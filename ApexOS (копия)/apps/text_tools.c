#include "types.h"
#include "lib.h"
#include "tui.h"
#include "fs.h"
#include "apps.h"

/* Text tools for the shell: grep, head, tail, wc, sort, uniq, rev, tac,
 * nl, diff, hexdump, base64. Paths arrive already resolved from shell.c. */

/* ---------- shared helpers ---------- */

static i32 read_all(const char *cmd, const char *path, char *buf) {
    if (!path) return -1;
    i32 n = fs_read(path, buf, FS_DATA_MAX);
    if (n < 0) {
        tui_write(cmd); tui_write(": "); tui_write(path); tui_write(": ");
        tui_write(fs_error()); tui_putc('\n');
        return -1;
    }
    buf[n] = 0;
    return n;
}

static void usage(const char *msg) {
    tui_write("usage: "); tui_write(msg); tui_putc('\n');
}

/* Length of the line starting at p, scanning at most rem bytes. */
static usize line_len(const char *p, usize rem) {
    usize i = 0;
    while (i < rem && p[i] != '\n') ++i;
    return i;
}

static void print_line(const char *p, usize len) {
    tui_write_n(p, len);
    tui_putc('\n');
}

static i32 line_cmp(const char *a, usize alen, const char *b, usize blen) {
    usize n = alen < blen ? alen : blen;
    for (usize i = 0; i < n; ++i)
        if ((u8)a[i] != (u8)b[i]) return (u8)a[i] < (u8)b[i] ? -1 : 1;
    if (alen == blen) return 0;
    return alen < blen ? -1 : 1;
}

static bool contains_cs(const char *hay, const char *needle) {
    usize hn = strlen(hay), nn = strlen(needle);
    if (!nn) return true;
    if (nn > hn) return false;
    for (usize i = 0; i + nn <= hn; ++i)
        if (!memcmp(hay + i, needle, nn)) return true;
    return false;
}

/* ---------- grep / head / tail / wc ---------- */

