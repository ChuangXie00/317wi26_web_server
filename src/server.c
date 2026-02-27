#include "server.h"

#include "conn_worker.h"
#include "log.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* 创建并初始化监听 socket。 */
static int create_listen_socket(int port) {
    // 监听 socket 文件描述符。
    int fd;
    // SO_REUSEADDR 开关，允许端口快速复用。
    int opt = 1;
    // IPv4 监听地址结构体。
    struct sockaddr_in addr;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        log_error("socket() failed: %s", strerror(errno));
        return -1;
    }

    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) != 0) {
        log_error("setsockopt(SO_REUSEADDR) failed: %s", strerror(errno));
        close(fd);
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        log_error("bind(port=%d) failed: %s", port, strerror(errno));
        close(fd);
        return -1;
    }

    if (listen(fd, 128) != 0) {
        log_error("listen() failed: %s", strerror(errno));
        close(fd);
        return -1;
    }

    return fd;
}

/* 服务器主循环：accept 新连接并分发给 worker 线程。 */
int server_run(server_config_t *config) {
    // 主监听 socket。
    int listen_fd;

    if (config == NULL) {
        return -1;
    }

    listen_fd = create_listen_socket(config->port);
    if (listen_fd < 0) {
        return -1;
    }

    log_info("Server listening on 0.0.0.0:%d, document_root=%s",
             config->port,
             config->document_root);

    for (;;) {
        // 客户端地址信息（兼容 IPv4/IPv6）。
        struct sockaddr_storage client_addr;
        // 地址结构体长度，accept 会回填。
        socklen_t client_addr_len = sizeof(client_addr);
        // 新连接 socket。
        int client_fd;
        // worker 线程 ID。
        pthread_t worker_tid;
        // 传递给 worker 的上下文参数。
        worker_args_t *worker_args;

        client_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_addr_len);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            log_error("accept() failed: %s", strerror(errno));
            continue;
        }

        worker_args = (worker_args_t *)malloc(sizeof(*worker_args));
        if (worker_args == NULL) {
            log_error("malloc(worker_args) failed");
            close(client_fd);
            continue;
        }

        memset(worker_args, 0, sizeof(*worker_args));
        worker_args->client_fd = client_fd;
        worker_args->client_addr = client_addr;
        worker_args->client_addr_len = client_addr_len;
        worker_args->config = config;

        if (conn_worker_spawn(&worker_tid, worker_args) != 0) {
            log_error("pthread_create() failed");
            close(client_fd);
            free(worker_args);
            continue;
        }

        // 当前活跃连接数（创建线程成功后 +1）。
        int current_active = atomic_fetch_add(&config->active_connections, 1) + 1;
        log_info("Worker started (fd=%d), active_connections=%d", client_fd, current_active);

        pthread_detach(worker_tid);
    }

    close(listen_fd);
    return 0;
}
