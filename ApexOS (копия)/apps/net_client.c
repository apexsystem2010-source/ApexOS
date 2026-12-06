#include "types.h"
#include "lib.h"
#include "tui.h"
#include "fs.h"
#include "drivers.h"
#include "net.h"
#include "apps.h"

/* ============================================================
 * HTTP/1.0 client over the minimal TCP stack.
 * Server answers with Content-Length (we do not handle chunked).
 * ============================================================ */

typedef struct { char host[64]; u16 port; char path[160]; } url_t;

static bool parse_url(const char *url, url_t *u) {
    const char *p = url;
    if (str_starts_with(p, "http://")) p += 7;
    else if (str_starts_with(p, "https://")) return false;  /* no TLS */
    const char *slash = strchr(p, '/');
    usize hostlen = slash ? (usize)(slash - p) : strlen(p);
    if (!hostlen || hostlen >= sizeof(u->host)) return false;
    memcpy(u->host, p, hostlen);
    u->host[hostlen] = 0;
    u->port = 80;
    char *colon = NULL;
    for (char *c = u->host; *c; ++c) if (*c == ':') colon = c;
    if (colon) {
        *colon = 0;
        u->port = (u16)atoi_u64(colon + 1);
        if (!u->port) u->port = 80;
    }
    strlcpy(u->path, slash ? slash : "/", sizeof(u->path));
    return true;
}

/* Performs one GET; copies up to cap body bytes. Returns HTTP status or -1. */
int http_fetch_large(const char *url, u8 *buf, usize cap, usize *len) {
    url_t u;
    if (len) *len = 0;
    if (!parse_url(url, &u)) return -1;
    u8 ip[4];
    if (!net_resolve(u.host, ip)) return -1;

    tcp_conn_t *c = net_tcp_connect(ip, u.port, 300);
    if (!c) return -1;

    char req[320];
    kprintf(req, sizeof(req),
            "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: ApexOS/2.0\r\nConnection: close\r\n\r\n",
            u.path, u.host);
    net_tcp_send(c, req, strlen(req));

    /* Read the whole response into a scratch heap */
    static u8 scratch[24 * 1024];
    usize total = 0;
    for (int round = 0; round < 24; ++round) {
        if (total >= sizeof(scratch)) break;
        i32 n = net_tcp_recv(c, scratch + total, sizeof(scratch) - total, 300);
        if (n <= 0) break;
        total += (usize)n;
    }
    net_tcp_close(c);

    /* Parse status line */
    int status = -1;
    if (total > 12 && memcmp(scratch, "HTTP/1.", 7) == 0) {
        status = (scratch[9] - '0') * 100 + (scratch[10] - '0') * 10 + (scratch[11] - '0');
    }
    /* Find end of headers */
    usize body = 0;
    for (usize i = 0; i + 3 < total; ++i) {
        if (scratch[i] == '\r' && scratch[i + 1] == '\n' && scratch[i + 2] == '\r' && scratch[i + 3] == '\n') {
            body = i + 4;
            break;
        }
    }
    if (!body) return status < 0 ? -1 : status;

    usize blen = total - body;
    if (blen > cap) blen = cap;
    if (len) *len = blen;
    if (buf) memcpy(buf, scratch + body, blen);
    return status;
}

int http_fetch(const char *url, char *body, usize cap, usize *body_len) {
    return http_fetch_large(url, (u8 *)body, cap, body_len);
}

