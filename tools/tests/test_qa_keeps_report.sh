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
# A run that stops early leaves its logs beside the report: every workflow that
# uploads reports must pick those up too.
python3 "$ROOT/tools/tests/check_uploads.py" "$ROOT"/.github/workflows/*.yml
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
# The rest goes as far as booting, so it needs QEMU. A stand-in for the boot
# check answers at once: nothing is really booted.
if grep -qE 'Missing prerequisite|No UEFI firmware' "$copy/x86_64.log"; then
    : # said above: no QEMU or firmware
elif [[ ! -f "$ROOT/build/limine-binary/limine" ]]; then
    echo '[QA-REPORT][SKIP] runs that reach booting: no Limine yet; run build.sh'
else
    # Far enough into a run to build boot images, which takes these.
    cp -r -- "$ROOT/boot" "$copy/"
    cp -r -- "$ROOT/build/limine-binary" "$copy/build/"
    mkdir -p "$copy/bin" "$copy/failing-mv"
    cat > "$copy/bin/python3" <<'SHIM'
#!/bin/sh
# With QA_PID set, the run is killed outright while it is booting.
[ -z "${QA_PID:-}" ] || { touch "$KILL_MARK"; kill -KILL "$QA_PID"; exit 1; }
echo '[QEMU][PASS] stand-in'
SHIM
    cat > "$copy/failing-mv/mv" <<SHIM
#!/bin/sh
# Stands in for a move that fails: any staged report onto the report folder.
for last; do :; done
case "\$last" in */build/qa/qemu) case "\$*" in *qemu.next*) touch "$copy/move-failed"; exit 1 ;; esac ;; esac
exec $(command -v mv) "\$@"
SHIM
    chmod +x "$copy/bin/python3" "$copy/failing-mv/mv"
    iso "$copy/build/parama.iso" /boot/kernel.elf
    # And a fault image recorded as built together with the kernel in it.
    iso "$copy/build/x86_64-fault/parama.iso" /boot/kernel.elf
    sha256sum "$copy/file" "$copy/build/x86_64-fault/parama.iso" > "$copy/build/x86_64-fault/pair.sha256"
    qa() { PATH="$copy/bin:$PATH" bash "$copy/tools/scripts/run_qemu_qa.sh" "$@" >"$copy/qa.log" 2>&1; }
    last_report() { rm -rf -- "$copy/build/qa"; mkdir -p "$copy/build/qa/qemu"; echo 'the last run' > "$copy/build/qa/qemu/summary.txt"
        printf './report-files.txt\n./summary.txt\n' > "$copy/build/qa/qemu/report-files.txt"; }
    kept() { grep -qsx 'the last run' "$copy"/build/qa/qemu/summary.txt "$copy"/build/qa/qemu.old.*/report/summary.txt; }
    fault() { echo "[QA-REPORT][FAIL] $1" >&2; tail -3 "$copy/qa.log" >&2; failed=1; }

    # A run that gets to the end replaces the report and keeps no spare.
    last_report
    qa || fault 'a run with passing boots failed'
    grep -qs '1/1 boots passed' "$copy/build/qa/qemu/summary.txt" || fault 'a finished run did not publish its report'
    ! compgen -G "$copy/build/qa/qemu.old*" >/dev/null || fault 'a finished run left the old report behind'

    # Neither is a report folder that holds anything a run did not write: one that
    # was never a report, or a report someone has added a file to.
    rm -rf -- "$copy/build/qa"
    mkdir -p "$copy/build/qa/qemu"
    echo 'mine' > "$copy/build/qa/qemu/archive"
    status=0
    qa || status=$?
    [[ $status -eq 2 && "$(cat "$copy/build/qa/qemu/archive" 2>/dev/null)" == 'mine' ]] \
        || fault "a folder no run made was not left alone (exit $status)"
    for added in mine 'default/mine'; do
        last_report
        qa && qa || fault 'two runs in a row failed'
        ! compgen -G "$copy/build/qa/qemu.old*" >/dev/null || fault 'a second run left the first report behind'
        echo 'mine' > "$copy/build/qa/qemu/$added"
        status=0
        qa || status=$?
        [[ $status -eq 2 && "$(cat "$copy/build/qa/qemu/$added" 2>/dev/null)" == 'mine' ]] \
            || fault "a file added to the report as $added was not left alone (exit $status)"
    done

    # A list that cannot be compared vouches for nothing.
    mkdir -p "$copy/failing-grep" "$copy/meddling-mv"
    cat > "$copy/failing-grep/grep" <<SHIM
#!/bin/sh
case "\$*" in *-Fxv*) exit 2 ;; esac
exec $(command -v grep) "\$@"
SHIM
    chmod +x "$copy/failing-grep/grep"
    last_report
    echo 'mine' > "$copy/build/qa/qemu/mine"
    status=0
    PATH="$copy/failing-grep:$copy/bin:$PATH" bash "$copy/tools/scripts/run_qemu_qa.sh" >"$copy/qa.log" 2>&1 || status=$?
    [[ $status -eq 2 && -f "$copy/build/qa/qemu/mine" ]] || fault "a report whose list could not be checked was replaced (exit $status)"

    # What someone else does while the report is being replaced. The stand-in acts
    # just after (MEDDLE=recreate) or just before (MEDDLE=add) the old one moves.
    cat > "$copy/meddling-mv/mv" <<SHIM
