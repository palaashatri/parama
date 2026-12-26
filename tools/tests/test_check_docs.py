#!/usr/bin/env python3
"""Runs check_docs.py on small documentation trees it must pass or fail."""
import pathlib
import shutil
import subprocess
import sys
import tempfile

CHECKER = pathlib.Path(__file__).with_name('check_docs.py')
bad = []


def case(what, ok, page='', index='[Security](security.md)', security='# Security\n'):
    """One tree: docs/page.md holds `page`, the index lists it and `index`."""
    with tempfile.TemporaryDirectory() as tree:
        root = pathlib.Path(tree)
        for name in ('tools/tests', 'docs'):
            (root / name).mkdir(parents=True)
        shutil.copy(CHECKER, root / 'tools/tests')
        for name, text in (('README.md', '# R\n'), ('AGENTS.md', '# A\n'), ('docs/page.md', page),
                           ('docs/security.md', security),
                           ('docs/README.md', f'[Page](page.md)\n\n{index}\n')):
            (root / name).write_text(text, encoding='utf-8')
        run = subprocess.run([sys.executable, str(root / 'tools/tests/check_docs.py')],
                             capture_output=True, text=True)
        if (run.returncode == 0) != ok:
            bad.append(f'{what}: expected {"a pass" if ok else "a failure"}\n{run.stderr}')


case('a link from the repository root', True, '[a](/AGENTS.md)\n')
case('a broken link from the repository root', False, '[a](/MISSING.md)\n')
case('an index link written ./', True, index='[s](./security.md)')
case('an index link with a title', True, index='[s](security.md "Security")')
case('an index link by reference', True, index='[s][sec]\n\n[sec]: security.md')
case('an index link only in a comment', False, index='<!-- [s](security.md) -->')
case('an index link only in code', False, index='`[s](security.md)`')
case('a definition the index never uses', False, index='[sec]: security.md')
two = '# Security\n## Setup\n## Setup\n'
case('the second of two equal headings', True, '[a](security.md#setup-1)\n', security=two)
case('a third that is not there', False, '[a](security.md#setup-2)\n', security=two)
case('a shorter fence inside a longer one', True, '````\n```\n[a](missing.md)\n```\n````\n')
case('a tilde fence', True, '~~~\n[a](missing.md)\n~~~\n')
case('a broken link after a fence closes', False, '````\n```\n````\n[a](missing.md)\n')
case('a broken link with a title', False, '[a](missing.md "Guide")\n')
case('a broken reference link', False, '[a][g]\n\n[g]: missing.md\n')
case('a good reference link', True, '[a][g]\n\n[g]: security.md "Guide"\n')

for line in bad:
    print(f'[DOCS-TEST][FAIL] {line}', file=sys.stderr)
if bad:
    sys.exit(1)
print('[DOCS-TEST][PASS] the documentation check passes and fails what it should')
