#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
: "${CC:=clang}"
mkdir -p build/tests
bash tools/tests/test_build_lock.sh
bash tools/tests/test_qa_keeps_report.sh
"$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Ikernel/include -Ithird_party tools/tests/test_memory.c kernel/core/memory/boot_alloc.c \
    -o build/tests/test_memory
"$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Ikernel/include -Ithird_party tools/tests/test_display.c kernel/core/display/boot_display.c \
    -o build/tests/test_display
./build/tests/test_memory
"$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Ikernel/include -Ithird_party tools/tests/test_frames.c kernel/core/memory/boot_alloc.c \
    kernel/core/memory/frames.c -o build/tests/test_frames
./build/tests/test_frames
# Page table code, once per CPU entry format.
for pair in "x86_64 TEST_X86_64" "arm64 TEST_ARM64"; do
    read -r cpu define <<< "$pair"
    "$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined "-D$define" \
        -Ikernel/include -Ithird_party tools/tests/test_vm.c kernel/core/memory/vm.c \
        "kernel/arch/$cpu/paging.c" kernel/core/memory/frames.c kernel/core/memory/boot_alloc.c \
        -o "build/tests/test_vm_$cpu"
    "./build/tests/test_vm_$cpu"
done
"$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Iinclude tools/tests/test_intelligence_abi.c \
    -o build/tests/test_intelligence_abi
./build/tests/test_display
./build/tests/test_intelligence_abi
"$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Ikernel/include tools/tests/test_devicetree.c kernel/core/devicetree/devicetree.c \
    -o build/tests/test_devicetree
./build/tests/test_devicetree
"$CC" -std=c2x -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Ikernel/arch/arm64 tools/tests/test_pl011.c kernel/arch/arm64/pl011.c \
    -o build/tests/test_pl011
./build/tests/test_pl011
# Shared kernel code must stay free of CPU-specific code (docs/hardware.md).
python3 tools/tests/check_shared.py kernel
checked=0
for pair in "build/kernel.elf x86_64" "build/x86_64-fault/kernel.elf x86_64" \
    "build/arm64/kernel.elf arm64" "build/arm64-fault/kernel.elf arm64"; do
    read -r elf arch <<< "$pair"
    [[ -f "$elf" ]] || continue
    python3 tools/tests/check_elf.py "$elf" "$arch"
    checked=$((checked + 1))
done
[[ $checked -gt 0 ]] || { echo '[CHECK][FAIL] No kernel built; run build.sh first' >&2; exit 1; }
# Documentation and workflows, last so that their failure hides no other result. The
# nightly workflow skips them: neither may hold back an ISO.
if [[ "${PARAMA_SKIP_REPO_CHECKS:-}" != 1 ]]; then
    python3 tools/tests/test_check_docs.py
    python3 tools/tests/check_docs.py
    python3 tools/tests/test_workflows.py
fi
