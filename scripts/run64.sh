#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

qemu-system-x86_64 \
-machine q35 \
-accel kvm \
-cpu host \
-smp 4 \
-m 4096 \
-rtc base=utc \
-drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
-drive file=build/images/aevum64-hardware.img,format=raw,snapshot=on \
-netdev user,id=net0 \
-device e1000,netdev=net0 \
-device qemu-xhci,id=xhci \
-device usb-kbd,bus=xhci.0 \
-device usb-mouse,bus=xhci.0 \
-serial stdio \
-no-reboot 2>&1 | tee /tmp/aevum64.log
