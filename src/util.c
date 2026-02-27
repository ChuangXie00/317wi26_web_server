#include "util.h"

#include <stdio.h>
#include <time.h>

/* 生成 RFC1123 时间字符串，用于 HTTP Date 与日志时间戳。 */
int util_format_rfc1123(char *out, size_t out_size) {
    // 当前 Unix 时间戳。
    time_t now;
    // UTC 分解时间结构。
    struct tm tm_utc;

    if (out == NULL || out_size == 0) {
        return -1;
    }

    now = time(NULL);
    if (gmtime_r(&now, &tm_utc) == NULL) {
        return -1;
    }

    if (strftime(out, out_size, "%a, %d %b %Y %H:%M:%S GMT", &tm_utc) == 0) {
        return -1;
    }

    return 0;
}
