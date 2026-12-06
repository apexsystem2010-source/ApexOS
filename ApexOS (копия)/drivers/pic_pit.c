#include "lib.h"
#include "io.h"
#include "drivers.h"

static volatile u64 ticks;
static u32 hz_value = 100;

void pic_init(void) {
    /* Remap PIC IRQs to vectors 32..47, then unmask timer + keyboard + NIC. */
    outb(0x20, 0x11); io_wait(); outb(0xa0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); outb(0xa1, 0x28); io_wait();
    outb(0x21, 0x04); io_wait(); outb(0xa1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait(); outb(0xa1, 0x01); io_wait();
    outb(0x21, 0xfc);               /* IRQ0 + IRQ1 */
    outb(0xa1, 0xff);
}

/* Re-allow IRQ11 (NIC). Called by the NIC driver after it installs its hook. */
void pic_unmask_irq(u8 irq) {
    if (irq < 8) outb(0x21, (u8)(inb(0x21) & ~(1u << irq)));
    else { outb(0xa1, (u8)(inb(0xa1) & ~(1u << (irq - 8)))); outb(0x21, (u8)(inb(0x21) & ~(1u << 2))); }
}

void pit_init(u32 hz) {
    if (!hz) hz = 100;
    hz_value = hz;
    u32 divisor = 1193182u / hz;
    if (!divisor) divisor = 1;
    outb(0x43, 0x36);
    outb(0x40, (u8)(divisor & 0xff));
    outb(0x40, (u8)(divisor >> 8));
}

void timer_irq_handler(void) { ++ticks; }
u64 timer_ticks(void) { return ticks; }
u64 timer_hz(void) { return hz_value; }
