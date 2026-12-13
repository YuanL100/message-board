# Message Board

A lightweight web message board system developed based on C/C++, supporting message posting, deletion, and administrator login functionality.

## Features

- 📝 **Message Posting** - Users can post messages
- 🗑️ **Message Management** - Administrators can delete messages
- 🔐 **Administrator Login** - Secure login verification mechanism
- 🔒 **Security Protection** - HTML escaping and URL decoding to prevent XSS attacks
- 📁 **Data Persistence** - Messages stored in local files

## Tech Stack

- **Backend**: C/C++ (POSIX Threads)
- **Web Server**: Custom HTTP Server
- **Frontend**: HTML + JavaScript
- **Build Tool**: CMake

## Project Structure

```
.
├── CMakeLists.txt          # CMake Build Configuration
├── main.cpp                # Program Entry Point
├── custom_handle.cpp       # Business Logic Handling
├── custom_handle.h         # Business Logic Header File
├── http.cpp                # HTTP Server Implementation
├── http.h                  # HTTP Server Header File
├── include/
│   └── myhead.h            # Common Header Files
├── wwwroot/                # Web Static Resources
│   ├── index.html          # Home Page
│   ├── login.html          # Login Page
│   ├── msgboard.html       # Message Board Page
│   ├── post.html           # Post Message Page
│   └── 404.html            # 404 Error Page
├── data/                   # Data Storage Directory
└── deploy/                 # Deployment Configuration
    └── thttpd.service      # systemd Service File
```

## Compilation & Build

### Environment Requirements

- GCC/G++ Compiler
- CMake
- POSIX Compatible System (Linux/Unix)

### Build Steps

```bash
# 1. Create build directory
mkdir build && cd build

# 2. Configure CMake
cmake ..

# 3. Compile
make

# 4. Run program (Default port 8080)
./message_board
```

### Custom Port

```bash
./message_board [port_number]
```

For example, run on port 8888:
```bash
./message_board 8888
```

## Usage

1. After starting the service, access `http://localhost:8080` in your browser
2. View the message board home page
3. Click the "Post Message" button to submit a new message
4. Administrators can log in via `/login.html` to delete messages

## Configuration

The following configurations can be modified in `custom_handle.cpp`:

```cpp
#define KB           // Buffer Size
#define HTML_SIZE    // HTML Escaping Buffer Size
```

The administrator key is not hard-coded: before first deployment, create an `admin.key` file in the program's working directory containing one line with your key (it is listed in `.gitignore` and never enters the repository).

## Directory Description

- `data/` - Stores message data files
- `wwwroot/` - Web static resource directory, containing HTML/CSS/JS files

## Deployment Recommendations

### Production Environment Deployment

You can use systemd service for management:

```bash
# Copy service file
sudo cp deploy/thttpd.service /etc/systemd/system/

# Start service
sudo systemctl start message_board

# Enable startup on boot
sudo systemctl enable message_board
```

### Security Recommendations

1. Modify the default administrator key
2. Use a firewall to restrict access ports
3. Consider using Nginx reverse proxy
4. Regularly back up the data directory

## License

This project is for learning and communication purposes only.

## Contribution Guidelines

Issues and Pull Requests are welcome!

---

If you have any questions, please submit an Issue for feedback.