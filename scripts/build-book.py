#!/usr/bin/env python3
"""Build the book: Markdown chapters -> one HTML file -> PDF.

    build-book.py                 diagrams, HTML and PDF
    build-book.py --html          stop after the HTML
    build-book.py --diagrams      only render book/diagrams into book/src/img
    build-book.py --check         check links, images, includes and code fences

Steps
  1. book/src/diagrams/*.dot (Graphviz), *.seq (mkseq.py) and mkillust.py -> book/src/img/*.svg
  2. "<!-- include-code: LANG PATH [FIRST-LAST] -->" lines -> the current file content
  3. pandoc -> HTML; index anchors from book/src/index-terms.txt; index chapter
  4. WeasyPrint -> PDF, with page numbers in the contents and in the index

Needs pandoc, graphviz, weasyprint, python3 and the DejaVu fonts
(see docker/Dockerfile.book).
"""
import argparse
import html
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC, IMG, BUILD = ROOT / "book/src", ROOT / "book/src/img", ROOT / "build"
OUT = ROOT / "book/linux-video-graphics-stack"
INCLUDE = re.compile(r"^<!-- include-code: (\S+) (\S+)(?: (\d+)-(\d+))? -->\s*$", re.M)


def run(*cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def diagrams():
    IMG.mkdir(exist_ok=True)
    for f in sorted((SRC / "diagrams").iterdir()):
        svg = IMG / (f.stem + ".svg")
        if svg.exists() and svg.stat().st_mtime > f.stat().st_mtime:
            continue
        if f.suffix == ".dot":
            run("dot", "-Tsvg", f, "-o", svg)
        elif f.suffix == ".seq":
            svg.write_text(run(sys.executable, ROOT / "scripts/mkseq.py", f, capture_output=True, text=True).stdout)
    run(sys.executable, ROOT / "scripts/mkillust.py", IMG)


def chapters():
    return sorted(SRC.glob("[0-9]*.md"))


def expand(text, name):
    def sub(m):
        lang, path, a, b = m.groups()
        f = ROOT / path
        if not f.is_file():
            sys.exit(f"{name}: cannot include {path}")
        lines = f.read_text().rstrip("\n").split("\n")
        if a:
            lines = lines[int(a) - 1:int(b)]
        body = "\n".join(lines).expandtabs(4)
        return f"**`{path}`**\n\n````{{.{lang} .listing}}\n{body}\n````\n"
    return INCLUDE.sub(sub, text)


def check():
    errors, anchors = [], {}
    for f in chapters():
        text = f.read_text()
        prose = re.sub(r"^(`{3,}|~{3,}).*?^\1", "", text, flags=re.M | re.S)
        anchors[f.name] = set(re.findall(r"\{#([\w-]+)", prose))
        if len(re.findall(r"^`{3,}", text, flags=re.M)) % 2:
            errors.append(f"{f.name}: unbalanced code fence")
        for img in re.findall(r"!\[[^\]]*\]\(([^)\s]+)", prose):
            if not (SRC / img).exists():
                errors.append(f"{f.name}: missing image {img}")
        for m in INCLUDE.finditer(text):
            if not (ROOT / m[2]).is_file():
                errors.append(f"{f.name}: missing include {m[2]}")
        for p in re.findall(r"`((?:examples|lab|scripts|results|docker)/[\w./-]+\.\w+)`", prose):
            if not (ROOT / p).exists():
                errors.append(f"{f.name}: missing file {p}")
    ids = set().union(*anchors.values())
    used = set()
    for f in chapters():
        text = f.read_text()
        used |= set(re.findall(r"img/([\w.-]+)", text))
        for a in re.findall(r"\]\(#([\w-]+)\)", text):
            if a not in ids:
                errors.append(f"{f.name}: unknown anchor #{a}")
    for i in IMG.iterdir():
        if i.name not in used:
            errors.append(f"unused image {i.name}")
    print("\n".join(errors) or "check: ok")
    return not errors


# ------------------------------------------------------------------- index
def load_terms():
    """Each line: "Entry" or "Entry | regex". Sub-entries use "Parent! child"."""
    terms = []
    for ln in (SRC / "index-terms.txt").read_text().splitlines():
        ln = ln.strip()
        if not ln or ln.startswith("#"):
            continue
        entry, _, rx = (p.strip() for p in ln.partition("|"))
        rx = rx or re.escape(entry.split("!")[-1].strip())
        terms.append((entry, re.compile(rf"(?<![\w/-])(?:{rx})(?![\w-])")))
    return terms


def add_index(doc):
    """Anchor the first occurrence of each term in each section, build the index."""
    terms, hits, n = load_terms(), {}, 0
    out, skip, seen, stop = [], 0, set(), False
    for tok in re.split(r"(<[^>]+>)", doc):
        if tok.startswith("<"):
            name = re.match(r"</?(\w+)", tok)
            name = name.group(1) if name else ""
            if name in ("pre", "nav", "header", "style", "script", "svg", "title", "figcaption"):
                skip += -1 if tok.startswith("</") else 1
            if re.match(r"<h[12]\b", tok):
                seen = set()
                stop = stop or 'id="bibliography"' in tok or 'id="glossary"' in tok
            out.append(tok)
            continue
        if skip or stop or not tok.strip():
            out.append(tok)
            continue
        marks = []
        for entry, rx in terms:
            if entry in seen:
                continue
            m = rx.search(html.unescape(tok) if "&" not in tok else tok)
            if m:
                seen.add(entry)
                n += 1
                hits.setdefault(entry, []).append(f"ix{n}")
                marks.append((m.start(), f'<a id="ix{n}"></a>'))
        for pos, a in sorted(marks, reverse=True):
            tok = tok[:pos] + a + tok[pos:]
        out.append(tok)
    missing = [e for e, _ in terms if e not in hits]
    if missing:
        print("index: no occurrence of", ", ".join(missing), file=sys.stderr)

    def refs(entry):
        return "".join(f'<a class="ix" href="#{i}"></a>' for i in hits.get(entry, []))
    tree = {}
    for e in hits:
        parent, _, child = (p.strip() for p in e.partition("!"))
        tree.setdefault(parent, {})[child] = e
    rows, letter = [], ""
    for parent in sorted(tree, key=lambda s: (s.lstrip("/_").lower(), s)):
        first = parent.lstrip("/_")[0].upper()
        first = first if first.isalpha() else "0–9"
        if first != letter:
            letter = first
            rows.append(f'<p class="ixl">{letter}</p>')
        kids = tree[parent]
        rows.append(f'<p class="ix">{html.escape(parent)} {refs(kids.get("", ""))}</p>')
        rows += [f'<p class="ix sub">{html.escape(c)} {refs(kids[c])}</p>' for c in sorted(kids, key=str.lower) if c]
    print(f"index: {len(hits)} entries, {n} references")
    return "".join(out).replace("<p>INDEX-GOES-HERE</p>", '<div class="index">' + "\n".join(rows) + "</div>")


def build(html_only):
    BUILD.mkdir(exist_ok=True)
    md = BUILD / "book.md"
    md.write_text("\n\n".join(expand(f.read_text(), f.name) for f in chapters()))
    hl = "--highlight-style=pygments"
    if "--syntax-highlighting" in run("pandoc", "--help", capture_output=True, text=True).stdout:
        hl = "--syntax-highlighting=pygments"
    page = BUILD / "book.html"
    run("pandoc", md, "--from", "markdown", "--to", "html5", "--standalone",
        "--toc", "--toc-depth=2", "--number-sections", hl, "--metadata-file", SRC / "metadata.yaml", "-o", page)
    text = add_index(page.read_text())
    # WeasyPrint ignores <ol start>: set the counter in CSS.
    text = re.sub(r'<ol start="(\d+)"', lambda m: f'<ol style="counter-reset: list-item {int(m[1]) - 1}" start="{m[1]}"', text)
    css = (ROOT / "book/style.css").read_text()
    text = text.replace("</head>", f"<style>\n{css}\n</style>\n</head>", 1)
    page.write_text(text.replace('src="img/', f'src="{IMG.as_uri()}/'))
    if html_only:
        print(page)
        return
    run("weasyprint", "--quiet", page, f"{OUT}.pdf")
    print(f"{OUT}.pdf")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for o in ("html", "diagrams", "check"):
        ap.add_argument("--" + o, action="store_true")
    a = ap.parse_args()
    diagrams()
    if a.diagrams:
        return 0
    if not check():
        return 1
    if not a.check:
        build(a.html)
    return 0


if __name__ == "__main__":
    sys.exit(main())
