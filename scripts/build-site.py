# <lang>
# <zh-CN>静态站点生成器：读 site/manifest.json（路径单一来源）与
# docs/*.md 正文，生成 site/dist/<lang>/*.html。只用 Python 标准库，
# 不引入 npm 包或文档生成器（ADR-0007）。
# 设计依据：ADR-0006 分语言文档、ADR-0007 无生成器、W-hid-P11 规划。</zh-CN>
# <en>Static site generator using only the Python standard library.
# Design reference: ADR-0006, ADR-0007, W-hid-P11.</en>
# </lang>
"""Generate the HIA-Dir static site from manifest.json and docs/*.md."""

import html
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SITE = REPO / "site"
DIST = SITE / "dist"
MANIFEST = SITE / "manifest.json"
TRANSLATIONS = SITE / "_translations"


def inline(text: str) -> str:
    """Convert inline markdown to HTML (code, bold, links)."""
    result = html.escape(text)
    result = re.sub(r"`([^`]+)`", r"<code>\1</code>", result)
    result = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", result)
    result = re.sub(
        r"\[([^\]]+)\]\(([^)]+)\)",
        lambda m: f'<a href="{html.escape(m.group(2))}">{m.group(1)}</a>',
        result,
    )
    return result


def markdown_to_html(md: str) -> str:
    """Minimal markdown converter: headings, tables, lists, code blocks, paragraphs."""
    lines = md.split("\n")
    out = []
    i = 0
    in_code = False
    code_lines = []

    while i < len(lines):
        line = lines[i]

        if line.startswith("```"):
            if in_code:
                out.append("<pre><code>" + html.escape("\n".join(code_lines)) + "</code></pre>")
                code_lines = []
                in_code = False
            else:
                in_code = True
            i += 1
            continue

        if in_code:
            code_lines.append(line)
            i += 1
            continue

        if not line.strip():
            i += 1
            continue

        # Heading
        heading = re.match(r"^(#{1,6})\s+(.*)$", line)
        if heading:
            level = len(heading.group(1))
            out.append(f"<h{level}>{inline(heading.group(2))}</h{level}>")
            i += 1
            continue

        # Table: header row + separator + body rows
        if "|" in line and i + 1 < len(lines) and re.match(r"^\|?[\s:|-]+\|", lines[i + 1]):
            header_cells = [c.strip() for c in line.strip().strip("|").split("|")]
            out.append("<table><thead><tr>" +
                       "".join(f"<th>{inline(c)}</th>" for c in header_cells) +
                       "</tr></thead><tbody>")
            i += 2
            while i < len(lines) and "|" in lines[i] and lines[i].strip():
                cells = [c.strip() for c in lines[i].strip().strip("|").split("|")]
                out.append("<tr>" + "".join(f"<td>{inline(c)}</td>" for c in cells) + "</tr>")
                i += 1
            out.append("</tbody></table>")
            continue

        # Unordered list
        if line.startswith("- "):
            items = []
            while i < len(lines) and lines[i].startswith("- "):
                items.append(f"<li>{inline(lines[i][2:])}</li>")
                i += 1
            out.append("<ul>" + "".join(items) + "</ul>")
            continue

        # Numbered list
        if re.match(r"^\d+\.\s+", line):
            items = []
            while i < len(lines) and re.match(r"^\d+\.\s+", lines[i]):
                items.append(f"<li>{inline(re.sub(r'^\d+\.\s+', '', lines[i]))}</li>")
                i += 1
            out.append("<ol>" + "".join(items) + "</ol>")
            continue

        # Blockquote
        if line.startswith("> "):
            out.append(f"<blockquote>{inline(line[2:])}</blockquote>")
            i += 1
            continue

        # Paragraph: join consecutive plain lines
        paragraph = [line.strip()]
        i += 1
        while i < len(lines) and lines[i].strip() and not re.match(
            r"^(#{1,6}\s|```|- |\d+\.\s|> |\|)", lines[i]
        ):
            paragraph.append(lines[i].strip())
            i += 1
        out.append("<p>" + inline(" ".join(paragraph)) + "</p>")

    return "\n".join(out)


def load_json(path: Path):
    with path.open(encoding="utf-8") as f:
        return json.load(f)


