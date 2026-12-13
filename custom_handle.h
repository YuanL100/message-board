#ifndef CUSTOM_HANDLE_H
#define CUSTOM_HANDLE_H

int parse_and_process(int sock, const char *querry_string, char * req_buf);

//声明加载历史留言函数：服务器启动时调用，把磁盘文件中的留言读入内存
void load_messages();


#endif