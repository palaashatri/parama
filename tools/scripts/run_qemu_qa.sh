#!/usr/bin/env bash
# UEFI boot gate for Linux/CI (QEMU). For x86_64, Windows VirtualBox remains primary.
#
# Usage: run_qemu_qa.sh [--arch x86_64|arm64] [--runs N] [--resolution WxH]... [ISO]
#   --arch CPU        default x86_64. arm64 also boots at EL2, and boots a kernel
#                     that makes a deliberate bad read, once per run each.
#   --runs N          cold boots per configuration (default 1; M1 gate uses 10)
#   --resolution WxH  also boot an ISO variant requesting this Limine mode;
#                     repeatable. Fails if the kernel reports a different mode.
# Always boots ISO (default: that CPU's ISO under build/) at the firmware's default
# mode. Resolution variants use the ISO's /boot/kernel.elf. The fault image must
# have been built together with that file; which file the ISO's boot entry loads
# is not checked. Each boot is a fresh QEMU process (cold power-on) and must show
# ordered serial markers, no fatal, and a screendump identical to a host render
# of the same kernel display code.
#
# Evidence: build/qa/qemu/<run>/<config>/run-NN.com1.log and run-NN.png, plus
# build/qa/qemu/<run>/summary.txt (build/qa/qemu-arm64/ for arm64). <run> is a new
# folder, named after the UTC start time, for every run: nothing already there is
# moved or removed, so clear old runs by hand. A run that stops early has no
# complete summary.txt. An ISO given by hand must be built from this checkout's
# revision: older kernels lack what is looked for. Check an older one with its own
# revision's copy of this script (git worktree add <folder> <rev>).
# build/qemu-com1.log is the last x86_64 log (CI artifact).
# One run per CPU at a time in a checkout; a second one is refused. A run waits for
# a build in progress, and builds wait while it takes its copies.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARCH=x86_64
RUNS=1
RESOLUTIONS=()
ISO=''
while [[ $# -gt 0 ]]; do
    case "$1" in
        --arch) ARCH="${2:?--arch needs a value}"; shift 2 ;;
        --runs) RUNS="${2:?--runs needs a value}"; shift 2 ;;
        --resolution) RESOLUTIONS+=("${2:?--resolution needs a value}"); shift 2 ;;
        -h|--help) sed -n '2,26p' "${BASH_SOURCE[0]}"; exit 0 ;;
        -*) echo "[QEMU][ERROR] Unknown option: $1" >&2; exit 2 ;;
        *) ISO="$1"; shift ;;
    esac
done
[[ "$RUNS" =~ ^[1-9][0-9]*$ ]] || { echo "[QEMU][ERROR] --runs must be a positive integer" >&2; exit 2; }
case "$ARCH" in
    x86_64) EMULATOR=qemu-system-x86_64; OUT="$ROOT/build"; QA="$ROOT/build/qa/qemu"
        FIRMWARES=(/usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/OVMF/OVMF_CODE.fd
            /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/edk2/x64/OVMF_CODE.fd) ;;
    arm64) EMULATOR=qemu-system-aarch64; OUT="$ROOT/build/arm64"; QA="$ROOT/build/qa/qemu-arm64"
        FIRMWARES=(/usr/share/qemu-efi-aarch64/QEMU_EFI.fd /usr/share/edk2/aarch64/QEMU_EFI.fd) ;;
    *) echo "[QEMU][ERROR] Unknown CPU: $ARCH (use x86_64 or arm64)" >&2; exit 2 ;;
esac
ISO="${ISO:-$OUT/parama.iso}"
# Hold builds off until this run has its own copies, so it never reads files from
# two builds or one that is half written.
command -v flock >/dev/null || { echo "[QEMU][ERROR] Missing prerequisite: flock" >&2; exit 2; }
mkdir -p "$ROOT/build"
exec 8>"$ROOT/build/.lock"
flock -s -n 8 || { echo '[QEMU] Waiting for a build to finish'; flock -s 8; }
for bin in "$EMULATOR" python3 cc xorriso; do
    command -v "$bin" >/dev/null || { echo "[QEMU][ERROR] Missing prerequisite: $bin" >&2; exit 2; }
