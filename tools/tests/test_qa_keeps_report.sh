#!/usr/bin/env bash
# A boot QA run that is refused its input must leave the last report where it is.
# Runs in a throwaway copy of the checkout, so real evidence is never at risk.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "$ROOT/build/tests"
copy="$(mktemp -d "$ROOT/build/tests/qa_copy.XXXXXX")"
trap 'rm -rf -- "$copy"' EXIT
cp -r -- "$ROOT/tools" "$ROOT/kernel" "$ROOT/third_party" "$copy/"
echo 'not a kernel' > "$copy/file"
iso() { # <output> <path inside>
    mkdir -p "$(dirname "$1")"
    rm -f -- "$1" # xorriso will not write over an image it did not make blank
    xorriso -outdev "$1" -map "$copy/file" "$2" >/dev/null 2>&1
}
failed=0 checked=0
refused() { # <cpu> <report folder> <expected refusal>
    local report="$copy/build/qa/$2/summary.txt" log="$copy/$1.log" status=0
    mkdir -p "$(dirname "$report")"
    echo 'the last run' > "$report"
    bash "$copy/tools/scripts/run_qemu_qa.sh" --arch "$1" >"$log" 2>&1 || status=$?
    if grep -qE 'Missing prerequisite|No UEFI firmware' "$log"; then
        echo "[QA-REPORT][SKIP] $1: $(tail -1 "$log")"
        return
    fi
    checked=$((checked + 1))
    if [[ $status -eq 0 ]] || ! grep -q "$3" "$log"; then
        echo "[QA-REPORT][FAIL] $1 was not refused as expected (exit $status):" >&2
        tail -3 "$log" >&2
        failed=1
    elif [[ "$(cat "$report" 2>/dev/null)" != 'the last run' ]]; then
        echo "[QA-REPORT][FAIL] $1: the refused run removed the last report" >&2
        failed=1
    fi
}
command -v xorriso >/dev/null || { echo '[QA-REPORT][SKIP] no xorriso'; exit 0; }
# ARM64: an ordinary ISO whose pair record a stopped rebuild has removed.
iso "$copy/build/arm64/parama.iso" /boot/kernel.elf
iso "$copy/build/arm64-fault/parama.iso" /boot/kernel.elf
refused arm64 qemu-arm64 'was not built together with'
# Either CPU: an ISO with no kernel in it.
iso "$copy/build/parama.iso" /other
refused x86_64 qemu 'No /boot/kernel.elf'
# A caller's ISO beside the report is the caller's: the run must not remove it.
mine="$copy/build/qa/qemu.next/mine.iso"
iso "$mine" /other
status=0
bash "$copy/tools/scripts/run_qemu_qa.sh" "$mine" >"$copy/mine.log" 2>&1 || status=$?
if [[ ! -f "$mine" ]]; then
    echo "[QA-REPORT][FAIL] a boot run removed the ISO it was given" >&2
    failed=1
fi
# The last report survives a run that stops while putting the new one in place,
# and a second run that stops the same way.
if grep -qE 'Missing prerequisite|No UEFI firmware' "$copy/x86_64.log"; then
    : # said above: no QEMU or firmware
elif [[ ! -f "$ROOT/build/limine-binary/limine" ]]; then
    echo '[QA-REPORT][SKIP] interrupted run: no Limine yet; run build.sh'
else
    # Far enough into a run to build boot images, which takes these.
    cp -r -- "$ROOT/boot" "$copy/"
    cp -r -- "$ROOT/build/limine-binary" "$copy/build/"
    mkdir -p "$copy/bin"
    cat > "$copy/bin/mv" <<SHIM
#!/bin/sh
# Stands in for a move that fails: any staged report onto the report folder.
for last; do :; done
case "\$last" in */build/qa/qemu) case "\$*" in *qemu.next*) touch "$copy/move-failed"; exit 1 ;; esac ;; esac
exec $(command -v mv) "\$@"
SHIM
    chmod +x "$copy/bin/mv"
    iso "$copy/build/parama.iso" /boot/kernel.elf
    # And a fault image recorded as built together with the kernel in it.
    iso "$copy/build/x86_64-fault/parama.iso" /boot/kernel.elf
    sha256sum "$copy/file" "$copy/build/x86_64-fault/parama.iso" > "$copy/build/x86_64-fault/pair.sha256"
    rm -rf -- "$copy/build/qa"
    mkdir -p "$copy/build/qa/qemu"
    echo 'the last run' > "$copy/build/qa/qemu/summary.txt"
    for attempt in 1 2; do
        status=0
        PATH="$copy/bin:$PATH" bash "$copy/tools/scripts/run_qemu_qa.sh" >"$copy/mv.log" 2>&1 || status=$?
        if [[ $status -eq 0 ]] || ! grep -qsx 'the last run' "$copy"/build/qa/qemu{,.old}/summary.txt; then
            echo "[QA-REPORT][FAIL] attempt $attempt: a failed move lost the last report (exit $status)" >&2
            tail -3 "$copy/mv.log" >&2
            failed=1
            break
        fi
        if [[ ! -e "$copy/move-failed" ]]; then
            echo "[QA-REPORT][FAIL] attempt $attempt stopped before the move it was meant to break:" >&2
            tail -3 "$copy/mv.log" >&2
            failed=1
            break
        fi
        rm -f -- "$copy/move-failed"
    done
fi
if [[ $checked -eq 0 ]]; then
    echo '[QA-REPORT][SKIP] no QEMU or firmware for either CPU; nothing was checked'
elif [[ $failed -eq 0 ]]; then
    echo "[QA-REPORT][PASS] a refused or interrupted boot run keeps the last report ($checked CPUs)"
fi
exit $failed
