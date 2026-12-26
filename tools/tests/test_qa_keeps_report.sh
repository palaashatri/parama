#!/usr/bin/env bash
# A boot QA run must not move, change or remove anything that was there before it:
# not an earlier report, not a file someone keeps beside one, not its own input.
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
fault() { echo "[QA-REPORT][FAIL] $1" >&2; [[ ! -f "$copy/qa.log" ]] || tail -3 "$copy/qa.log" >&2; failed=1; }
# Every folder, link and file under build/qa, with what each holds.
state() {
    (cd "$copy/build/qa" 2>/dev/null || exit 0
     find . -mindepth 1 ! -name '*.lock' -printf '%y %p %l\n'
     find . -type f ! -name '*.lock' -exec sha256sum {} +) | LC_ALL=C sort
}
# True if everything in the first state is still there, unchanged.
untouched() { [[ -z "$(LC_ALL=C comm -23 <(echo "$1") <(state))" ]]; }
# A report folder as an earlier run or a person might have left it.
leftovers() {
    rm -rf -- "$copy/build/qa"
    for report in qemu qemu-arm64; do
        mkdir -p "$copy/build/qa/$report/default" "$copy/build/qa/$report.old/report"
        echo 'the last run' > "$copy/build/qa/$report/summary.txt"
        echo 'mine' > "$copy/build/qa/$report/default/run-01.com1.log"
        echo 'mine' > "$copy/build/qa/$report.old/report/archive"
        ln -s "$copy/file" "$copy/build/qa/$report/link"
    done
}
refused() { # <cpu> <expected refusal> [argument]...
    local before status=0 cpu="$1" why="$2"
    shift 2
    leftovers
    before="$(state)"
    bash "$copy/tools/scripts/run_qemu_qa.sh" --arch "$cpu" "$@" >"$copy/qa.log" 2>&1 || status=$?
    if grep -qE 'Missing prerequisite|No UEFI firmware' "$copy/qa.log"; then
        echo "[QA-REPORT][SKIP] $cpu: $(tail -1 "$copy/qa.log")"
        return
    fi
    checked=$((checked + 1))
    [[ $status -ne 0 ]] && grep -q "$why" "$copy/qa.log" || fault "$cpu was not refused as expected (exit $status)"
    [[ "$(state)" == "$before" ]] || fault "$cpu: a refused run left something changed"
}
# Each job that boots must upload its own CPU's reports, and the check of that
# must notice when one stops doing so.
uploads() { python3 "$ROOT/tools/tests/check_uploads.py" "$@"; }
uploads "$ROOT"/.github/workflows/*.yml
broken() { # <what> <sed program for a copy of ci.yml>
    rm -rf -- "$copy/workflows"
    cp -r -- "$ROOT/.github/workflows" "$copy/workflows"
    sed -i "$2" "$copy/workflows/ci.yml"
    ! uploads "$copy"/workflows/*.yml >/dev/null 2>&1 || fault "the upload check accepted $1"
}
# The first job's lines end where the ARM64 job starts.
broken 'a job with no report upload' '1,/build-and-boot-arm64:/{/build\/qa\//d}'
broken 'a job whose paths go to another action' '1,/build-and-boot-arm64:/s#actions/upload-artifact@#actions/cache@#'
broken 'a job uploading the other CPU only' '1,/build-and-boot-arm64:/s#build/qa/qemu\*#build/qa/qemu-arm64*#'
! uploads "$ROOT/.github/workflows/ci.yml" >/dev/null 2>&1 || fault 'the upload check accepted a missing workflow'
# What follows needs xorriso; a failure above still counts without it.
command -v xorriso >/dev/null || { echo '[QA-REPORT][SKIP] no xorriso'; exit "$failed"; }
# ARM64: an ordinary ISO whose pair record a stopped rebuild has removed.
iso "$copy/build/arm64/parama.iso" /boot/kernel.elf
iso "$copy/build/arm64-fault/parama.iso" /boot/kernel.elf
refused arm64 'was not built together with'
# Either CPU: an ISO with no kernel in it.
iso "$copy/build/parama.iso" /other
refused x86_64 'No /boot/kernel.elf' --resolution 800x600
# The rest goes as far as booting, so it needs QEMU. A stand-in for the boot
# check answers at once: nothing is really booted.
if grep -qE 'Missing prerequisite|No UEFI firmware' "$copy/qa.log"; then
    : # said above: no QEMU or firmware
elif [[ ! -f "$ROOT/build/limine-binary/limine" ]]; then
    echo '[QA-REPORT][SKIP] runs that reach booting: no Limine yet; run build.sh'
else
    # Far enough into a run to build boot images, which takes these.
    cp -r -- "$ROOT/boot" "$copy/"
    cp -r -- "$ROOT/build/limine-binary" "$copy/build/"
    mkdir -p "$copy/bin"
    cat > "$copy/bin/python3" <<'SHIM'
#!/bin/sh
# With QA_PID set, the run is killed outright while it is booting.
[ -z "${QA_PID:-}" ] || { touch "$KILL_MARK"; kill -KILL "$QA_PID"; exit 1; }
echo '[QEMU][PASS] stand-in'
SHIM
    chmod +x "$copy/bin/python3"
    iso "$copy/build/parama.iso" /boot/kernel.elf
    # And a fault image recorded as built together with the kernel in it.
    iso "$copy/build/x86_64-fault/parama.iso" /boot/kernel.elf
    sha256sum "$copy/file" "$copy/build/x86_64-fault/parama.iso" > "$copy/build/x86_64-fault/pair.sha256"
    qa() { PATH="$copy/bin:$PATH" bash "$copy/tools/scripts/run_qemu_qa.sh" "$@" >"$copy/qa.log" 2>&1; }
    reports() { grep -ls '1/1 boots passed' "$copy"/build/qa/qemu/*/summary.txt | wc -l; }

    # Each finished run adds one report of its own and leaves the rest alone.
    leftovers
    for n in 1 2; do
        before="$(state)"
        qa || fault 'a run with passing boots failed'
        untouched "$before" || fault "run $n moved, changed or removed something that was there"
        [[ $(reports) -eq $n ]] || fault "run $n did not add one report"
    done

    # The fault image is paired with the ISO's kernel, so even a default run needs it.
    iso "$copy/elsewhere.iso" /other
    refused x86_64 'No /boot/kernel.elf' "$copy/elsewhere.iso"

    # An ISO kept among the reports is just an ISO.
    leftovers
    iso "$copy/build/qa/qemu/mine.iso" /boot/kernel.elf
    before="$(state)"
    qa "$copy/build/qa/qemu/mine.iso" || fault 'an ISO kept among the reports was not accepted'
    untouched "$before" || fault 'a run touched the ISO it was given'

    # A run killed while booting.
    leftovers
    before="$(state)"
    status=0
    rm -f -- "$copy/kill-reached"
    KILL_MARK="$copy/kill-reached" QA_PATH="$copy/bin:$PATH" bash -c 'export QA_PID=$$; PATH="$QA_PATH" exec bash "$0"' \
        "$copy/tools/scripts/run_qemu_qa.sh" >"$copy/qa.log" 2>&1 || status=$?
    [[ $status -ne 0 ]] || fault 'the run that should have been killed finished'
    [[ -e "$copy/kill-reached" ]] || fault 'the run stopped before it was booting, so nothing was interrupted'
    untouched "$before" || fault 'a killed run moved, changed or removed something that was there'
fi
if [[ $checked -eq 0 ]]; then
    echo '[QA-REPORT][SKIP] no QEMU or firmware for either CPU; nothing was checked'
elif [[ $failed -eq 0 ]]; then
    echo "[QA-REPORT][PASS] a boot run leaves everything that was there as it was ($checked refusals checked)"
fi
exit $failed
