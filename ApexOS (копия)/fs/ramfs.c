#include "fs.h"
#include "lib.h"

static fs_node_t nodes[FS_MAX_NODES];
static const char *last_error = "ok";

static fs_node_t *find(const char *path) {
    for (usize i = 0; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && streq(nodes[i].name, path)) return &nodes[i];
    return NULL;
}

static bool valid_path(const char *path) {
    if (!path || path[0] != '/') return false;
    usize n = strlen(path);
    if (n >= FS_NAME_MAX) return false;
    if (n == 1) return true;                   /* "/" is valid */
    if (path[n - 1] == '/') return false;
    for (usize i = 0; i < n; ++i) {
        if (path[i] == '/' && i + 1 < n && path[i + 1] == '/') return false;
        if (path[i] == '/' && i > 0) {
            usize start = i + 1, end = start;
            while (end < n && path[end] != '/') ++end;
            usize clen = end - start;
            if (!clen) return false;
            if (clen == 1 && path[start] == '.') return false;
            if (clen == 2 && path[start] == '.' && path[start + 1] == '.') return false;
        }
    }
    return true;
}

/* Parent of "/a/b/c" is "/a/b"; parent of "/a" and "/" is "/". */
static bool parent_exists(const char *path) {
    if (streq(path, "/")) return true;
    usize n = strlen(path), slash = n;
    while (slash > 0 && path[slash - 1] != '/') --slash;
    char parent[FS_NAME_MAX];
    usize plen = slash - 1;
    if (plen == 0) { parent[0] = '/'; parent[1] = 0; }
    else { memcpy(parent, path, plen); parent[plen] = 0; }
    fs_node_t *node = find(parent);
    return node && node->is_dir;
}

void fs_init(void) {
    memset(nodes, 0, sizeof(nodes));
    nodes[0].used = true;
    nodes[0].is_dir = true;
    nodes[0].name[0] = '/';
    nodes[0].name[1] = 0;
    last_error = "ok";
}

bool fs_format(void) { fs_init(); return true; }

bool fs_create(const char *path, bool directory) {
    if (!valid_path(path)) { last_error = "invalid path (need /absolute/path)"; return false; }
    if (streq(path, "/")) { last_error = "root exists"; return false; }
    if (!parent_exists(path)) { last_error = "parent directory not found"; return false; }
    if (find(path)) { last_error = "already exists"; return false; }
    fs_node_t *slot = NULL;
    for (usize i = 1; i < FS_MAX_NODES; ++i) if (!nodes[i].used) { slot = &nodes[i]; break; }
    if (!slot) { last_error = "filesystem full"; return false; }
    memset(slot, 0, sizeof(*slot));
    strlcpy(slot->name, path, FS_NAME_MAX);
    slot->is_dir = directory;
    slot->used = true;
    last_error = "ok";
    return true;
}

bool fs_write(const char *path, const void *data, usize size) {
    if (!valid_path(path) || (!data && size)) { last_error = "invalid path or buffer"; return false; }
    fs_node_t *node = find(path);
    if (!node) { last_error = "not found"; return false; }
    if (node->is_dir) { last_error = "is a directory"; return false; }
    if (size > FS_DATA_MAX) { last_error = "file too large (4 KiB limit)"; return false; }
    if (data) memcpy(node->data, data, size);
    node->size = size;
    last_error = "ok";
    return true;
}

i32 fs_read(const char *path, void *out, usize capacity) {
    return fs_read_part(path, out, capacity, 0);
}

i32 fs_read_part(const char *path, void *out, usize capacity, usize offset) {
    if (!valid_path(path) || !out) { last_error = "invalid path or buffer"; return -1; }
    fs_node_t *node = find(path);
    if (!node) { last_error = "not found"; return -1; }
    if (node->is_dir) { last_error = "is a directory"; return -1; }
    if (offset > node->size) return 0;
    usize n = node->size - offset;
    if (n > capacity) n = capacity;
    memcpy(out, node->data + offset, n);
    last_error = "ok";
    return (i32)n;
}

bool fs_append(const char *path, const void *data, usize size) {
    if (!valid_path(path) || (!data && size)) { last_error = "invalid path or buffer"; return false; }
    fs_node_t *node = find(path);
    if (!node) { last_error = "not found"; return false; }
    if (node->is_dir) { last_error = "is a directory"; return false; }
    if (node->size + size > FS_DATA_MAX) { last_error = "file too large (4 KiB limit)"; return false; }
    if (size) memcpy(node->data + node->size, data, size);
    node->size += size;
    last_error = "ok";
    return true;
}

bool fs_delete(const char *path) {
    if (!valid_path(path)) { last_error = "invalid path"; return false; }
    fs_node_t *node = find(path);
    if (!node || node == &nodes[0]) { last_error = "not found or root"; return false; }
    if (node->is_dir) {
        usize n = strlen(path);
        for (usize i = 1; i < FS_MAX_NODES; ++i) {
            if (nodes[i].used && str_starts_with(nodes[i].name, path) && nodes[i].name[n] == '/') {
                last_error = "directory not empty";
                return false;
            }
        }
    }
    memset(node, 0, sizeof(*node));
    last_error = "ok";
    return true;
}

