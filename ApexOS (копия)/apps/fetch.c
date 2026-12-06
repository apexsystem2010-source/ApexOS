#include "types.h"
#include "lib.h"
#include "io.h"
#include "tui.h"
#include "fs.h"
#include "drivers.h"
#include "net.h"
#include "apps.h"
#include "bootinfo.h"

#define MODE_EASY 0   /* 80x25 VGA */
#define MODE_APEX 1   /* pseudo 2x1 cells / half-block art */

static void print_ip_line(const char *label, const u8 ip[4]) {
    char s[24];
    net_ip_to_str(ip, s, sizeof(s));
    tui_write(label);
    tui_set_color(C_CYAN, 0);
    tui_write(s);
    tui_set_color(C_LGRAY, 0);
}

void util_fetch(void) {
    char cpu[64];
    char mem[48];
    net_info_t ni;
    net_get_info(&ni);

    tui_set_color(C_LCYAN, 0);
    tui_write("\n   /\\_/\\   \n");
    tui_write("  ( o.o )  \n");
    tui_write("   > ^ <   \n");
    tui_write("  ApexOS   \n");
    tui_set_color(C_LGRAY, 0);
    tui_write("\n");

    tui_set_color(C_WHITE, 0);
    tui_write("  apexos");
    tui_set_color(C_LCYAN, 0);
    tui_write(" 2.0\n");
    tui_set_color(C_LGRAY, 0);
    tui_write("  ----------\n");

    cpu_info_brand(cpu, sizeof(cpu));
    tui_set_color(C_YELLOW, 0); tui_write("  OS:     ");
    tui_set_color(C_LGRAY, 0); tui_write("ApexOS 2.0 x86_64\n");
    tui_set_color(C_YELLOW, 0); tui_write("  Kernel: ");
    tui_set_color(C_LGRAY, 0); tui_write(KERNEL_VERSION);
    tui_write(" (Multiboot2, legacy VGA)\n");
    tui_set_color(C_YELLOW, 0); tui_write("  Host:   ");
    tui_set_color(C_LGRAY, 0); tui_write("Ryzen 5 2400G / NVIDIA GTX 1050 Ti\n");
    tui_set_color(C_YELLOW, 0); tui_write("  Uptime: ");
    tui_set_color(C_LGRAY, 0); {
        u64 sec = timer_ticks() / (timer_hz() ? timer_hz() : 100);
        kprintf(mem, sizeof(mem), "%u min %u sec\n", (u32)(sec / 60), (u32)(sec % 60));
        tui_write(mem);
    }
    tui_set_color(C_YELLOW, 0); tui_write("  CPU:    ");
    tui_set_color(C_LGRAY, 0); tui_write(cpu); tui_write("\n");
    tui_set_color(C_YELLOW, 0); tui_write("  RAM:    ");
    tui_set_color(C_LGRAY, 0); {
        u64 kb = boot_usable_memory(0x36d76289, (u32)(u64)bootinfo_addr()) / 1024;
        kprintf(mem, sizeof(mem), "%u MiB usable, %u MiB kernel-FS\n", (u32)(kb / 1024), (u32)(fs_used_bytes() / (1024 * 1024)));
        tui_write(mem);
    }
    tui_set_color(C_YELLOW, 0); tui_write("  FS:     ");
    tui_set_color(C_LGRAY, 0); { kprintf(mem, sizeof(mem), "RAMFS (%u nodes, 4 KiB per file)\n", (u32)fs_count()); tui_write(mem); }
    tui_set_color(C_YELLOW, 0); tui_write("  Shell:  ");
    tui_set_color(C_LGRAY, 0); tui_write("apex\1\1\n");
    tui_set_color(C_YELLOW, 0); tui_write("  Network:");
    tui_set_color(C_LGRAY, 0); {
        if (ni.up) { tui_write(" up  "); }
        else tui_write(" down\n");
    }
    if (ni.up) {
        print_ip_line(" ", ni.ip);
        tui_write("\n");
    }
    tui_set_color(C_LGRAY, 0);
    tui_write("  "); for (int i = 0; i < 24; ++i) { tui_set_color((u8)(1 + (i % 6)), 0); tui_write("  "); }
    tui_set_color(C_LGRAY, 0); tui_write("\n");
}

