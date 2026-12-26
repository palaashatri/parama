#!/usr/bin/env python3
"""The workflows must install what check.sh imports, and must still produce boot
evidence when a host check (the documentation one included) fails."""
import pathlib
import re
import sys

FLOWS = pathlib.Path(__file__).resolve().parents[2] / '.github/workflows'
bad = []
for flow in ('ci.yml', 'nightly.yml'):
    text = (FLOWS / flow).read_text(encoding='utf-8')
    steps = re.split(r'(?m)^      - ', text)
    boots = [s for s in steps if 'run_qemu_qa.sh' in s]
    if not boots:
        bad.append(f'{flow}: no boot gate step')
    for step in boots:
        condition = next((line for line in step.splitlines() if line.strip().startswith('if:')), '')
        if 'check.sh' in step or '!cancelled()' not in condition or "steps.build.outcome == 'success'" not in condition:
            bad.append(f'{flow}: the boot gate is skipped when a host check fails')
    if sum('id: build' in s for s in steps) != len(boots):
        bad.append(f'{flow}: every boot gate needs a build step with `id: build`')
    if text.count('python3-markdown-it') != len(boots):
        bad.append(f'{flow}: a job runs check.sh without python3-markdown-it')

for line in bad:
    print(f'[CI-TEST][FAIL] {line}', file=sys.stderr)
if bad:
    sys.exit(1)
print('[CI-TEST][PASS] boot evidence survives a failed host check')
