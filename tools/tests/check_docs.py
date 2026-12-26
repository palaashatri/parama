#!/usr/bin/env python3
"""Check the documentation: every relative link and anchor resolves, every docs
page is listed in docs/README.md, and AGENTS.md stays a short instruction file."""
import re
import sys
from pathlib import Path
from urllib.parse import unquote

try:
    from markdown_it import MarkdownIt
except ImportError:
    sys.exit('[DOCS][FAIL] needs the Markdown parser: sudo apt-get install python3-markdown-it')

ROOT = Path(__file__).resolve().parents[2]

def refuse_link(path):
    """A path reached through a symbolic link is not ours to read, or even to list."""
    if path.is_symlink():
        sys.exit(f'[DOCS][FAIL] {path.relative_to(ROOT)} is reached through a symbolic link')


refuse_link(ROOT / 'docs')
PAGES = [ROOT / 'README.md', ROOT / 'AGENTS.md', *sorted((ROOT / 'docs').glob('*.md'))]
problems = []


def parse(path):
    """The page as CommonMark reads it (with GitHub's tables), and its definitions."""
    env = {}
    tokens = MarkdownIt('commonmark').enable('table').parse(path.read_text(encoding='utf-8'), env)
    return tokens, env.get('references', {})


def links(path):
    """The destinations of a page's links: all that are written, and those that show."""
    tokens, references = parse(path)
    # Kept encoded: an encoded '#' or ':' belongs to the name, not to the address.
    shown = [child.attrGet('href' if child.type == 'link_open' else 'src') or ''
             for token in tokens if token.type == 'inline'
             for child in token.children if child.type in ('link_open', 'image')]
    # A definition nothing uses renders as nothing, but must still point somewhere.
    return shown + [r['href'] for r in references.values()], shown


def resolve(page, name):
    """Where a link leads; a leading slash means the top of the repository. None if the
    way there leaves the checkout or passes a symbolic link: the answer would then
    depend on the machine."""
    if not name:
        return page
    way = [] if name.startswith('/') else list(page.parent.relative_to(ROOT).parts)
    for part in Path(name.lstrip('/')).parts:
        if part == '..':
            if not way:
                return None
            way.pop()
        else:
            way.append(part)
            if ROOT.joinpath(*way).is_symlink():
                return None
    return ROOT.joinpath(*way)


def external(target):
    return re.match(r'[A-Za-z][A-Za-z0-9+.-]*:', target)


def anchors(path):
    """The anchors GitHub gives the headings: a repeat gets -1, -2 and so on."""
    found, tokens = set(), parse(path)[0]
    for number, token in enumerate(tokens):
        if token.type != 'heading_open':
            continue
        heading = ''.join(c.content for c in tokens[number + 1].children
                          if c.type in ('text', 'code_inline'))
        base = re.sub(r'\s', '-', re.sub(r'[^\w\s-]', '', heading.lower()).strip())
        slug, repeat = base, 0
        while slug in found:
            repeat += 1
            slug = f'{base}-{repeat}'
        found.add(slug)
    return found


# Before any page is read.
for page in PAGES:
    refuse_link(page)

for page in PAGES:
    for target in links(page)[0]:
        if external(target):
            continue
        name, anchor = (unquote(part) for part in target.partition('#')[::2])
        linked = resolve(page, name)
        # Only the checkout decides the result, not what else this machine holds.
        if linked is None:
            problems.append(f'{page.relative_to(ROOT)}: link leaves the repository or passes a symlink: {target}')
        elif not linked.exists():
            problems.append(f'{page.relative_to(ROOT)}: broken link {target}')
        elif anchor and anchor not in anchors(linked):
            problems.append(f'{page.relative_to(ROOT)}: no heading for {target}')

index = ROOT / 'docs/README.md'
listed = {resolve(index, unquote(t.partition('#')[0])) for t in links(index)[1] if not external(t)}
for page in (ROOT / 'docs').glob('*.md'):
    if page.name != 'README.md' and page not in listed:
        problems.append(f'docs/README.md does not list {page.name}')
length = len((ROOT / 'AGENTS.md').read_text(encoding='utf-8').splitlines())
if length > 200:
    problems.append(f'AGENTS.md has {length} lines; move design text to docs/ (limit 200)')

for problem in problems:
    print(f'[DOCS][FAIL] {problem}', file=sys.stderr)
if problems:
    sys.exit(1)
print(f'[DOCS][PASS] {len(PAGES)} pages: links, index and AGENTS.md length')