done
[[ -f "$ISO" ]] || { echo "[QEMU][ERROR] Missing ISO: $ISO" >&2; exit 2; }
firmware=''
for path in "${FIRMWARES[@]}"; do
    if [[ -f "$path" ]]; then firmware="$path"; break; fi
done
[[ -n "$firmware" ]] || { echo '[QEMU][ERROR] No UEFI firmware found for this CPU' >&2; exit 2; }

# One run per CPU at a time. Each gets a folder of its own, so a run never has to
# move or delete an earlier one. A refused run removes the folder it just made;
# one that has started booting keeps it, for its logs.
mkdir -p "$QA"
exec 9>"$QA.lock"
flock -n 9 || { echo "[QEMU][ERROR] Another $ARCH boot QA is running in this checkout" >&2; exit 2; }
QA="$(mktemp -d "$QA/$(date -u +%Y%m%dT%H%M%SZ).XXXXXX")"
STAGING="$QA"
trap 'rm -rf -- "$STAGING"' EXIT
RENDERER="$QA/render_splash"
cc -std=c2x -O1 -Wall -Wextra -Werror -I"$ROOT/kernel/include" -I"$ROOT/third_party" \
    "$ROOT/tools/tests/render_splash.c" "$ROOT/kernel/core/display/boot_display.c" -o "$RENDERER"

# Test a private copy, so a rebuild during the run cannot swap what is being tested.
# Everything below is about what is inside this ISO, not whatever build/ holds.
cp -- "$ISO" "$QA/tested.iso"
SOURCE_ISO="$ISO"
ISO="$QA/tested.iso"
KERNEL="$QA/kernel.elf"
if xorriso -osirrox on -indev "$ISO" -extract /boot/kernel.elf "$KERNEL" >/dev/null 2>&1 && [[ -s "$KERNEL" ]]; then
    kernel_sha="$(sha256sum "$KERNEL" | cut -d' ' -f1)"
    kernel_note="$kernel_sha (taken from the ISO)"
