# PA1 Web Server（中文说明）

## 1. 项目简介

这是一个为课程 PA1 作业实现的简易 Web Server（C 语言，多线程模型）。  
项目目标是满足作业中的核心要求：在 Linux 环境下，提供基础静态文件服务，并支持必要的 HTTP 行为与错误处理。

当前实现重点包括：

- 支持 HTTP/1.0
- 支持部分 HTTP/1.1（keep-alive + timeout heuristic）
- 仅支持 `GET`
- 支持静态资源类型：`HTML`、`TXT`、`JPG`、`GIF`
- 支持状态码：`200`、`400`、`403`、`404`
- 响应头包含：`Date`、`Content-Type`、`Content-Length`
- 具备目录穿越与 root 越界防护
- 日志双写：终端 + `logs/server_YYYYMMDD_HHMMSS.txt`

## 2. 运行环境

建议环境：

- WSL2 Ubuntu（已在 Ubuntu 24.04 测试）
- `gcc`
- `make`
- `pthread`
- `curl`（测试）


## 3. 功能与模块

### 3.1 启动与配置

- `src/main.c`  
  程序入口，初始化日志、解析参数、启动服务器。
- `src/config.c` + `src/config.h`  
  解析 `-document_root` 和 `-port`，检查合法性（端口范围 8000-9999，目录存在）。

### 3.2 服务端并发模型

- `src/server.c` + `src/server.h`  
  负责 `socket/bind/listen/accept`，每个连接创建一个 worker 线程。
- `src/conn_worker.c` + `src/conn_worker.h`  
  处理单连接请求流程；支持 HTTP/1.1 持久连接；使用动态超时策略：
  `clamp(2, 30, 30 - active_connections)`。

### 3.3 HTTP解析响应

- `src/http_parse.c` + `src/http_parse.h`  
  解析 request line，解析 `Connection` 头（`close/keep-alive`）。
- `src/http_response.c` + `src/http_response.h`  
  组装并发送响应头/响应体，支持可配置 `HTTP/1.0` 或 `HTTP/1.1` 与 `Connection` 策略。

### 3.4 安全

- `src/fs.c` + `src/fs.h`  
  路径规范化、真实路径拼接、文件只读打开、权限检查、root 越界检查（含 symlink 场景）。
- `src/mime.c` + `src/mime.h`  
  扩展名到 MIME 的映射（html/txt/jpg/gif）。

### 3.5 日志工具

- `src/log.c` + `src/log.h`  
  线程安全日志；启动时自动创建 `logs/`；日志双写到终端和文件。
- `src/util.c` + `src/util.h`  
  RFC1123 时间格式化（用于 Date 头和日志时间）。

## 4. 运行与测试方法

### 4.1 编译启动

```bash
cd /home/tsechong/pa1
make
./server -document_root /tmp/pa1_www -port 8888
```

清理：

```bash
make clean
```

### 4.2 测试准备

```bash
ROOT=/tmp/pa1_www
rm -rf "$ROOT"
mkdir -p "$ROOT"
printf '<html><body>index ok</body></html>\n' > "$ROOT/index.html"
printf 'text ok\n' > "$ROOT/test.txt"
printf 'secret\n' > "$ROOT/secret.txt"
chmod 000 "$ROOT/secret.txt"
ln -sf /etc/passwd "$ROOT/leak"
```

### 4.3 基础功能测试（curl）

```bash
curl -v http://127.0.0.1:8888/
curl -v http://127.0.0.1:8888/test.txt
curl -v http://127.0.0.1:8888/not_found.html
curl -v -X POST http://127.0.0.1:8888/
curl -v http://127.0.0.1:8888/secret.txt
```

预期状态码：`200 / 200 / 404 / 400 / 403`

### 4.4 安全测试（路径穿越）

```bash
curl -v --path-as-is http://127.0.0.1:8888/../etc/passwd
curl -v --path-as-is http://127.0.0.1:8888/%2e%2e/etc/passwd
curl -v http://127.0.0.1:8888/leak
```

预期状态码：均为 `403`

### 4.5 HTTP/1.1 keep-alive 与超时测试

```bash
curl -v --http1.1 http://127.0.0.1:8888/test.txt
curl -v --http1.1 -H "Connection: close" http://127.0.0.1:8888/test.txt
```

观察点：

- HTTP/1.1 默认返回 `Connection: keep-alive`
- 显式 `Connection: close` 时返回 `Connection: close`
- 高并发时，空闲连接会被更短 timeout 回收（见日志）

### 4.6 日志位置

- 终端实时输出
- 文件日志：`logs/server_YYYYMMDD_HHMMSS.txt`
