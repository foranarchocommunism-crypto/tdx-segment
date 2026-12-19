"""Render the user README's small Markdown subset as an offline HTML manual."""
from __future__ import annotations

import html
import posixpath
import re


def inline(text: str) -> str:
    text = html.escape(text, quote=True)
    text = re.sub(r"`([^`]+)`", r"<code>\1</code>", text)

    def image(match: re.Match[str]) -> str:
        alt, target = match.groups()
        if target.startswith("https://img.shields.io/"):
            return f'<span class="badge">{alt}</span>'
        return f'<img src="{target}" alt="{alt}">'

    text = re.sub(r"!\[([^\]]*)\]\(([^\s)]+)\)", image, text)
    text = re.sub(r"\[([^\[\]]+)\]\(([^\s)]+)\)", r'<a href="\2">\1</a>', text)
    return re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", text)


def render_body(markdown: str, *, allow_equations: bool = False) -> str:
    """Render the Markdown subset used in the bundled manuals."""
    output: list[str] = []
    paragraph: list[str] = []
    in_list = False
    in_numbered = False
    in_table = False

    def flush() -> None:
        if paragraph:
            output.append("<p>" + inline(" ".join(paragraph)) + "</p>")
            paragraph.clear()

    equations: list[str] | None = None
    for raw in markdown.splitlines():
        line = raw.strip()
        if equations is not None:
            if line == "```":
                output.append("<pre>" + html.escape("\n".join(equations)) + "</pre>")
                equations = None
            else:
                equations.append(raw)
            continue
        numbered = re.match(r"^\d+\. (.+)$", line)
        if in_numbered and not numbered:
            output.append("</ol>")
            in_numbered = False
        if in_list and not line.startswith("- "):
            output.append("</ul>")
            in_list = False
        if in_table and not line.startswith("|"):
            output.append("</tbody></table></div>")
            in_table = False
        if line.startswith("```"):
            if not allow_equations or line != "```text":
                raise ValueError("Unsupported fence in the offline manual")
            flush()
            equations = []
        elif not line:
            flush()
        elif re.match(r"</?(div|details|summary)\b", line):
            flush()
            output.append(line)
        elif match := re.match(r"^(#{1,6})\s+(.+)$", line):
            flush()
            level, title = len(match[1]), match[2]
            anchor = re.sub(r"[^\w\-\s]", "", title.lower()).replace(" ", "-")
            output.append(f'<h{level} id="{anchor}">{inline(title)}</h{level}>')
        elif line == "---":
            flush()
            output.append("<hr>")
        elif line.startswith("|"):
            flush()
            cells = [cell.strip() for cell in line.strip("|").split("|")]
            if all(re.fullmatch(r":?-+:?", cell) for cell in cells):
                continue
            if not in_table:
                output.append('<div class="table-scroll"><table><thead><tr>' + "".join("<th>" + inline(cell) + "</th>" for cell in cells) + "</tr></thead><tbody>")
                in_table = True
            else:
                output.append("<tr>" + "".join("<td>" + inline(cell) + "</td>" for cell in cells) + "</tr>")
        elif numbered:
            flush()
            if not in_numbered:
                output.append("<ol>")
                in_numbered = True
            output.append("<li>" + inline(numbered[1]) + "</li>")
        elif line.startswith("- "):
            flush()
            if not in_list:
                output.append("<ul>")
                in_list = True
            output.append("<li>" + inline(line[2:]) + "</li>")
        else:
            paragraph.append(line)
    flush()
    if in_list:
        output.append("</ul>")
    if in_table:
        output.append("</tbody></table></div>")
    if in_numbered:
        output.append("</ol>")
    if equations is not None:
        raise ValueError("Unclosed equation block")
    return "\n".join(output)


def render_page(body: str, title: str) -> str:
    return """<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>""" + html.escape(title) + """</title>
<style>
:root{color-scheme:light;--ink:#233249;--muted:#62738a;--accent:#247565}
*{box-sizing:border-box}html{scroll-behavior:smooth}body{margin:0;background:#edf2f7;color:var(--ink);font:16px/1.85 "Microsoft YaHei","PingFang SC",sans-serif}
main{max-width:1040px;margin:36px auto;padding:42px 54px;background:white;border:1px solid #dfe6ee;border-radius:22px;box-shadow:0 12px 42px #2030490c}
h1{font-size:34px;letter-spacing:1px;line-height:1.4;margin:8px 0 14px}h2{font-size:25px;margin:42px 0 18px;padding-bottom:10px;border-bottom:1px solid #dfe6ee}h3{font-size:20px;margin-top:30px}
p{margin:15px 0}a{color:var(--accent);text-decoration:none}a:hover{text-decoration:underline}img{display:block;max-width:100%;height:auto;margin:24px auto;border-radius:12px}
code{font:0.9em Consolas,monospace;background:#eef3f7;border-radius:5px;padding:3px 6px;overflow-wrap:anywhere}strong{font-weight:650}
.badge{display:inline-block;padding:2px 12px;margin:0 4px;border:1px solid #cfe5dd;border-radius:20px;background:#f0f8f4;color:#316f60;font-size:13px}
.table-scroll{overflow:auto}table{border-collapse:collapse;width:100%;margin:20px 0;font-size:15px}th{text-align:left;background:#f0f5f8}th,td{padding:12px 16px;border:1px solid #dfe6ee}
nav{display:flex;gap:12px 22px;flex-wrap:wrap;padding:15px 0;border-block:1px solid #dfe6ee}
pre{font:0.9em/1.8 Consolas,"Microsoft YaHei",monospace;background:#f0f5f8;border-left:3px solid #31746b;padding:14px 18px;white-space:pre-wrap;overflow-wrap:anywhere}
section[id]{scroll-margin-top:20px}td{vertical-align:top}
details{margin:24px 0;border:1px solid #dfe6ee;border-radius:12px;padding:14px 20px}summary{cursor:pointer;color:#36566a}li{margin:10px 0}hr{border:0;border-top:1px solid #dfe6ee;margin-top:34px}
@media(max-width:700px){main{margin:0;border:0;border-radius:0;padding:26px 20px}h1{font-size:28px}h2{font-size:23px}th,td{padding:10px}body{font-size:15px}}
@media print{body{background:white}main{margin:0;border:0;box-shadow:none;padding:0}details{break-inside:avoid}h2,h3{break-after:avoid}}
</style></head><body><main>""" + body + "</main></body></html>\n"

