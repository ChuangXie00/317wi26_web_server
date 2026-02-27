#ifndef FS_H
#define FS_H

#include <stddef.h>
#include <sys/types.h>

#define FS_PATH_OK 0
#define FS_PATH_BAD_REQUEST 400
#define FS_PATH_FORBIDDEN 403

int fs_normalize_request_path(const char *request_path, char *normalized_path, size_t out_size);
int fs_join_path(const char *document_root, const char *request_path, char *out, size_t out_size);
int fs_open_readonly(const char *document_root,
                     const char *absolute_path,
                     int *file_fd_out,
                     off_t *file_size_out);

#endif
