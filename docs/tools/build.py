"""Create an offline Japanese manual from the same Markdown files used on GitHub."""
import argparse
from base64 import b64encode
from dataclasses import dataclass
from datetime import datetime, timezone
from functools import lru_cache
from html import escape
import os
from pathlib import Path
import re
import shutil
import subprocess

TOOLS = Path(__file__).resolve().parent
DOCS = TOOLS.parent
ROOT = DOCS.parent
REPO = "https://github.com/inculia/ampscribe"
BOOK = "AmpScribe-Guide-ja-1.0.1"
ISSUE = "2026.12.15"
CHAPTERS = sorted(DOCS.glob("[0-9][0-9]-*.md"))
SECTIONS = ("演奏と設定", "技術仕様", "開発と検証")
MARK = ('<svg aria-hidden="true" width="40" height="34" viewBox="0 0 40 34">'
        '<path d="M2 14v6 M8 9v16 M14 2v30 M20 7v20 M26 11v12 M32 6v22 M38 14v6"'
        ' fill="none" stroke="currentColor" stroke-linecap="round" stroke-width="3"/></svg>')


@dataclass(frozen=True)
class Page:
    file: Path
    number: int
    chapter: int
    group: str
    index: int
    title: str
    md: str

    @property
    def slug(self):
        return f"s{self.chapter}{self.index}"

    @property
    def section(self):
        return SECTIONS[0 if self.chapter <= 3 else 1 if self.chapter <= 6 else 2]


def pages():
    items = []
    for ch, path in enumerate(CHAPTERS, 1):
        begin, *parts = re.split(r"^## ", path.read_text(encoding="utf-8"), flags=re.M)
        if not parts or not begin.startswith("# ") or int(path.name[:2]) != ch:
            raise ValueError(f"Missing heading or chapter number in {path}")
        for n, part in enumerate(parts, 1):
            title, md = part.strip().split("\n", 1)
            items.append(Page(path, len(items)+3, ch, begin[2:].strip(), n, title, md))
    return items


@lru_cache(maxsize=None)
def asset(url):
    path = (DOCS / url).resolve()
    if not path.is_relative_to(DOCS / "assets"):
        raise ValueError(url)
    mime = {".png": "png", ".svg": "svg+xml"}[path.suffix]
    return f"data:image/{mime};base64," + b64encode(path.read_bytes()).decode("ascii")


def page_targets(items):
    first = {p.file.name: p.slug for p in items if p.index == 1}
    for p in items:
        anchor = re.sub(r"[^\w -]", "", p.title.lower()).replace(" ", "-")
        first[f"{p.file.name}#{anchor}"] = p.slug
    return first


def resolve(url, first):
    if url in first:
        return "#" + first[url]
    if url.startswith(("https://", "#")):
        return url
    path = (DOCS / url).resolve()
    if not path.exists():
        raise FileNotFoundError(url)
    mode = "tree" if path.is_dir() else "blob"
    return f"{REPO}/{mode}/main/{path.relative_to(ROOT).as_posix()}"


def render(p, first):
    body = subprocess.check_output([
        "pandoc", "-f", "gfm", "-t", "html5", "--no-highlight", "--wrap=none"],
        input=p.md, text=True, encoding="utf-8")
    # Let the browser size the columns to the Japanese text and numerical values.
    body = re.sub(r"<colgroup>.*?</colgroup>", "", body, flags=re.S)
    body = re.sub(r'<h3\b[^>]*>', '<h3>', body)
    body = re.sub(r'<p>(<em>.*?</em>)</p>', r'<p class="caption">\1</p>', body)
    body = re.sub(r'<p>(<img .*?/>)</p>', r'<figure>\1</figure>', body)
    body = re.sub(r'href="([^"]+)"', lambda m: 'href="'+resolve(m[1], first)+'"', body)
    body = re.sub(r'src="([^"]+)"', lambda m: 'src="'+asset(m[1])+'"', body)
    body = body.replace("<table>", f'<div class="table"><table aria-label="{escape(p.title)}">')
    body = body.replace("</table>", "</table></div>")
    return body


def foot(num, total):
    return f"""<footer><a href="#contents">目次に戻る</a>
    <span>AmpScribe　 /　{ISSUE}</span><b>{num:02d}　/　{total:02d}</b></footer>"""


def cover():
    return f"""<section class="sheet cover" id="home" aria-label="表紙">
    <div class="cover-brand"><span>{MARK}AmpScribe</span><time>{ISSUE}</time></div>
    <div class="platform">inculia　 /　 WINDOWS x64　 /　 VST3</div>
    <h1>演奏ガイドと技術仕様</h1>
    <p>録音からアンプの設定を読み取り、自分のギターに合わせる</p>
    <img class="hero" src="{asset('assets/ai-start.png')}" alt="AmpScribe の操作パネル">
    <div class="versions"><div>AmpScribe <b>1.0.1</b></div>
    <div>ギターアンプ <b>11 回路</b></div></div>
    <div class="doors"><a href="#s11">演奏と設定　→</a>
    <a href="#s41">技術仕様　→</a><a href="#s71">開発と検証　→</a></div>
    </section>"""