def render_manual(markdown: str) -> str:
    return render_page(render_body(markdown), "缠论线段自动划分 · 使用说明")


def render_algorithm(guide: str) -> str:
    heading, _, rest = guide.partition("\n")
    intro, formal_heading, body = rest.partition("\n## 上篇 离散数学定义\n")
    formal, readable_heading, readable = body.partition("\n## 下篇 文字说明\n")
    if not heading.startswith("# ") or not formal_heading or not readable_heading:
        raise ValueError("The algorithm guide requires formal and readable sections")
    def section_links(text: str) -> str:
        return text.replace("](#上篇-离散数学定义)", "](#definitions)").replace(
            "](#下篇-文字说明)", "](#reading)"
        )

    body = "<h1>" + inline(heading[2:]) + "</h1>" + """
<nav aria-label="章节">
<a href="#definitions">上篇 · 离散数学定义</a>
<a href="#reading">下篇 · 文字说明</a>
</nav>
""" + render_body(section_links(intro)) + """
<section id="definitions"><h2>上篇 · 离散数学定义</h2>
""" + render_body(section_links(formal), allow_equations=True) + """
</section>
<section id="reading"><h2>下篇 · 文字说明</h2>
""" + render_body(section_links(readable)) + """
</section>
"""
    return render_page(body, "笔与线段的划分规则 · v1.0.0")


def algorithm_for_package(guide: str, website: str) -> str:
    """Resolve doc-relative references for a manual at the ZIP root."""
    def resolve(match: re.Match[str]) -> str:
        target = match[1]
        if target.startswith(("#", "https://", "http://")):
            return match[0]
        path = posixpath.normpath(posixpath.join("docs/algorithm", target))
        if path == "docs/user/usage.md":
            return "](使用说明.html)"
        if path.startswith("docs/assets/"):
            return "](" + path + ")"
        return "](" + website + path + ")"

    pattern = r"\]\(([^\s)]+)\)"
    return render_algorithm(re.sub(pattern, resolve, guide))


def with_slot_picker(page: str, formula: str) -> str:
    """Generate a local, read-only copy of the actual packaged formula."""
    if formula.count("TDXDLL1(") != 1:
        raise ValueError("Check formal DLL calls before generating the selector")
    choices = "".join(f'<option value="{i}">第 {i} 号</option>' for i in range(1, 11))
    picker = r"""<section style="padding:20px;background:#ebf6f0;border-radius:10px">
<label>我绑定的是 <select id="slot">CHOICES</select></label>
<button type="button" id="copy" style="padding:9px 16px;margin:8px;background:#186055;border:0;border-radius:6px;color:white">复制 02 主图公式</button>
<span role="status" id="status">请先核对号码</span>
<textarea aria-label="02 主图公式" readonly id="formula" rows="4" style="display:block;width:100%">FORMULA</textarea>
</section>
<script>
const code = document.getElementById("formula");
const slot = document.getElementById("slot");
const info = document.getElementById("status");
const original = code.value;
function updateFormula() {
  code.value = original.replace(/TDXDLL1\(/g, "TDXDLL" + slot.value + "(");
  info.textContent = "已选第 " + slot.value + " 号";
}
slot.addEventListener("change", updateFormula);
document.getElementById("copy").addEventListener("click", async () => {
  updateFormula();
  code.select();
  try {
    await navigator.clipboard.writeText(code.value);
    info.textContent = "复制成功，请在通达信粘贴";
  } catch {
    code.focus();
    code.select();
    info.textContent = "已选中，请按 Ctrl + C 复制";
  }
});
updateFormula();
</script>""".replace("CHOICES", choices).replace("FORMULA", html.escape(formula))
    needle = "四、新建主图公式</h2>"
    if page.count(needle) != 1:
        raise ValueError("Missing installation section")
    return page.replace(needle, needle + picker)
