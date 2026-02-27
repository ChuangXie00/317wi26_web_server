#include "http_parse.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* 解析请求行中的 method/path/version。 */
int http_parse_request_line(const char *buf, size_t len, http_request_t *req) {
    // 首行结束位置（'\n'）。
    const char *line_end;
    // 规范化后的请求行长度。
    size_t line_len;
    // 请求行临时缓冲区。
    char line_buf[2048];
    // sscanf 返回值，应当恰好解析出 3 个字段。
    int rc;

    if (buf == NULL || req == NULL || len == 0) {
        return -1;
    }

    line_end = (const char *)memchr(buf, '\n', len);
    if (line_end == NULL) {
        return -1;
    }

    line_len = (size_t)(line_end - buf);
    if (line_len > 0 && buf[line_len - 1] == '\r') {
        --line_len;
    }
    if (line_len == 0 || line_len >= sizeof(line_buf)) {
        return -1;
    }

    memcpy(line_buf, buf, line_len);
    line_buf[line_len] = '\0';

    memset(req, 0, sizeof(*req));
    rc = sscanf(line_buf, "%15s %1023s %15s", req->method, req->path, req->version);
    if (rc != 3) {
        return -1;
    }
    if (req->path[0] != '/') {
        return -1;
    }
    if (strcmp(req->version, "HTTP/1.0") != 0 && strcmp(req->version, "HTTP/1.1") != 0) {
        return -1;
    }

    return 0;
}

/* 判断 token 是否等于指定字符串（忽略大小写）。 */
static int token_equals_ci(const char *token, size_t token_len, const char *target) {
    // 目标字符串长度。
    size_t target_len = strlen(target);
    // 比较索引。
    size_t i;

    if (token_len != target_len) {
        return 0;
    }
    for (i = 0; i < token_len; ++i) {
        if (tolower((unsigned char)token[i]) != tolower((unsigned char)target[i])) {
            return 0;
        }
    }
    return 1;
}

/* 解析 Connection 头，提取 close/keep-alive 指令。 */
int http_parse_connection_header(const char *buf, size_t len, int *has_close, int *has_keep_alive) {
    // 头部开始位置（跳过 request-line）。
    const char *cursor;
    // 缓冲区结束位置。
    const char *end;

    if (buf == NULL || has_close == NULL || has_keep_alive == NULL || len == 0) {
        return -1;
    }

    *has_close = 0;
    *has_keep_alive = 0;

    cursor = (const char *)memchr(buf, '\n', len);
    if (cursor == NULL) {
        return -1;
    }
    cursor += 1;
    end = buf + len;

    while (cursor < end) {
        // 当前行结束位置。
        const char *line_end = (const char *)memchr(cursor, '\n', (size_t)(end - cursor));
        // 当前行有效长度（不含 CRLF）。
        size_t line_len;
        // ':' 分隔符位置。
        const char *colon;

        if (line_end == NULL) {
            line_end = end;
        }

        line_len = (size_t)(line_end - cursor);
        if (line_len > 0 && cursor[line_len - 1] == '\r') {
            --line_len;
        }

        if (line_len == 0) {
            return 0;
        }

        colon = memchr(cursor, ':', line_len);
        if (colon != NULL) {
            // 头名称长度。
            size_t name_len = (size_t)(colon - cursor);
            // 头值起点。
            const char *value = colon + 1;
            // 头值长度。
            size_t value_len = line_len - (size_t)(value - cursor);

            while (name_len > 0 && isspace((unsigned char)cursor[name_len - 1])) {
                --name_len;
            }
            while (value_len > 0 && isspace((unsigned char)*value)) {
                ++value;
                --value_len;
            }

            if (token_equals_ci(cursor, name_len, "Connection")) {
                // token 扫描位置。
                size_t off = 0;

                while (off < value_len) {
                    // token 起点（跳过空白和逗号）。
                    size_t start;
                    // token 终点。
                    size_t stop;

                    while (off < value_len &&
                           (value[off] == ',' || isspace((unsigned char)value[off]))) {
                        ++off;
                    }
                    start = off;
                    while (off < value_len && value[off] != ',') {
                        ++off;
                    }
                    stop = off;
                    while (stop > start && isspace((unsigned char)value[stop - 1])) {
                        --stop;
                    }

                    if (stop > start) {
                        if (token_equals_ci(value + start, stop - start, "close")) {
                            *has_close = 1;
                        } else if (token_equals_ci(value + start, stop - start, "keep-alive")) {
                            *has_keep_alive = 1;
                        }
                    }
                }
            }
        }

        if (line_end >= end) {
            break;
        }
        cursor = line_end + 1;
    }

    return 0;
}
