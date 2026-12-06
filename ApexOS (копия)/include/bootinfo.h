#ifndef APEX_BOOTINFO_H
#define APEX_BOOTINFO_H
#include "types.h"

/* Multiboot2 info pointer saved by boot/entry.asm */
u32  bootinfo_addr(void);
u64  boot_usable_memory(u32 multiboot_magic, u32 multiboot_info);
void cpu_vendor(char out[13]);
void cpu_info_brand(char *out, usize size);
u32  cpu_max_leaf(void);

#endif
