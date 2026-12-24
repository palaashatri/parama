#!/usr/bin/env bash
# Tests the toolkit, the apps, their permissions and the Start screen on this PC, without a window, with
# memory and undefined-behaviour checks on. Also proves the preview compiles.
# Usage: test_ui.sh [random touches per run, default 4000]
# Needs: clang, libclang-rt-dev, cmake, ninja, pkg-config, libfreetype-dev and libsdl2-dev.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
cmake -S tools/preview -B build/preview-checked -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSANITIZE=ON >/dev/null
cmake --build build/preview-checked
FONT=third_party/sofia-sans/SofiaSans.ttf
./build/preview-checked/toolkit-test "$FONT"
./build/preview-checked/policy-test
./build/preview-checked/apps-test "$FONT"
./build/preview-checked/start-test "$FONT" "${1:-4000}"
./build/preview-checked/desktop-test "$FONT"