def build_page(page, lang, manifest, strings, pages):
    title = page["title"].get(lang, page["title"][manifest["default_language"]])
    nav = "\n".join(
        f'<a href="{p["output"]}"{" class=active" if p["id"] == page["id"] else ""}>'
        f'{html.escape(p["title"].get(lang, p["title"][manifest["default_language"]]))}</a>'
        for p in pages
    )

    source_path = page.get("source")
    if source_path:
        md_path = REPO / source_path
        if md_path.exists():
            content = markdown_to_html(md_path.read_text(encoding="utf-8"))
        else:
            content = f"<p>Source not found: {html.escape(source_path)}</p>"
        if lang == "en":
            content = (
                '<div class="notice">' + html.escape(strings["translation_pending"]) +
                "</div>\n" + content
            )
    else:
        content = (
            f'<h1>{html.escape(strings["site_name"])}</h1>'
            f'<p class="tagline">{html.escape(strings["tagline"])}</p>'
            "<p>HIA-Dir is a multi-pane file manager with configurable layouts "
            "(1/2/4/8/16 panes), per-pane state, batch file operations and "
            "instant filtering. Chinese-first bilingual project.</p>"
            f'<p><a href="usage.html">{html.escape(strings["nav_label"])}</a></p>'
        )

    edit_link = ""
    if source_path:
        edit_link = (
            f'<a href="https://github.com/mandolin/HIA-Dir-Win/blob/main/{source_path}">'
            f'{html.escape(strings["edit_link"])}</a>'
        )

    # 页面位于 dist/<lang>/，跨语言链接必须先回到 dist 根，
    # 否则会解析成 dist/<lang>/<lang>/... 导致 404。
    lang_switch = "\n".join(
        f'<a href="../{l}/{page["output"]}"{" class=active" if l == lang else ""}>{l}</a>'
        for l in manifest["languages"]
    )

    doc = f"""<!DOCTYPE html>
<html lang="{lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)} · {html.escape(strings['site_name'])}</title>
<style>
:root {{ color-scheme: light; --bg:#f8fafc; --fg:#0f172a; --muted:#64748b;
        --line:#e2e8f0; --accent:#0d9488; --notice:#fef3c7; }}
body {{ margin:0; font:15px/1.6 "Segoe UI","Microsoft YaHei",sans-serif;
        background:var(--bg); color:var(--fg); }}
header {{ background:#fff; border-bottom:1px solid var(--line); padding:14px 24px; }}
header h1 {{ margin:0; font-size:20px; }}
nav a, .langs a {{ margin:0 10px 0 0; color:var(--accent); text-decoration:none; }}
nav a.active, .langs a.active {{ font-weight:600; border-bottom:2px solid var(--accent); }}
main {{ max-width:960px; margin:24px auto; padding:0 20px; }}
.tagline {{ color:var(--muted); font-size:17px; }}
.notice {{ background:var(--notice); border-left:4px solid #d97706;
           padding:10px 14px; margin:16px 0; }}
table {{ border-collapse:collapse; width:100%; margin:14px 0; }}
th,td {{ border:1px solid var(--line); padding:6px 10px; text-align:left; }}
th {{ background:#f1f5f9; }}
pre {{ background:#0f172a; color:#e2e8f0; padding:14px; overflow:auto; border-radius:6px; }}
code {{ font-family:Consolas,monospace; }}
blockquote {{ border-left:4px solid var(--line); margin:12px 0; padding:4px 14px; color:var(--muted); }}
footer {{ border-top:1px solid var(--line); margin-top:40px; padding:16px 24px;
          color:var(--muted); font-size:13px; }}
</style>
</head>
<body>
<header>
  <h1>{html.escape(strings['site_name'])}</h1>
  <nav>{nav}</nav>
  <div class="langs">{html.escape(strings['language_label'])}: {lang_switch}</div>
</header>
<main>
{content}
<hr>
<p>{edit_link} <small>{html.escape(strings['generated_note'])}</small></p>
</main>
<footer>{html.escape(strings['footer'])}</footer>
</body>
</html>
"""
    return doc


def main() -> int:
    manifest = load_json(MANIFEST)
    pages = manifest["pages"]
    languages = manifest["languages"]

    for lang in languages:
        strings = load_json(TRANSLATIONS / f"{lang}.json")
        out_dir = DIST / lang
        out_dir.mkdir(parents=True, exist_ok=True)
        for page in pages:
            output = out_dir / page["output"]
            output.write_text(build_page(page, lang, manifest, strings, pages), encoding="utf-8")

    # Root index redirects to default language (single source: manifest).
    default = manifest["default_language"]
    (DIST / "index.html").write_text(
        f'<!DOCTYPE html><html><meta http-equiv="refresh" '
        f'content="0; url={default}/index.html"></html>',
        encoding="utf-8",
    )

    print(f"generated pages={len(pages)} languages={len(languages)} default={default}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
