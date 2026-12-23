#!/usr/bin/env python3
"""Check the documentation: every relative link and anchor resolves, every docs
page is listed in docs/README.md, and AGENTS.md stays a short instruction file."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PAGES = [ROOT / 'README.md', ROOT / 'AGENTS.md', *sorted((ROOT / 'docs').glob('*.md'))]
problems = []


def prose(path):
    return re.sub(r'(?ms)^```.*?^```', '', path.read_text(encoding='utf-8'))


def anchors(path):
    found = set()
    for heading in re.findall(r'(?m)^#+ (.+)$', prose(path)):
        slug = re.sub(r'[^\w\s-]', '', heading.lower()).strip()
        found.add(re.sub(r'\s', '-', slug))
    return found


for page in PAGES:
    for target in re.findall(r'\]\(([^)\s]+)\)', prose(page)):
        if re.match(r'[a-z]+:', target):
            continue
        name, _, anchor = target.partition('#')
        linked = (page.parent / name).resolve() if name else page
        if not linked.exists():
            problems.append(f'{page.relative_to(ROOT)}: broken link {target}')
        elif anchor and anchor not in anchors(linked):
            problems.append(f'{page.relative_to(ROOT)}: no heading for {target}')

index = (ROOT / 'docs/README.md').read_text(encoding='utf-8')
for page in (ROOT / 'docs').glob('*.md'):
    if page.name != 'README.md' and f']({page.name})' not in index:
        problems.append(f'docs/README.md does not list {page.name}')
length = len((ROOT / 'AGENTS.md').read_text(encoding='utf-8').splitlines())
if length > 200:
    problems.append(f'AGENTS.md has {length} lines; move design text to docs/ (limit 200)')

for problem in problems:
    print(f'[DOCS][FAIL] {problem}', file=sys.stderr)
if problems:
    sys.exit(1)
print(f'[DOCS][PASS] {len(PAGES)} pages: links, index and AGENTS.md length')
