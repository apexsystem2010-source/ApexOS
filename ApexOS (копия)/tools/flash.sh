#!/usr/bin/env bash
# Записать ApexOS на флешку для UEFI-загрузки (/dev/sdX — устройство, не раздел).
set -euo pipefail
ISO="${1:-build/apexos.iso}"
DEV="${2:-}"
if [[ -z "$DEV" ]]; then
  echo "usage: $0 [ISO] /dev/sdX"
  echo "Доступные съёмные диски:"
  lsblk -o NAME,SIZE,MODEL,TRAN,RM | awk 'NR==1 || $5=="usb"'
  exit 2
fi
[[ -f "$ISO" ]] || { echo "нет $ISO — сначала make iso"; exit 1; }
[[ -b "$DEV" ]] || { echo "$DEV не блочное устройство"; exit 1; }
read -rp "Стереть $DEV и записать $(du -h "$ISO" | cut -f1)? [yes/N] " ok
[[ "$ok" == "yes" ]] || exit 1
sudo dd if="$ISO" of="$DEV" bs=4M conv=fsync status=progress
sync
echo "Готово. В UEFI: Secure Boot = Disabled, нужен CSM/Legacy (ядро пишет в VGA text)."