void util_help(void) {
    tui_set_color(C_LCYAN, 0);
    tui_write("ApexOS shell commands\n");
    tui_set_color(C_LGRAY, 0);
    tui_write("  Navigation     cd PATH, pwd, ls [PATH], tree [PATH]\n");
    tui_write("  Files          touch PATH, mkdir PATH, rm PATH, rmdir PATH\n");
    tui_write("                 cat PATH, write PATH TEXT, append PATH TEXT\n");
    tui_write("                 cp SRC DST, mv SRC DST, edit PATH, stat PATH\n");
    tui_write("                 find [DIR] TEXT, du [PATH], df\n");
    tui_write("  Text tools     grep [-i|-v] TEXT PATH, head|tail [-n N] PATH\n");
    tui_write("                 wc [-l|-w|-c] PATH, sort|uniq|rev|tac|nl PATH\n");
    tui_write("                 diff FILE1 FILE2, hexdump PATH, base64 [-d] PATH\n");
    tui_write("  System         fetch, neofetch, cpuinfo, meminfo, uptime, date\n");
    tui_write("                 uname [-a], version, whoami, hostname [NAME]\n");
    tui_write("                 ifconfig, netstat, host HOST, reboot, halt\n");
    tui_write("  Network        ping HOST, wget URL [PATH], apm list|install PKG|search TEXT\n");
    tui_write("  Apps           snake, pong, matrix, banner TEXT, cowsay TEXT\n");
    tui_write("                 rand [MAX], calc A OP B, echo TEXT, sleep SEC\n");
    tui_write("  Shell          history [-c], clear, help, exit\n");
    tui_write("  Note: paths may be absolute (/home/user/a.txt) or relative to cwd\n");
}

void util_cpuinfo(void) {
    char brand[64];
    char out[128];
    cpu_info_brand(brand, sizeof(brand));
    tui_set_color(C_LCYAN, 0); tui_write("  /proc/cpuinfo (synthetic)\n");
    tui_set_color(C_LGRAY, 0);
    tui_write("  vendor_id       : "); cpu_vendor(out); tui_write(out); tui_write("\n");
    tui_write("  model name      : "); tui_write(brand); tui_write("\n");
    {
        u32 a, b, c, d;
        u32 l = cpu_max_leaf();
        char v[32];
        kprintf(v, sizeof(v), "%u", l);
        tui_write("  max cpuid leaf  : "); tui_write(v); tui_write("\n");
        cpuid(1, 0, &a, &b, &c, &d);
        u32 family = (a >> 8) & 0xF;
        u32 model = (a >> 4) & 0xF;
        u32 stepping = a & 0xF;
        kprintf(v, sizeof(v), "%u.%u.%u", family, model, stepping);
        tui_write("  family.model.st : "); tui_write(v); tui_write("\n");
        tui_write("  features        : ");
        if (d & (1u << 4))  tui_write("tsc ");
        if (d & (1u << 25)) tui_write("sse ");
        if (d & (1u << 26)) tui_write("sse2 ");
        if (c & (1u << 0))  tui_write("sse3 ");
        if (c & (1u << 19)) tui_write("sse4.1 ");
        if (c & (1u << 20)) tui_write("sse4.2 ");
        if (c & (1u << 22)) tui_write("movbe ");
        if (c & (1u << 21)) tui_write("avx ");
        tui_write("\n");
    }
}

