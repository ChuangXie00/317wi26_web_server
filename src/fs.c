#define _XOPEN_SOURCE 700

#include "fs.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* 判断字符是否为十六进制数字。 */
static int is_hex_char(char c) {
    return isxdigit((unsigned char)c) != 0;
}

/* 将十六进制字符转换为数值 0-15。 */
static int hex_value(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    c = (char)tolower((unsigned char)c);
    return 10 + (c - 'a');
}

/* 执行最小 URL 解码，仅用于安全检查。 */
static int url_decode_path(const char *in, char *out, size_t out_size) {
    // 输入扫描索引。
    size_t i = 0;
    // 输出写入索引。
    size_t j = 0;

    if (in == NULL || out == NULL || out_size == 0) {
        return -1;
    }

    while (in[i] != '\0') {
        if (j + 1 >= out_size) {
            return -1;
        }
        if (in[i] == '%') {
            if (in[i + 1] == '\0' || in[i + 2] == '\0') {
                return -1;
            }
            if (!is_hex_char(in[i + 1]) || !is_hex_char(in[i + 2])) {
                return -1;
            }
            out[j++] = (char)((hex_value(in[i + 1]) << 4) | hex_value(in[i + 2]));
            i += 3;
            continue;
        }
        out[j++] = in[i++];
    }

    out[j] = '\0';
    return 0;
}

/* 检查路径片段是否包含目录穿越（"." 或 ".."）。 */
static int has_forbidden_segment(const char *decoded_path) {
    // 当前扫描位置。
    const char *p = decoded_path;

    while (*p != '\0') {
        // 当前片段起点。
        const char *seg_start;
        // 当前片段长度。
        size_t seg_len;

        while (*p == '/') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }

        seg_start = p;
        while (*p != '\0' && *p != '/') {
            ++p;
        }
        seg_len = (size_t)(p - seg_start);

        if ((seg_len == 1 && seg_start[0] == '.') ||
            (seg_len == 2 && seg_start[0] == '.' && seg_start[1] == '.')) {
            return 1;
        }
    }

    return 0;
}

/* 判断目标路径是否仍在 document_root 内。 */
static int is_within_root(const char *root_real, const char *target_real) {
    // 根目录路径长度。
    size_t root_len = strlen(root_real);

    if (strncmp(root_real, target_real, root_len) != 0) {
        return 0;
    }
    if (target_real[root_len] == '\0' || target_real[root_len] == '/') {
        return 1;
    }
    return 0;
}

/* 规范化请求路径：处理默认首页并执行路径安全检查。 */
int fs_normalize_request_path(const char *request_path, char *normalized_path, size_t out_size) {
    // 纯路径长度（不含 query/fragment）。
    size_t pure_len;
    // 解码后的路径缓冲区（仅用于安全检查）。
    char decoded_path[2048];

    if (request_path == NULL || normalized_path == NULL || out_size == 0) {
        return FS_PATH_BAD_REQUEST;
    }
    if (request_path[0] != '/') {
        return FS_PATH_BAD_REQUEST;
    }

    pure_len = strcspn(request_path, "?#");
    if (pure_len == 0) {
        return FS_PATH_BAD_REQUEST;
    }
    if (pure_len == 1 && request_path[0] == '/') {
        request_path = "/index.html";
        pure_len = strlen(request_path);
    }
    if (pure_len >= out_size) {
        return FS_PATH_BAD_REQUEST;
    }

    memcpy(normalized_path, request_path, pure_len);
    normalized_path[pure_len] = '\0';

    if (url_decode_path(normalized_path, decoded_path, sizeof(decoded_path)) != 0) {
        return FS_PATH_BAD_REQUEST;
    }
    if (decoded_path[0] != '/') {
        return FS_PATH_BAD_REQUEST;
    }
    if (has_forbidden_segment(decoded_path)) {
        return FS_PATH_FORBIDDEN;
    }

    return FS_PATH_OK;
}

/* 拼接 document_root 与请求路径，生成文件系统路径。 */
int fs_join_path(const char *document_root, const char *request_path, char *out, size_t out_size) {
    // 去掉前导 '/' 后的相对路径。
    const char *relative_path;
    // snprintf 返回值，用于检测截断。
    int n;

    if (document_root == NULL || request_path == NULL || out == NULL || out_size == 0) {
        return -1;
    }
    if (request_path[0] != '/') {
        return -1;
    }

    relative_path = request_path + 1;
    n = snprintf(out, out_size, "%s/%s", document_root, relative_path);
    if (n < 0 || (size_t)n >= out_size) {
        return -1;
    }

    return 0;
}

/* 以只读方式打开文件，并映射为 HTTP 状态码。 */
int fs_open_readonly(const char *document_root,
                     const char *absolute_path,
                     int *file_fd_out,
                     off_t *file_size_out) {
    // 文件元信息。
    struct stat st;
    // 打开的文件描述符。
    int fd;
    // document_root 真实绝对路径。
    char root_real[PATH_MAX];
    // 目标文件真实绝对路径。
    char target_real[PATH_MAX];

    if (document_root == NULL || absolute_path == NULL || file_fd_out == NULL || file_size_out == NULL) {
        return 500;
    }

    if (stat(absolute_path, &st) != 0) {
        if (errno == ENOENT || errno == ENOTDIR) {
            return 404;
        }
        if (errno == EACCES) {
            return 403;
        }
        return 500;
    }
    if (!S_ISREG(st.st_mode)) {
        return 404;
    }
    if (access(absolute_path, R_OK) != 0) {
        if (errno == EACCES) {
            return 403;
        }
        return 404;
    }

    fd = open(absolute_path, O_RDONLY);
    if (fd < 0) {
        if (errno == EACCES) {
            return 403;
        }
        if (errno == ENOENT || errno == ENOTDIR) {
            return 404;
        }
        return 500;
    }

    if (fstat(fd, &st) != 0) {
        close(fd);
        return 500;
    }
    if (realpath(document_root, root_real) == NULL) {
        close(fd);
        return 500;
    }
    if (realpath(absolute_path, target_real) == NULL) {
        close(fd);
        return 500;
    }
    if (!is_within_root(root_real, target_real)) {
        close(fd);
        return 403;
    }

    *file_fd_out = fd;
    *file_size_out = st.st_size;
    return 0;
}
