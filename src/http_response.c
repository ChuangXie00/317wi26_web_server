#include "http_response.h"

#include "util.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* 将缓冲区完整写入 socket，处理短写与 EINTR。 */
static int send_all(int fd, const void *buf, size_t len) {
    // 当前已发送的字节数。
    size_t sent = 0;
    // 发送缓冲区的字节视图。
    const char *data = (const char *)buf;

    while (sent < len) {
        // 本次 write 返回的实际写入字节数。
        ssize_t n = write(fd, data + sent, len - sent);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return -1;
        }
        sent += (size_t)n;
    }

    return 0;
}

/* 根据状态码返回标准 reason phrase。 */
const char *http_response_reason_phrase(int status_code) {
    switch (status_code) {
        case 200:
            return "OK";
        case 400:
            return "Bad Request";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 500:
            return "Internal Server Error";
        default:
            return "Unknown";
    }
}

/* 构造并发送 HTTP/1.0 响应头。 */
static int send_headers(int fd,
                        int status_code,
                        const char *reason_phrase,
                        const char *content_type,
                        off_t content_length,
                        const http_response_opts_t *opts) {
    // Date 头的 RFC1123 字符串。
    char date_buf[64];
    // 整体响应头缓冲区。
    char header_buf[512];
    // snprintf 返回的头部长度。
    int header_len;
    // 响应协议版本。
    const char *http_version = "HTTP/1.0";
    // Connection 头值。
    const char *connection_value = "close";

    if (reason_phrase == NULL) {
        reason_phrase = http_response_reason_phrase(status_code);
    }
    if (content_type == NULL) {
        content_type = "application/octet-stream";
    }
    if (opts != NULL) {
        if (opts->http_version != NULL) {
            http_version = opts->http_version;
        }
        if (opts->keep_alive) {
            connection_value = "keep-alive";
        }
    }

    if (util_format_rfc1123(date_buf, sizeof(date_buf)) != 0) {
        snprintf(date_buf, sizeof(date_buf), "Thu, 01 Jan 1970 00:00:00 GMT");
    }

    header_len = snprintf(header_buf,
                          sizeof(header_buf),
                          "%s %d %s\r\n"
                          "Date: %s\r\n"
                          "Content-Type: %s\r\n"
                          "Content-Length: %lld\r\n"
                          "Connection: %s\r\n"
                          "\r\n",
                          http_version,
                          status_code,
                          reason_phrase,
                          date_buf,
                          content_type,
                          (long long)content_length,
                          connection_value);
    if (header_len <= 0 || (size_t)header_len >= sizeof(header_buf)) {
        return -1;
    }

    return send_all(fd, header_buf, (size_t)header_len);
}

/* 发送不带文件体的简单错误/提示响应（可配置版本与连接策略）。 */
int http_response_send_simple_ex(int fd,
                                 int status_code,
                                 const char *reason_phrase,
                                 const http_response_opts_t *opts) {
    // 文本响应体。
    char body_buf[128];
    // 响应体长度。
    int body_len;

    if (reason_phrase == NULL) {
        reason_phrase = http_response_reason_phrase(status_code);
    }

    body_len = snprintf(body_buf, sizeof(body_buf), "%d %s\n", status_code, reason_phrase);
    if (body_len < 0 || (size_t)body_len >= sizeof(body_buf)) {
        return -1;
    }

    if (send_headers(fd, status_code, reason_phrase, "text/plain", (off_t)body_len, opts) != 0) {
        return -1;
    }

    return send_all(fd, body_buf, (size_t)body_len);
}

/* 发送 200 文件响应：头部 + 文件内容（可配置版本与连接策略）。 */
int http_response_send_file_ex(int fd,
                               int file_fd,
                               off_t file_size,
                               const char *content_type,
                               const http_response_opts_t *opts) {
    // 文件读取缓冲区。
    char file_buf[8192];

    if (send_headers(fd, 200, http_response_reason_phrase(200), content_type, file_size, opts) != 0) {
        return -1;
    }

    for (;;) {
        // 本次从文件读取到的字节数。
        ssize_t n = read(file_fd, file_buf, sizeof(file_buf));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        if (send_all(fd, file_buf, (size_t)n) != 0) {
            return -1;
        }
    }

    return 0;
}

/* 发送不带文件体的简单错误/提示响应（兼容旧接口）。 */
int http_response_send_simple(int fd, int status_code, const char *reason_phrase) {
    // 默认响应配置：HTTP/1.0 + close。
    http_response_opts_t opts = {"HTTP/1.0", 0};
    return http_response_send_simple_ex(fd, status_code, reason_phrase, &opts);
}

/* 发送 200 文件响应（兼容旧接口）。 */
int http_response_send_file(int fd, int file_fd, off_t file_size, const char *content_type) {
    // 默认响应配置：HTTP/1.0 + close。
    http_response_opts_t opts = {"HTTP/1.0", 0};
    return http_response_send_file_ex(fd, file_fd, file_size, content_type, &opts);
}
