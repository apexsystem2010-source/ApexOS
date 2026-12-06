#include "snake.h"
#include "drivers.h"
#include "tui.h"
#include "lib.h"
#include "io.h"

#define BOARD_W 40
#define BOARD_H 16
#define MAX_SNAKE 120
static i16 sx[MAX_SNAKE], sy[MAX_SNAKE];
static u16 length;
static i16 food_x, food_y;
static i8 dx, dy;
static u32 random_state = 0x41504558;
static u32 random_next(void) { random_state ^= random_state << 13; random_state ^= random_state >> 17; random_state ^= random_state << 5; return random_state; }
static void draw(void) {
    tui_clear(); tui_set_color(14, 0); tui_write("APEXOS 2.0  |  SNAKE\n");
    tui_set_color(7, 0); tui_write("WASD: move   Q: quit\n+");
    for (u8 x=0; x<BOARD_W; ++x) tui_putc('-');
    tui_write("+\n");
    for (u8 y=0; y<BOARD_H; ++y) {
        tui_putc('|');
        for (u8 x=0; x<BOARD_W; ++x) {
            char c=' ';
            if (x==food_x && y==food_y) c='*';
            for (u16 i=0; i<length; ++i) if (sx[i]==x && sy[i]==y) { c=i ? 'o' : '@'; break; }
            tui_putc(c);
        }
        tui_write("|\n");
    }
    tui_putc('+'); for (u8 x=0; x<BOARD_W; ++x) tui_putc('-'); tui_write("+\n");
}
void snake_run(void) {
    length=4; dx=1; dy=0;
    for (u16 i=0;i<length;++i) { sx[i]=18-i; sy[i]=8; }
    food_x=(i16)(random_next()%BOARD_W); food_y=(i16)(random_next()%BOARD_H);
    u64 last=timer_ticks(); bool alive=true;
    while (alive) {
        char c;
        while (keyboard_getchar(&c)) {
            if ((c=='w'||c=='W') && dy==0) { dx=0; dy=-1; }
            else if ((c=='s'||c=='S') && dy==0) { dx=0; dy=1; }
            else if ((c=='a'||c=='A') && dx==0) { dx=-1; dy=0; }
            else if ((c=='d'||c=='D') && dx==0) { dx=1; dy=0; }
            else if (c=='q'||c=='Q') alive=false;
        }
        if (!alive) break;
        if (timer_ticks()-last < 10) { cpu_halt(); continue; }
        last=timer_ticks();
        i16 nx=sx[0]+dx, ny=sy[0]+dy;
        if (nx<0||nx>=BOARD_W||ny<0||ny>=BOARD_H) break;
        for (u16 i=0;i<length;++i) if (sx[i]==nx&&sy[i]==ny) alive=false;
        if (!alive) break;
        bool ate=(nx==food_x&&ny==food_y);
        if (ate&&length<MAX_SNAKE) ++length;
        for (u16 i=length-1;i>0;--i) { sx[i]=sx[i-1]; sy[i]=sy[i-1]; }
        sx[0]=nx; sy[0]=ny;
        if (ate) { food_x=(i16)(random_next()%BOARD_W); food_y=(i16)(random_next()%BOARD_H); }
        draw();
    }
    tui_set_color(12,0); tui_write("Game over. Press any key to return.\n");
    char c; while (!keyboard_getchar(&c)) cpu_halt();
}
