#include "conn_worker.h"

#include "fs.h"
#include "http_parse.h"
#include "http_response.h"
#include "log.h"
#include "mime.h"

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/types.h>
#include <unistd.h>

/* 将 sockaddr 转换为可打印的 IP 与端口。 */
static void format_client_addr(const struct sockaddr_storage *addr,
                               char *ip_out,
                               size_t ip_out_size,
                               int *port_out) {
    // 指向 IPv4/IPv6 地址字段的统一指针。
    void *src = NULL;
    // 输出端口（主机字节序）。
    int port = 0;

    if (addr->ss_family == AF_INET) {
        const struct sockaddr_in *addr4 = (const struct sockaddr_in *)addr;
        src = (void *)&addr4->sin_addr;
        port = ntohs(addr4->sin_port);
    } else if (addr->ss_family == AF_INET6) {
        const struct sockaddr_in6 *addr6 = (const struct sockaddr_in6 *)addr;
        src = (void *)&addr6->sin6_addr;
        port = ntohs(addr6->sin6_port);
    }

    if (src == NULL || inet_ntop(addr->ss_family, src, ip_out, (socklen_t)ip_out_size) == NULL) {
        snprintf(ip_out, ip_out_size, "unknown");
    }
    *port_out = port;
}

/* 整数夹取函数。 */
static int clamp_int(int min_v, int max_v, int v) {
    if (v < min_v) {
        return min_v;
    }
    if (v > max_v) {
        return max_v;
    }
    return v;
}

/* 根据活跃连接数计算 idle timeout。 */
static int compute_idle_timeout_sec(const server_config_t *config) {
    // 当前活跃连接数。
    int active = atomic_load(&config->active_connections);
    // 原始超时值：30 - active_connections。
    int raw_timeout = 30 - active;
    return clamp_int(2, 30, raw_timeout);
}

/* 查找一个完整 HTTP 头的结束位置（返回结束偏移）。 */
static int find_request_end(const char *buf, size_t used, size_t *req_end) {
    // 扫描索引。
    size_t i;

    if (buf == NULL || req_end == NULL) {
        return -1;
    }

    for (i = 0; i + 3 < used; ++i) {
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            *req_end = i + 4;
            return 1;
        }
    }
    for (i = 0; i + 1 < used; ++i) {
        if (buf[i] == '\n' && buf[i + 1] == '\n') {
            *req_end = i + 2;
            return 1;
        }
    }
    return 0;
}

/* 等待 socket 可读，超时返回 0。 */
static int wait_readable(int fd, int timeout_sec) {
    // 读事件集合。
    fd_set readfds;
    // select 超时结构体。
    struct timeval tv;
    // select 返回码。
    int rc;

    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    tv.tv_sec = timeout_sec;
    tv.tv_usec = 0;

    for (;;) {
        rc = select(fd + 1, &readfds, NULL, NULL, &tv);
        if (rc < 0 && errno == EINTR) {
            continue;
        }
        return rc;
    }
}

/* 读取并拼出一个完整请求头，支持连接复用时的残留字节。 */
static int recv_one_request(int client_fd,
                            char *buf,
                            size_t buf_size,
                            size_t *used,
                            size_t *req_end,
                            int timeout_sec) {
    // 头部结束查找结果（1=找到，0=未找到）。
    int found;

    if (buf == NULL || used == NULL || req_end == NULL || buf_size < 2) {
        return -1;
    }

    found = find_request_end(buf, *used, req_end);
    if (found == 1) {
        return 1;
    }
    if (found < 0) {
        return -1;
    }

    for (;;) {
        // 等待可读的返回值（0=超时，>0=可读，<0=错误）。
        int wait_rc = wait_readable(client_fd, timeout_sec);
        // 本次读取到的字节数。
        ssize_t n;

        if (wait_rc == 0) {
            return 0;
        }
        if (wait_rc < 0) {
            return -1;
        }
        if (*used + 1 >= buf_size) {
            return -1;
        }

        n = read(client_fd, buf + *used, buf_size - *used - 1);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return -1;
        }

        *used += (size_t)n;
        buf[*used] = '\0';

        found = find_request_end(buf, *used, req_end);
        if (found == 1) {
            return 1;
        }
        if (found < 0) {
            return -1;
        }
    }
}

/* 根据协议版本和 Connection 头决定是否保持连接。 */
static int should_keep_alive(const http_request_t *req, int has_close, int has_keep_alive) {
    if (strcmp(req->version, "HTTP/1.1") == 0) {
        return has_close ? 0 : 1;
    }
    if (strcmp(req->version, "HTTP/1.0") == 0) {
        return has_keep_alive ? 1 : 0;
    }
    return 0;
}

/* 生成当前响应的协议与连接选项。 */
static void build_response_opts(const http_request_t *req, int keep_alive, http_response_opts_t *opts) {
    opts->http_version = (strcmp(req->version, "HTTP/1.1") == 0) ? "HTTP/1.1" : "HTTP/1.0";
    opts->keep_alive = keep_alive;
}

