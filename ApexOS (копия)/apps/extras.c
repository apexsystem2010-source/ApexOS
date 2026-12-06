#include "types.h"
#include "lib.h"
#include "io.h"
#include "tui.h"
#include "fs.h"
#include "drivers.h"
#include "apps.h"

/* Shell extras: filesystem introspection (stat/du/df/find) and
 * small amusements (banner/cowsay/rand/matrix). */

static void usage(const char *msg) {
    tui_write("usage: "); tui_write(msg); tui_putc('\n');
}

/* name is inside dir when dir is "/", or name == dir, or name starts with "dir/". */
static bool under(const char *name, const char *dir) {
    if (!dir || streq(dir, "/")) return name[0] == '/';
    usize n = strlen(dir);
    if (!str_starts_with(name, dir)) return false;
    return name[n] == 0 || name[n] == '/';
}

static void print_size(usize bytes) {
    char num[24];
    itoa_u64((u64)bytes, num);
    tui_write(num);
    tui_write(" bytes");
    if (bytes >= 1024) {
        tui_write(" (");
        itoa_u64((u64)(bytes / 1024), num);
        tui_write(num);
        tui_write(" KiB)");
    }
}

/* ---------- stat / du / df / find ---------- */

void util_stat(const char *path) {
    if (!path) { usage("stat PATH"); return; }
    if (!fs_exists(path)) {
        tui_write("stat: no such file: "); tui_write(path); tui_putc('\n');
        return;
    }
    bool dir = fs_is_dir(path);
    tui_set_color(C_LCYAN, 0); tui_write("  file   "); tui_set_color(C_LGRAY, 0);
    tui_write(path); tui_putc('\n');
    tui_set_color(C_LCYAN, 0); tui_write("  type   "); tui_set_color(C_LGRAY, 0);
    tui_write(dir ? "directory\n" : "regular file\n");
    tui_set_color(C_LCYAN, 0); tui_write("  size   "); tui_set_color(C_LGRAY, 0);
    if (dir) tui_write("n/a\n");
    else { print_size(fs_size(path)); tui_putc('\n'); }
    if (!dir) {
        tui_set_color(C_LCYAN, 0); tui_write("  limit  "); tui_set_color(C_LGRAY, 0);
        tui_write("4096 bytes per file\n");
    }
}

static const char *walk_prefix;
static const char *walk_needle;
static usize walk_nodes, walk_files, walk_bytes;
static int  walk_hits;

static void walk_visit(const fs_node_t *node) {
    if (!under(node->name, walk_prefix)) return;
    ++walk_nodes;
    if (node->is_dir) return;
    ++walk_files;
    walk_bytes += node->size;
}

static void find_visit(const fs_node_t *node) {
    if (streq(node->name, walk_prefix)) return;
    if (!under(node->name, walk_prefix)) return;
    if (*walk_needle && !strstr_ci(node->name, walk_needle)) return;
    tui_set_color(node->is_dir ? C_LCYAN : C_LGRAY, 0);
    tui_write(node->name);
    if (node->is_dir) tui_putc('/');
    if (!node->is_dir) {
        char num[24];
        itoa_u64((u64)node->size, num);
        tui_write("  "); tui_write(num); tui_write(" bytes");
    }
    tui_putc('\n');
    ++walk_hits;
}

void util_du(const char *path) {
    static char target[FS_NAME_MAX];
    strlcpy(target, path ? path : "/", sizeof(target));
    if (!fs_exists(target)) {
        tui_write("du: no such file: "); tui_write(target); tui_putc('\n');
        return;
    }
    if (!fs_is_dir(target)) {
        print_size(fs_size(target));
        tui_write("  "); tui_write(target); tui_putc('\n');
        return;
    }
    walk_prefix = target; walk_needle = NULL;
    walk_nodes = walk_files = walk_bytes = 0;
    fs_visit_all(walk_visit);
    char num[24];
    tui_write("  ");
    itoa_u64((u64)walk_files, num); tui_write(num); tui_write(" files, ");
    itoa_u64((u64)walk_nodes, num); tui_write(num); tui_write(" nodes, ");
    print_size(walk_bytes);
    tui_write("\n");
}

void util_df(void) {
    char num[24];
    usize nodes = fs_count();
    usize total_nodes = FS_MAX_NODES;
    usize data = 0;
    walk_prefix = "/"; walk_needle = NULL;
    walk_nodes = walk_files = walk_bytes = 0;
    fs_visit_all(walk_visit);
    data = walk_bytes;

    tui_set_color(C_LCYAN, 0); tui_write("RAMFS (in-memory)\n"); tui_set_color(C_LGRAY, 0);

    tui_write("  nodes       ");
    itoa_u64((u64)nodes, num); tui_write(num);
    tui_write(" / ");
    itoa_u64((u64)total_nodes, num); tui_write(num); tui_write("   [");
    int filled = total_nodes ? (int)((nodes * 20 + total_nodes - 1) / total_nodes) : 0;
    if (filled == 0 && nodes) filled = 1;
    for (int i = 0; i < 20; ++i) tui_putc(i < filled ? '#' : '.');
    tui_write("]\n");

    tui_write("  data        ");
    print_size(data);
    tui_write(" / ");
    print_size((usize)FS_MAX_NODES * FS_DATA_MAX);
    tui_putc('\n');

    tui_write("  per file    ");
    itoa_u64(FS_DATA_MAX, num); tui_write(num); tui_write(" bytes max\n");
}

