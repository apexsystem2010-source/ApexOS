#include "lib.h"
#include "io.h"
#include "tui.h"

#define VGA ((volatile u16 *)0xb8000)
#define VGA_CMD 0x3d4
#define VGA_DATA 0x3d5
static u8 color = 0x07, x, y, scroll_top, scroll_bottom = 24 - 0;
static bool ansi_escape;
static bool ansi_csi;
static u16 ansi_params[2];
static u8 ansi_param_count;
static bool ansi_has_value;

static void update_cursor(void) {
    u16 pos = (u16)y * TUI_WIDTH + x;
    outb(VGA_CMD, 0x0f); outb(VGA_DATA, (u8)pos);
    outb(VGA_CMD, 0x0e); outb(VGA_DATA, (u8)(pos >> 8));
}

static void put_at_raw(u8 px, u8 py, char c, u8 attr) {
    VGA[(u16)py * TUI_WIDTH + px] = (u16)(u8)c | ((u16)attr << 8);
}

/* Scroll only within [scroll_top, scroll_bottom]. */
static void scroll(void) {
    if (scroll_bottom >= TUI_HEIGHT) scroll_bottom = TUI_HEIGHT - 1;
    for (u8 row = scroll_top; row < scroll_bottom; ++row)
        for (u8 col = 0; col < TUI_WIDTH; ++col)
            VGA[(u16)row * TUI_WIDTH + col] = VGA[(u16)(row + 1) * TUI_WIDTH + col];
    for (u8 col = 0; col < TUI_WIDTH; ++col) put_at_raw(col, scroll_bottom, ' ', color);
    y = scroll_bottom;
}

static void ansi_apply(char command) {
    u16 first = ansi_params[0];
    if (command == 'm') {
        for (u8 i = 0; i < ansi_param_count; ++i) {
            u16 value = ansi_params[i];
            if (value == 0) color = 0x07;
            else if (value >= 30 && value <= 37) color = (color & 0xf0) | (u8)(value - 30);
            else if (value >= 40 && value <= 47) color = (color & 0x0f) | (u8)((value - 40) << 4);
            else if (value == 39) color = (color & 0xf0) | 0x07;
            else if (value == 49) color = (color & 0x0f);
            else if (value >= 90 && value <= 97) color = (color & 0xf0) | (u8)(value - 90 + 8);
            else if (value >= 100 && value <= 107) color = (color & 0x0f) | (u8)(((value - 100) + 8) << 4);
        }
    } else if (command == 'H' || command == 'f') {
        u16 row = first ? first : 1;
        u16 column = ansi_param_count > 1 && ansi_params[1] ? ansi_params[1] : 1;
        y = (u8)(row > TUI_HEIGHT ? TUI_HEIGHT - 1 : row - 1);
        x = (u8)(column > TUI_WIDTH ? TUI_WIDTH - 1 : column - 1);
    } else if (command == 'J' && (first == 2 || first == 0)) {
        u16 start = first == 2 ? 0 : (u16)y * TUI_WIDTH + x;
        for (u16 i = start; i < TUI_WIDTH * TUI_HEIGHT; ++i) VGA[i] = (u16)' ' | ((u16)color << 8);
        if (first == 2) x = y = 0;
    } else if (command == 'K') {
        for (u8 col = x; col < TUI_WIDTH; ++col) put_at_raw(col, y, ' ', color);
    }
}

void tui_init(void) {
    x = y = 0;
    color = 0x07;
    scroll_top = 0;
    scroll_bottom = TUI_HEIGHT - 1;
    ansi_escape = ansi_csi = false;
    ansi_param_count = 0;
    ansi_params[0] = ansi_params[1] = 0;
    ansi_has_value = false;
    tui_clear();
    tui_cursor(true);
}

void tui_clear(void) {
    for (u16 i = 0; i < TUI_WIDTH * TUI_HEIGHT; ++i) VGA[i] = (u16)' ' | ((u16)color << 8);
    x = y = 0;
    update_cursor();
}

