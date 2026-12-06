#!/bin/bash
# Собирает USB-образ для UEFI: GPT + FAT32 ESP c /EFI/BOOT/BOOTX64.EFI (GRUB) и ядром.
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD=build
OUT="$BUILD/apexos.efi.img"
IMG_MB=64
KERNEL="$BUILD/kernel.elf"
[ -f "$KERNEL" ] || { echo "сначала make iso"; exit 1; }

rm -rf "$BUILD/esp" "$BUILD/boot.elf" "$OUT"
mkdir -p "$BUILD/esp/EFI/BOOT" "$BUILD/esp/boot/grub"

# 1. Автономный GRUB: grub.cfg вшивается внутрь EFI-бинарника.
grub-mkstandalone -O x86_64-efi \
  -o "$BUILD/esp/EFI/BOOT/BOOTX64.EFI" \
  --modules="normal part_gpt part_msdos fat configfile search search_fs_file \
             terminal efi_gop all_video echo ls test multiboot2 echo serial" \
  "boot/grub/grub.cfg=boot/grub-efi.cfg" \
  "boot/grub/fonts/unicode.pf2=/usr/share/grub/unicode.pf2"

# 2. Ядро на разделе ESP.
cp "$KERNEL" "$BUILD/esp/boot/kernel.elf"

# 3. GPT + один FAT32-раздел с флагом ESP на весь диск.
truncate -s ${IMG_MB}M "$OUT"
parted -s "$OUT" mklabel gpt
parted -s "$OUT" mkpart ESP fat32 1MiB 100%
parted -s "$OUT" set 1 esp on
mformat -i "$OUT@@1MiB" -F -v APEXOS ::
mcopy -i "$OUT@@1MiB" -s "$BUILD/esp/EFI" ::/
mcopy -i "$OUT@@1MiB" -s "$BUILD/esp/boot" ::/

echo "готово: $OUT ($(du -h "$OUT" | cut -f1))"
echo "UEFI увидит раздел как 'APEXOS'; Secure Boot выключить."