int util_grep(const char *needle, const char *path, bool invert, bool ignore_case) {
    if (!path) { usage("grep [-i] [-v] TEXT PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("grep", path, buf);
    if (n < 0) return -1;
    int line = 1, hits = 0;
    char *p = buf;
    while (*p) {
        char *e = p;
        while (*e && *e != '\n') ++e;
        char o = *e; *e = 0;
        bool match = ignore_case ? strstr_ci(p, needle) : contains_cs(p, needle);
        if (invert) match = !match;
        if (match) {
            char num[12]; itoa_u64((u64)line, num);
            tui_set_color(C_LGREEN, 0); tui_write(num); tui_set_color(C_LGRAY, 0);
            tui_write(":");
            tui_set_color(C_WHITE, 0); tui_write(p); tui_set_color(C_LGRAY, 0);
            tui_putc('\n');
            ++hits;
        }
        *e = o;
        if (!o) break;
        p = e + 1;
        ++line;
    }
    return hits;
}

int util_head(const char *path, int lines) {
    if (!path) { usage("head [-n N] PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("head", path, buf);
    if (n < 0) return -1;
    if (lines < 1) lines = 1;
    int seen = 0;
    i32 i;
    for (i = 0; i < n; ++i) {
        tui_putc(buf[i]);
        if (buf[i] == '\n' && ++seen >= lines) break;
    }
    if (i >= n && (n == 0 || buf[n - 1] != '\n')) tui_putc('\n');
    return 0;
}

int util_tail(const char *path, int lines) {
    if (!path) { usage("tail [-n N] PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("tail", path, buf);
    if (n < 0) return -1;
    if (lines < 1) lines = 1;
    i32 end = n;
    if (end > 0 && buf[end - 1] == '\n') --end;
    i32 start = 0, seen = 0;
    for (i32 i = end; i > 0; --i) {
        if (buf[i - 1] == '\n') {
            if (++seen >= lines) { start = i; break; }
        }
    }
    tui_write_n(buf + start, (usize)(n - start));
    if (n > start && buf[n - 1] != '\n') tui_putc('\n');
    return 0;
}

int util_wc(const char *path, char mode) {
    if (!path) { usage("wc [-l|-w|-c] PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("wc", path, buf);
    if (n < 0) return -1;
    u32 lines = 0, words = 0;
    bool in_word = false;
    for (i32 i = 0; i < n; ++i) {
        char c = buf[i];
        if (c == '\n') ++lines;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') in_word = false;
        else if (!in_word) { in_word = true; ++words; }
    }
    char num[12];
    if (mode == 'l') { itoa_u64(lines, num); tui_write(num); }
    else if (mode == 'w') { itoa_u64(words, num); tui_write(num); }
    else if (mode == 'c') { itoa_u64((u64)n, num); tui_write(num); }
    else {
        itoa_u64(lines, num); tui_write(num); tui_write(" ");
        itoa_u64(words, num); tui_write(num); tui_write(" ");
        itoa_u64((u64)n, num); tui_write(num); tui_write(" ");
        tui_write(path);
    }
    tui_putc('\n');
    return 0;
}

/* ---------- sorting and line surgery ---------- */

int util_sort(const char *path) {
    if (!path) { usage("sort PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    static u16 idx[FS_DATA_MAX + 1];
    i32 n = read_all("sort", path, buf);
    if (n < 0) return -1;
    usize count = 0;
    for (i32 i = 0; i < n && count <= FS_DATA_MAX; ) {
        idx[count++] = (u16)i;
        i += (i32)line_len(buf + i, (usize)(n - i)) + 1;
    }
    for (usize a = 1; a < count; ++a) {              /* insertion sort on line offsets */
        u16 key = idx[a];
        usize klen = line_len(buf + key, (usize)(n - key));
        usize b = a;
        while (b > 0) {
            usize plen = line_len(buf + idx[b - 1], (usize)(n - idx[b - 1]));
            if (line_cmp(buf + idx[b - 1], plen, buf + key, klen) <= 0) break;
            idx[b] = idx[b - 1];
            --b;
        }
        idx[b] = key;
    }
    for (usize i = 0; i < count; ++i)
        print_line(buf + idx[i], line_len(buf + idx[i], (usize)(n - idx[i])));
    return 0;
}

int util_uniq(const char *path) {
    if (!path) { usage("uniq PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("uniq", path, buf);
    if (n < 0) return -1;
    usize prev_off = 0, prev_len = 0;
    bool have_prev = false;
    for (i32 i = 0; i < n; ) {
        usize len = line_len(buf + i, (usize)(n - i));
        if (!have_prev || line_cmp(buf + i, len, buf + prev_off, prev_len) != 0) {
            print_line(buf + i, len);
            prev_off = (usize)i; prev_len = len; have_prev = true;
        }
        i += (i32)len + 1;
    }
    return 0;
}

int util_rev(const char *path) {
    if (!path) { usage("rev PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("rev", path, buf);
    if (n < 0) return -1;
    for (i32 i = 0; i < n; ) {
        usize len = line_len(buf + i, (usize)(n - i));
        for (usize k = len; k > 0; --k) tui_putc(buf[i + k - 1]);
        tui_putc('\n');
        i += (i32)len + 1;
    }
    return 0;
}

int util_tac(const char *path) {
    if (!path) { usage("tac PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    static u16 idx[FS_DATA_MAX + 1];
    i32 n = read_all("tac", path, buf);
    if (n < 0) return -1;
    usize count = 0;
    for (i32 i = 0; i < n && count <= FS_DATA_MAX; ) {
        idx[count++] = (u16)i;
        i += (i32)line_len(buf + i, (usize)(n - i)) + 1;
    }
    while (count) {
        --count;
        usize off = idx[count];
        print_line(buf + off, line_len(buf + off, (usize)(n - off)));
    }
    return 0;
}

int util_nl(const char *path) {
    if (!path) { usage("nl PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("nl", path, buf);
    if (n < 0) return -1;
    u64 line = 1;
    for (i32 i = 0; i < n; ++line) {
        usize len = line_len(buf + i, (usize)(n - i));
        char num[12];
        itoa_u64(line, num);
        usize pad = 4 > strlen(num) ? 4 - strlen(num) : 0;
        tui_set_color(C_DGRAY, 0);
        for (usize k = 0; k < pad; ++k) tui_putc(' ');
        tui_write(num);
        tui_set_color(C_LGRAY, 0);
        tui_write("  ");
        print_line(buf + i, len);
        i += (i32)len + 1;
    }
    return 0;
}

int util_diff(const char *path_a, const char *path_b) {
    if (!path_a || !path_b) { usage("diff FILE1 FILE2"); return -1; }
    static char a[FS_DATA_MAX + 1], b[FS_DATA_MAX + 1];
    i32 na = read_all("diff", path_a, a);
    if (na < 0) return -1;
    i32 nb = read_all("diff", path_b, b);
    if (nb < 0) return -1;
    usize ia = 0, ib = 0;
    u64 line = 1, diffs = 0;
    while (ia < (usize)na || ib < (usize)nb) {
        usize la = line_len(a + ia, (usize)na - ia);
        usize lb = line_len(b + ib, (usize)nb - ib);
        bool same = (la == lb) && !memcmp(a + ia, b + ib, la);
        if (!same) {
            char num[12]; itoa_u64(line, num);
            tui_set_color(C_DGRAY, 0); tui_write(num); tui_write(":\n");
            tui_set_color(C_LRED, 0); tui_write("< "); tui_write_n(a + ia, la); tui_putc('\n');
            tui_set_color(C_LGREEN, 0); tui_write("> "); tui_write_n(b + ib, lb); tui_putc('\n');
            tui_set_color(C_LGRAY, 0);
            ++diffs;
        }
        ia += la + 1; ib += lb + 1; ++line;
    }
    char num[12];
    if (!diffs) { tui_set_color(C_LGREEN, 0); tui_write("files are identical\n"); }
    else {
        itoa_u64(diffs, num);
        tui_set_color(C_YELLOW, 0); tui_write(num); tui_write(" differing lines\n");
    }
    tui_set_color(C_LGRAY, 0);
    return (int)diffs;
}

/* ---------- binary view and base64 ---------- */

int util_hexdump(const char *path) {
    if (!path) { usage("hexdump PATH"); return -1; }
    static char buf[FS_DATA_MAX];
    i32 n = fs_read(path, buf, FS_DATA_MAX);
    if (n < 0) {
        tui_write("hexdump: "); tui_write(path); tui_write(": ");
        tui_write(fs_error()); tui_putc('\n');
        return -1;
    }
    char out[12];
    for (i32 off = 0; off < n; off += 16) {
        itoa_hex((u64)(u32)off, 8, out);
        tui_set_color(C_DGRAY, 0); tui_write(out); tui_write("  ");
        tui_set_color(C_LGRAY, 0);
        for (int i = 0; i < 16; ++i) {
            if (off + i < n) { itoa_hex((u8)buf[off + i], 2, out); tui_write(out); }
            else tui_write("  ");
            tui_putc(' ');
            if (i == 7) tui_putc(' ');
        }
        tui_write(" |");
        for (int i = 0; i < 16 && off + i < n; ++i) {
            char c = buf[off + i];
            tui_putc((c >= 32 && c < 127) ? c : '.');
        }
        tui_write("|\n");
    }
    char num[12];
    itoa_u64((u64)(u32)n, num);
    tui_set_color(C_DGRAY, 0); tui_write(num); tui_write(" bytes\n"); tui_set_color(C_LGRAY, 0);
    return 0;
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static i32 b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int util_base64(const char *path, bool decode) {
    if (!path) { usage("base64 [-d] PATH"); return -1; }
    static char buf[FS_DATA_MAX + 1];
    i32 n = read_all("base64", path, buf);
    if (n < 0) return -1;
    if (!decode) {
        int col = 0;
        for (i32 i = 0; i < n; i += 3) {
            u32 v = (u32)(u8)buf[i] << 16;
            if (i + 1 < n) v |= (u32)(u8)buf[i + 1] << 8;
            if (i + 2 < n) v |= (u32)(u8)buf[i + 2];
            char quad[4];
            quad[0] = B64[(v >> 18) & 63];
            quad[1] = B64[(v >> 12) & 63];
            quad[2] = (i + 1 < n) ? B64[(v >> 6) & 63] : '=';
            quad[3] = (i + 2 < n) ? B64[v & 63] : '=';
            tui_write_n(quad, 4);
            col += 4;
            if (col >= 76) { tui_putc('\n'); col = 0; }
        }
        if (col) tui_putc('\n');
    } else {
        u32 acc = 0;
        int bits = 0;
        char last = 0;
        for (i32 i = 0; i < n; ++i) {
            char c = buf[i];
            if (c == '\n' || c == '\r' || c == ' ' || c == '\t' || c == '=') continue;
            i32 v = b64_val(c);
            if (v < 0) {
                tui_write("base64: invalid character\n");
                return -1;
            }
            acc = (acc << 6) | (u32)v;
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                last = (char)((acc >> bits) & 0xFF);
                tui_putc(last);
            }
        }
        if (!last || last != '\n') tui_putc('\n');
    }
    return 0;
}