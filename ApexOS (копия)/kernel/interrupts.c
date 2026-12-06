#include "types.h"
#include "lib.h"
#include "drivers.h"
#include "io.h"

/* The small generated assembly file provides the 256 stubs and common entry. */
typedef struct PACKED { u16 low, selector; u8 ist, flags; u16 mid; u32 high, zero; } idt_entry_t;
typedef struct PACKED { u16 limit; u64 base; } idtr_t;
extern void *isr_stub_table[256];
static idt_entry_t idt[256] ALIGNED(16);

static void idt_set(u8 n, void *handler, u8 flags) {
    u64 a = (u64)handler;
    idt[n].low = (u16)a;
    idt[n].selector = 0x08;
    idt[n].ist = 0;
    idt[n].flags = flags;
    idt[n].mid = (u16)(a >> 16);
    idt[n].high = (u32)(a >> 32);
    idt[n].zero = 0;
}

void interrupts_init(void) {
    for (u16 i = 0; i < 256; ++i) idt_set((u8)i, isr_stub_table[i], 0x8e);
    idtr_t idtr = { (u16)(sizeof(idt) - 1), (u64)idt };
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

/* Called from isr_common after the assembly stub normalizes the frame. */
void interrupt_dispatch(u64 vector) {
    if (vector == 32) timer_irq_handler();
    else if (vector == 33) keyboard_irq_handler();
    else if (vector < 32) exception_halt();
    if (vector >= 32 && vector < 48) {
        if (vector >= 40) outb(0xa0, 0x20);
        outb(0x20, 0x20);
    }
}

void exception_halt(void) {
    __asm__ volatile ("cli");
    for (;;) cpu_halt();
}
