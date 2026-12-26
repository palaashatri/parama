#!/usr/bin/env python3
"""Fails unless each job that boots uploads the files of a run of its own CPU;
each run has a folder of its own. Usage: check_uploads.py <workflow>..."""
import pathlib
import re
import sys

# Named here, not read from the workflows: a step that is removed or points at
# the other CPU must not change what is expected of it.
REQUIRED = {
    ("ci.yml", "build-and-boot"): "qemu",
    ("ci.yml", "build-and-boot-arm64"): "qemu-arm64",
    ("nightly.yml", "nightly"): "qemu",
}


def covers(pattern: str, path: str) -> bool:
    parts = re.split(r"(\*\*/|\*)", pattern)
    regex = "".join({"**/": "(?:.*/)?", "*": "[^/]*"}.get(part, re.escape(part)) for part in parts)
    return re.fullmatch(regex, path) is not None


def job_text(workflow: str, job: str) -> str:
    """The lines of one job, or nothing if there is no such job."""
    found = re.search(rf"^  {re.escape(job)}:\n((?:(?:    .*)?\n)+)", workflow, re.M)
    return found[1] if found else ""


files = {pathlib.Path(name).name: pathlib.Path(name) for name in sys.argv[1:]}
bad = []
for (name, job), report in REQUIRED.items():
    text = job_text(files[name].read_text(), job) if name in files else ""
    # Only the paths of a step that uploads count: the same block elsewhere keeps nothing.
    uploading = [step for step in re.split(r"^(?= {6}- )", text, flags=re.M)
                 if re.search(r"^[ -]+uses: actions/upload-artifact@", step, re.M)]
    patterns = [p for step in uploading
                for block in re.findall(r"^( +)path: \|\n((?:\1 +.*\n)+)", step, re.M)
                for p in block[1].split()]
    for tail in ("default/run-01.com1.log", "default/run-01.png", "summary.txt"):
        path = f"build/qa/{report}/20260101T000000Z.abc123/{tail}"
        if not any(covers(p, path) for p in patterns):
            bad.append(f"{name}, job {job}: nothing uploads {path}")
if bad:
    print("\n".join(f"[QA-REPORT][FAIL] {line}" for line in bad), file=sys.stderr)
    sys.exit(1)
