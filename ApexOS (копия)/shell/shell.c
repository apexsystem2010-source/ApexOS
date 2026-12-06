#include "types.h"
#include "lib.h"
#include "io.h"
#include "tui.h"
#include "fs.h"
#include "drivers.h"
#include "net.h"
#include "apps.h"
#include "bootinfo.h"
#include "shell.h"

#define INPUT_MAX 160
#define ARGV_MAX  16
#define HIST_MAX  16

static char cwd[FS_NAME_MAX] = "/";
static char hostname[32] = "apex";
static char input[INPUT_MAX];
static usize input_len;
static char history[HIST_MAX][INPUT_MAX];
static int hist_count;

static void prompt(void) {
    tui_set_color(C_LGREEN, 0);
    tui_write(hostname);
    tui_set_color(C_LGRAY, 0);
    tui_write(":");
    tui_set_color(C_LCYAN, 0);
    tui_write(cwd);
    tui_set_color(C_LGRAY, 0);
    tui_write("$ ");
}

static void err(const char *msg) {
    tui_set_color(C_LRED, 0);
    tui_write(msg);
    tui_set_color(C_LGRAY, 0);
}

static const char *resolve(const char *in, char *out) {
    if (!in) { strlcpy(out, cwd, FS_NAME_MAX); return out; }
    if (!fs_normalize(cwd, in, out, FS_NAME_MAX)) return NULL;
    return out;
}

/* Resolve one path argument into `out`; false on error with a message. */
static bool arg_path(const char *in, char *out, const char *cmd) {
    if (!resolve(in, out)) {
        err(cmd); err(": path too long\n");
        return false;
    }
    return true;
}

/* --- line editor with history --- */
static void read_line(void) {
    input_len = 0;
    input[0] = 0;
    for (;;) {
        char c;
        if (!keyboard_getchar(&c)) { cpu_halt(); continue; }
        if (c == '\n') {
            tui_putc('\n');
            input[input_len] = 0;
            return;
        }
        if (c == '\b') {
            if (input_len) { --input_len; tui_putc('\b'); }
            continue;
        }
        if (input_len + 1 < INPUT_MAX && c >= 32 && c < 127) {
            input[input_len++] = c;
            tui_putc(c);
        }
    }
}

static int split_argv(char *line, char **argv) {
    int argc = 0;
    char *p = line;
    while (*p && argc < ARGV_MAX) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (*p == '"') {
            ++p;
            argv[argc++] = p;
            while (*p && *p != '"') ++p;
            if (*p) *p++ = 0;
        } else {
            argv[argc++] = p;
            while (*p && *p != ' ' && *p != '\t') ++p;
            if (*p) *p++ = 0;
        }
    }
    return argc;
}

static void push_history(const char *cmd) {
    if (!*cmd) return;
    if (hist_count == HIST_MAX) {
        for (int i = 1; i < HIST_MAX; ++i) strlcpy(history[i - 1], history[i], INPUT_MAX);
        --hist_count;
    }
    strlcpy(history[hist_count++], cmd, INPUT_MAX);
}


static void print_node(const fs_node_t *n) {
    const char *path = n->name;
    usize plen = strlen(path);
    usize start = plen;
    while (start > 0 && path[start - 1] != '/') --start;
    tui_set_color(n->is_dir ? C_LCYAN : C_LGRAY, 0);
    tui_write(path + start);
    if (n->is_dir) tui_putc('/');
    tui_write("  ");
    tui_set_color(C_LGRAY, 0);
}

static void ls_path(const char *path) {
    char target[FS_NAME_MAX];
    if (!resolve(path, target)) { err("ls: path too long\n"); return; }
    if (!fs_exists(target)) { err("ls: no such file or directory: "); tui_write(target); tui_putc('\n'); return; }
    if (fs_is_dir(target)) {
        fs_list(target, print_node);
        tui_putc('\n');
        if (streq(fs_error(), "directory not found")) err("ls: cannot list\n");
    } else {
        fs_node_t tmp;
        memset(&tmp, 0, sizeof(tmp));
        strlcpy(tmp.name, target, FS_NAME_MAX);
        tmp.is_dir = false;
        print_node(&tmp);
        tui_putc('\n');
    }
}