elif [[ "$ARCH" == x86_64 && ${#RESOLUTIONS[@]} -eq 0 ]]; then
    # Booted as supplied, the ISO may keep its kernel wherever its boot entry says.
    kernel_note='not recorded: no /boot/kernel.elf in the ISO'
else
    # Resolution variants and the ARM64 fault image are checked against that file.
    echo "[QEMU][ERROR] No /boot/kernel.elf in $SOURCE_ISO" >&2; exit 2
fi

# Configuration list: "label|iso|expected-resolution|extra checks"
# The default CPU lacks the newer protections; QEMU's "max" one has them all.
if [[ "$ARCH" == arm64 ]]; then
    DEFAULT_CHECK="--expect-cpu=ARM64, EL1"
    PROTECTIONS="--expect-protections=PXN on, UXN on, WXN on, PAN missing"
else
    DEFAULT_CHECK="--expect-cpu=x86-64"
    PROTECTIONS="--expect-protections=NX on, WP on, SMEP missing, SMAP missing, UMIP missing"
fi
CONFIGS=("default|$ISO||$DEFAULT_CHECK|$PROTECTIONS")
for res in "${RESOLUTIONS[@]}"; do
    variant="$QA/parama-$res.iso"
    bash "$ROOT/tools/scripts/make_iso.sh" --arch "$ARCH" --kernel "$KERNEL" "$variant" "$res" >/dev/null 2>"$QA/make_iso-$res.err" || {
        cat "$QA/make_iso-$res.err" >&2; echo "[QEMU][ERROR] Could not build $res ISO variant" >&2; exit 2; }
    CONFIGS+=("$res|$variant|$res|$DEFAULT_CHECK")
done
FAULT_DIR="$ROOT/build/$ARCH-fault"
FAULT_SOURCE="$FAULT_DIR/parama.iso"
[[ -f "$FAULT_SOURCE" ]] || { echo "[QEMU][ERROR] Missing $FAULT_SOURCE; run build.sh $ARCH" >&2; exit 2; }
FAULT_ISO="$QA/tested-fault.iso"
cp -- "$FAULT_SOURCE" "$FAULT_ISO"
fault_sha="$(sha256sum "$FAULT_ISO" | cut -d' ' -f1)"
PAIR="$FAULT_DIR/pair.sha256"
if ! grep -qs "^$kernel_sha " "$PAIR" || ! grep -qs "^$fault_sha " "$PAIR"; then
    echo "[QEMU][ERROR] $FAULT_SOURCE was not built together with the kernel in $SOURCE_ISO; run build.sh $ARCH" >&2; exit 2
fi
if [[ "$ARCH" == arm64 ]]; then
    CONFIGS+=("el2|$ISO||--el2|--expect-cpu=ARM64, EL2|--expect-protections=PXN on, UXN on, WXN on, PAN on")
else
    CONFIGS+=("max|$ISO||--cpu=max|--expect-protections=NX on, WP on, SMEP on, SMAP on, UMIP on")
fi
CONFIGS+=("fault-read|$FAULT_ISO||--expect-fault=read")
# The other faults are picked by the command line of the same fault test kernel.
FAULT_KERNEL="$QA/kernel-fault.elf"
xorriso -osirrox on -indev "$FAULT_ISO" -extract /boot/kernel.elf "$FAULT_KERNEL" >/dev/null 2>&1 && [[ -s "$FAULT_KERNEL" ]] || {
    echo "[QEMU][ERROR] No /boot/kernel.elf in $FAULT_SOURCE" >&2; exit 2; }
for kind in write alias run stack stale; do
    bash "$ROOT/tools/scripts/make_iso.sh" --arch "$ARCH" --kernel "$FAULT_KERNEL" --cmdline "fault=$kind" \
        "$QA/fault-$kind.iso" >/dev/null 2>"$QA/make_iso-$kind.err" || {
        cat "$QA/make_iso-$kind.err" >&2; echo "[QEMU][ERROR] Could not build the $kind fault ISO" >&2; exit 2; }
    CONFIGS+=("fault-$kind|$QA/fault-$kind.iso||--expect-fault=$kind")
done

exec 8>&- # every file to be booted is now under $QA

trap - EXIT # from here on there are logs worth keeping

{
    echo "PARAMA QEMU boot QA, $ARCH ($(date -u +%Y-%m-%dT%H:%M:%SZ))"
    echo "kernel sha256: $kernel_note"
    echo "iso sha256:    $(sha256sum "$ISO" | cut -d' ' -f1)"
    echo "fault iso:     $fault_sha (built with /boot/kernel.elf; boot entry not checked)"
    echo "firmware:      $firmware"
    echo "emulator:      $("$EMULATOR" --version | head -1)"
    echo "runs per configuration: $RUNS"
} > "$QA/summary.txt"

failures=0
last_log=''
for config in "${CONFIGS[@]}"; do
    IFS='|' read -r label iso expect checks <<< "$config"
    IFS='|' read -r -a extra <<< "$checks"
    mkdir -p "$QA/$label"
    passed=0
    for ((run = 1; run <= RUNS; ++run)); do
        n=$(printf '%02d' "$run")
        log="$QA/$label/run-$n.com1.log"
        if result=$(python3 "$ROOT/tools/scripts/qemu_boot_qa.py" --arch "$ARCH" "${extra[@]}" --iso "$iso" --firmware "$firmware" \
                --log "$log" --png "$QA/$label/run-$n.png" --renderer "$RENDERER" \
                --expect-resolution "$expect" 2>&1); then
            passed=$((passed + 1))
        else
            failures=$((failures + 1))
            [[ -f "$log" ]] && { echo "--- serial ($label run $n) ---" >&2; cat "$log" >&2; }
        fi
        echo "[$label run $n] $result"
        echo "[$label run $n] $result" >> "$QA/summary.txt"
        last_log="$log"
    done
    echo "[$label] $passed/$RUNS boots passed" | tee -a "$QA/summary.txt"
done
[[ "$ARCH" == x86_64 && -n "$last_log" && -f "$last_log" ]] && cp "$last_log" "$ROOT/build/qemu-com1.log"

if [[ $failures -ne 0 ]]; then
    echo "[QEMU][FAIL] $failures boot(s) failed; evidence in $QA" >&2
    exit 1
fi
echo "[QEMU][PASS] All UEFI boots passed; evidence in $QA"
