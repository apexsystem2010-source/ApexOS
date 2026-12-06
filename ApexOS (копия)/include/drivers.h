#ifndef APEX_DRIVERS_H
#define APEX_DRIVERS_H
#include "types.h"

#define KERNEL_VERSION "0.2.0"

void interrupts_init(void);
void pic_init(void);
void pic_unmask_irq(u8 irq);
void pit_init(u32 frequency_hz);
void keyboard_init(void);
bool keyboard_getchar(char *out);
void keyboard_push_back(char c);
int  keyboard_peek_raw(void);
int  keyboard_wait_key(char *out, u64 timeout_ticks);
u64  timer_ticks(void);
u64  timer_hz(void);
void timer_irq_handler(void);
void keyboard_irq_handler(void);
void exception_halt(void);

void serial_init(void);
void serial_write(const char *s);
void serial_write_n(const char *s, usize n);
void serial_log(const char *msg);

#endif
