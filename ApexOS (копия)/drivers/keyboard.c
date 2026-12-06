#include "lib.h"
#include "io.h"
#include "drivers.h"

#define KEY_QUEUE_SIZE 256
static volatile char queue[KEY_QUEUE_SIZE];
static volatile u16 head, tail;
static bool shift_down;

static const char keymap[128] = {
    [0x02]='1',[0x03]='2',[0x04]='3',[0x05]='4',[0x06]='5',[0x07]='6',[0x08]='7',[0x09]='8',[0x0a]='9',[0x0b]='0',
    [0x0c]='-',[0x0d]='=',[0x0e]='\b',[0x0f]='\t',[0x10]='q',[0x11]='w',[0x12]='e',[0x13]='r',[0x14]='t',[0x15]='y',
    [0x16]='u',[0x17]='i',[0x18]='o',[0x19]='p',[0x1a]='[',[0x1b]=']',[0x1c]='\n',[0x1e]='a',[0x1f]='s',[0x20]='d',
    [0x21]='f',[0x22]='g',[0x23]='h',[0x24]='j',[0x25]='k',[0x26]='l',[0x27]=';',[0x28]='\'',[0x29]='`',[0x2b]='\\',
    [0x2c]='z',[0x2d]='x',[0x2e]='c',[0x2f]='v',[0x30]='b',[0x31]='n',[0x32]='m',[0x33]=',',[0x34]='.',[0x35]='/',[0x39]=' '
};
static const char shifted[128] = {
    [0x02]='!',[0x03]='@',[0x04]='#',[0x05]='$',[0x06]='%',[0x07]='^',[0x08]='&',[0x09]='*',[0x0a]='(',[0x0b]=')',
    [0x0c]='_',[0x0d]='+',[0x10]='Q',[0x11]='W',[0x12]='E',[0x13]='R',[0x14]='T',[0x15]='Y',[0x16]='U',[0x17]='I',
    [0x18]='O',[0x19]='P',[0x1a]='{',[0x1b]='}',[0x1e]='A',[0x1f]='S',[0x20]='D',[0x21]='F',[0x22]='G',[0x23]='H',
    [0x24]='J',[0x25]='K',[0x26]='L',[0x27]=':',[0x28]='"',[0x29]='~',[0x2b]='|',[0x2c]='Z',[0x2d]='X',[0x2e]='C',
    [0x2f]='V',[0x30]='B',[0x31]='N',[0x32]='M',[0x33]='<',[0x34]='>',[0x35]='?'
};

void keyboard_init(void) {
    /* Drain the controller buffer: GRUB may have left scancodes there. */
    while (inb(0x64) & 1) (void)inb(0x60);
    head = tail = 0;
    shift_down = false;
}

void keyboard_irq_handler(void) {
    u8 sc = inb(0x60);
    if (sc == 0xe0 || sc == 0xe1) {         /* extended prefix: skip */
        u8 next = inb(0x60);
        if (sc == 0xe0 && (next & 0x7f) == 0x1c) return; /* keypad enter */
        return;
    }
    if (sc == 0x2a || sc == 0x36) { shift_down = true; return; }
    if (sc == 0xaa || sc == 0xb6) { shift_down = false; return; }
    if (sc & 0x80) return;
    char c = shift_down ? shifted[sc] : keymap[sc];
    if (!c) return;
    u16 next = (u16)((head + 1) % KEY_QUEUE_SIZE);
    if (next != tail) { queue[head] = c; head = next; }
}

bool keyboard_getchar(char *out) {
    if (head == tail) return false;
    *out = queue[tail];
    tail = (u16)((tail + 1) % KEY_QUEUE_SIZE);
    return true;
}

void keyboard_push_back(char c) {
    u16 prev = (u16)((tail + KEY_QUEUE_SIZE - 1) % KEY_QUEUE_SIZE);
    if (prev == head) return;
    tail = prev;
    queue[tail] = c;
}

/* Blocking read with halt; used by interactive editors and games. */
int keyboard_wait_key(char *out, u64 timeout_ticks) {
    u64 start = timer_ticks();
    for (;;) {
        if (keyboard_getchar(out)) return 0;
        if (timeout_ticks && timer_ticks() - start >= timeout_ticks) return -1;
        cpu_halt();
    }
}

/* Raw keyboard read with halt. */
int keyboard_peek_raw(void) {
    char c;
    if (!keyboard_getchar(&c)) { cpu_halt(); return -1; }
    return (unsigned char)c;
}