void util_find(const char *dir, const char *needle) {
    static char target[FS_NAME_MAX];
    strlcpy(target, dir ? dir : "/", sizeof(target));
    if (!fs_exists(target) || !fs_is_dir(target)) {
        tui_write("find: not a directory: "); tui_write(target); tui_putc('\n');
        return;
    }
    walk_prefix = target; walk_needle = needle ? needle : "";
    walk_hits = 0;
    fs_visit_all(find_visit);
    if (!walk_hits) { tui_set_color(C_DGRAY, 0); tui_write("find: no matches\n"); }
    else {
        char num[12];
        itoa_u64((u64)walk_hits, num);
        tui_set_color(C_DGRAY, 0); tui_write(num); tui_write(" matches\n");
    }
    tui_set_color(C_LGRAY, 0);
}

/* ---------- banner: 5x5 block letters ---------- */

/* 37 glyphs: A-Z, 0-9, space. Each row is a 5-bit bitmap, bit 4 = leftmost. */
static const u8 FONT5[37][5] = {
    { 0x0E, 0x11, 0x1F, 0x11, 0x11 }, /* A */
    { 0x1E, 0x11, 0x1E, 0x11, 0x1E }, /* B */
    { 0x0E, 0x10, 0x10, 0x10, 0x0E }, /* C */
    { 0x1E, 0x11, 0x11, 0x11, 0x1E }, /* D */
    { 0x1F, 0x10, 0x1E, 0x10, 0x1F }, /* E */
    { 0x1F, 0x10, 0x1E, 0x10, 0x10 }, /* F */
    { 0x0E, 0x10, 0x13, 0x11, 0x0E }, /* G */
    { 0x11, 0x11, 0x1F, 0x11, 0x11 }, /* H */
    { 0x1F, 0x04, 0x04, 0x04, 0x1F }, /* I */
    { 0x07, 0x02, 0x02, 0x12, 0x0C }, /* J */
    { 0x11, 0x12, 0x1C, 0x12, 0x11 }, /* K */
    { 0x10, 0x10, 0x10, 0x10, 0x1F }, /* L */
    { 0x11, 0x1B, 0x15, 0x11, 0x11 }, /* M */
    { 0x11, 0x19, 0x15, 0x13, 0x11 }, /* N */
    { 0x0E, 0x11, 0x11, 0x11, 0x0E }, /* O */
    { 0x1E, 0x11, 0x1E, 0x10, 0x10 }, /* P */
    { 0x0E, 0x11, 0x11, 0x12, 0x0D }, /* Q */
    { 0x1E, 0x11, 0x1E, 0x12, 0x11 }, /* R */
    { 0x0F, 0x10, 0x0E, 0x01, 0x1E }, /* S */
    { 0x1F, 0x04, 0x04, 0x04, 0x04 }, /* T */
    { 0x11, 0x11, 0x11, 0x11, 0x0E }, /* U */
    { 0x11, 0x11, 0x11, 0x0A, 0x04 }, /* V */
    { 0x11, 0x11, 0x15, 0x1B, 0x11 }, /* W */
    { 0x11, 0x0A, 0x04, 0x0A, 0x11 }, /* X */
    { 0x11, 0x0A, 0x04, 0x04, 0x04 }, /* Y */
    { 0x1F, 0x02, 0x04, 0x08, 0x1F }, /* Z */
    { 0x0E, 0x13, 0x15, 0x19, 0x0E }, /* 0 */
    { 0x04, 0x0C, 0x04, 0x04, 0x0E }, /* 1 */
    { 0x0E, 0x11, 0x06, 0x08, 0x1F }, /* 2 */
    { 0x0E, 0x11, 0x06, 0x11, 0x0E }, /* 3 */
    { 0x02, 0x06, 0x0A, 0x1F, 0x02 }, /* 4 */
    { 0x1F, 0x10, 0x1E, 0x01, 0x1E }, /* 5 */
    { 0x0E, 0x10, 0x1E, 0x11, 0x0E }, /* 6 */
    { 0x1F, 0x01, 0x02, 0x04, 0x04 }, /* 7 */
    { 0x0E, 0x11, 0x0E, 0x11, 0x0E }, /* 8 */
    { 0x0E, 0x11, 0x0F, 0x01, 0x0E }, /* 9 */
    { 0x00, 0x00, 0x00, 0x00, 0x00 }  /* space */
};

