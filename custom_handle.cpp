#include"custom_handle.h"
#include<myhead.h>
#include<vector>
#include<string>
#include<ctype.h>
#include<fstream>

#define KB 1024
#define HTML_SIZE (64*1024)
//管理员口令：删除留言时校验。口令不写死在代码里，首次校验时从运行目录下的
//admin.key 文件读取（该文件只放在服务器上，已加入 .gitignore，不进仓库）。
//文件缺失或为空时直接报错退出，避免悄悄放行。
static const std::string& admin_key()
{
    static std::string key = []{
        std::ifstream f("admin.key");
        std::string s;
        std::getline(f, s);
        while(!s.empty() && (s.back()=='\n' || s.back()=='\r' || s.back()==' ' || s.back()=='\t'))
            s.pop_back();
        if(s.empty())
        {
            fprintf(stderr, "错误：未找到管理员口令文件 admin.key，请在运行目录创建该文件并写入一行口令\n");
            exit(1);
        }
        return s;
    }();
    return key;
}
#define ADMIN_KEY (admin_key().c_str())

//-----留言板相关：全局数据-----------------------------------------
//定义一条留言的结构体
struct Message
{
    int id;             //留言编号（唯一，用于删除操作）
    std::string name;       //昵称
    std::string content;    //留言内容
    std::string time_str;   //发送时间（"年-月-日 时:分"，旧数据可能为空）
};

//全局留言列表（服务器进程的内存中存储所有留言）
std::vector<Message> g_messages;
//保护留言列表的互斥锁（服务器是多线程的，必须加锁）
pthread_mutex_t g_msg_lock = PTHREAD_MUTEX_INITIALIZER;
//下一个留言的编号（从1开始自增，删除不影响已分配的编号）
int g_next_id = 1;

//功能：URL解码，将%XX还原为原始字节，+还原为空格
//参数1：源字符串
//参数2：目标缓冲区
//参数3：目标缓冲区大小
static void url_decode(const char *src, char *dst, int dst_size)
{
    int i = 0;      //遍历源字符串
    int j = 0;      //填充目标缓冲区

    while(src[i] != '\0' && j < dst_size-1)
    {
        if(src[i]=='%' && isxdigit(src[i+1]) && isxdigit(src[i+2]))
        {
            //两位十六进制数字转换成一个字节
            char hex[3] = {src[i+1], src[i+2], '\0'};
            dst[j++] = (char)strtol(hex, NULL, 16);
            i += 3;
        }
        else if(src[i] == '+')
        {
            dst[j++] = ' ';     //+号在URL中表示空格
            i++;
        }
        else
        {
            dst[j++] = src[i++];    //普通字符直接拷贝
        }
    }
    dst[j] = '\0';      //将字符串补充完整
}

