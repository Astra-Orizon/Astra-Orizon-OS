#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

esp=/boot/efi
target="$esp/EFI/Aevum64/BOOTX64.EFI"
candidate="$PWD/build/uefi64/BOOTX64.EFI"

mountpoint -q "$esp"
test -s "$candidate"

dev=$(findmnt -nro SOURCE --mountpoint "$esp")

if [[ "$dev" != "/dev/nvme0n1p5" ]]; then
    echo "[FAIL] Unexpected EFI partition: $dev"
    exit 1
fi

sudo -v
sudo test -f "$target"

entry=$(sudo efibootmgr | awk \
    '/^Boot[0-9A-Fa-f]{4}\*?[[:space:]]+AevumOS 64-bit/{
        print substr($1,5,4)
    }')

if [[ ! "$entry" =~ ^[0-9A-Fa-f]{4}$ ]]; then
    echo "[FAIL] AevumOS boot entry missing or ambiguous"
    exit 1
fi

echo "EFI partition: $dev"
echo "Boot entry: $entry"
echo "Debian boot order will remain unchanged."

read -r -p "Install AevumOS onto this PC? [y/N] " answer

case "$answer" in
    y|Y|yes|YES) ;;
    *) echo "Installation cancelled."; exit 0 ;;
esac

backup="$HOME/Aevum64-backups"
mkdir -p "$backup"

backup="$backup/BOOTX64-$(date +%Y%m%d-%H%M%S).EFI"

sudo cp "$target" "$backup"
sudo cmp "$target" "$backup"

stage=$(sudo mktemp \
    "$esp/EFI/Aevum64/UPDATE-XXXXXXXX.tmp")

trap 'sudo rm -f "$stage"' EXIT

sudo cp "$candidate" "$stage"
sudo cmp "$candidate" "$stage"
sudo sync -f "$stage"

sudo mv -fT "$stage" "$target"
sudo cmp "$candidate" "$target"
sudo sync -f "$target"

sudo efibootmgr --bootnext "$entry"
sync

echo "[OK] AevumOS installed"
echo "[OK] Previous EFI backed up: $backup"
echo "[OK] AevumOS selected for next boot"
echo "RESET PC MANUALLY"
