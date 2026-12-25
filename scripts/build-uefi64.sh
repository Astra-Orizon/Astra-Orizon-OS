#!/usr/bin/env bash

set -Eeuo pipefail

project=$(cd "$(dirname "$0")/.." && pwd)
build="$project/build/uefi64"
image="$project/build/images/aevum64-hardware.img"
tree="$project/build/hardware64-boot"
gnu_efi="$project/tools/gnu-efi/usr"
cc_bin="${CC:-gcc}"
ld_bin="${LD:-ld}"
objcopy_bin="${OBJCOPY:-objcopy}"
cc_extra=()
if "$cc_bin" --version 2>/dev/null | grep -qi clang; then
    cc_extra=(-target x86_64-unknown-linux-gnu)
fi

for tool in "$cc_bin" "$ld_bin" "$objcopy_bin" truncate mformat mmd mcopy; do
    command -v "$tool" >/dev/null 2>&1 || {
        printf 'UEFI build: required command is missing: %s\n' "$tool" >&2
        exit 1
    }
done

[[ -f "$project/build/x86_64/kernel-uefi64.bin" ]] || {
    printf 'UEFI build: kernel.bin has not been built\n' >&2
    exit 1
}

[[ -f "$gnu_efi/lib/elf_x86_64_efi.lds" &&
   -f "$gnu_efi/lib/crt0-efi-x86_64.o" ]] || {
    printf 'UEFI build: local GNU-EFI toolchain is missing under %s\n' "$gnu_efi" >&2
    exit 1
}

mkdir -p "$build" "$tree/EFI/BOOT" "$project/build/images"
cp "$project/build/x86_64/kernel-uefi64.bin" "$build/kernel.elf"

"$cc_bin" "${cc_extra[@]}" -m64 -ffreestanding -fno-stack-protector -fpic -fshort-wchar \
    -mno-red-zone -fno-asynchronous-unwind-tables \
    -fno-unwind-tables -Wall -Wextra -c "$project/boot/uefi/loader64.c" \
    -o "$build/loader.o"
"$cc_bin" "${cc_extra[@]}" -m64 -ffreestanding -fno-stack-protector -fpic -mno-red-zone \
    -c "$project/boot/uefi/transition64.S" -o "$build/transition.o"

(
    cd "$build"
    # Keep the ELF header: the UEFI loader validates and loads the embedded
    # kernel image itself before entering 32-bit mode.
    cp kernel.elf kernel.raw
    "$objcopy_bin" -I binary -O elf64-x86-64 -B i386:x86-64 \
        kernel.raw kernel-embed.o
    "$objcopy_bin" --redefine-sym _binary_kernel_raw_start=_binary_kernel_elf_start \
        --redefine-sym _binary_kernel_raw_end=_binary_kernel_elf_end \
        --redefine-sym _binary_kernel_raw_size=_binary_kernel_elf_size kernel-embed.o
    "$ld_bin" -nostdlib -znocombreloc -T "$gnu_efi/lib/elf_x86_64_efi.lds" \
        -shared -Bsymbolic "$gnu_efi/lib/crt0-efi-x86_64.o" \
        loader.o transition.o kernel-embed.o -L"$gnu_efi/lib" \
        -lefi -lgnuefi -o loader.so
    # Keep compiler-generated read-only constants. Omitting .rodata produced a
    # PE image whose loader strings pointed into relocation data on real UEFI.
    "$objcopy_bin" -I elf64-x86-64 -O pei-x86-64 --subsystem efi-app \
        -j .text -j .rodata -j .sdata -j .data -j .dynamic -j .dynsym \
        -j .rel -j .rela -j .reloc \
        loader.so BOOTX64.EFI
)

cp "$build/BOOTX64.EFI" "$tree/EFI/BOOT/BOOTX64.EFI"
truncate -s 64M "$image"
mformat -i "$image" -F -v AEVUM64 ::
mmd -i "$image" ::/EFI
mmd -i "$image" ::/EFI/BOOT
mcopy -i "$image" "$build/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI

printf 'Built UEFI hardware image: %s\n' "$image"