static void do_cat(const char *path) {
    char target[FS_NAME_MAX];
    static char buf[FS_DATA_MAX + 1];
    if (!resolve(path, target)) { err("cat: path too long\n"); return; }
    i32 n = fs_read(target, buf, FS_DATA_MAX);
    if (n < 0) { err("cat: "); err(fs_error()); tui_putc('\n'); return; }
    buf[n] = 0;
    tui_write(buf);
    if (n && buf[n - 1] != '\n') tui_putc('\n');
}

static void file_write(const char *path, const char *text, bool append) {
    static char line[FS_DATA_MAX];
    char target[FS_NAME_MAX];
    if (!resolve(path, target)) { err("write: path too long\n"); return; }
    usize len = strlen(text);
    if (len + 2 > sizeof(line)) { err("write: text too long\n"); return; }
    memcpy(line, text, len);
    line[len++] = '\n';               /* line-oriented: one command = one line */
    if (!fs_exists(target)) {
        if (!fs_create(target, false)) { err(fs_error()); tui_putc('\n'); return; }
    }
    bool ok = append ? fs_append(target, line, len) : fs_write(target, line, len);
    if (!ok) { err(fs_error()); tui_putc('\n'); }
}

/* Simple full-screen text editor: F2/Ctrl-S cannot reach us, so commands are ^S/^Q/^X.
 * Arrows are unavailable (set 1 short codes are consumed by the keyboard driver);
 * editing uses Backspace and Enter. */
static void do_edit(const char *path) {
    static char buf[FS_DATA_MAX];
    static char disk[FS_DATA_MAX + 1];
    char target[FS_NAME_MAX];
    if (!resolve(path, target)) { err("edit: path too long\n"); return; }
    usize len = 0;
    if (fs_exists(target)) {
        i32 n = fs_read(target, disk, FS_DATA_MAX);
        if (n >= 0) { len = (usize)n; memcpy(buf, disk, len); }
    }
    tui_clear();
    tui_set_color(C_BLACK, C_LGRAY);
    tui_hbar(0, 0, TUI_WIDTH, ' ', 0x70);
    tui_write_at(1, 0, " ApexOS editor ", 0x70);
    tui_write_at(TUI_WIDTH - 22, 0, "Ctrl+S save  Ctrl+Q quit ", 0x70);
    tui_set_color(C_LGRAY, 0);
    tui_cursor(true);
    tui_scroll_region(1, TUI_HEIGHT - 1);
    tui_set_cursor(0, 1);
    for (usize i = 0; i < len; ++i) tui_putc(buf[i]);
    tui_set_color(C_BLACK, C_LGRAY);
    tui_hbar(0, TUI_HEIGHT - 1, TUI_WIDTH, ' ', 0x70);
    tui_set_color(C_LGRAY, 0);
    for (;;) {
        char c;
        if (!keyboard_getchar(&c)) { cpu_halt(); continue; }
        if (c == 19 || c == 15) {   /* Ctrl+S */
            if (!fs_exists(target)) fs_create(target, false);
            bool ok = fs_write(target, buf, len);
            tui_set_color(C_BLACK, C_LGREEN);
            tui_hbar(0, TUI_HEIGHT - 1, TUI_WIDTH, ' ', 0x20);
            tui_write_at(1, TUI_HEIGHT - 1, ok ? " saved " : " save failed ", 0x20);
            tui_set_color(C_LGRAY, 0);
            continue;
        }
        if (c == 17 || c == 24) break;   /* Ctrl+Q */
        if (c == '\b') { if (len) { --len; tui_putc('\b'); } continue; }
        if ((c >= 32 && c < 127) || c == '\n') {
            if (len + 1 < sizeof(buf)) { buf[len++] = c; tui_putc(c); }
        }
    }
    tui_reset_scroll();
    tui_clear();
}

