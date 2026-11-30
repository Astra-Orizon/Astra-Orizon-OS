#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
efi_dir="$repo_dir/build/hardware-boot"

usage() {
    cat <<'USAGE'
Usage:
  scripts/usb-boot.sh list
  scripts/usb-boot.sh install PARTITION=/dev/sdX1

This installs Astra OS as a removable UEFI boot option by copying:
  build/hardware-boot/EFI/BOOT/BOOTX64.EFI
  build/kernel.bin

It does not partition, format, or erase disks. The target must be a mounted
USB FAT partition. On a Linux build machine, run "make uefi-image" before
installing. This helper uses Linux disk tools; it is not the macOS USB workflow.
USAGE
}

need_cmd() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "Missing required command: $1" >&2
        exit 1
    fi
}

list_usb() {
    need_cmd lsblk
    echo "Current disks and partitions:"
    lsblk -o NAME,PATH,TYPE,RM,RO,SIZE,FSTYPE,LABEL,MODEL,TRAN,MOUNTPOINTS
    echo
    echo "Likely USB disks:"
    if ! lsblk -dn -o PATH,TYPE,RM,RO,SIZE,MODEL,TRAN | awk '$2 == "disk" && ($3 == 1 || $7 == "usb") { found=1; print } END { exit found ? 0 : 1 }'; then
        echo "  none detected"
    fi
}

value_for() {
    local key="$1"
    shift
    for arg in "$@"; do
        case "$arg" in
            "$key"=*) printf '%s\n' "${arg#*=}"; return 0 ;;
        esac
    done
    return 1
}

install_usb() {
    need_cmd lsblk
    need_cmd findmnt
    need_cmd cp
    need_cmd mkdir

    local partition="${PARTITION:-}"
    if [ -z "$partition" ]; then
        partition="$(value_for PARTITION "$@" || true)"
    fi
    if [ -z "$partition" ]; then
        echo "Set PARTITION=/dev/sdX1. Refusing to guess." >&2
        exit 1
    fi
    if [ ! -b "$partition" ]; then
        echo "$partition is not a block device." >&2
        exit 1
    fi

    local part_type parent parent_rm parent_tran fstype mountpoint
    part_type="$(lsblk -dn -o TYPE "$partition")"
    parent="$(lsblk -no PKNAME "$partition" | head -n 1)"
    parent="/dev/$parent"
    parent_rm="$(lsblk -dn -o RM "$parent")"
    parent_tran="$(lsblk -dn -o TRAN "$parent")"
    fstype="$(lsblk -dn -o FSTYPE "$partition")"
    mountpoint="$(findmnt -n -o TARGET --source "$partition" || true)"

    if [ "$part_type" != "part" ]; then
        echo "$partition is not a partition. Use a partition like /dev/sdX1." >&2
        exit 1
    fi
    if [ "$parent_rm" != "1" ] && [ "$parent_tran" != "usb" ]; then
        echo "$partition belongs to $parent, which does not look removable/USB." >&2
        echo "Refusing to touch it." >&2
        exit 1
    fi
    case "$fstype" in
        vfat|fat|fat16|fat32|msdos) ;;
        *)
            echo "$partition has filesystem '$fstype', not FAT/VFAT." >&2
            echo "UEFI removable boot expects a FAT partition." >&2
            exit 1
            ;;
    esac
    if [ -z "$mountpoint" ]; then
        echo "$partition is not mounted. Mount it first, then rerun this command." >&2
        exit 1
    fi
    if [ ! -f "$efi_dir/EFI/BOOT/BOOTX64.EFI" ] || [ ! -f "$repo_dir/build/kernel.bin" ]; then
        echo "Missing current EFI boot files. Run: make uefi-image" >&2
        exit 1
    fi

    echo "Installing Astra OS removable UEFI files to $partition mounted at $mountpoint"
    mkdir -p "$mountpoint/EFI/BOOT"
    cp "$efi_dir/EFI/BOOT/BOOTX64.EFI" "$mountpoint/EFI/BOOT/BOOTX64.EFI"
    cp "$repo_dir/build/kernel.bin" "$mountpoint/kernel.bin"
    sync
    echo "Done. Boot menu entry should be the USB drive / UEFI removable device."
}

case "${1:-}" in
    list) list_usb ;;
    install) shift; install_usb "$@" ;;
    ""|-h|--help|help) usage ;;
    *) echo "Unknown command: $1" >&2; usage >&2; exit 1 ;;
esac
