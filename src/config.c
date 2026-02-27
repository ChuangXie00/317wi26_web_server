#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* 解析并校验端口号，限制在作业要求范围内。 */
static int parse_port(const char *port_str, int *port_out) {
    // strtol 结束位置，用于校验输入是否全为数字。
    char *endptr = NULL;
    // 临时端口值，先用 long 承接解析结果再转 int。
    long port = strtol(port_str, &endptr, 10);

    if (port_str[0] == '\0' || endptr == NULL || *endptr != '\0') {
        return -1;
    }
    if (port < 8000 || port > 9999) {
        return -1;
    }

    *port_out = (int)port;
    return 0;
}

/* 打印命令行用法说明。 */
void config_print_usage(const char *program_name) {
    fprintf(stderr, "Usage: %s -document_root <path> -port <8000-9999>\n", program_name);
}

/* 解析命令行参数并完成基础合法性检查。 */
int config_parse_args(int argc, char **argv, server_config_t *config) {
    // 参数扫描索引。
    int i;
    // 是否已提供 -document_root。
    int have_root = 0;
    // 是否已提供 -port。
    int have_port = 0;
    // 文件系统状态，用于检查目录是否存在。
    struct stat st;

    if (config == NULL) {
        return -1;
    }

    memset(config, 0, sizeof(*config));
    atomic_init(&config->active_connections, 0);

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-document_root") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for -document_root\n");
                return -1;
            }
            if (strlen(argv[i + 1]) >= sizeof(config->document_root)) {
                fprintf(stderr, "document_root path is too long\n");
                return -1;
            }
            strcpy(config->document_root, argv[i + 1]);
            have_root = 1;
            ++i;
        } else if (strcmp(argv[i], "-port") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for -port\n");
                return -1;
            }
            if (parse_port(argv[i + 1], &config->port) != 0) {
                fprintf(stderr, "Invalid port: %s (must be 8000-9999)\n", argv[i + 1]);
                return -1;
            }
            have_port = 1;
            ++i;
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return -1;
        }
    }

    if (!have_root || !have_port) {
        fprintf(stderr, "Both -document_root and -port are required\n");
        return -1;
    }

    if (stat(config->document_root, &st) != 0) {
        fprintf(stderr, "document_root does not exist: %s (%s)\n",
                config->document_root,
                strerror(errno));
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        fprintf(stderr, "document_root is not a directory: %s\n", config->document_root);
        return -1;
    }

    return 0;
}
