#!/usr/bin/env python3
"""Checks that the PC build is secure by default.

Usage: check_hardening.py BUILD_FOLDER

Reads the compiler commands CMake recorded and every program it linked, and
proves that a warning stops the build."""
import json
import platform
import shlex
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

build = Path(sys.argv[1])
commands = json.loads((build / 'compile_commands.json').read_text())
assert commands, 'no compiler commands recorded'
arm = platform.machine() in ('aarch64', 'arm64')
wanted = ['-Werror', '-fstack-protector-strong', '-fstack-clash-protection', '-ftrivial-auto-var-init=zero',
          '-D_FORTIFY_SOURCE=3', '-D_GLIBCXX_ASSERTIONS', '-fPIE',
          '-mbranch-protection=standard' if arm else '-fcf-protection=full']
for entry in commands:
    words = shlex.split(entry['command'])
    for flag in wanted:
        assert flag in words or (flag == '-fPIE' and '-fPIC' in words), f'{entry["file"]}: built without {flag}'
    assert not any(w.startswith(('-Wno-error', '-fno-stack-protector')) for w in words), f'{entry["file"]}: a protection is switched off'

# A warning must stop the build: compile one, the way the project compiles.
words = shlex.split(commands[0]['command'])
with tempfile.TemporaryDirectory() as folder:
    source = Path(folder) / 'warns.cpp'
    source.write_text('int f() { int unused = 0; return 1; }\n')
    out = words.index('-o')
    words[out + 1] = str(Path(folder) / 'warns.o')
    words[words.index('-c') + 1] = str(source)
    result = subprocess.run(words, cwd=commands[0]['directory'], capture_output=True, text=True)
    assert result.returncode != 0 and 'unused' in result.stderr, 'a warning did not stop the build'

programs = [p for p in build.iterdir() if p.is_file() and (p.name.endswith('-test') or p.name == 'parama-preview')]
assert programs, 'no programs built'
for program in programs:
    data = program.read_bytes()
    assert data[:6] == b'\x7fELF\x02\x01', f'{program}: not a 64-bit ELF'
    assert struct.unpack_from('<H', data, 16)[0] == 3, f'{program}: not position independent'
    phoff = struct.unpack_from('<Q', data, 32)[0]
    phentsize, phnum = struct.unpack_from('<HH', data, 54)
    stack = relro = False
    dynamic = None
    for i in range(phnum):
        kind, flags, offset, _, _, size = struct.unpack_from('<IIQQQQ', data, phoff + i * phentsize)
        if kind == 1:
            assert not (flags & 1 and flags & 2), f'{program}: a segment is writable and executable'
        elif kind == 0x6474E551:
            stack = True
            assert not flags & 1, f'{program}: the stack is executable'
        elif kind == 0x6474E552:
            relro = True
        elif kind == 2:
            dynamic = (offset, size)
    assert stack, f'{program}: does not say the stack is not executable'
    assert relro and dynamic, f'{program}: no read-only relocations'
    now = False
    for offset in range(dynamic[0], dynamic[0] + dynamic[1], 16):
        tag, value = struct.unpack_from('<QQ', data, offset)
        if tag == 0:
            break
        now |= (tag == 30 and bool(value & 8)) or (tag == 0x6FFFFFFB and bool(value & 1)) or tag == 24
    assert now, f'{program}: symbols are not all bound at start'
    assert b'__stack_chk_fail' in data, f'{program}: no stack protector'
print(f'[HARDENING][PASS] {build}: {len(commands)} sources, {len(programs)} programs')
