#include "drivers.h"
#include "tui.h"
#include "lib.h"
#include "io.h"
#include "io.h"

/* Pong paced by the PIT: one step per 3 ticks (100 Hz -> ~33 fps). */
#define W 76
#define H 20

void pong_run(void) {
    int bx = W / 2, by = H / 2, dx = 1, dy = 1;
    int p1 = H / 2 - 2, p2 = H / 2 - 2;
    int s1 = 0, s2 = 0;
    tui_clear();
    u64 last = timer_ticks();
    bool quit = false;
    while (!quit) {
        char c;
        while (keyboard_getchar(&c)) {
            if (c == 'w' && p1 > 0) --p1;
            if (c == 's' && p1 < H - 4) ++p1;
            if (c == 'q') quit = true;
        }
        if (quit) break;
        if (timer_ticks() - last < 3) { cpu_halt(); continue; }
        last = timer_ticks();

        bx += dx; by += dy;
        if (by <= 0 || by >= H - 1) { dy = -dy; by += dy; }
        if (bx == 2 && by >= p1 && by < p1 + 4) { dx = 1; }
        if (bx == W - 3 && by >= p2 && by < p2 + 4) { dx = -1; }
        if (bx <= 0) { ++s2; bx = W / 2; by = H / 2; dx = 1; dy = 1; }
        if (bx >= W - 1) { ++s1; bx = W / 2; by = H / 2; dx = -1; dy = 1; }
        if (p2 + 2 < by) ++p2; else if (p2 + 1 > by) --p2;   /* simple AI */

        tui_clear();
        char sc[32];
        kprintf(sc, sizeof(sc), "PONG   P1 %d : %d CPU   (w/s move, q quit)", s1, s2);
        tui_set_color(C_YELLOW, 0);
        tui_write_at(1, 0, sc, 0x0E);
        tui_set_color(C_LGRAY, 0);
        for (int y = 0; y < H; ++y) {
            tui_put_cell(1, (u8)(2 + y), '|', 0x07);
            tui_put_cell(W, (u8)(2 + y), '|', 0x07);
            tui_put_cell(W / 2, (u8)(2 + y), (y % 2) ? ':' : ' ', 0x08);
        }
        for (int i = 0; i < 4; ++i) tui_put_cell(2, (u8)(2 + p1 + i), '#', 0x0B);
        for (int i = 0; i < 4; ++i) tui_put_cell(W - 3, (u8)(2 + p2 + i), '#', 0x0C);
        tui_put_cell((u8)bx, (u8)(2 + by), 'O', 0x0E);
    }
    tui_clear();
}