void tui_set_color(u8 fg, u8 bg) { color = (u8)((bg << 4) | (fg & 0x0f)); }
void tui_cursor(bool visible) { outb(VGA_CMD, 0x0a); outb(VGA_DATA, visible ? 0x0e : 0x20); }
void tui_set_cursor(u8 px, u8 py) {
    x = px < TUI_WIDTH ? px : TUI_WIDTH - 1;
    y = py < TUI_HEIGHT ? py : TUI_HEIGHT - 1;
    update_cursor();
}
void tui_get_cursor(u8 *px, u8 *py) { if (px) *px = x; if (py) *py = y; }
void tui_scroll_region(u8 top, u8 bottom) {
    if (top < bottom && bottom < TUI_HEIGHT) { scroll_top = top; scroll_bottom = bottom; }
}
void tui_reset_scroll(void) { scroll_top = 0; scroll_bottom = TUI_HEIGHT - 1; }

void tui_putc(char c) {
    if (ansi_escape) {
        if (!ansi_csi) {
            if (c == '[') { ansi_csi = true; ansi_params[0] = ansi_params[1] = 0; ansi_param_count = 1; ansi_has_value = false; }
            else ansi_escape = false;
            return;
        }
        if (c >= '0' && c <= '9') {
            u8 index = (u8)(ansi_param_count - 1);
            ansi_params[index] = (u16)(ansi_params[index] * 10 + (c - '0'));
            ansi_has_value = true;
            return;
        }
        if (c == ';') { if (ansi_param_count < 2) ++ansi_param_count; ansi_has_value = false; return; }
        if (c == 'm' && !ansi_has_value && ansi_param_count == 1) ansi_params[0] = 0;
        ansi_apply(c);
        ansi_escape = ansi_csi = false;
        return;
    }
    if (c == 0x1b) { ansi_escape = true; return; }
    if (c == '\n') { x = 0; if (++y > scroll_bottom) scroll(); }
    else if (c == '\r') x = 0;
    else if (c == '\b') { if (x) --x; put_at_raw(x, y, ' ', color); }
    else if (c == '\t') { do { tui_putc(' '); } while (x % 4); }
    else {
        put_at_raw(x, y, c, color);
        if (++x >= TUI_WIDTH) { x = 0; if (++y > scroll_bottom) scroll(); }
    }
    update_cursor();
}

void tui_write_n(const char *s, usize n) { for (usize i = 0; i < n; ++i) tui_putc(s[i]); }
void tui_write(const char *s) { tui_write_n(s, strlen(s)); }

/* ---- Raw-cell API (no cursor movement, no ANSI) ---- ---- */
void tui_put_cell(u8 px, u8 py, char c, u8 attr) {
    if (px >= TUI_WIDTH || py >= TUI_HEIGHT) return;
    put_at_raw(px, py, c, attr);
}
u8 tui_get_attr(u8 px, u8 py) {
    return (u8)(VGA[(u16)py * TUI_WIDTH + px] >> 8);
}
void tui_fill(u8 px, u8 py, u8 w, u8 h, char c, u8 attr) {
    for (u8 yy = 0; yy < h; ++yy)
        for (u8 xx = 0; xx < w; ++xx)
            tui_put_cell((u8)(px + xx), (u8)(py + yy), c, attr);
}
void tui_write_at(u8 px, u8 py, const char *s, u8 attr) {
    while (*s) { tui_put_cell(px++, py, *s++, attr); if (px >= TUI_WIDTH) break; }
}
void tui_box(u8 px, u8 py, u8 w, u8 h, u8 attr) {
    if (w < 2 || h < 2) return;
    tui_put_cell(px, py, '+', attr);
    tui_put_cell((u8)(px + w - 1), py, '+', attr);
    tui_put_cell(px, (u8)(py + h - 1), '+', attr);
    tui_put_cell((u8)(px + w - 1), (u8)(py + h - 1), '+', attr);
    tui_hbar((u8)(px + 1), py, (u8)(w - 2), '-', attr);
    tui_hbar((u8)(px + 1), (u8)(py + h - 1), (u8)(w - 2), '-', attr);
    for (u8 yy = 1; yy + 1 < h; ++yy) {
        tui_put_cell(px, (u8)(py + yy), '|', attr);
        tui_put_cell((u8)(px + w - 1), (u8)(py + yy), '|', attr);
    }
}
void tui_hbar(u8 px, u8 py, u8 w, char c, u8 attr) {
    for (u8 i = 0; i < w; ++i) tui_put_cell((u8)(px + i), py, c, attr);
}
