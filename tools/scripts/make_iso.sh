#!/usr/bin/env bash
# Packages a kernel into a Limine ISO: hybrid BIOS/UEFI for x86_64, UEFI for arm64.
# Usage: make_iso.sh [--arch x86_64|arm64] [--kernel kernel.elf] [--cmdline TEXT]
#        <output.iso> [WIDTHxHEIGHT]
# Defaults: x86_64, and that CPU's kernel under build/.
# The optional resolution adds a Limine `resolution:` line to the boot entry.
# Limine silently falls back if the mode is unavailable, so QA must compare the
# kernel's "[kernel] Framebuffer:" serial line against the requested mode.
# Requires build.sh to have fetched and verified Limine into build/limine-binary.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARCH=x86_64
KERNEL=''
CMDLINE='' # read by fault test kernels only
while [[ "${1:-}" == --* ]]; do
    case "$1" in
        --arch) ARCH="${2:?--arch needs a value}"; shift 2 ;;
        --kernel) KERNEL="${2:?--kernel needs a value}"; shift 2 ;;
        --cmdline) CMDLINE="${2:?--cmdline needs a value}"; shift 2 ;;
        *) echo "[ISO][ERROR] Unknown option: $1" >&2; exit 2 ;;
    esac
done
case "$ARCH" in
    x86_64) KERNEL="${KERNEL:-$ROOT/build/kernel.elf}"; LOADER=BOOTX64.EFI ;;
    arm64) KERNEL="${KERNEL:-$ROOT/build/arm64/kernel.elf}"; LOADER=BOOTAA64.EFI ;;
    *) echo "[ISO][ERROR] Unknown CPU: $ARCH" >&2; exit 2 ;;
esac
ISO="${1:?usage: make_iso.sh [--arch CPU] [--kernel ELF] <output.iso> [WIDTHxHEIGHT]}"
RESOLUTION="${2:-}"
LIMINE_DIR="$ROOT/build/limine-binary"
if [[ -n "$RESOLUTION" && ! "$RESOLUTION" =~ ^[0-9]+x[0-9]+$ ]]; then
    echo "[ISO][ERROR] Resolution must look like 800x600, got: $RESOLUTION" >&2; exit 2
fi
if [[ -n "$CMDLINE" && ! "$CMDLINE" =~ ^[a-z]+=[a-z]+$ ]]; then
    echo "[ISO][ERROR] Command line must look like fault=write, got: $CMDLINE" >&2; exit 2
fi
[[ -f "$KERNEL" ]] || { echo "[ISO][ERROR] $KERNEL missing; run build.sh $ARCH" >&2; exit 2; }
for file in limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin "$LOADER" limine; do
    [[ -f "$LIMINE_DIR/$file" ]] || { echo "[ISO][ERROR] Limine missing $file; run build.sh" >&2; exit 5; }
done
STAGE="$(mktemp -d "$ROOT/build/iso_root.XXXXXX")"
trap 'rm -rf -- "$STAGE"' EXIT
mkdir -p "$STAGE/boot/limine" "$STAGE/EFI/BOOT"
cp "$KERNEL" "$STAGE/boot/kernel.elf"
cp "$ROOT/boot/limine.conf" "$STAGE/boot/limine/limine.conf"
if [[ -n "$RESOLUTION" ]]; then
    printf '    resolution: %sx32\n' "$RESOLUTION" >> "$STAGE/boot/limine/limine.conf"
fi
cp "$LIMINE_DIR/limine-uefi-cd.bin" "$STAGE/boot/limine/"
cp "$LIMINE_DIR/$LOADER" "$STAGE/EFI/BOOT/$LOADER"
if [[ -n "$CMDLINE" ]]; then
    printf '    cmdline: %s\n' "$CMDLINE" >> "$STAGE/boot/limine/limine.conf"
fi
mkdir -p "$(dirname "$ISO")"
if [[ "$ARCH" == arm64 ]]; then
    xorriso -as mkisofs -R -r -J -hfsplus -apm-block-size 2048 \
        --efi-boot boot/limine/limine-uefi-cd.bin \
        -efi-boot-part --efi-boot-image --protective-msdos-label \
        -o "$ISO" "$STAGE"
    exit 0
fi
cp "$LIMINE_DIR/limine-bios.sys" "$LIMINE_DIR/limine-bios-cd.bin" "$STAGE/boot/limine/"
xorriso -as mkisofs -R -r -J \
    -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 \
    -boot-info-table -hfsplus -apm-block-size 2048 \
    --efi-boot boot/limine/limine-uefi-cd.bin \
    -efi-boot-part --efi-boot-image --protective-msdos-label \
    -o "$ISO" "$STAGE"
"$LIMINE_DIR/limine" bios-install "$ISO"