void util_meminfo(void) {
    u64 usable = boot_usable_memory(0x36d76289, (u32)(u64)bootinfo_addr());
    char v[64];
    tui_set_color(C_LCYAN, 0); tui_write("  /proc/meminfo (synthetic)\n");
    tui_set_color(C_LGRAY, 0);
    kprintf(v, sizeof(v), "  MemTotal:       %u KiB\n", (u32)(usable / 1024));
    tui_write(v);
    kprintf(v, sizeof(v), "  MemFree:        %u KiB (no allocator yet)\n", (u32)(usable / 1024));
    tui_write(v);
    kprintf(v, sizeof(v), "  RamFS:          %u nodes, %u bytes of meta\n", (u32)fs_count(), (u32)fs_used_bytes());
    tui_write(v);
    tui_write("  Swap:           0 KiB\n");
}

void util_uptime(void) {
    u64 sec = timer_ticks() / (timer_hz() ? timer_hz() : 100);
    char v[96];
    kprintf(v, sizeof(v), "up %u min %u sec, %u ticks at %u Hz\n",
            (u32)(sec / 60), (u32)(sec % 60), (u32)timer_ticks(), (u32)timer_hz());
    tui_write(v);
}

void util_date(void) {
    /* RTC via CMOS ports 0x70/0x71: no timezone handling. */
    u8 sec, min, hour, day, month, year;
    outb(0x70, 0x00); sec = inb(0x71);
    outb(0x70, 0x02); min = inb(0x71);
    outb(0x70, 0x04); hour = inb(0x71);
    outb(0x70, 0x07); day = inb(0x71);
    outb(0x70, 0x08); month = inb(0x71);
    outb(0x70, 0x09); year = inb(0x71);
    u8 regB;
    outb(0x70, 0x0B); regB = inb(0x71);
    bool bcd = !(regB & 0x04);
    if (bcd) {
        sec = (u8)((sec & 0x0F) + (sec >> 4) * 10);
        min = (u8)((min & 0x0F) + (min >> 4) * 10);
        hour = (u8)((hour & 0x0F) + (hour >> 4) * 10);
        day = (u8)((day & 0x0F) + (day >> 4) * 10);
        month = (u8)((month & 0x0F) + (month >> 4) * 10);
        year = (u8)((year & 0x0F) + (year >> 4) * 10);
    }
    if (!(regB & 0x02) && (hour & 0x80)) {
        hour = (u8)(((hour & 0x7F) + 12) % 24);
    }
    char v[64];
    kprintf(v, sizeof(v), "%04d-%02d-%02d %02d:%02d:%02d (RTC)\n",
            2000 + year, month, day, hour, min, sec);
    tui_write(v);
}

void util_ifconfig(void) {
    net_info_t ni;
    net_get_info(&ni);
    char mac[24], ip[24], gw[24], mask[24];
    net_mac_to_str(ni.mac, mac, sizeof(mac));
    net_ip_to_str(ni.ip, ip, sizeof(ip));
    net_ip_to_str(ni.gw, gw, sizeof(gw));
    net_ip_to_str(ni.mask, mask, sizeof(mask));
    tui_set_color(C_LCYAN, 0); tui_write(net_device_name()); tui_write("\n");
    tui_set_color(C_LGRAY, 0);
    tui_write("  link     : ");
    if (ni.up) tui_set_color(C_LGREEN, 0), tui_write("up\n") ; else tui_set_color(C_LRED, 0), tui_write("down\n");
    tui_set_color(C_LGRAY, 0);
    tui_write("  mac      : "); tui_write(mac); tui_write("\n");
    tui_write("  inet     : "); tui_write(ip); tui_write("\n");
    tui_write("  netmask  : "); tui_write(mask); tui_write("\n");
    tui_write("  gateway  : "); tui_write(gw); tui_write("\n");
    tui_write("  rx/tx    : "); {
        char v[32]; kprintf(v, sizeof(v), "%u / %u pkts\n", (u32)net_rx_packets(), (u32)net_tx_packets()); tui_write(v);
    }
    tui_write("  server   : http://10.0.2.2:8080 (Python package server)\n");
}
