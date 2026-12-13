# 留言板 (Message Board)

一个基于 C/C++ 开发的轻量级 Web 留言板系统，支持消息发布、删除和管理员登录功能。

## 功能特性

- 📝 **消息发布** - 用户可以发布留言
- 🗑️ **消息管理** - 管理员可以删除留言
- 🔐 **管理员登录** - 安全的登录验证机制
- 🔒 **安全防护** - HTML 转义和 URL 解码，防止 XSS 攻击
- 📁 **数据持久化** - 消息存储在本地文件中

## 技术栈

- **后端**: C/C++ (POSIX 线程)
- **Web 服务器**: 自定义 HTTP 服务器
- **前端**: HTML + JavaScript
- **构建工具**: CMake

## 项目结构

```
.
├── CMakeLists.txt          # CMake 构建配置
├── main.cpp                # 程序入口
├── custom_handle.cpp       # 业务逻辑处理
├── custom_handle.h         # 业务逻辑头文件
├── http.cpp                # HTTP 服务器实现
├── http.h                  # HTTP 服务器头文件
├── include/
│   └── myhead.h            # 公共头文件
├── wwwroot/                # Web 静态资源
│   ├── index.html          # 首页
│   ├── login.html          # 登录页面
│   ├── msgboard.html       # 留言板页面
│   ├── post.html           # 发布留言页面
│   └── 404.html            # 404 错误页面
├── data/                   # 数据存储目录
└── deploy/                 # 部署配置
    └── thttpd.service      # systemd 服务文件
```

## 编译构建

### 环境要求

- GCC/G++ 编译器
- CMake
- POSIX 兼容系统 (Linux/Unix)

### 编译步骤

```bash
# 1. 创建构建目录
mkdir build && cd build

# 2. 配置 CMake
cmake ..

# 3. 编译
make

# 4. 运行程序 (默认端口 8080)
./message_board
```

### 自定义端口

```bash
./message_board [端口号]
```

例如在端口 8888 上运行：
```bash
./message_board 8888
```

## 使用方法

1. 启动服务后，在浏览器中访问 `http://localhost:8080`
2. 查看留言板首页
3. 点击"发布留言"按钮提交新留言
4. 管理员可通过 `/login.html` 登录后删除留言

## 配置说明

在 `custom_handle.cpp` 中可以修改以下配置：

```cpp
#define KB           // 缓冲区大小
#define HTML_SIZE    // HTML 转义缓冲区大小
```

管理员口令不写在代码里：首次部署前，在程序运行目录新建 `admin.key` 文件，写入一行口令即可（该文件已加入 `.gitignore`，不会进仓库）。

## 目录说明

- `data/` - 存放留言数据文件
- `wwwroot/` - Web 静态资源目录，包含 HTML/CSS/JS 文件

## 部署建议

### 生产环境部署

可以使用 systemd 服务进行管理：

```bash
# 复制服务文件
sudo cp deploy/thttpd.service /etc/systemd/system/

# 启动服务
sudo systemctl start message_board

# 设置开机自启
sudo systemctl enable message_board
```

### 安全建议

1. 修改默认的管理员密钥
2. 使用防火墙限制访问端口
3. 考虑使用 Nginx 反向代理
4. 定期备份数据目录

## 许可证

本项目仅供学习交流使用。

## 贡献指南

欢迎提交 Issue 和 Pull Request！

---

如有问题，请提交 Issue 反馈。