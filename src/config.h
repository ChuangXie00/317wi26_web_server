#ifndef CONFIG_H
#define CONFIG_H

#include <limits.h>
#include <stdatomic.h>

typedef struct {
    // 文档根目录绝对路径。
    char document_root[PATH_MAX];
    // 服务器监听端口（要求 8000-9999）。
    int port;
    // 当前活动连接数（用于并发统计和后续 timeout heuristic）。
    _Atomic int active_connections;
} server_config_t;

int config_parse_args(int argc, char **argv, server_config_t *config);
void config_print_usage(const char *program_name);

#endif