static void echo_cmd(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (i > 1) tui_putc(' ');
        tui_write(argv[i]);
    }
    tui_putc('\n');
}

static void calc_cmd(char **argv, int argc) {
    if (argc < 4) { tui_write("usage: calc A OP B  (OP: + - * /)\n"); return; }
    i64 a = 0, b = 0;
    /* integers only; strtoll is not available */
    bool neg = false;
    const char *p = argv[1];
    if (*p == '-') { neg = true; ++p; }
    a = (i64)atoi_u64(p);
    if (neg) a = -a;
    b = (i64)atoi_u64(argv[3]);
    char out[48];
    char op = argv[2][0];
    if (op == '+') itoa_i64(a + b, out);
    else if (op == '-') itoa_i64(a - b, out);
    else if (op == '*') itoa_i64(a * b, out);
    else if (op == '/') { if (!b) { err("calc: division by zero\n"); return; } itoa_i64(a / b, out); }
    else { err("calc: unknown operator\n"); return; }
    tui_write(out); tui_putc('\n');
}

static int tree_depth;

static void tree_visit(const fs_node_t *n) {
    for (int i = 0; i < tree_depth; ++i) tui_write("  ");
    tui_set_color(n->is_dir ? C_LCYAN : C_LGRAY, 0);
    const char *path = n->name;
    usize plen = strlen(path), start = plen;
    while (start > 0 && path[start - 1] != '/') --start;
    tui_write(path + start);
    if (n->is_dir) tui_putc('/');
    tui_putc('\n');
    tui_set_color(C_LGRAY, 0);
    if (n->is_dir) {
        ++tree_depth;
        fs_list(n->name, tree_visit);
        --tree_depth;
    }
}

static void tree_cmd(const char *dir) {
    char target[FS_NAME_MAX];
    if (!resolve(dir, target)) { err("tree: path too long\n"); return; }
    if (!fs_is_dir(target)) { err("tree: not a directory\n"); return; }
    tui_set_color(C_LCYAN, 0);
    tui_write(target);
    if (!streq(target, "/")) tui_putc('/');
    tui_putc('\n');
    tui_set_color(C_LGRAY, 0);
    tree_depth = 1;
    fs_list(target, tree_visit);
}

static void list_history(void) {
    for (int i = 0; i < hist_count; ++i) {
        char n[16];
        itoa_u64((u64)i + 1, n);
        tui_write(n); tui_write("  "); tui_write(history[i]); tui_putc('\n');
    }
}

static void do_mkdir_p(const char *path) {
    char target[FS_NAME_MAX];
    if (!resolve(path, target)) { err("mkdir: path too long\n"); return; }
    /* create missing parents */
    char partial[FS_NAME_MAX];
    usize n = strlen(target);
    for (usize i = 1; i <= n; ++i) {
        if (i == n || target[i] == '/') {
            memcpy(partial, target, i);
            partial[i] = 0;
            if (!fs_exists(partial)) {
                if (!fs_create(partial, true)) { err("mkdir: "); err(fs_error()); tui_putc('\n'); return; }
            }
        }
    }
}

