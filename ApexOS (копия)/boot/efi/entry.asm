; ApexOS 2.0 — UEFI-путь.
; Реальный загрузчик EFI живёт в EFI/BOOT/BOOTX64.EFI (см. boot/efi/loader.c),
; а ядро собирается тем же Multiboot2-ELF и загружается GRUB-ом в EFI-режиме.
; Поэтому этот файл — заглушка для сборки сообщения в GRUB: он выставляет
; magic, чтобы ядро могло отличить UEFI от BIOS (адрес video-тега).
BITS 64
GLOBAL efi_stub
efi_stub:
    ret
SECTION .note.GNU-stack noalloc noexec nowrite progbits
