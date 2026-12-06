#include "bootinfo.h"
#include "lib.h"
#include "io.h"

#define MULTIBOOT2_BOOT_MAGIC 0x36d76289u
#define MB_TAG_END 0
#define MB_TAG_MMAP 6

/* Address of the Multiboot2 memory-map structure supplied by GRUB. */
extern u32 boot_info;

u32 bootinfo_addr(void) { return boot_info; }

u64 boot_usable_memory(u32 magic, u32 info_addr) {
    if (magic != MULTIBOOT2_BOOT_MAGIC || !info_addr) return 0;
    const u8 *info = (const u8 *)(u64)info_addr;
    u32 total_size = *(const u32 *)info;
    if (total_size < 16 || total_size > 16u * 1024u * 1024u) return 0;
    u64 total = 0;
    for (u32 off = 8; off + 8 <= total_size;) {
        const u32 *tag = (const u32 *)(info + off);
        u32 type = tag[0], size = tag[1];
        if (size < 8 || size > total_size - off) return 0;
        if (type == MB_TAG_MMAP && size >= 16) {
            u32 entry_size = *(const u32 *)(info + off + 8);
            if (entry_size < 24) return 0;
            for (u32 pos = off + 16; pos + entry_size <= off + size; pos += entry_size) {
                const u64 *entry = (const u64 *)(info + pos);
                const u32 mtype = *(const u32 *)(info + pos + 16);
                if (mtype == 1) total += entry[1];
            }
        }
        if (type == MB_TAG_END) break;
        off = (off + size + 7u) & ~7u;
    }
    return total;
}

void cpu_vendor(char out[13]) {
    u32 a, b, c, d;
    __asm__ volatile ("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0), "c"(0));
    out[0] = (char)b;       out[1] = (char)(b >> 8);  out[2] = (char)(b >> 16); out[3] = (char)(b >> 24);
    out[4] = (char)d;       out[5] = (char)(d >> 8);  out[6] = (char)(d >> 16); out[7] = (char)(d >> 24);
    out[8] = (char)c;       out[9] = (char)(c >> 8);  out[10] = (char)(c >> 16); out[11] = (char)(c >> 24);
    out[12] = '\0';
}

u32 cpu_max_leaf(void) {
    u32 a, b, c, d;
    __asm__ volatile ("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0), "c"(0));
    return a;
}

/* CPUID 0x80000002..4 holds a 48-byte brand string like
 * "AMD Ryzen 5 2400G with Radeon Vega Graphics". */
void cpu_info_brand(char *out, usize size) {
    char buf[49];
    for (u32 i = 0; i < 3; ++i) {
        u32 a, b, c, d;
        __asm__ volatile ("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0x80000002u + i));
        memcpy(buf + i * 16 + 0, &a, 4);
        memcpy(buf + i * 16 + 4, &b, 4);
        memcpy(buf + i * 16 + 8, &c, 4);
        memcpy(buf + i * 16 + 12, &d, 4);
    }
    buf[48] = 0;
    usize n = 0;
    while (buf[n] == ' ') ++n;             /* leading spaces */
    usize j = 0;
    while (buf[n] && j + 1 < size) out[j++] = buf[n++];
    out[j] = 0;
}
