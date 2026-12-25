#!/usr/bin/env bash
set -e

cd "$(dirname "$0")"

exec qemu-system-x86_64 \
    -machine q35 \
    -accel kvm \
    -cpu host \
    -smp 4 \
    -m 2048 \
    -cdrom build/images/astraos.iso \
    -boot d \
    -drive file=build/vm/aevum-data.img,if=none,id=ssd,format=raw \
    -device nvme,drive=ssd,serial=AEVUMDEV001 \
    -audiodev pa,id=sound \
    -device intel-hda \
    -device hda-output,audiodev=sound \
    -serial stdio \
    -no-reboot
