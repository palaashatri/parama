#!/usr/bin/env python3
"""Fails unless every workflow step that uploads boot reports picks up the files
of a run, each of which has a folder of its own. Usage: check_uploads.py <workflow>..."""
import pathlib
import re
import sys


def covers(pattern: str, path: str) -> bool:
    parts = re.split(r"(\*\*/|\*)", pattern)
    regex = "".join({"**/": "(?:.*/)?", "*": "[^/]*"}.get(part, re.escape(part)) for part in parts)
    return re.fullmatch(regex, path) is not None


bad, steps = [], 0
for name in sys.argv[1:]:
    for block in re.findall(r"^( +)path: \|\n((?:\1 +.*\n)+)", pathlib.Path(name).read_text(), re.M):
        patterns = block[1].split()
        if not any(p.startswith("build/qa/") for p in patterns):
            continue
        steps += 1
        report = "qemu-arm64" if any("qemu-arm64" in p for p in patterns) else "qemu"
        for tail in ("default/run-01.com1.log", "default/run-01.png", "summary.txt"):
            path = f"build/qa/{report}/20260101T000000Z.abc123/{tail}"
            if not any(covers(p, path) for p in patterns):
                bad.append(f"{name}: nothing uploads {path}")
if bad or not steps:
    print("\n".join(f"[QA-REPORT][FAIL] {line}" for line in bad or ["no workflow uploads a report"]),
          file=sys.stderr)
    sys.exit(1)
