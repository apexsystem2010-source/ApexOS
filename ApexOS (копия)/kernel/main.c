#include "lib.h"
#include "io.h"
#include "tui.h"
#include "fs.h"
#include "drivers.h"
#include "net.h"
#include "apps.h"
#include "shell.h"
#include "bootinfo.h"

static void demo_tree(void) {
    fs_create("/home", true);
    fs_create("/home/user", true);
    fs_create("/pkgs", true);
    fs_create("/readme.txt", false);
    fs_create("/home/user/notes.txt", false);
    fs_write("/readme.txt",
             "ApexOS 2.0 - small x86_64 kernel.\n"
             "Commands: help, fetch, ifconfig, ping, apm, wget, snake, pong.\n",
             104);
    fs_write("/home/user/notes.txt", "RAM-FS resets on reboot.\n", 24);
}

void kernel_main(u32 magic, u32 info) {
    serial_init();
    serial_log("boot: entered long mode");
    (void)magic; (void)info;

    tui_init();
    serial_log("tui ok");
    tui_set_color(C_LCYAN, 0);
    tui_write("ApexOS 2.0 booting...\n");
    tui_set_color(C_LGRAY, 0);

    interrupts_init();
    pic_init();
    keyboard_init();
    pit_init(100);
    serial_log("irq/pit ok");

    fs_init();
    demo_tree();
    serial_log("ramfs ok");

    net_init();
    serial_log(net_ready() ? "net up" : "net down");


    __asm__ volatile ("sti");
    shell_run();

    for (;;) cpu_halt();
}