/* ---------------- ping ---------------- */
void app_ping(int argc, char **argv) {
    if (argc < 2) { tui_write("usage: ping HOST | ping -c N HOST\n"); return; }
    int count = 4;
    int first = 1;
    if (argc >= 4 && streq(argv[1], "-c")) { count = (int)atoi_u64(argv[2]); first = 3; }
    u8 ip[4];
    const char *host = first < argc ? argv[first] : NULL;
    if (!host) { tui_write("usage: ping HOST\n"); return; }
    char ips[24];
    if (!net_parse_ip(host, ip)) {
        tui_set_color(C_LGRAY, 0);
        tui_write("resolve "); tui_write(host); tui_write(" ... ");
        if (!net_resolve(host, ip)) {
            tui_set_color(C_LRED, 0); tui_write("failed\n"); tui_set_color(C_LGRAY, 0);
            return;
        }
    }
    net_ip_to_str(ip, ips, sizeof(ips));
    tui_set_color(C_LGRAY, 0);
    tui_write("PING "); tui_write(host); tui_write(" ("); tui_write(ips); tui_write(") 56(84) bytes of data.\n");

    int ok = 0;
    for (int i = 0; i < count; ++i) {
        u64 rtt = 0;
        char line[96];
        if (net_ping(ip, &rtt) == 0) {
            ++ok;
            kprintf(line, sizeof(line), "64 bytes from %s: icmp_seq=%d ttl=64 time=%u.%u ms\n",
                    ips, i + 1, (u32)(rtt * 1000 / (timer_hz() ? timer_hz() : 100)) / 1000,
                    (u32)(rtt * 1000) % 1000 / 100);
            tui_set_color(C_LGREEN, 0);
            tui_write(line);
        } else {
            kprintf(line, sizeof(line), "Request timeout for icmp_seq %d\n", i + 1);
            tui_set_color(C_LRED, 0);
            tui_write(line);
        }
        tui_set_color(C_LGRAY, 0);
    }
    char sum[96];
    kprintf(sum, sizeof(sum), "\n--- %s ping statistics ---\n%d packets transmitted, %d received\n", ips, count, ok);
    tui_write(sum);
}

/* ---------------- wget ---------------- */
void app_wget(int argc, char **argv) {
    if (argc < 2) { tui_write("usage: wget URL [LOCAL_PATH]\n"); return; }
    const char *url = argv[1];
    char path[FS_NAME_MAX] = "/download";
    if (argc >= 3) strlcpy(path, argv[2], sizeof(path));
    tui_set_color(C_LGRAY, 0);
    tui_write("-- connecting to "); tui_write(url); tui_write("\n");

    static u8 body[FS_DATA_MAX];
    usize len = 0;
    int status = http_fetch_large(url, body, sizeof(body), &len);
    if (status < 0) { tui_set_color(C_LRED, 0); tui_write("wget: connection failed (server running? net up?)\n"); tui_set_color(C_LGRAY, 0); return; }
    char line[96];
    kprintf(line, sizeof(line), "-- HTTP %d, %u bytes\n", status, (u32)len);
    tui_write(line);
    if (status != 200) { tui_set_color(C_LRED, 0); tui_write("wget: non-200 response\n"); tui_set_color(C_LGRAY, 0); return; }
    if (fs_exists(path)) fs_delete(path);
    if (!fs_create(path, false)) { tui_set_color(C_LRED, 0); tui_write("wget: "); tui_write(fs_error()); tui_write("\n"); tui_set_color(C_LGRAY, 0); return; }
    if (!fs_write(path, body, len)) { tui_set_color(C_LRED, 0); tui_write("wget: write failed\n"); tui_set_color(C_LGRAY, 0); return; }
    tui_set_color(C_LGREEN, 0);
    kprintf(line, sizeof(line), "-- saved to %s\n", path);
    tui_write(line);
    tui_set_color(C_LGRAY, 0);
}

/* ---------------- apm: Apex Package Manager ---------------- */
static char server_url[160] = "http://10.0.2.2:8080";
static const char *server_base(void) { return server_url; }
static void server_set(const char *url) { strlcpy(server_url, url, sizeof(server_url)); }

