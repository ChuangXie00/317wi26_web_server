#ifndef HTTP_RESPONSE_H
#define HTTP_RESPONSE_H

#include <sys/types.h>

typedef struct {
    // 响应协议版本（HTTP/1.0 或 HTTP/1.1）。
    const char *http_version;
    // 是否保持连接（1=keep-alive，0=close）。
    int keep_alive;
} http_response_opts_t;

const char *http_response_reason_phrase(int status_code);
int http_response_send_simple(int fd, int status_code, const char *reason_phrase);
int http_response_send_file(int fd, int file_fd, off_t file_size, const char *content_type);
int http_response_send_simple_ex(int fd,
                                 int status_code,
                                 const char *reason_phrase,
                                 const http_response_opts_t *opts);
int http_response_send_file_ex(int fd,
                               int file_fd,
                               off_t file_size,
                               const char *content_type,
                               const http_response_opts_t *opts);

#endif
