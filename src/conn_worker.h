#ifndef CONN_WORKER_H
#define CONN_WORKER_H

#include "config.h"

#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>

typedef struct {
    // 客户端连接的 socket fd。
    int client_fd;
    // 客户端地址（IPv4/IPv6 通用存储）。
    struct sockaddr_storage client_addr;
    // client_addr 的有效长度。
    socklen_t client_addr_len;
    // 全局配置引用（包含活动连接计数）。
    server_config_t *config;
} worker_args_t;

int conn_worker_spawn(pthread_t *thread_id, worker_args_t *args);

#endif