/* Catalogue format from the Python server: "name|version|description\n" */
void app_apm(int argc, char **argv) {
    if (argc < 2) { tui_write("usage: apm list | apm search TEXT | apm install PKG | apm server URL|reset\n"); return; }
    static u8 body[8192];
    usize len = 0;
    char url[192];

    if (streq(argv[1], "server")) {
        if (argc >= 3 && !streq(argv[2], "reset")) {
            server_set(argv[2]);
        } else server_set("http://10.0.2.2:8080");
        tui_write("apm: server = "); tui_write(server_base()); tui_write("\n");
        return;
    }
    if (streq(argv[1], "list") || streq(argv[1], "search")) {
        bool search = streq(argv[1], "search");
        const char *query = (search && argc >= 3) ? argv[2] : NULL;
        kprintf(url, sizeof(url), "%s/index", server_base());
        int st = http_fetch_large(url, body, sizeof(body) - 1, &len);
        if (st != 200) { tui_set_color(C_LRED, 0); tui_write("apm: cannot reach package server "); tui_write(server_base()); tui_write("\n"); tui_set_color(C_LGRAY, 0); return; }
        body[len] = 0;
        tui_set_color(C_LCYAN, 0);
        tui_write("NAME            VER   DESCRIPTION\n");
        tui_set_color(C_LGRAY, 0);
        const char *p = (const char *)body;
        while (*p) {
            const char *e = strchr(p, '\n');
            char linebuf[160];
            usize l = e ? (usize)(e - p) : strlen(p);
            if (l >= sizeof(linebuf)) l = sizeof(linebuf) - 1;
            memcpy(linebuf, p, l);
            linebuf[l] = 0;
            if (!search || strstr_ci(linebuf, query)) { tui_write(linebuf); tui_write("\n"); }
            if (!e) break;
            p = e + 1;
        }
        return;
    }
    if (streq(argv[1], "install")) {
        if (argc < 3) { tui_write("usage: apm install PKG\n"); return; }
        kprintf(url, sizeof(url), "%s/pkg/%s", server_base(), argv[2]);
        int st = http_fetch_large(url, body, sizeof(body) - 1, &len);
        if (st != 200) {
            tui_set_color(C_LRED, 0);
            kprintf((char *)body, sizeof(body), "apm: package '%s' not found (HTTP %d)\n", argv[2], st);
            tui_write((char *)body);
            tui_set_color(C_LGRAY, 0);
            return;
        }
        char path[FS_NAME_MAX];
        kprintf(path, sizeof(path), "/pkgs/%s", argv[2]);
        if (!fs_is_dir("/pkgs")) { fs_create("/pkgs", true); }
        if (fs_exists(path)) fs_delete(path);
        if (!fs_create(path, false)) {
            tui_set_color(C_LRED, 0); tui_write("apm: file: "); tui_write(fs_error()); tui_write("\n"); tui_set_color(C_LGRAY, 0); return;
        }
        usize n = len;
        bool truncated = false;
        if (n > FS_DATA_MAX) { n = FS_DATA_MAX; truncated = true; }
        fs_write(path, body, n);
        char line[128];
        kprintf(line, sizeof(line), "apm: installed %s (%u bytes)%s\n", argv[2], (u32)n, truncated ? " [truncated to 4 KiB]" : "");
        tui_set_color(C_LGREEN, 0); tui_write(line); tui_set_color(C_LGRAY, 0);
        if (!truncated) {
            bool run = (n > 2 && body[0] == '#' && body[1] == '!');
            if (run) {
                tui_write("apm: run with: run ");
                tui_write(path);
                tui_write("\n");
            }
        }
        return;
    }
    tui_write("apm: unknown action\n");
}

void app_netstat(void) {
    char v[64];
    tui_write("device: "); tui_write(net_device_name()); tui_write("\n");
    kprintf(v, sizeof(v), "rx packets: %u\n", (u32)net_rx_packets()); tui_write(v);
    kprintf(v, sizeof(v), "tx packets: %u\n", (u32)net_tx_packets()); tui_write(v);
    net_info_t ni;
    net_get_info(&ni);
    char ip[24];
    net_ip_to_str(ni.ip, ip, sizeof(ip));
    tui_write("local address: "); tui_write(ip); tui_write(":0\n");
}

void app_host(char **argv) {
    if (!argv || !argv[0]) { tui_write("usage: host NAME\n"); return; }
    u8 ip[4];
    if (!net_resolve(argv[0], ip)) { tui_write("host: not found\n"); return; }
    char s[24];
    net_ip_to_str(ip, s, sizeof(s));
    tui_write(argv[0]); tui_write(" -> "); tui_write(s); tui_write("\n");
}
