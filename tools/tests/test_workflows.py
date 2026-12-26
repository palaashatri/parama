#!/usr/bin/env python3
"""The workflows must still produce boot evidence when a host check fails. CI
must run the documentation check; publishing the nightly ISO does not wait on it."""
import pathlib
import re
import sys

FLOWS = pathlib.Path(__file__).resolve().parents[2] / '.github/workflows'
# Matched whole: any extra term, such as success(), can skip the gate.
BOOT_IF = {
    'ci.yml': "if: ${{ !cancelled() && steps.build.outcome == 'success' }}",
    'nightly.yml': "if: ${{ !cancelled() && steps.gate.outputs.build == 'true' && steps.build.outcome == 'success' }}",
}


def problems(flow, text):
    found = []
    steps = re.split(r'(?m)^      - ', text)
    boots = [s for s in steps if 'run_qemu_qa.sh' in s]
    if not boots:
        found.append(f'{flow}: no boot gate step')
    for step in boots:
        conditions = [line.strip() for line in step.splitlines() if line.strip().startswith('if:')]
        if 'check.sh' in step or conditions != [BOOT_IF[flow]]:
            found.append(f'{flow}: the boot gate can be skipped when a host check fails')
    if sum('id: build' in s for s in steps) != len(boots):
        found.append(f'{flow}: every boot gate needs a build step with `id: build`')
    skips = len(re.findall(r'(?m)^ +PARAMA_SKIP_REPO_CHECKS: 1$', text))
    if flow == 'ci.yml' and (skips or text.count('python3-markdown-it') != len(boots)):
        found.append(f'{flow}: every job must run the documentation check, with python3-markdown-it')
    if flow == 'nightly.yml' and skips != 1:
        found.append(f'{flow}: documentation and workflow checks must not hold back the nightly ISO')
    return found


bad = []
for flow in BOOT_IF:
    text = (FLOWS / flow).read_text(encoding='utf-8')
    bad += problems(flow, text)
    # The check must notice a condition that needs the earlier steps to pass.
    if not problems(flow, text.replace('!cancelled() && ', '!cancelled() && success() && ')):
        bad.append(f'{flow}: success() in the boot condition goes unnoticed')

# Those two checks run last, so their failure hides no result, and only they are skipped.
script = (FLOWS.parents[1] / 'tools/scripts/check.sh').read_text(encoding='utf-8')
kernel, skipped, block = script.partition('if [[ "${PARAMA_SKIP_REPO_CHECKS:-}" != 1 ]]; then\n')
if not skipped or 'check_elf.py' not in kernel or 'check_elf.py' in block or any(
        name not in block or name in kernel for name in ('check_docs.py', 'test_check_docs.py', 'test_workflows.py')):
    bad.append('check.sh: documentation and workflow checks must come after the kernel checks')

for line in bad:
    print(f'[CI-TEST][FAIL] {line}', file=sys.stderr)
if bad:
    sys.exit(1)
print('[CI-TEST][PASS] boot evidence survives a failed host check')
