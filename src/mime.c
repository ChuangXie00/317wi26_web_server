#include "mime.h"

#include <string.h>

/* 根据文件扩展名返回 Content-Type。 */
const char *mime_from_path(const char *path) {
    // 指向路径中的最后一个 '.'，用于提取扩展名。
    const char *ext;

    if (path == NULL) {
        return "application/octet-stream";
    }

    ext = strrchr(path, '.');
    if (ext == NULL) {
        return "application/octet-stream";
    }

    if (strcmp(ext, ".html") == 0) {
        return "text/html";
    }
    if (strcmp(ext, ".txt") == 0) {
        return "text/plain";
    }
    if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0) {
        return "image/jpeg";
    }
    if (strcmp(ext, ".gif") == 0) {
        return "image/gif";
    }
    return "application/octet-stream";
}
