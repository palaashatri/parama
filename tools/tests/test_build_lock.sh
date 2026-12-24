#!/usr/bin/env bash
# A build publishes several files one after another. While it holds the
# checkout's build lock, no other build and no boot run may go ahead.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "$ROOT/build/tests"
exec 8>"$ROOT/build/.lock"
flock 8
failed=0
waits() { # <script under tools/scripts> [arguments]
    local log="$ROOT/build/tests/build_lock.log" status=0
    timeout 3 bash "$ROOT/tools/scripts/$1" "${@:2}" >"$log" 2>&1 8>&- || status=$?
    if [[ $status -ne 124 ]] || ! grep -q 'Waiting for' "$log"; then
        echo "[LOCK][FAIL] $* did not wait (exit $status):" >&2
        tail -3 "$log" >&2
        failed=1
    fi
}
waits build.sh x86_64
waits build.sh arm64
waits run_qemu_qa.sh --arch x86_64
waits run_qemu_qa.sh --arch arm64
[[ $failed -eq 0 ]] && echo '[LOCK][PASS] builds and boot runs wait for a build in progress'
exit $failed
