#include "log.h"

#include "util.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

// 日志互斥锁：避免多线程并发写日志互相覆盖。
static pthread_mutex_t g_log_lock = PTHREAD_MUTEX_INITIALIZER;
// 日志文件句柄（若初始化失败则为 NULL，只输出终端）。
static FILE *g_log_file = NULL;
// 当前日志文件路径。
static char g_log_path[PATH_MAX];

/* 初始化日志系统：创建 logs 目录并打开时间戳日志文件。 */
int log_init(void) {
    // 当前时间戳。
    time_t now;
    // 本地时间结构。
    struct tm tm_local;
    // 文件名中的时间戳片段。
    char ts[32];

    pthread_mutex_lock(&g_log_lock);

    if (g_log_file != NULL) {
        pthread_mutex_unlock(&g_log_lock);
        return 0;
    }

    if (mkdir("logs", 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "Failed to create logs directory: %s\n", strerror(errno));
        pthread_mutex_unlock(&g_log_lock);
        return -1;
    }

    now = time(NULL);
    if (localtime_r(&now, &tm_local) == NULL) {
        fprintf(stderr, "Failed to build localtime for log filename\n");
        pthread_mutex_unlock(&g_log_lock);
        return -1;
    }
    if (strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", &tm_local) == 0) {
        fprintf(stderr, "Failed to format log filename timestamp\n");
        pthread_mutex_unlock(&g_log_lock);
        return -1;
    }
    if (snprintf(g_log_path, sizeof(g_log_path), "logs/server_%s.txt", ts) >= (int)sizeof(g_log_path)) {
        fprintf(stderr, "Log file path is too long\n");
        pthread_mutex_unlock(&g_log_lock);
        return -1;
    }

    g_log_file = fopen(g_log_path, "a");
    if (g_log_file == NULL) {
        fprintf(stderr, "Failed to open log file %s: %s\n", g_log_path, strerror(errno));
        pthread_mutex_unlock(&g_log_lock);
        return -1;
    }

    // 行缓冲模式：每行日志写入后尽快落盘。
    setvbuf(g_log_file, NULL, _IOLBF, 0);
    pthread_mutex_unlock(&g_log_lock);
    return 0;
}

/* 关闭日志系统，释放文件句柄。 */
void log_shutdown(void) {
    pthread_mutex_lock(&g_log_lock);
    if (g_log_file != NULL) {
        fclose(g_log_file);
        g_log_file = NULL;
        g_log_path[0] = '\0';
    }
    pthread_mutex_unlock(&g_log_lock);
}

/* 日志核心打印函数：统一时间戳、级别和格式。 */
static void log_vprint(const char *level, const char *fmt, va_list ap) {
    // RFC1123 时间字符串。
    char date_buf[64];
    // 输出到终端的可变参数副本。
    va_list ap_term;
    // 输出到文件的可变参数副本。
    va_list ap_file;

    if (util_format_rfc1123(date_buf, sizeof(date_buf)) != 0) {
        snprintf(date_buf, sizeof(date_buf), "unknown-date");
    }

    va_copy(ap_term, ap);
    va_copy(ap_file, ap);

    pthread_mutex_lock(&g_log_lock);
    fprintf(stderr, "[%s] [%s] ", date_buf, level);
    vfprintf(stderr, fmt, ap_term);
    fputc('\n', stderr);
    fflush(stderr);

    if (g_log_file != NULL) {
        fprintf(g_log_file, "[%s] [%s] ", date_buf, level);
        vfprintf(g_log_file, fmt, ap_file);
        fputc('\n', g_log_file);
        fflush(g_log_file);
    }

    pthread_mutex_unlock(&g_log_lock);
    va_end(ap_term);
    va_end(ap_file);
}

/* INFO 级别日志接口。 */
void log_info(const char *fmt, ...) {
    // 可变参数列表。
    va_list ap;

    va_start(ap, fmt);
    log_vprint("INFO", fmt, ap);
    va_end(ap);
}

/* ERROR 级别日志接口。 */
void log_error(const char *fmt, ...) {
    // 可变参数列表。
    va_list ap;

    va_start(ap, fmt);
    log_vprint("ERROR", fmt, ap);
    va_end(ap);
}