/* 连接处理线程入口：支持 HTTP/1.1 keep-alive + idle timeout。 */
static void *worker_main(void *opaque) {
    // 线程参数，包含 client fd 和地址等上下文。
    worker_args_t *args = (worker_args_t *)opaque;
    // 客户端 IP 文本缓冲区。
    char ip[INET6_ADDRSTRLEN];
    // 客户端端口。
    int port = 0;
    // 接收缓冲区（可容纳多个连续请求头）。
    char request_buf[65536];
    // 缓冲区当前有效字节数。
    size_t used = 0;
    // 当前请求头结束偏移。
    size_t req_end = 0;
    // 解析后的请求行结构体。
    http_request_t request;
    // 规范化后的 URL 路径。
    char normalized_path[1024];
    // 文档根目录拼接后的绝对路径。
    char absolute_path[PATH_MAX];
    // 要发送的文件描述符。
    int file_fd = -1;
    // 文件总字节数（用于 Content-Length）。
    off_t file_size = 0;
    // 文件系统模块返回的状态码（0 表示成功）。
    int fs_status = 0;
    // 路径规范化阶段返回的 HTTP 状态码。
    int path_status = 0;
    // Connection: close 是否出现。
    int has_close = 0;
    // Connection: keep-alive 是否出现。
    int has_keep_alive = 0;
    // 当前请求的 keep-alive 决策。
    int keep_alive = 0;
    // 当前请求的 idle timeout（秒）。
    int idle_timeout_sec = 0;
    // 响应 Content-Type。
    const char *content_type;
    // 响应选项（版本 + Connection）。
    http_response_opts_t resp_opts = {"HTTP/1.0", 0};

    format_client_addr(&args->client_addr, ip, sizeof(ip), &port);
    log_info("Accepted connection from %s:%d (fd=%d)", ip, port, args->client_fd);

    for (;;) {
        // 接收阶段返回值（1=读到完整请求，0=超时，-1=错误/断开）。
        int recv_state;

        idle_timeout_sec = compute_idle_timeout_sec(args->config);
        recv_state = recv_one_request(args->client_fd,
                                      request_buf,
                                      sizeof(request_buf),
                                      &used,
                                      &req_end,
                                      idle_timeout_sec);
        if (recv_state == 0) {
            log_info("Idle timeout from %s:%d (fd=%d, timeout=%ds)", ip, port, args->client_fd, idle_timeout_sec);
            break;
        }
        if (recv_state < 0) {
            if (used > 0) {
                log_error("Failed to read complete request from %s:%d", ip, port);
                (void)http_response_send_simple(args->client_fd, 400, http_response_reason_phrase(400));
            }
            break;
        }

        if (http_parse_request_line(request_buf, req_end, &request) != 0) {
            log_error("Malformed request from %s:%d", ip, port);
            (void)http_response_send_simple(args->client_fd, 400, http_response_reason_phrase(400));
            break;
        }
        if (http_parse_connection_header(request_buf, req_end, &has_close, &has_keep_alive) != 0) {
            log_error("Malformed headers from %s:%d", ip, port);
            (void)http_response_send_simple(args->client_fd, 400, http_response_reason_phrase(400));
            break;
        }

        keep_alive = should_keep_alive(&request, has_close, has_keep_alive);
        build_response_opts(&request, keep_alive, &resp_opts);

        log_info("Request %s:%d -> %s %s %s (keep_alive=%d, timeout=%ds)",
                 ip,
                 port,
                 request.method,
                 request.path,
                 request.version,
                 keep_alive,
                 idle_timeout_sec);

        if (strcmp(request.method, "GET") != 0) {
            (void)http_response_send_simple_ex(args->client_fd,
                                               400,
                                               http_response_reason_phrase(400),
                                               &resp_opts);
            keep_alive = 0;
            goto post_request;
        }

        path_status = fs_normalize_request_path(request.path, normalized_path, sizeof(normalized_path));
        if (path_status != FS_PATH_OK) {
            (void)http_response_send_simple_ex(args->client_fd,
                                               path_status,
                                               http_response_reason_phrase(path_status),
                                               &resp_opts);
            goto post_request;
        }

        if (fs_join_path(args->config->document_root, normalized_path, absolute_path, sizeof(absolute_path)) != 0) {
            (void)http_response_send_simple_ex(args->client_fd,
                                               400,
                                               http_response_reason_phrase(400),
                                               &resp_opts);
            keep_alive = 0;
            goto post_request;
        }

        fs_status = fs_open_readonly(args->config->document_root, absolute_path, &file_fd, &file_size);
        if (fs_status != 0) {
            (void)http_response_send_simple_ex(args->client_fd,
                                               fs_status,
                                               http_response_reason_phrase(fs_status),
                                               &resp_opts);
            goto post_request;
        }

        content_type = mime_from_path(absolute_path);
        if (http_response_send_file_ex(args->client_fd, file_fd, file_size, content_type, &resp_opts) != 0) {
            log_error("Failed to send file response for %s", absolute_path);
            keep_alive = 0;
        }

post_request:
        if (file_fd >= 0) {
            close(file_fd);
            file_fd = -1;
        }
        if (used > req_end) {
            memmove(request_buf, request_buf + req_end, used - req_end);
            used -= req_end;
        } else {
            used = 0;
        }
        req_end = 0;

        if (!keep_alive) {
            break;
        }
    }

    // 连接归还后剩余活动连接数。
    int remaining_active = atomic_fetch_sub(&args->config->active_connections, 1) - 1;
    if (close(args->client_fd) != 0) {
        log_error("close(%d) failed: %s", args->client_fd, strerror(errno));
    }
    log_info("Connection closed (fd=%d), active_connections=%d", args->client_fd, remaining_active);

    free(args);
    return NULL;
}

/* 创建 worker 线程。 */
int conn_worker_spawn(pthread_t *thread_id, worker_args_t *args) {
    // pthread_create 返回码。
    int rc;

    rc = pthread_create(thread_id, NULL, worker_main, args);
    if (rc != 0) {
        return -1;
    }
    return 0;
}