#!/bin/sh
for last; do :; done
case "\$last" in
*/qemu.old.*/report)
    [ "\$MEDDLE" != add ] || echo mine > "$copy/build/qa/qemu/mine"
    if [ "\$MEDDLE" = link ]; then
        rm -rf "$copy/build/qa/qemu/default" && ln -s "$copy/outside" "$copy/build/qa/qemu/default"
    fi
    $(command -v mv) "\$@" || exit
    [ "\$MEDDLE" != recreate ] || { mkdir -p "$copy/build/qa/qemu" && echo mine > "$copy/build/qa/qemu/mine"; }
    exit 0 ;;
esac
exec $(command -v mv) "\$@"
SHIM
    chmod +x "$copy/meddling-mv/mv"
    meddled() { PATH="$copy/meddling-mv:$copy/bin:$PATH" MEDDLE="$1" bash "$copy/tools/scripts/run_qemu_qa.sh" >"$copy/qa.log" 2>&1; }
    last_report
    meddled add || fault 'a run with a file added late failed'
    compgen -G "$copy/build/qa/qemu.old.*/report/mine" >/dev/null || fault 'a file added while the report was replaced was removed'
    last_report
    mkdir -p "$copy/outside"
    echo 'mine' > "$copy/outside/run-01.com1.log"
    qa || fault 'a run with passing boots failed'
    printf './default/run-01.com1.log\n' >> "$copy/build/qa/qemu/report-files.txt"
    echo 'log' > "$copy/build/qa/qemu/default/run-01.com1.log"
    meddled link || fault 'a run with a folder turned into a link failed'
    [[ -f "$copy/outside/run-01.com1.log" ]] || fault 'deleting the old report followed a link out of it'
    last_report
    status=0
    meddled recreate || status=$?
    [[ $status -ne 0 ]] && kept || fault "a report that could not be put in place counted as published (exit $status)"
    ! compgen -G "$copy/build/qa/qemu/qemu.next*" >/dev/null || fault 'the new report was put inside another folder'

    # A folder the run did not make is not its to remove, whatever its name.
    last_report
    mkdir -p "$copy/build/qa/qemu.old"
    echo 'mine' > "$copy/build/qa/qemu.old/archive"
    qa || fault 'a run beside a folder named qemu.old failed'
    [[ "$(cat "$copy/build/qa/qemu.old/archive" 2>/dev/null)" == 'mine' ]] || fault 'a run removed a file it did not make'

    # A run killed while booting keeps the last report, and so do runs after it
    # that fail to put their own in place.
    last_report
    status=0
    rm -f -- "$copy/kill-reached"
    KILL_MARK="$copy/kill-reached" QA_PATH="$copy/bin:$PATH" bash -c 'export QA_PID=$$; PATH="$QA_PATH" exec bash "$0"' \
        "$copy/tools/scripts/run_qemu_qa.sh" >"$copy/qa.log" 2>&1 || status=$?
    [[ $status -ne 0 ]] || fault 'the run that should have been killed finished'
    [[ -e "$copy/kill-reached" ]] || fault 'the run stopped before it was booting, so nothing was interrupted'
    [[ "$(cat "$copy/build/qa/qemu/summary.txt" 2>/dev/null)" == 'the last run' ]] \
        || fault 'a run killed while booting lost the last report'
    for attempt in 1 2; do
        status=0
        PATH="$copy/failing-mv:$copy/bin:$PATH" bash "$copy/tools/scripts/run_qemu_qa.sh" >"$copy/qa.log" 2>&1 || status=$?
        [[ $status -ne 0 ]] && kept || fault "attempt $attempt: a failed move lost the last report (exit $status)"
        [[ -e "$copy/move-failed" ]] || fault "attempt $attempt stopped before the move it was meant to break"
        rm -f -- "$copy/move-failed"
    done

    # An ISO the caller keeps where reports go is refused, never swept away.
    for where in qemu; do
        last_report
        mine="$copy/build/qa/$where/mine.iso"
        iso "$mine" /boot/kernel.elf
        status=0
        qa "$mine" || status=$?
        [[ -f "$mine" ]] || fault "a run removed the ISO it was given in $where"
        [[ $status -eq 2 ]] || fault "an ISO inside $where was not refused (exit $status)"
        last_report
        mkdir -p "$copy/build/qa/$where"
        ln -sf "$copy/build/parama.iso" "$copy/build/qa/$where/link.iso"
        status=0
        qa "$copy/build/qa/$where/link.iso" || status=$?
        [[ -L "$copy/build/qa/$where/link.iso" && $status -eq 2 ]] || fault "a link inside $where was not refused (exit $status)"
        # A path that only passes through the report folder breaks with it too,
        # whether it is given directly or by a link from elsewhere.
        last_report
        ln -sfn "$copy/build" "$copy/build/qa/$where/elsewhere"
        ln -sfn "$copy/build/qa/$where/elsewhere/parama.iso" "$copy/build/through.iso"
        for given in "$copy/build/qa/$where/elsewhere/parama.iso" "$copy/build/through.iso"; do
            status=0
            qa "$given" || status=$?
            [[ -L "$copy/build/qa/$where/elsewhere" && $status -eq 2 ]] \
                || fault "a path through $where was not refused (exit $status)"
        done
    done
fi
if [[ $checked -eq 0 ]]; then
    echo '[QA-REPORT][SKIP] no QEMU or firmware for either CPU; nothing was checked'
elif [[ $failed -eq 0 ]]; then
    echo "[QA-REPORT][PASS] a refused or interrupted boot run keeps the last report ($checked CPUs)"
fi
exit $failed
