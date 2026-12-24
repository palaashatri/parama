#!/usr/bin/env bash
# Builds the kernel ELF + a bootable ISO with checksummed Limine.
# Usage: build.sh [x86_64|arm64]   (default x86_64)
#   x86_64: build/kernel.elf, build/parama.iso (hybrid BIOS/UEFI)
#   arm64:  build/arm64/kernel.elf, build/arm64/parama.iso (UEFI), and
#           build/arm64-fault/, the same kernel that then reads a bad address
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
ARCH="${1:-x86_64}"
case "$ARCH" in
    x86_64) OUT="$ROOT/build" ;;
    arm64) OUT="$ROOT/build/arm64" ;;
    *) echo "[BUILD][ERROR] Unknown CPU: $ARCH (use x86_64 or arm64)" >&2; exit 2 ;;
esac
for bin in cmake ninja clang ld.lld curl tar sha256sum xorriso cc make flock; do
    command -v "$bin" >/dev/null || { echo "[BUILD][ERROR] Missing prerequisite: $bin" >&2; exit 2; }
done
# A build publishes several files and both CPUs share the Limine download, so one
# build runs at a time in a checkout. Boot runs take the same lock while reading.
mkdir -p "$ROOT/build"
exec 8>"$ROOT/build/.lock"
flock -n 8 || { echo '[BUILD] Waiting for another build or boot run'; flock 8; }
compile() { # <output directory> [extra CMake options]
    cmake -S "$ROOT" -B "$1" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ROOT/toolchain/$ARCH-none.cmake" "${@:2}"
    cmake --build "$1" --parallel
}
compile "$OUT"
[[ "$ARCH" != arm64 ]] || rm -f -- "$ROOT/build/arm64-fault/pair.sha256" # written last, once both images match
[[ "$ARCH" != arm64 ]] || compile "$ROOT/build/arm64-fault" -DPARAMA_FAULT_TEST=ON
# Pin and verify the upstream binary distribution. Never execute unverified downloads.
LIMINE_VERSION=12.9.3
LIMINE_SHA256=9f42fe9ea2e84d71056529969b1d5c24ba9a2287ffcc01bcce58b0ef8aa98b1d
ARCHIVE="$ROOT/build/limine-binary-v${LIMINE_VERSION}.tar.gz"
LIMINE_DIR="$ROOT/build/limine-binary"
if [[ ! -f "$ARCHIVE" ]]; then
    curl --fail --location --retry 3 --output "$ARCHIVE.tmp" \
      "https://github.com/limine-bootloader/limine/releases/download/v${LIMINE_VERSION}/limine-binary.tar.gz"
    mv "$ARCHIVE.tmp" "$ARCHIVE"
fi
printf '%s  %s\n' "$LIMINE_SHA256" "$ARCHIVE" | sha256sum --check --status || {
    echo "[BUILD][ERROR] Limine SHA-256 mismatch; remove $ARCHIVE and retry" >&2
    exit 3
}
if [[ ! -d "$LIMINE_DIR" ]]; then
    tar -tzf "$ARCHIVE" > "$ROOT/build/limine-archive-list.txt"
    grep -Eq '^limine-binary/' "$ROOT/build/limine-archive-list.txt" || { echo "Invalid Limine archive layout" >&2; exit 4; }
    tar -xzf "$ARCHIVE" -C "$ROOT/build"
fi
if [[ ! -x "$LIMINE_DIR/limine" ]]; then
    make -C "$LIMINE_DIR" -j2
fi
ISO="$OUT/parama.iso"
bash "$ROOT/tools/scripts/make_iso.sh" --kernel "$OUT/kernel.elf" --arch "$ARCH" "$ISO"
if [[ "$ARCH" == arm64 ]]; then
    bash "$ROOT/tools/scripts/make_iso.sh" --kernel "$ROOT/build/arm64-fault/kernel.elf" --arch arm64 "$ROOT/build/arm64-fault/parama.iso"
    (cd "$ROOT/build" && sha256sum arm64/kernel.elf arm64-fault/parama.iso > arm64-fault/pair.sha256)
fi
printf '[BUILD] ISO ready: %s\n' "$ISO"
printf '[BUILD] ISO SHA256: '; sha256sum "$ISO" | cut -d' ' -f1
