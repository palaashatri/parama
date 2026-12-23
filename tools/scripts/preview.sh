#!/usr/bin/env bash
# Builds the Start screen for this PC and opens it in a window.
# Usage: preview.sh [options for the preview, such as --scale 1.5 or --hour 21]
# Needs: clang, cmake, ninja, pkg-config, libfreetype-dev and libsdl2-dev.
# On Windows, run it inside WSL2; the window opens on the Windows desktop.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
cmake -S "$ROOT/tools/preview" -B "$ROOT/build/preview" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$ROOT/build/preview" --target parama-preview >&2
exec "$ROOT/build/preview/parama-preview" "$@"
