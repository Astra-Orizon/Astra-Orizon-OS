#!/bin/sh
set -eu
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
mkdir -p build
# Native mode is the supported default: no browser service, host connection,
# or Linux component is started. Set ASTRA_COMPAT=1 only when explicitly
# opting into the optional macOS WebKit bridge.
compat_mode=0
if [ "${ASTRA_COMPAT:-0}" = 1 ]; then
    printf 'Starting browser compatibility service…\n'
engine="$PWD/build/web-compat/AstraWebEngine"
mkdir -p build/web-compat
if [ ! -x "$engine" ] || [ tools/web-compat/MacWebEngine.swift -nt "$engine" ]; then
    if ! swiftc -module-cache-path "$PWD/build/web-compat/module-cache" -framework AppKit -framework WebKit -framework Network tools/web-compat/MacWebEngine.swift -o "$engine" > build/web-compat/build.log 2>&1; then
        tail -n 20 build/web-compat/build.log
        exit 1
    fi
fi
if ! curl --noproxy '*' -fsS --max-time 2 http://127.0.0.1:18081/health 2>/dev/null | grep -q 'Astra Mac WebKit engine ready'; then
    "$engine" "$PWD/tools/web-compat" > build/web-compat/service.log 2>&1 &
    engine_pid=$!
    ready=0
    for attempt in 1 2 3 4 5 6 7 8 9 10; do
        if curl --noproxy '*' -fsS --max-time 2 http://127.0.0.1:18081/health 2>/dev/null | grep -q 'Astra Mac WebKit engine ready'; then ready=1; break; fi
        if ! kill -0 "$engine_pid" 2>/dev/null; then break; fi
        sleep 1
    done
    if [ "$ready" != 1 ]; then
        cat build/web-compat/service.log
        printf 'Browser service could not start.\n'
        exit 1
    fi
fi
fi
printf 'Building and starting Astra…\n'
if ! make macos-uefi-image WEB_COMPAT="$compat_mode" > build/launch-build.log 2>&1; then
    tail -n 20 build/launch-build.log
    printf '\nAstra could not build. Full details: %s/build/launch-build.log\n' "$PWD"
    exit 1
fi
qemu_share="$(brew --prefix qemu)/share/qemu"
vars_file=$(mktemp "$PWD/build/uefi/launch-vars.XXXXXX")
trap 'rm -f "$vars_file"' EXIT HUP INT TERM
cp "$qemu_share/edk2-i386-vars.fd" "$vars_file"
qemu-system-x86_64 -name 'Astra OS' -machine q35,accel=tcg -cpu max -m 512M \
    -drive "if=pflash,format=raw,readonly=on,file=$qemu_share/edk2-x86_64-code.fd" \
    -drive "if=pflash,format=raw,file=$vars_file" \
    -drive format=raw,file=build/images/astra-hardware.img -snapshot \
    -nic user,model=rtl8139 -serial file:build/launch-serial.log -display cocoa -no-reboot
