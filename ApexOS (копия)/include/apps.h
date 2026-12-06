#ifndef APEX_APPS_H
#define APEX_APPS_H
#include "types.h"
#include "fs.h"

/* Shell utilities and network clients used by shell.c. */

void util_fetch(void);
void util_neofetch(void);
void util_cpuinfo(void);
void util_meminfo(void);
void util_uptime(void);
void util_date(void);
void util_ifconfig(void);
void util_help(void);

void app_ping(int argc, char **argv);
void app_wget(int argc, char **argv);
void app_apm(int argc, char **argv);
void app_netstat(void);
void app_host(char **argv);

/* Generic HTTP client: writes body to path, returns status code or -1 */
int http_fetch(const char *url, char *body, usize cap, usize *body_len);
int http_fetch_large(const char *url, u8 *buf, usize cap, usize *len);

/* Text tools: all take resolved absolute paths */
int util_grep(const char *needle, const char *path, bool invert, bool ignore_case);
int util_head(const char *path, int lines);
int util_tail(const char *path, int lines);
int util_wc(const char *path, char mode);        /* 0=all, 'l', 'w', 'c' */
int util_sort(const char *path);
int util_uniq(const char *path);
int util_rev(const char *path);
int util_tac(const char *path);
int util_nl(const char *path);
int util_diff(const char *a, const char *b);
int util_hexdump(const char *path);
int util_base64(const char *path, bool decode);

/* FS introspection and amusements (apps/extras.c) */
void util_stat(const char *path);
void util_du(const char *path);
void util_df(void);
void util_find(const char *dir, const char *needle);
void util_banner(const char *text);
void util_cowsay(const char *text);
void util_rand(const char *max_s);
void util_matrix(void);

#endif
