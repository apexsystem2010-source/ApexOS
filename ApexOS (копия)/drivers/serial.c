#include "io.h"
#include "types.h"

#define COM1 0x3F8

/* COM1 at 115200 8N1. Serial log survives a black screen and QEMU -serial. */
void serial_init(void) {
    outb(COM1 + 1, 0x00);           /* disable interrupts */
    outb(COM1 + 3, 0x80);           /* DLAB on */
    outb(COM1 + 0, 0x01);           /* divisor 1 = 115200 */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);           /* 8 bits, no parity, one stop */
    outb(COM1 + 2, 0xC7);           /* FIFO on, clear */
    outb(COM1 + 4, 0x0B);           /* DTR, RTS, OUT2 */
}

static void serial_putc(char c) {
    while (!(inb(COM1 + 5) & 0x20)) { }
    outb(COM1, (u8)c);
}

void serial_write(const char *s) {
    while (*s) serial_putc(*s++);
}

void serial_write_n(const char *s, usize n) {
    for (usize i = 0; i < n; ++i) serial_putc(s[i]);
}

static void put_u32(u32 v) {
    char b[16]; int n = 0;
    if (!v) { serial_putc('0'); return; }
    while (v) { b[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) serial_putc(b[--n]);
}

void serial_log(const char *msg) {
    serial_write("[apex] ");
    serial_write(msg);
    serial_putc('\n');
}

void serial_logn(const char *msg, u32 value) {
    serial_write("[apex] ");
    serial_write(msg);
    serial_putc('=');
    put_u32(value);
    serial_putc('\n');
}
