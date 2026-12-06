#ifndef APEX_TUI_H
#define APEX_TUI_H
#include "types.h"

#define TUI_WIDTH 80
#define TUI_HEIGHT 25

/* Color indexes follow VGA text-mode colors */
#define C_BLACK 0
#define C_BLUE 1
#define C_GREEN 2
#define C_CYAN 3
#define C_RED 4
#define C_MAGENTA 5
#define C_BROWN 6
#define C_LGRAY 7
#define C_DGRAY 8
#define C_LBLUE 9
#define C_LGREEN 10
#define C_LCYAN 11
#define C_LRED 12
#define C_LMAGENTA 13
#define C_YELLOW 14
#define C_WHITE 15

void tui_init(void);
void tui_clear(void);
void tui_set_color(u8 foreground, u8 background);
void tui_putc(char c);
void tui_write(const char *s);
void tui_write_n(const char *s, usize n);
void tui_cursor(bool visible);
void tui_set_cursor(u8 x, u8 y);
void tui_get_cursor(u8 *x, u8 *y);
void tui_scroll_region(u8 top, u8 bottom);
void tui_reset_scroll(void);

/* Direct cell access: no cursor side effects. */
void tui_put_cell(u8 x, u8 y, char c, u8 attr);
u8   tui_get_attr(u8 x, u8 y);
void tui_fill(u8 x, u8 y, u8 w, u8 h, char c, u8 attr);
void tui_write_at(u8 x, u8 y, const char *s, u8 attr);
void tui_box(u8 x, u8 y, u8 w, u8 h, u8 attr);
void tui_hbar(u8 x, u8 y, u8 w, char c, u8 attr);

#endif