//功能：HTML转义，防止留言内容中的< > & "破坏页面结构（防注入）
//参数1：源字符串
//参数2：目标缓冲区
//参数3：目标缓冲区大小
static void html_escape(const char *src, char *dst, int dst_size)
{
    int j = 0;      //填充目标缓冲区

    for(int i=0; src[i]!='\0'; i++)
    {
        const char *rep = NULL;     //记录需要替换成的实体字符串
        switch(src[i])
        {
            case '<': rep = "&lt;";   break;
            case '>': rep = "&gt;";   break;
            case '&': rep = "&amp;";  break;
            case '"': rep = "&quot;"; break;
            default:  break;
        }

        if(rep != NULL)     //该字符需要转义
        {
            int len = strlen(rep);
            if(j + len >= dst_size) break;      //防止越界
            strcpy(dst+j, rep);
            j += len;
        }
        else                //普通字符直接拷贝
        {
            if(j >= dst_size-1) break;          //防止越界
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';      //将字符串补充完整
}

//功能：存储转义，把反斜杠转成\\，把换行转成\n两个字面字符
//说明：数据文件一行存一条留言，换行必须编码，否则会破坏行结构
//参数1：源字符串
//参数2：目标缓冲区
//参数3：目标缓冲区大小
static void escape_content(const char *src, char *dst, int dst_size)
{
    int j = 0;      //填充目标缓冲区

    for(int i=0; src[i]!='\0' && j<dst_size-3; i++)
    {
        if(src[i] == '\\')          //反斜杠转义成两个反斜杠
        {
            dst[j++] = '\\';
            dst[j++] = '\\';
        }
        else if(src[i] == '\n')     //换行转义成 \n 两个字面字符
        {
            dst[j++] = '\\';
            dst[j++] = 'n';
        }
        else
        {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

//功能：加载还原，把\\n还原成换行，把\\\\还原成反斜杠
//参数1：源字符串
//参数2：输出字符串（引用传参）
static void unescape_content(const char *src, std::string &dst)
{
    for(int i=0; src[i]!='\0'; i++)
    {
        if(src[i]=='\\' && src[i+1]=='n')       //\n 还原成换行
        {
            dst += '\n';
            i++;
        }
        else if(src[i]=='\\' && src[i+1]=='\\') //\\ 还原成反斜杠
        {
            dst += '\\';
            i++;
        }
        else
        {
            dst += src[i];
        }
    }
}

//功能：将一条留言追加写入磁盘文件，实现永久保存
//参数1：留言编号
//参数2：发送时间字符串
//参数3：昵称
//参数4：留言内容
//说明：存储格式为一行一条留言：编号|昵称|内容|时间\n
//      昵称中的|会替换成空格；内容中的换行和反斜杠先转义再存储
static int save_message(int id, const char *time_str, char *name, char *content)
{
    //清理会破坏存储格式的字符：昵称和内容中的|与换行（换行由转义函数处理）
    for(int i=0; name[i]!='\0'; i++)
    {
        if(name[i]=='|' || name[i]=='\n') name[i] = ' ';
    }
    for(int i=0; content[i]!='\0'; i++)
    {
        if(content[i]=='|') content[i] = ' ';
    }

    //内容转义：换行和反斜杠编码存储，加载时再还原
    char esc[4096] = "";
    escape_content(content, esc, sizeof(esc));

    //打开数据文件：不存在则创建，O_APPEND保证每次写入都追加到文件末尾
    int fd = open("../data/messages.txt", O_WRONLY|O_CREAT|O_APPEND, 0644);
    if(fd == -1)
    {
        perror("open messages.txt error");
        return -1;
    }

    //组装一行记录：编号|昵称|内容|时间\n
    char line[6144] = "";
    snprintf(line, sizeof(line), "%d|%s|%s|%s\n", id, name, esc, time_str);

    write(fd, line, strlen(line));      //将这一行写入文件
    close(fd);
    return 0;
}

//功能：服务器启动时，把磁盘文件中的历史留言读入内存
//说明：在创建线程之前调用，此时还没有并发，不需要加锁
void load_messages()
{
    //以只读方式打开数据文件，首次运行文件不存在时直接返回
    int fd = open("../data/messages.txt", O_RDONLY);
    if(fd == -1)
    {
        printf("暂无历史留言文件，从空墙开始\n");
        return;
    }

    //获取文件大小，申请一块刚好装下整个文件的缓冲区
    struct stat st;
    fstat(fd, &st);
    char *buf = (char *)malloc(st.st_size + 1);

    //将整个文件一次性读入缓冲区
    int ret = read(fd, buf, st.st_size);
    buf[ret] = '\0';
    close(fd);

    //按行解析：新格式为 编号|昵称|内容|时间，兼容旧的 编号|昵称|内容 和 昵称|内容
    char *save = NULL;                      //strtok_r的分段游标
    char *line = strtok_r(buf, "\n", &save);
    while(line != NULL)
    {
        if(line[0] != '\0')                 //跳过空行
        {
            char *save2 = NULL;             //按|分段的游标，每行都要重置
            char *t1 = strtok_r(line, "|", &save2);
            char *t2 = strtok_r(NULL, "|", &save2);
            char *t3 = strtok_r(NULL, "|", &save2);
            char *t4 = strtok_r(NULL, "|", &save2);

            int id = 0;
            const char *nm = NULL;
            std::string ct;                 //还原转义后的内容
            const char *tm = "";            //时间字段，缺省为空

            if(t3 != NULL)                  //三段及以上：带编号的格式
            {
                id = atoi(t1);
                nm = t2;
                unescape_content(t3, ct);   //内容还原换行和反斜杠
                if(t4 != NULL) tm = t4;     //四段：带时间
                if(id >= g_next_id) g_next_id = id + 1;     //推进编号计数器
            }
            else if(t2 != NULL)             //两段旧格式：自动分配编号
            {
                id = g_next_id++;
                nm = t1;
                unescape_content(t2, ct);
            }
            else                            //格式不合法，跳过这一行
            {
                line = strtok_r(NULL, "\n", &save);
                continue;
            }

            g_messages.push_back({id, nm, ct, tm});
        }
        line = strtok_r(NULL, "\n", &save);
    }

    free(buf);
    printf("已从文件恢复 %d 条历史留言\n", (int)g_messages.size());
}

//功能：把内存中的全部留言重写到磁盘文件（删除留言后使用）
//说明：以 O_TRUNC 打开文件会先清空原内容，再逐条写入
static void rewrite_file()
{
    //清空并重建数据文件
    int fd = open("../data/messages.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644);
    if(fd == -1)
    {
        perror("rewrite messages.txt error");
        return;
    }

    //逐条写入：编号|昵称|内容|时间\n
    for(int i=0; i<(int)g_messages.size(); i++)
    {
        char esc[4096] = "";
        escape_content(g_messages[i].content.c_str(), esc, sizeof(esc));

        char line[6144] = "";
        snprintf(line, sizeof(line), "%d|%s|%s|%s\n",
                 g_messages[i].id, g_messages[i].name.c_str(), esc, g_messages[i].time_str.c_str());
        write(fd, line, strlen(line));
    }
    close(fd);
}

//功能：删除指定编号的留言（内存和磁盘文件同步删除）
//参数1：套接字文件描述符
//参数2：要删除的留言编号
static int handle_del(int sock, int id)
{
    //加锁：查找并删除内存中的留言
    pthread_mutex_lock(&g_msg_lock);

    int found = 0;      //标记是否找到
    for(int i=0; i<(int)g_messages.size(); i++)
    {
        if(g_messages[i].id == id)
        {
            g_messages.erase(g_messages.begin() + i);
            found = 1;
            break;
        }
    }

    if(found == 1)
    {
        rewrite_file();     //内存已变，重写文件保持两边一致
        printf("已删除编号为 %d 的留言\n", id);
    }

    pthread_mutex_unlock(&g_msg_lock);

    //回复网页端删除结果
    const char *reply = (found == 1) ? "OK" : "没找到该留言";
    send(sock, reply, strlen(reply), 0);
    return 0;
}

//功能：处理发表留言的请求，将留言存入全局列表
static int handle_msg(int sock, char *req_buf)
{
    char name[64] = "";         //存储解码后的昵称
    char content[1024] = "";    //存储解码后的留言内容

    //解析数据，格式为：name=xxx&content=yyy（沿用现有登录解析的指针风格）
    char *name_s = strstr(req_buf, "name=");
    char *content_s = strstr(req_buf, "content=");
    if(name_s == NULL || content_s == NULL)
    {
        //参数不完整，直接返回错误
        send(sock, "参数错误", strlen("参数错误"), 0);
        return -1;
    }

    name_s += strlen("name=");      //锁定昵称的起始位置
    *(content_s-1) = '\0';          //将昵称部分截断成字符串
    content_s += strlen("content=");//锁定留言内容的起始位置

    //URL解码，中文经过编码传输，必须解码后才能正常显示
    url_decode(name_s, name, sizeof(name));
    url_decode(content_s, content, sizeof(content));

    //生成发送时间：格式为 年-月-日 时:分
    char time_str[32] = "";
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M", t);

    //加锁后存入全局留言列表（多线程环境必须保护共享数据）
    pthread_mutex_lock(&g_msg_lock);
    //分配编号，写入磁盘文件（内部会清理|并转义换行），再存入内存，保证两边一致
    int id = g_next_id++;
    save_message(id, time_str, name, content);
    g_messages.push_back({id, name, content, time_str});
    pthread_mutex_unlock(&g_msg_lock);

    printf("收到留言：%s -> %s\n", name, content);

    //回复网页端，表示留言成功
    send(sock, "OK", 2, 0);
    return 0;
}

//功能：处理获取留言列表的请求，把全部留言组装成HTML片段返回
static int show_msg(int sock)
{
    //使用std::string动态拼接HTML，留言再多也不会撑爆固定大小的缓冲区
    std::string reply;

    //加锁遍历（读共享数据同样需要加锁）
    pthread_mutex_lock(&g_msg_lock);

    //倒序遍历，最新的留言显示在最上面
    for(int i=(int)g_messages.size()-1; i>=0; i--)
    {
        char name[128] = "";        //转义后的昵称
        char content[2048] = "";    //转义后的留言内容
        html_escape(g_messages[i].name.c_str(), name, sizeof(name));
        html_escape(g_messages[i].content.c_str(), content, sizeof(content));

        //转义后把换行转换成<br>标签，实现留言换行原样显示
        std::string html_content;
        for(int k=0; content[k]!='\0'; k++)
        {
            if(content[k] == '\n')
            {
                html_content += "<br>";
            }
            else
            {
                html_content += content[k];
            }
        }

        //组装一条留言的HTML结构，样式类名交给前端css定义
        //note上携带data-id属性，删除按钮点击时调用前端delMsg(id)函数
        reply += "<div class=\"note\" data-id=\"" + std::to_string(g_messages[i].id) + "\">";
        reply += "<button class=\"note-del\" onclick=\"delMsg(" + std::to_string(g_messages[i].id) + ")\">&times;</button>";
        reply += "<div class=\"note-name\">";
        reply += name;
        reply += "</div>";
        reply += "<div class=\"note-content\">";
        reply += html_content;
        reply += "</div>";

        //发送时间：旧数据没有时间时就不渲染时间标签
        if(!g_messages[i].time_str.empty())
        {
            reply += "<div class=\"note-time\">";
            reply += g_messages[i].time_str;
            reply += "</div>";
        }

        reply += "</div>";
    }

    pthread_mutex_unlock(&g_msg_lock);

    //将组装好的HTML片段整体发送给网页端
    send(sock, reply.c_str(), reply.size(), 0);
    return 0;
}

//处理求和的相关逻辑
static int handle_add(int sock, const char * req_buf)
{
    int num1, num2;     //存储传过来的两个数据

    //使用函数，将数据解析出来
    sscanf(req_buf, "\"data1=%ddata2=%d\"", &num1, &num2);
    printf("num1 = %d, num2 = %d\n", num1, num2);

    char reply_buf[HTML_SIZE] = "";
    sprintf(reply_buf, "%d", num1+num2);      //将和转换为字符串
    printf("reply_buf = %s\n", reply_buf);

    send(sock, reply_buf, strlen(reply_buf), 0);

    
    return 0;

}


//定义有关处理登录界面的函数
int handle_login(int sock, char *req_buf)
{
    char reply_buf[HTML_SIZE] = "";          //定义用于回复消息的容器

    //解析数据
    char *uname = strstr(req_buf, "username=");      //将uname指针锁定到账号的起始位置
    //将指针进行偏移
    uname += strlen("username=");
    char *ptr = strstr(req_buf, "password=");         //锁定密码的位置
    *(ptr-1) = '\0';                       //将账号部分整成字符串

    //锁定密码
    char *passwd = ptr + strlen("password=");
    printf("账号：%s    密码：%s\n", uname, passwd);

    //判断账号和密码是否匹配：登录成功的逻辑--->当账号和密码相等表示登录成功
    if(strcmp(uname, passwd) == 0)
    {
        //程序执行至此，表示登录成功，此时可以跳转到首页
        sprintf(reply_buf, "<script>localStorage.setItem('usr_user_name', '%s'); </script>", uname);    //用户名
        strcat(reply_buf, "<script>window.location.href='/index.html'; </script>");                //要跳转的页面

        //消息已经组装成功，此时发给网页端
        send(sock, reply_buf, strlen(reply_buf), 0);

    }

    return 0;

}

//处理相关数据使用的函数
int parse_and_process(int sock, const char *querry_string, char * req_buf)
{
    //留言板：GET请求携带checkkey=口令，用于进入管理模式前校验口令
    if(querry_string != NULL && strstr(querry_string, "checkkey=") != NULL)
    {
        char key[64] = "";
        //口令经URL编码传输，先解码再与正确口令比较
        url_decode(strstr(querry_string, "checkkey=") + 9, key, sizeof(key));

        if(strcmp(key, ADMIN_KEY) == 0)
        {
            send(sock, "OK", 2, 0);     //口令正确
        }
        else
        {
            send(sock, "口令错误", strlen("口令错误"), 0);     //口令错误
        }
        return 0;
    }

    //留言板：GET请求携带del=编号&key=口令，表示删除留言（仅管理员）
    if(querry_string != NULL && strstr(querry_string, "del=") != NULL)
    {
        //解析要删除的编号
        int del_id = atoi(strstr(querry_string, "del=") + 4);

        //校验管理员口令
        const char *key_s = strstr(querry_string, "key=");
        if(key_s != NULL && strcmp(key_s + 4, ADMIN_KEY) == 0)
        {
            return handle_del(sock, del_id);
        }

        //口令不正确，拒绝删除
        send(sock, "口令错误", strlen("口令错误"), 0);
        return -1;
    }

    //留言板：GET请求携带list=1，表示拉取全部留言
    if(querry_string != NULL && strstr(querry_string, "list=1"))
    {
        return show_msg(sock);
    }

    //留言板：POST请求携带name=和content=，表示发表留言
    if(strstr(req_buf, "name=") && strstr(req_buf, "content="))
    {
        return handle_msg(sock, req_buf);
    }

    //先处理求和请求  "hello world"   , world
    if(strstr(req_buf, "data1=") && strstr(req_buf, "data2="))
    {
        return handle_add(sock, req_buf);

    }else if(strstr(req_buf,"username=") && strstr(req_buf,"password="))
    {
        //处理登录请求
        return handle_login(sock, req_buf);
    }else
    {
        //处理其他请求
    }

    return 0;

}