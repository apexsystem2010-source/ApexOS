# ApexOS 2.0

Небольшая хобби-ОС для x86_64: NASM-загрузчик (Multiboot2), ядро и драйверы на freestanding C,
консоль VGA, шелл с десятками команд, RAM-FS, минимальный сетевой стек (e1000 + IPv4/ICMP/UDP/TCP),
Python-сервер пакетов.

> Прототип, не production. Нет ELF-loadera, USB, APIC, SMP, юзерспейса и постоянной ФС.
> Видео — VGA text mode, поэтому на современном железе нужен Legacy/CSM boot.

## Сборка и запуск

Зависимости (CachyOS/Arch):

```sh
sudo pacman -S --needed nasm xorriso qemu-system-x86 edk2-ovmf
```

```sh
make            # build/kernel.elf
make iso        # build/apexos.iso
make server     # Python-сервер пакетов на 0.0.0.0:8080
make run        # QEMU, legacy BIOS, сеть с hostfwd (гость видит хост как 10.0.2.2)
make run-uefi   # QEMU с OVMF (проверка UEFI-пути; VGA text там нет — ожидайте чёрный экран)
```

Отдельным терминалом:

```sh
make server
```

## Сеть

Гость получает `10.0.2.15/24`, шлюз `10.0.2.2`. Python-сервер слушает `0.0.0.0:8080` на хосте,
из ОС он доступен как `http://10.0.2.2:8080`.

В шелле:

```
ifconfig                       # состояние e1000
ping 10.0.2.2                  # ICMP
apm list                       # каталог пакетов: GET /index
apm search notes               # фильтр по каталогу
apm install hello              # GET /pkg/hello -> /pkgs/hello
wget http://10.0.2.2:8080/hello.txt /hello.txt
```

API сервера: `/index`, `/pkg/<name>`, `/api/packages`, `/api/status`, `/hello.txt`.

## Команды шелла

63 команды (72 имени с алиасами).

Навигация и файлы: `cd pwd ls dir tree touch mkdir rm rmdir cat write append cp mv edit`.
ФС: `stat find du df diff`.
Текст: `grep head tail wc sort uniq rev tac nl hexdump xxd base64 echo calc`.
Система: `fetch neofetch cpuinfo meminfo uptime date uname version whoami hostname`.
Сеть и питание: `ifconfig ip netstat ping wget apm host reboot halt poweroff`.
Приложения и игрушки: `snake pong matrix banner cowsay rand sleep`.
Шелл: `history clear help run exit logout`.

Пути — абсолютные (`/home/user/a.txt`) или относительно `cwd`; `.` и `..` поддерживаются.
`write` и `append` дописывают текст одной строкой (перевод строки добавляется автоматически).
Флаги: `grep [-i] [-v]`, `head|tail [-n N]`, `wc [-l|-w|-c]`, `base64 [-d]`, `history [-c]`.
Например: `sort /home/user/a.txt`, `find / txt`, `diff a.txt b.txt`, `hexdump /readme.txt`.

Рамки RAM-FS: 256 узлов, 4 KiB на файл, всё пропадает при перезагрузке.

## Реальное железо

```sh
lsblk -o NAME,SIZE,MODEL,TRAN          # найти флешку
./tools/flash.sh build/apexos.iso /dev/sdX
```

Скрипт спрашивает подтверждение и пишет ISO на устройство целиком (`dd`, гибридный ISO).

Что нужно на плате:

- **Legacy/CSM enabled**, Secure Boot disabled — ядро печатает в VGA text (`0xB8000`), а в UEFI нет текстового буфера;
- **PS/2 или USB Legacy для клавиатуры** — включить «USB Legacy Support» в настройках;
- Сетевая карта: драйвер только для Intel e1000 — на реальном ПК с Realtek RTL8111 интернета не будет;
- NVIDIA GTX 1050 Ti: свой драйвер не пишется. В Legacy-режиме VGA text идёт через legacy VGA BIOS карты,
  кадровый буфер NVIDIA (framebuffer-путь, `boot/efi/`) не используется.

Если экран чёрный: `make run` в QEMU с `-serial file:` — ядро пишет `[apex] ...` и `[net] ...` в COM1.

## Структура

```
boot/entry.asm        Multiboot2 → long mode, GDT, identity map 4 GiB
boot/grub.cfg         меню GRUB
boot/efi/             заготовка UEFI-загрузчика (GOP), не подключена к сборке
kernel/               main, lib (kprintf/строки), bootinfo (CPUID/mmap), IDT/ISR
drivers/              serial (COM1), keyboard (PS/2), pic_pit (100 Гц), net (e1000 + стек)
tui/vga.c             VGA-консоль с ANSI SGR/CSI + примитивы прямого доступа к ячейкам
fs/ramfs.c            дерево путей, 256 узлов, 4 KiB/файл
shell/shell.c         argv, история, файловые и системные команды
apps/                 fetch, net_client (ping/wget/apm), text_tools (grep/sort/diff/hexdump), extras (stat/du/df/find/banner/cowsay/matrix)
games/                snake, pong
server/apex-server.py Python-сервер пакетов
tools/flash.sh        запись ISO на флешку
```

## Известные ограничения

- Сетевой стек написан и собирается, но в QEMU на этой машине `ping` пока не проходит:
  регистры e1000 по MMIO читаются корректно, TX-дескрипторы продвигаются (`TDH/TDT`), приём не подтверждён.
  Это открытый дефект, а не работающая сеть.
- `wget` принимает только HTTP без chunked, тело сохраняется до 4 KiB.
- Клавиатура: только PS/2, set 1, без стрелок и F-клавиш.
- Один поток, без вытеснения; команды вроде `ping` блокируют шелл на время работы.