static const u8 *glyph_for(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return FONT5[c - 'A'];
    if (c >= '0' && c <= '9') return FONT5[26 + (c - '0')];
    return FONT5[36];
}

void util_banner(const char *text) {
    if (!text || !*text) { usage("banner TEXT"); return; }
    usize len = strlen(text);
    const usize per_line = 13;
    tui_set_color(C_LCYAN, 0);
    for (usize start = 0; start < len; start += per_line) {
        for (int row = 0; row < 5; ++row) {
            for (usize i = start; i < len && i < start + per_line; ++i) {
                const u8 *g = glyph_for(text[i]);
                u8 bits = g[row];
                for (int col = 4; col >= 0; --col)
                    tui_putc((bits & (u8)(1u << col)) ? (char)0xdb : ' ');
                tui_putc(' ');
            }
            tui_putc('\n');
        }
        tui_putc('\n');
    }
    tui_set_color(C_LGRAY, 0);
}

void util_cowsay(const char *text) {
    if (!text || !*text) { usage("cowsay TEXT"); return; }
    usize len = strlen(text);
    if (len > 60) len = 60;
    tui_putc(' ');
    for (usize i = 0; i < len + 2; ++i) tui_putc('_');
    tui_putc('\n');
    tui_write("< "); tui_write_n(text, len); tui_write(" >\n");
    tui_putc(' ');
    for (usize i = 0; i < len + 2; ++i) tui_putc('-');
    tui_putc('\n');
    tui_write("        \\   ^__^\n");
    tui_write("         \\  (oo)\\_______\n");
    tui_write("            (__)\\       )\\/\\\n");
    tui_write("                ||----w |\n");
    tui_write("                ||     ||\n");
}

/* ---------- rand / matrix ---------- */

static u64 rnd_state = 0x2545F4914F6CDD1DULL;

static u64 rnd_next(void) {
    rnd_state ^= rdtsc() + timer_ticks() * 0x9E3779B97F4A7C15ULL;
    rnd_state = rnd_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return rnd_state >> 33;
}

void util_rand(const char *max_s) {
    u64 max = max_s && *max_s ? atoi_u64(max_s) : 100;
    if (!max) max = 100;
    char out[24];
    itoa_u64(rnd_next() % max, out);
    tui_write(out);
    tui_putc('\n');
}

void util_matrix(void) {
    static const char glyphs[] = "0123456789ABCDEFabcdef+*=<>";
    struct { u8 pos, speed, len; } col[TUI_WIDTH];
    tui_clear();
    tui_cursor(false);
    for (int c = 0; c < TUI_WIDTH; ++c) {
        u64 r = rnd_next();
        col[c].pos = (u8)(r % TUI_HEIGHT);
        col[c].speed = (u8)(1 + ((r >> 8) & 1));
        col[c].len = (u8)(3 + ((r >> 16) % 12));
    }
    u64 start = timer_ticks();
    for (;;) {
        char ch;
        if (keyboard_getchar(&ch)) break;                       /* any key exits */
        if (timer_ticks() - start > timer_hz() * 30) break;     /* 30 s cap */
        for (int c = 0; c < TUI_WIDTH; ++c) {
            u64 r = rnd_next();
            char g = glyphs[r % (sizeof(glyphs) - 1)];
            int tail = (int)col[c].pos - (int)col[c].len;
            if (tail >= 0 && tail < TUI_HEIGHT)
                tui_put_cell((u8)c, (u8)tail, ' ', 0x07);
            int prev = (int)col[c].pos - 1;
            if (prev >= 0 && prev < TUI_HEIGHT)
                tui_put_cell((u8)c, (u8)prev, g, 0x02);
            if (col[c].pos < TUI_HEIGHT)
                tui_put_cell((u8)c, col[c].pos, g, 0x0a);
            int next = (int)col[c].pos + (int)col[c].speed;
            if (next >= TUI_HEIGHT + (int)col[c].len) {
                for (int row = 0; row < TUI_HEIGHT; ++row)
                    tui_put_cell((u8)c, (u8)row, ' ', 0x07);
                u64 rr = rnd_next();
                col[c].pos = 0;
                col[c].speed = (u8)(1 + ((rr >> 8) & 1));
                col[c].len = (u8)(3 + ((rr >> 16) % 12));
            } else {
                col[c].pos = (u8)next;
            }
        }
        u64 frame = timer_ticks();
        while (timer_ticks() - frame < 2) cpu_halt();           /* ~50 fps */
    }
    /* drain keys typed during the animation */
    { char junk; while (keyboard_getchar(&junk)) {} }
    tui_cursor(true);
    tui_set_color(C_LGRAY, 0);
    tui_clear();
    tui_write("matrix: stopped\n");
}