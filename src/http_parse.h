#ifndef HTTP_PARSE_H
#define HTTP_PARSE_H

#include <stddef.h>

typedef struct {
    // HTTP 方法（如 GET）。
    char method[16];
    // 请求路径（如 /index.html）。
    char path[1024];
    // 协议版本（HTTP/1.0 或 HTTP/1.1）。
    char version[16];
} http_request_t;

int http_parse_request_line(const char *buf, size_t len, http_request_t *req);
int http_parse_connection_header(const char *buf, size_t len, int *has_close, int *has_keep_alive);

#endif
