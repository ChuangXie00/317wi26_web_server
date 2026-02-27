# PA1 Web Server

## 1. Project Overview

This project is a lightweight Web Server implemented in C for the PA1 assignment, using a multi-threaded model.
Its goal is to satisfy the core assignment requirements on Linux/WSL by serving static files and handling essential HTTP behaviors.

Current implemented highlights:

- HTTP/1.0 support
- Partial HTTP/1.1 support (keep-alive + timeout heuristic)
- `GET` only
- Static resource types: `HTML`, `TXT`, `JPG`, `GIF`
- Status codes: `200`, `400`, `403`, `404`
- Required headers: `Date`, `Content-Type`, `Content-Length`
- Directory traversal and document-root escape protection
- Dual logging: terminal + `logs/server_YYYYMMDD_HHMMSS.txt`

## 2. Environment

Recommended environment:

- WSL2 Ubuntu (tested on Ubuntu 24.04)
- `gcc` 
- `make`
- `pthread`
- `curl` (testing)

## 3. Features and Modules

### 3.1 Bootstrap and Configuration

- `src/main.c`  
  Program entry point; initializes logging, parses arguments, and starts the server.
- `src/config.c` + `src/config.h`  
  Parses `-document_root` and `-port`; validates input (port range 8000-9999, root directory exists).

### 3.2 Server and Concurrency Model

- `src/server.c` + `src/server.h`  
  Handles `socket/bind/listen/accept`; creates one worker thread per connection.
- `src/conn_worker.c` + `src/conn_worker.h`  
  Handles per-connection request processing; supports HTTP/1.1 persistent connections; applies dynamic timeout:
  `clamp(2, 30, 30 - active_connections)`.

### 3.3 HTTP Parsing and Response

- `src/http_parse.c` + `src/http_parse.h`  
  Parses request line and `Connection` header (`close` / `keep-alive`).
- `src/http_response.c` + `src/http_response.h`  
  Builds and sends response headers/body; supports configurable `HTTP/1.0` or `HTTP/1.1` and `Connection` behavior.

### 3.4 File Handling and Security

- `src/fs.c` + `src/fs.h`  
  Path normalization, real-path resolution, read-only open, permission checks, and document-root boundary checks (including symlink escape cases).
- `src/mime.c` + `src/mime.h`  
  Extension-to-MIME mapping (`html/txt/jpg/gif`).

### 3.5 Logging and Utilities

- `src/log.c` + `src/log.h`  
  Thread-safe logging; auto-creates `logs/`; dual output to terminal and file.
- `src/util.c` + `src/util.h`  
  RFC1123 time formatting (used by `Date` header and logs).

## 4. Build, Run, and Test

### 4.1 Build and Run

```bash
cd /home/tsechong/pa1
make
./server -document_root /tmp/pa1_www -port 8888
```

Clean:

```bash
make clean
```

### 4.2 Test Data Setup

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

### 4.3 Basic Functional Tests (curl)

```bash
curl -v http://127.0.0.1:8888/
curl -v http://127.0.0.1:8888/test.txt
curl -v http://127.0.0.1:8888/not_found.html
curl -v -X POST http://127.0.0.1:8888/
curl -v http://127.0.0.1:8888/secret.txt
```

Expected status codes: `200 / 200 / 404 / 400 / 403`

### 4.4 Security Tests (Path Traversal)

```bash
curl -v --path-as-is http://127.0.0.1:8888/../etc/passwd
curl -v --path-as-is http://127.0.0.1:8888/%2e%2e/etc/passwd
curl -v http://127.0.0.1:8888/leak
```

Expected status codes: all `403`

### 4.5 HTTP/1.1 Keep-Alive and Timeout Checks

```bash
curl -v --http1.1 http://127.0.0.1:8888/test.txt
curl -v --http1.1 -H "Connection: close" http://127.0.0.1:8888/test.txt
```

What to verify:

- HTTP/1.1 returns `Connection: keep-alive` by default
- Explicit `Connection: close` returns `Connection: close`
- Under higher concurrency, idle connections are reclaimed faster (see logs)

### 4.6 Log Location

- Real-time terminal output
- File logs at `logs/server_YYYYMMDD_HHMMSS.txt`
