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
    """The page without what Markdown does not render: fenced blocks and comments."""
    kept, fence = [], ''
    for line in path.read_text(encoding='utf-8').splitlines():
        mark = re.match(r' {0,3}(`{3,}|~{3,})(.*)$', line)
        if not fence:
            if mark and not (mark[1][0] == '`' and '`' in mark[2]):
                fence = mark[1]
            else:
                kept.append(line)
        # Only the same character, at least as many and nothing after, closes it.
        elif mark and mark[1].startswith(fence) and not mark[2].strip():
            fence = ''
    return re.sub(r'(?s)<!--.*?-->', '', '\n'.join(kept))


def links(path):
    """The destinations of a page's links: all that are written, and those that show."""
    text = re.sub(r'(?<!`)(`+)(?!`)(?:(?!\n\n).)+?(?<!`)\1(?!`)', '', prose(path), flags=re.S)
    title = r'(?:\s+(?:"[^"]*"|\'[^\']*\'|\([^)]*\)))?'
    inline = re.findall(r'\]\(\s*(<[^>\n]*>|[^)\s]+)' + title + r'\s*\)', text)
    definition = r'(?m)^ {0,3}\[([^\]\n]+)\]:[ \t]*(<[^>\n]*>|\S+).*$'
    defined = {label.lower(): target for label, target in re.findall(definition, text)}
    body = re.sub(definition, '', text)
    used = [(second or first).lower() for first, second in re.findall(r'\[([^\]]+)\]\[([^\]]*)\]', body)]
    used += [label.lower() for label in re.findall(r'\[([^\]]+)\](?![\[(])', body)]
    written = [t.strip('<>') for t in inline + list(defined.values())]
    shown = [t.strip('<>') for t in inline + [defined[u] for u in used if u in defined]]
    return written, shown


def resolve(page, name):
    """A leading slash means the top of the repository, not of this machine."""
    if not name:
        return page
    return (ROOT / name.lstrip('/') if name.startswith('/') else page.parent / name).resolve()


def anchors(path):
    """The anchors GitHub gives the headings: a repeat gets -1, -2 and so on."""
    found = set()
    for heading in re.findall(r'(?m)^#+ (.+)$', prose(path)):
        base = re.sub(r'\s', '-', re.sub(r'[^\w\s-]', '', heading.lower()).strip())
        slug, number = base, 0
        while slug in found:
            number += 1
            slug = f'{base}-{number}'
        found.add(slug)
    return found


for page in PAGES:
    for target in links(page)[0]:
        if re.match(r'[a-z]+:', target):
            continue
        name, _, anchor = target.partition('#')
        linked = resolve(page, name)
        if not linked.exists():
            problems.append(f'{page.relative_to(ROOT)}: broken link {target}')
        elif anchor and anchor not in anchors(linked):
            problems.append(f'{page.relative_to(ROOT)}: no heading for {target}')

index = ROOT / 'docs/README.md'
listed = {resolve(index, t.partition('#')[0]) for t in links(index)[1] if not re.match(r'[a-z]+:', t)}
for page in (ROOT / 'docs').glob('*.md'):
    if page.name != 'README.md' and page.resolve() not in listed:
        problems.append(f'docs/README.md does not list {page.name}')
length = len((ROOT / 'AGENTS.md').read_text(encoding='utf-8').splitlines())
if length > 200:
    problems.append(f'AGENTS.md has {length} lines; move design text to docs/ (limit 200)')

for problem in problems:
    print(f'[DOCS][FAIL] {problem}', file=sys.stderr)
if problems:
    sys.exit(1)
print(f'[DOCS][PASS] {len(PAGES)} pages: links, index and AGENTS.md length')
