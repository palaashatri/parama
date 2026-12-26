#!/usr/bin/env python3
"""Runs check_docs.py on small documentation trees it must pass or fail."""
import pathlib
import shutil
import subprocess
import sys
import tempfile

CHECKER = pathlib.Path(__file__).with_name('check_docs.py')
bad = []


def case(what, ok, page='', index='[Security](security.md)', security='# Security\n', linked_out=None,
         alias=False, loop=False, far_docs=False):
    """One tree: docs/page.md holds `page`, the index lists it and `index`."""
    with tempfile.TemporaryDirectory() as tree, tempfile.TemporaryDirectory() as outside:
        root = pathlib.Path(tree)
        for name in ('tools/tests', 'docs'):
            (root / name).mkdir(parents=True)
        shutil.copy(CHECKER, root / 'tools/tests')
        for name, text in (('README.md', '# R\n'), ('AGENTS.md', '# A\n'), ('docs/page.md', page),
                           ('docs/security.md', security),
                           ('docs/README.md', f'[Page](page.md)\n\n{index}\n')):
            (root / name).write_text(text.replace('{tree}', root.name), encoding='utf-8')
        if alias:  # docs/again is a second way to the same pages.
            (root / 'docs/again').symlink_to(root / 'docs')
        if loop:  # A page that is a link to itself.
            (root / 'docs/self.md').symlink_to(root / 'docs/self.md')
        if far_docs:  # The whole docs folder lives elsewhere.
            (root / 'docs').rename(pathlib.Path(outside) / 'docs')
            (root / 'docs').symlink_to(pathlib.Path(outside) / 'docs')
        if linked_out is not None:  # README.md becomes a link to a file outside the tree.
            (pathlib.Path(outside) / 'R.md').write_text(linked_out, encoding='utf-8')
            (root / 'README.md').unlink()
            (root / 'README.md').symlink_to(pathlib.Path(outside) / 'R.md')
        run = subprocess.run([sys.executable, str(root / 'tools/tests/check_docs.py')],
                             capture_output=True, text=True)
        # A crash also exits 1, so a failure must be the checker's own verdict.
        crashed = 'Traceback' in run.stderr
        if run.returncode != (0 if ok else 1) or crashed or (not ok and '[DOCS][FAIL]' not in run.stderr):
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
case('comment delimiters in code hide nothing', False, 'Use `<!--` to open.\n[a](missing.md)\nUse `-->` to close.\n')
case('a code span does not join its neighbours', True, '[a]`literal`(missing.md)\n')
case('a link with a code label', False, '[`a`](missing.md)\n')
case('the first definition of a label wins', False, '[a][g]\n\n[g]: missing.md\n[g]: security.md\n')
case('an underlined heading', True, '[a](security.md#setup)\n[b](security.md#more)\n',
     security='Setup\n=====\n\nMore\n----\n')
linked = '# Security\n## [Guide](page.md) to `boot`\n'
case('a heading anchor uses the text of its link', True, '[a](security.md#guide-to-boot)\n', security=linked)
case('and not the address of its link', False, '[a](security.md#guidepagemd-to-boot)\n', security=linked)
case('a link in an indented code block', True, 'x\n\n    [a](missing.md)\n')
case('a broken image', False, '![a](missing.png)\n')
case('a link in a table', False, '| a |\n|---|\n| [a](missing.md) |\n')
case('a link out of the repository', False, '[a](../../../../../../etc/hostname)\n')
case('an address with a capital scheme', True, '[a](HTTPS://example.com/x)\n')
case('an encoded # is part of the file name', False, '[a](security.md%23security)\n')
case('an encoded space in a file name', True, '[a](/docs/security%2Emd)\n')
case('an encoded anchor', True, '[a](security.md#%73ecurity)\n')
case('an empty link', True, '[a]()\n![b]()\n')
case('a page that is a link out of the repository', False, linked_out='# R\n\n[a](#r)\n')
case('a way out of the repository and back in', False, '[a](../../{tree}/docs/security.md)\n')
case('a way through a symbolic link', False, '[a](again/security.md)\n', alias=True)
case('up and down again inside the repository', True, '[a](../docs/security.md)\n')
case('a page that is a link to itself', False, loop=True)
case('a docs folder that is a link out of the repository', False, far_docs=True)

for line in bad:
    print(f'[DOCS-TEST][FAIL] {line}', file=sys.stderr)
if bad:
    sys.exit(1)
print('[DOCS-TEST][PASS] the documentation check passes and fails what it should')
