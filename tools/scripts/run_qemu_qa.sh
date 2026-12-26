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
# Evidence: build/qa/qemu/<config>/run-NN.com1.log and run-NN.png, plus
# build/qa/qemu/summary.txt (build/qa/qemu-arm64/ for arm64). That report is
# replaced only by a run that reaches its end. A run that stops earlier leaves it
# in place, except between the two moves that publish the new one, when the old
# one is in qemu.old.*/report (qemu-arm64.old.*/report). Such a run keeps its own
# logs in qemu.next.*/ (qemu-arm64.next.*/). An ISO found through the report
# folder is refused, since that folder is replaced. So is a report folder holding
# anything a run did not write (report-files.txt lists what it wrote): move it
# away. Only listed files are ever deleted. An ISO given by hand must be built from
# this checkout's revision: older kernels lack what is looked for. Check an older
# one with its own revision's copy of this script (git worktree add <folder> <rev>).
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
        -h|--help) sed -n '2,30p' "${BASH_SOURCE[0]}"; exit 0 ;;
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

# The report folder is replaced at the end, so finding the ISO must not lead
# through it, by name or by any link on the way.
inside="$(realpath -m -- "$QA")"
through_report() { # <path> [links followed]
    local at="$1" parent to
    [[ $at == /* ]] || at="$PWD/$at"
    while [[ $at != / ]]; do
        parent="$(realpath -m -- "$(dirname -- "$at")")"
        [[ "$parent/$(basename -- "$at")/" != "$inside"/* ]] || return 0
        if [[ -L $at && ${2:-0} -lt 40 ]]; then
            to="$(readlink -- "$at")"
            [[ $to == /* ]] || to="$parent/$to"
            ! through_report "$to" $((${2:-0} + 1)) || return 0
        fi
        at="$(dirname -- "$at")"
    done
    return 1
}
if through_report "$ISO"; then
    echo "[QEMU][ERROR] $ISO leads into $QA, which a run replaces; copy it elsewhere first" >&2
    exit 2
fi

# The report under $QA belongs to one run at a time, so hold a lock on it. The
# lock sits beside $QA because $QA is replaced at the end.
mkdir -p "$(dirname "$QA")"
exec 9>"$QA.lock"
flock -n 9 || { echo "[QEMU][ERROR] Another $ARCH boot QA is running in this checkout" >&2; exit 2; }
# Work beside the last report, in a folder no one else has: an ISO the caller
# keeps under build/ must not be swept away. A refused run removes it again; one
# that has started booting keeps it, for its logs.
REPORT="$QA"
QA="$(mktemp -d "$REPORT.next.XXXXXX")"
STAGING="$QA"
trap 'rm -rf -- "$STAGING"' EXIT
RENDERER="$QA/render_splash"
cc -std=c2x -O1 -Wall -Wextra -Werror -I"$ROOT/kernel/include" -I"$ROOT/third_party" \
    "$ROOT/tools/tests/render_splash.c" "$ROOT/kernel/core/display/boot_display.c" -o "$RENDERER"

# Test a private copy, so a rebuild during the run cannot swap what is being tested.
# Everything below is about the kernel inside this ISO, not whatever build/ holds.
cp -- "$ISO" "$QA/tested.iso"
SOURCE_ISO="$ISO"
ISO="$QA/tested.iso"
KERNEL="$QA/kernel.elf"
xorriso -osirrox on -indev "$ISO" -extract /boot/kernel.elf "$KERNEL" >/dev/null 2>&1 && [[ -s "$KERNEL" ]] || {
    echo "[QEMU][ERROR] No /boot/kernel.elf in $SOURCE_ISO" >&2; exit 2; }
kernel_sha="$(sha256sum "$KERNEL" | cut -d' ' -f1)"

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

# Publishing replaces the last report, so it may hold only what a run put there.
# Anything that stops that being checked counts against it.
list_report() { # <folder>: what is in it, folders marked with a trailing slash
    (cd "$1" && find . -mindepth 1 \( -type d -printf '%p/\n' -o -print \))
}
only_ours() {
    [[ -e "$REPORT" || -L "$REPORT" ]] || return 0
    [[ -d "$REPORT" && ! -L "$REPORT" && -f "$REPORT/report-files.txt" ]] || return 1
    local found status=0
    found="$(list_report "$REPORT")" || return 1
    grep -Fxv -f "$REPORT/report-files.txt" <<< "$found" >/dev/null || status=$?
    [[ $status -eq 1 ]] # nothing unlisted; 0 is something unlisted, more is an error
}
# Deletes what a report's own list names, never a whole folder: anything added to
# it, at any time, stays behind.
remove_listed() { # <report folder>
    local dir="$1" list entry top
    [[ -d $dir && ! -L $dir ]] && list="$(LC_ALL=C sort -r "$dir/report-files.txt")" || return 0
    top="$(realpath -- "$dir")"
    while IFS= read -r entry; do # reverse order: a folder's files before the folder
        [[ $entry == ./* && $entry != */../* ]] || continue
        [[ "$(realpath -m -- "$(dirname -- "$dir/$entry")")/" == "$top"/* ]] || continue
        if [[ $entry == */ ]]; then
            rmdir -- "$dir/$entry" 2>/dev/null || :
        elif [[ ! -d "$dir/$entry" || -L "$dir/$entry" ]]; then
            rm -f -- "$dir/$entry"
        fi
    done <<< "$list"
}
only_ours || {
    echo "[QEMU][ERROR] $REPORT holds files this runner did not write; move it elsewhere first" >&2; exit 2; }

exec 8>&- # every file to be booted is now under $QA

trap - EXIT # from here on there are logs worth keeping

{
    echo "PARAMA QEMU boot QA, $ARCH ($(date -u +%Y-%m-%dT%H:%M:%SZ))"
    echo "kernel sha256: $kernel_sha (taken from the ISO)"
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

# The new report is complete: list what is in it and put it in place. The old one
# waits in a folder made here while that happens.
: > "$QA/report-files.txt"
list_report "$QA" > "$QA/report-files.txt"
spare=""
if [[ -e "$REPORT" ]]; then
    spare="$(mktemp -d "$REPORT.old.XXXXXX")"
    mv -- "$REPORT" "$spare/report"
fi
# -T: onto that very path, never inside a folder someone has since made there.
mv -T -- "$QA" "$REPORT" || {
    echo "[QEMU][ERROR] Could not put the report at $REPORT; it is in $QA" >&2; exit 2; }
if [[ -n "$spare" ]]; then
    remove_listed "$spare/report"
    rmdir -- "$spare/report" "$spare" 2>/dev/null ||
        echo "[QEMU] Kept what was not part of the last report in $spare/report" >&2
fi
QA="$REPORT"
if [[ $failures -ne 0 ]]; then
    echo "[QEMU][FAIL] $failures boot(s) failed; evidence in $QA" >&2
    exit 1
fi
echo "[QEMU][PASS] All UEFI boots passed; evidence in $QA"
