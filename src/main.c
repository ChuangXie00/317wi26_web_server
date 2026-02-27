#include "config.h"
#include "log.h"
#include "server.h"

#include <stdio.h>
#include <stdlib.h>

/* 程序入口：解析参数并启动服务器主循环。 */
int main(int argc, char **argv) {
    // 运行时配置：包含 document_root 和监听端口。
    server_config_t config;

    if (log_init() != 0) {
        fprintf(stderr, "Failed to initialize logging subsystem\n");
        return 1;
    }
    if (atexit(log_shutdown) != 0) {
        fprintf(stderr, "Failed to register log shutdown hook\n");
        return 1;
    }

    if (config_parse_args(argc, argv, &config) != 0) {
        config_print_usage(argv[0]);
        return 1;
    }

    log_info("Starting server");
    if (server_run(&config) != 0) {
        log_error("Server terminated with error");
        return 1;
    }

    return 0;
}
