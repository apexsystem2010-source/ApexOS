#ifndef APEX_FS_H
#define APEX_FS_H
#include "types.h"

#define FS_MAX_NODES 256
#define FS_NAME_MAX  64
#define FS_DATA_MAX  4096
#define FS_MAX_OPEN  256

typedef struct {
    char name[FS_NAME_MAX];   /* full path from root, e.g. /home/user/a.txt */
    bool is_dir;
    bool used;
    usize size;
    u8 data[FS_DATA_MAX];
} fs_node_t;

void fs_init(void);
bool fs_format(void);
bool fs_create(const char *path, bool directory);      /* fail if exists */
bool fs_write(const char *path, const void *data, usize size);
i32  fs_read(const char *path, void *out, usize capacity);
i32  fs_read_part(const char *path, void *out, usize capacity, usize offset);
bool fs_append(const char *path, const void *data, usize size);
bool fs_delete(const char *path);
bool fs_rename(const char *from, const char *to);
bool fs_copy(const char *from, const char *to);
bool fs_exists(const char *path);
bool fs_is_dir(const char *path);
usize fs_size(const char *path);
void fs_list(const char *directory, void (*visit)(const fs_node_t *node));
void fs_visit_all(void (*visit)(const fs_node_t *node));   /* every used node, creation order */
usize fs_count(void);
usize fs_used_bytes(void);
const char *fs_error(void);

/* Path helpers: resolve relative paths against cwd and collapse . and .. */
bool fs_normalize(const char *cwd, const char *in, char *out, usize size);

#endif
