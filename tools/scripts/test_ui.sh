#!/usr/bin/env bash
# Tests the toolkit and the Start screen on this PC, without a window, with
# memory and undefined-behaviour checks on. Also proves the preview compiles.
# Usage: test_ui.sh [random touches per run, default 4000]
# Needs: clang, libclang-rt-dev, cmake, ninja, pkg-config, libfreetype-dev and libsdl2-dev.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
cmake -S tools/preview -B build/preview-checked -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSANITIZE=ON >/dev/null
cmake --build build/preview-checked --target start-test parama-preview
./build/preview-checked/start-test third_party/sofia-sans/SofiaSans.ttf "${1:-4000}"