int shell_exec_line(const char *line) {
    static char copy[INPUT_MAX];
    static char raw[INPUT_MAX];
    static char* argv[ARGV_MAX];
    strlcpy(copy, line, sizeof(copy));
    strlcpy(raw, line, sizeof(raw));
    int argc = split_argv(copy, argv);
    if (!argc) return 0;
    const char *cmd = argv[0];
    char target[FS_NAME_MAX], target2[FS_NAME_MAX];

    if (streq(cmd, "help")) util_help();
    else if (streq(cmd, "fetch")) util_fetch();
    else if (streq(cmd, "neofetch")) util_fetch();
    else if (streq(cmd, "cpuinfo")) util_cpuinfo();
    else if (streq(cmd, "meminfo")) util_meminfo();
    else if (streq(cmd, "uptime")) util_uptime();
    else if (streq(cmd, "date")) util_date();
    else if (streq(cmd, "ifconfig") || streq(cmd, "ip")) util_ifconfig();
    else if (streq(cmd, "netstat")) app_netstat();
    else if (streq(cmd, "ping")) app_ping(argc, argv);
    else if (streq(cmd, "wget")) app_wget(argc, argv);
    else if (streq(cmd, "apm")) app_apm(argc, argv);
    else if (streq(cmd, "host")) app_host(argv[0] ? &argv[1] : NULL);
    else if (streq(cmd, "clear")) tui_clear();
    else if (streq(cmd, "echo")) echo_cmd(argc, argv);
    else if (streq(cmd, "calc")) calc_cmd(argv, argc);
    else if (streq(cmd, "history")) {
        if (argc > 1 && (streq(argv[1], "-c") || streq(argv[1], "clear"))) hist_count = 0;
        else list_history();
    }
    else if (streq(cmd, "pwd")) { tui_write(cwd); tui_putc('\n'); }
    else if (streq(cmd, "uname")) {
        if (argc > 1 && streq(argv[1], "-a")) {
            tui_write("ApexOS 2.0 apex 0.2.0 x86_64 Multiboot2 GNU-ish\n");
        } else tui_write("ApexOS\n");
    }
    else if (streq(cmd, "exit") || streq(cmd, "logout")) {
        tui_write("logout (use reboot or halt to leave)\n");
    }
    else if (streq(cmd, "snake")) { extern void snake_run(void); snake_run(); }
    else if (streq(cmd, "pong")) { extern void pong_run(void); pong_run(); }
    else if (streq(cmd, "sleep")) {
        u64 sec = argc > 1 ? atoi_u64(argv[1]) : 1;
        u64 end = timer_ticks() + sec * timer_hz();
        while (timer_ticks() < end) cpu_halt();
    }
    else if (streq(cmd, "reboot")) { outb(0x64, 0xfe); }
    else if (streq(cmd, "halt") || streq(cmd, "poweroff")) { cpu_cli(); for (;;) cpu_halt(); }
    else if (streq(cmd, "cd")) {
        const char *p = argc > 1 ? argv[1] : "/";
        if (!resolve(p, target)) { err("cd: path too long\n"); return -1; }
        if (!fs_is_dir(target)) { err("cd: not a directory: "); tui_write(target); tui_putc('\n'); return -1; }
        strlcpy(cwd, target, sizeof(cwd));
    }
    else if (streq(cmd, "ls") || streq(cmd, "dir")) ls_path(argc > 1 ? argv[1] : NULL);
    else if (streq(cmd, "tree")) tree_cmd(argc > 1 ? argv[1] : cwd);
    else if (streq(cmd, "cat")) { if (argc < 2) err("usage: cat PATH\n"); else do_cat(argv[1]); }
    else if (streq(cmd, "touch")) {
        if (argc < 2) { err("usage: touch PATH\n"); return -1; }
        if (!resolve(argv[1], target)) { err("touch: path too long\n"); return -1; }
        if (!fs_exists(target) && !fs_create(target, false)) { err(fs_error()); tui_putc('\n'); }
    }
    else if (streq(cmd, "mkdir")) { if (argc < 2) err("usage: mkdir PATH\n"); else do_mkdir_p(argv[1]); }
    else if (streq(cmd, "rm")) { for (int i = 1; i < argc; ++i) if (resolve(argv[i], target) && fs_delete(target)) {} else { err("rm: "); err(fs_error()); tui_putc('\n'); } }
    else if (streq(cmd, "rmdir")) {
        for (int i = 1; i < argc; ++i) {
            if (resolve(argv[i], target) && fs_delete(target)) {}
            else { err("rmdir: "); err(fs_error()); tui_putc('\n'); }
        }
    }
    else if (streq(cmd, "write")) {
        if (argc < 3) { err("usage: write PATH TEXT\n"); return -1; }
        /* Everything after the path token, in the original buffer */
        usize off = (usize)(argv[1] - copy) + strlen(argv[1]);
        while (raw[off] == ' ') ++off;
        file_write(argv[1], raw + off, false);
    }
    else if (streq(cmd, "append")) {
        if (argc < 3) { err("usage: append PATH TEXT\n"); return -1; }
        usize off = (usize)(argv[1] - copy) + strlen(argv[1]);
        while (raw[off] == ' ') ++off;
        file_write(argv[1], raw + off, true);
    }
    else if (streq(cmd, "cp")) {
        if (argc < 3) { err("usage: cp SRC DST\n"); return -1; }
        if (!resolve(argv[1], target) || !resolve(argv[2], target2)) { err("cp: path too long\n"); return -1; }
        if (!fs_copy(target, target2)) { err("cp: "); err(fs_error()); tui_putc('\n'); }
    }
    else if (streq(cmd, "mv")) {
        if (argc < 3) { err("usage: mv SRC DST\n"); return -1; }
        if (!resolve(argv[1], target) || !resolve(argv[2], target2)) { err("mv: path too long\n"); return -1; }
        if (!fs_rename(target, target2)) { err("mv: "); err(fs_error()); tui_putc('\n'); }
    }
    else if (streq(cmd, "edit") || streq(cmd, "vi") || streq(cmd, "nano")) {
        if (argc < 2) err("usage: edit PATH\n"); else do_edit(argv[1]);
    }
    else if (streq(cmd, "grep")) {
        bool invert = false, ignore_case = false;
        int i = 1;
        while (i < argc && argv[i][0] == '-' && argv[i][1]) {
            if (streq(argv[i], "-i")) ignore_case = true;
            else if (streq(argv[i], "-v")) invert = true;
            else if (streq(argv[i], "-iv") || streq(argv[i], "-vi")) { ignore_case = invert = true; }
            else break;
            ++i;
        }
        const char *needle = i < argc ? argv[i] : "";
        const char *path = i + 1 < argc ? argv[i + 1] : NULL;
        if (!path) err("usage: grep [-i] [-v] TEXT PATH\n");
        else if (arg_path(path, target, "grep")) util_grep(needle, target, invert, ignore_case);
    }
    else if (streq(cmd, "head") || streq(cmd, "tail")) {
        int lines = 10, i = 1;
        if (i + 1 < argc && streq(argv[i], "-n")) { lines = (int)atoi_u64(argv[i + 1]); i += 2; }
        const char *path = i < argc ? argv[i] : NULL;
        if (!path) err("usage: head|tail [-n N] PATH\n");
        else if (arg_path(path, target, cmd)) {
            if (streq(cmd, "head")) util_head(target, lines);
            else util_tail(target, lines);
        }
    }
    else if (streq(cmd, "wc")) {
        char mode = 0;
        int i = 1;
        if (i < argc && argv[i][0] == '-' && argv[i][1] && !argv[i][2]) { mode = argv[i][1]; ++i; }
        const char *path = i < argc ? argv[i] : NULL;
        if (!path) err("usage: wc [-l|-w|-c] PATH\n");
        else if (arg_path(path, target, "wc")) util_wc(target, mode);
    }
    else if (streq(cmd, "sort") || streq(cmd, "uniq") || streq(cmd, "rev") || streq(cmd, "tac") ||
             streq(cmd, "nl") || streq(cmd, "hexdump") || streq(cmd, "xxd") || streq(cmd, "base64")) {
        bool decode = false;
        int i = 1;
        if (streq(cmd, "base64") && i < argc && streq(argv[i], "-d")) { decode = true; ++i; }
        const char *path = i < argc ? argv[i] : NULL;
        if (!path) { err("usage: "); err(cmd); err(" [-d] PATH\n"); }
        else if (arg_path(path, target, cmd)) {
            if (streq(cmd, "sort")) util_sort(target);
            else if (streq(cmd, "uniq")) util_uniq(target);
            else if (streq(cmd, "rev")) util_rev(target);
            else if (streq(cmd, "tac")) util_tac(target);
            else if (streq(cmd, "nl")) util_nl(target);
            else if (streq(cmd, "base64")) util_base64(target, decode);
            else util_hexdump(target);
        }
    }
    else if (streq(cmd, "diff")) {
        if (argc < 3) err("usage: diff FILE1 FILE2\n");
        else if (arg_path(argv[1], target, "diff") && arg_path(argv[2], target2, "diff")) util_diff(target, target2);
    }
    else if (streq(cmd, "stat")) {
        if (argc < 2) err("usage: stat PATH\n");
        else if (arg_path(argv[1], target, "stat")) util_stat(target);
    }
    else if (streq(cmd, "du")) {
        if (argc < 2) util_du(cwd);
        else if (arg_path(argv[1], target, "du")) util_du(target);
    }
    else if (streq(cmd, "df")) util_df();
    else if (streq(cmd, "find")) {
        if (argc == 2) util_find(cwd, argv[1]);
        else if (argc >= 3 && arg_path(argv[1], target, "find")) util_find(target, argv[2]);
        else if (argc < 2) err("usage: find [DIR] TEXT\n");
    }
    else if (streq(cmd, "whoami")) tui_write("root\n");
    else if (streq(cmd, "hostname")) {
        if (argc > 1) {
            strlcpy(hostname, argv[1], sizeof(hostname));
            tui_write("hostname set to ");
        }
        tui_write(hostname); tui_putc('\n');
    }
    else if (streq(cmd, "version")) {
        tui_write("ApexOS 2.0  kernel "); tui_write(KERNEL_VERSION);
        tui_write("  shell apex  x86_64 Multiboot2\n");
    }
    else if (streq(cmd, "banner") || streq(cmd, "cowsay") || streq(cmd, "rand") || streq(cmd, "matrix")) {
        usize off = (usize)(argv[0] - copy) + strlen(argv[0]);
        while (raw[off] == ' ') ++off;
        if (streq(cmd, "banner")) {
            if (!raw[off]) err("usage: banner TEXT\n"); else util_banner(raw + off);
        } else if (streq(cmd, "cowsay")) {
            if (!raw[off]) err("usage: cowsay TEXT\n"); else util_cowsay(raw + off);
        } else if (streq(cmd, "rand")) {
            util_rand(argc > 1 ? argv[1] : NULL);
        } else {
            util_matrix();
        }
    }
    else if (streq(cmd, "run")) {
        /* Execute a downloaded package: it is printed, not executed, since ApexOS has no mmap/ELF loader yet */
        if (argc < 2) err("usage: run PATH\n");
        else { tui_write("run: executing "); tui_write(argv[1]); tui_write("\n"); do_cat(argv[1]); }
    }
    else { err("unknown command: "); tui_write(cmd); tui_write("  (type help)\n"); }
    return 0;
}

void shell_run(void) {
    static bool init = false;
    if (!init) {
        init = true;
        tui_set_color(C_LGREEN, 0);
        tui_write("ApexOS 2.0 - x86_64 kernel  |  type 'help' for commands\n");
        tui_set_color(C_LGRAY, 0);
        tui_write("Try: fetch, ifconfig, ping 10.0.2.2, apm list, wget http://10.0.2.2:8080/hello.txt\n");
        tui_write("RAM-FS is volatile.\n\n");
    }
    for (;;) {
        prompt();
        read_line();
        if (!input_len) continue;
        if (!streq(input, "history")) push_history(input);
        shell_exec_line(input);
    }
}