def navigation(items):
    blocks = []
    for chapter in CHAPTERS:
        head, *rest = [p for p in items if p.file == chapter]
        links = "".join(f'<a href="#{p.slug}"><span>{escape(p.title)}</span>'
                        f'<small>{p.number:02d}</small></a>' for p in [head, *rest])
        blocks.append(f'<div class="group"><b><i>{head.chapter:02d}</i>'
                      f'{escape(head.group)}</b>{links}</div>')
    toc = f"""<section class="sheet" id="contents" aria-label="目次">
    <div class="kicker">AmpScribe <span>使い方　 /　 技術仕様　 /　 開発と検証</span></div>
    <article><h2>目次</h2><div class="index">{"".join(blocks)}</div>
    <p class="hint">見出しを選ぶと該当ページに移動します。実装へのリンクは GitHub のソースを開きます。<br>
    第1〜3章は操作、第4〜6章は アンプと音色推定の技術仕様、第7〜8章は開発と検証を扱います。</p>
    </article>{foot(2, len(items)+2)}</section>"""
    nav = f"""<a class="skip screen" href="#s11">本文へ移動</a>
    <header class="screen"><a href="#home">{MARK}AmpScribe</a>
    <button aria-expanded="false" aria-controls="sidebar" id="menu">目次・検索</button></header>
    <div class="veil screen"></div>
    <aside id="sidebar" class="screen">
    <div class="find"><input type="search" aria-label="本文を検索" placeholder="本文を検索　例  INPUT" id="find">
    <div class="result"><span id="count" role="status"></span><a href="#contents">目次一覧</a></div></div>
    <nav aria-label="章とページ">{"".join(blocks)}</nav>
    </aside>"""
    return nav, toc


def build(out):
    items = pages()
    first = page_targets(items)
    nav, toc = navigation(items)
    sections = []
    for p in items:
        sections.append(f"""<section class="sheet chapter" id="{p.slug}" aria-labelledby="h{p.slug}">
        <div class="kicker"><span><i>{p.chapter:02d}</i>{escape(p.group)}</span>
        <span>{p.section}　/　{p.index:02d}</span></div>
        <article><h2 id="h{p.slug}">{escape(p.title)}</h2>{render(p, first)}</article>
        {foot(p.number, len(items)+2)}</section>""")
    css = (TOOLS / "layout.css").read_text(encoding="utf-8")
    script = (TOOLS / "reader.js").read_text(encoding="utf-8")
    doc = f"""<!doctype html><html lang="ja"><head>
    <meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
    <meta name="color-scheme" content="light"><meta name="referrer" content="no-referrer">
    <title>AmpScribe　演奏ガイドと技術仕様</title>
    <style>{css}</style></head><body>{nav}
    <main>{cover()}{toc}{"".join(sections)}</main>
    <dialog id="zoom" aria-label="図の拡大表示" class="screen">
    <div><button id="enlarge">さらに拡大</button><button id="close">閉じる</button></div>
    <figure><img alt=""></figure></dialog><script>{script}</script></body></html>"""
    out.mkdir(parents=True, exist_ok=True)
    html = out / f"{BOOK}.html"
    html.write_text(doc, encoding="utf-8")
    print(f"{html}   {len(items)+2} pages")
    return html


def stamp_pdf(path):
    """Use the source date for Skia's two PDF metadata times, preserving xref offsets."""
    epoch = os.environ.get("SOURCE_DATE_EPOCH")
    date = (datetime.fromtimestamp(int(epoch), timezone.utc) if epoch
            else datetime.strptime(ISSUE, "%Y.%m.%d").replace(tzinfo=timezone.utc))
    digits = date.strftime("%Y%m%d%H%M%S").encode("ascii")
    data = path.read_bytes()
    info, end, pages = data.partition(b"endobj")
    if end and b"/Producer (Skia/PDF" in info and b"stream" not in info:
        result, count = re.subn(rb"(/(?:CreationDate|ModDate) \(D:)\d{14}(?=\+00'00'\))",
                                lambda m: m[1] + digits, info)
        if count == 2 and len(result) == len(info):
            path.write_bytes(result + end + pages)
            return
    print("Unrecognized PDF metadata layout. Keeping original timestamps.")


def print_pdf(html, browser):
    from playwright.sync_api import sync_playwright
    pdf = html.parent / "pdf" / f"{BOOK}.pdf"
    pdf.parent.mkdir(exist_ok=True)
    with sync_playwright() as pw:
        chrome = pw.chromium.launch(executable_path=browser, headless=True)
        tab = chrome.new_page(locale="ja-JP")
        tab.emulate_media(media="print")
        tab.set_content(html.read_text(encoding="utf-8"))
        tab.evaluate("document.fonts.ready")
        tab.evaluate("Promise.all(Array.from(document.images).filter(i=>i.src).map(i=>i.decode()))")
        gaps = tab.evaluate("""() => Array.from(document.querySelectorAll('.sheet'), s => {
          const content=s.querySelector('article') || s.querySelector('.doors');
          const end=s.querySelector('footer');
          const limit=(end || s).getBoundingClientRect().top;
          const space=(end ? limit : s.getBoundingClientRect().bottom)-content.getBoundingClientRect().bottom;
          return [s.id,Math.floor(space),s.scrollWidth-s.clientWidth];
        })""")
        print("Space above footer (px)", " ".join(f"{s}={n}" for s,n,w in gaps))
        issue = [s for s,n,w in gaps if n<8 or w>1]
        if issue:
            raise RuntimeError("Check page overflow, fonts or CSS: " + ", ".join(issue))
        tab.pdf(path=pdf, prefer_css_page_size=True, print_background=True, outline=True, tagged=True)
        chrome.close()
    stamp_pdf(pdf)
    print(pdf)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--output", type=Path, default=ROOT / "build/docs")
    cli.add_argument("--pdf", action="store_true", help="Print through Chromium")
    cli.add_argument("--browser", default=shutil.which("chromium"), help="Chromium path")
    args = cli.parse_args()
    result = build(args.output.resolve())
    if args.pdf:
        print_pdf(result, args.browser)