bool fs_rename(const char *from, const char *to) {
    if (!valid_path(from) || !valid_path(to)) { last_error = "invalid path"; return false; }
    fs_node_t *node = find(from);
    if (!node) { last_error = "not found"; return false; }
    if (find(to)) { last_error = "destination exists"; return false; }
    if (!parent_exists(to)) { last_error = "destination parent not found"; return false; }
    strlcpy(node->name, to, FS_NAME_MAX);
    /* Move children too */
    usize n = strlen(from);
    for (usize i = 1; i < FS_MAX_NODES; ++i) {
        char tmp[FS_NAME_MAX];
        if (nodes[i].used && i != (usize)(node - nodes) &&
            str_starts_with(nodes[i].name, from) && nodes[i].name[n] == '/') {
            strlcpy(tmp, nodes[i].name, FS_NAME_MAX);
            char newname[FS_NAME_MAX];
            strlcpy(newname, to, FS_NAME_MAX);
            strcat(newname, tmp + n);
            strlcpy(nodes[i].name, newname, FS_NAME_MAX);
        }
    }
    last_error = "ok";
    return true;
}

bool fs_copy(const char *from, const char *to) {
    static u8 buf[FS_DATA_MAX];
    if (!valid_path(to)) { last_error = "invalid path"; return false; }
    fs_node_t *src = find(from);
    if (!src) { last_error = "not found"; return false; }
    if (src->is_dir) { last_error = "copy of directories is not supported"; return false; }
    if (find(to)) { last_error = "destination exists"; return false; }
    if (!parent_exists(to)) { last_error = "destination parent not found"; return false; }
    i32 n = fs_read(from, buf, sizeof(buf));
    if (n < 0) return false;
    if (!fs_create(to, false)) return false;
    return fs_write(to, buf, (usize)n);
}

bool fs_exists(const char *path) { return find(path) != NULL; }
bool fs_is_dir(const char *path) { fs_node_t *n = find(path); return n && n->is_dir; }
usize fs_size(const char *path) { fs_node_t *n = find(path); return n ? n->size : 0; }

void fs_list(const char *directory, void (*visit)(const fs_node_t *)) {
    if (!directory || !*directory || !visit || !find(directory) || !find(directory)->is_dir) {
        last_error = "directory not found";
        return;
    }
    usize n = strlen(directory);
    for (usize i = 1; i < FS_MAX_NODES; ++i) {
        if (!nodes[i].used || !str_starts_with(nodes[i].name, directory)) continue;
        const char *rest = nodes[i].name + n;
        if (directory[n - 1] != '/') {
            if (*rest != '/') continue;   /* /foo is not a parent of /foobar */
            ++rest;
        }
        if (*rest == 0) continue;
        bool direct_child = strchr(rest, '/') == NULL;
        if (direct_child) visit(&nodes[i]);
    }
    last_error = "ok";
}

void fs_visit_all(void (*visit)(const fs_node_t *node)) {
    if (!visit) return;
    for (usize i = 0; i < FS_MAX_NODES; ++i) if (nodes[i].used) visit(&nodes[i]);
}

usize fs_count(void) {
    usize c = 0;
    for (usize i = 0; i < FS_MAX_NODES; ++i) if (nodes[i].used) ++c;
    return c;
}

usize fs_used_bytes(void) {
    usize c = sizeof(fs_node_t) * fs_count();
    return c;
}

const char *fs_error(void) { return last_error; }

/* Reduce "a//b/./c/../d" to canonical components. */
bool fs_normalize(const char *cwd, const char *in, char *out, usize size) {
    char tmp[FS_NAME_MAX * 2];
    if (!in || !*in) return false;
    if (in[0] == '/') strlcpy(tmp, in, sizeof(tmp));
    else { strlcpy(tmp, cwd, sizeof(tmp)); strcat(tmp, "/"); strcat(tmp, in); }

    char parts[32][64];
    int count = 0;
    const char *p = tmp;
    while (*p) {
        while (*p == '/') ++p;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != '/') ++p;
        usize len = (usize)(p - start);
        if (len == 1 && start[0] == '.') continue;
        if (len == 2 && start[0] == '.' && start[1] == '.') { if (count > 0) --count; continue; }
        if (len >= 64) return false;
        if (count >= 32) return false;
        memcpy(parts[count], start, len);
        parts[count][len] = 0;
        ++count;
    }
    usize pos = 0;
    out[0] = 0;
    for (int i = 0; i < count; ++i) {
        if (pos + 1 >= size) return false;
        out[pos++] = '/';
        usize len = strlen(parts[i]);
        if (pos + len >= size) return false;
        memcpy(out + pos, parts[i], len);
        pos += len;
        out[pos] = 0;
    }
    if (pos == 0) { if (size < 2) return false; out[0] = '/'; out[1] = 0; }
    return true;
}
