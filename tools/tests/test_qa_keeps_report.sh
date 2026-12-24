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
[[ $failed -eq 0 ]] && echo "[QA-REPORT][PASS] a refused boot run keeps the last report ($checked CPUs)"
exit $failed
