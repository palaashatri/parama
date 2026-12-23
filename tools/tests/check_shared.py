#!/usr/bin/env python3
"""Fails if shared kernel code contains CPU-specific code. Usage: check_shared.py <kernel folder>

Looks at everything outside arch/ for assembly source files, inline assembly in
any spelling, and the four PC serial port numbers. Checks itself first."""
import pathlib
import re
import sys

ASSEMBLY = re.compile(r"\b(?:asm|__asm|__asm__)\b")
PORTS = re.compile(r"\b0x0*[23][ef]8[ul]*\b|\bCOM[1-4] *\+", re.IGNORECASE)


def problem(name: str, text: str) -> str | None:
    if pathlib.PurePath(name).suffix.lower() in (".s", ".asm"):
        return "assembly file"
    for number, line in enumerate(text.splitlines(), 1):
        if ASSEMBLY.search(line):
            return f"line {number}: inline assembly"
        if PORTS.search(line):
            return f"line {number}: PC serial port number"
    return None


for name, text in (("a.S", "nop"), ("a.c", '__asm("nop");'), ("a.c", "asm volatile (x);"), ("a.c", '__asm__("");'),
                   ("a.c", "out(0x2f8);"), ("a.c", "0x3F8u"), ("a.c", "COM1 + 5")):
    assert problem(name, text), f"self-check missed {name}: {text}"
for text in ("int plasma, asm_count;", "0x3f80", "0x13f8"):
    assert problem("a.c", text) is None, f"self-check false alarm: {text}"

root = pathlib.Path(sys.argv[1])
files = [p for p in sorted(root.rglob("*")) if p.is_file() and p.relative_to(root).parts[0] != "arch"]
bad = [f"{p}: {why}" for p in files if (why := problem(p.name, p.read_text(errors="replace")))]
if bad or not files:
    print("\n".join(f"[SHARED][FAIL] {line}" for line in bad or [f"no files in {root}"]), file=sys.stderr)
    sys.exit(1)
print(f"[SHARED][PASS] {len(files)} shared kernel files have no CPU-specific code")
