import re
import html
import sys

if len(sys.argv) >= 3:
    SRC, DST = sys.argv[1], sys.argv[2]
else:
    SRC = r"D:\mywork\aiinfo\promo\zhihu-body.md"
    DST = r"D:\mywork\aiinfo\promo\zhihu-body.html"


def inline(s):
    s = html.escape(s)
    s = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", s)
    s = re.sub(r"`([^`]+)`", r"<code>\1</code>", s)
    return s


def convert(md):
    lines = md.split("\n")
    out = []
    i = 0
    n = len(lines)
    while i < n:
        line = lines[i]

        if line.strip().startswith("```"):
            buf = []
            i += 1
            while i < n and not lines[i].strip().startswith("```"):
                buf.append(lines[i])
                i += 1
            i += 1
            out.append("<pre><code>" + html.escape("\n".join(buf)) + "</code></pre>")
            continue

        if line.strip().startswith("|"):
            buf = []
            while i < n and lines[i].strip().startswith("|"):
                buf.append(lines[i])
                i += 1
            rows = [r for r in buf if not re.match(r"^\|[\s\-:|]+\|?\s*$", r.strip())]
            cells = [[c.strip() for c in r.strip().strip("|").split("|")] for r in rows]
            if cells:
                out.append("<table><tbody>")
                for idx, row in enumerate(cells):
                    tag = "th" if idx == 0 else "td"
                    out.append("<tr>" + "".join("<%s>%s</%s>" % (tag, inline(c), tag) for c in row) + "</tr>")
                out.append("</tbody></table>")
            continue

        m = re.match(r"^(#{1,6})\s+(.*)$", line)
        if m:
            lvl = len(m.group(1))
            out.append("<h%d>%s</h%d>" % (lvl, inline(m.group(2)), lvl))
            i += 1
            continue

        if re.match(r"^---+\s*$", line):
            out.append("<hr>")
            i += 1
            continue

        if re.match(r"^\s*-\s+", line):
            out.append("<ul>")
            while i < n and re.match(r"^\s*-\s+", lines[i]):
                out.append("<li>%s</li>" % inline(re.sub(r"^\s*-\s+", "", lines[i])))
                i += 1
            out.append("</ul>")
            continue

        if re.match(r"^\s*\d+\.\s+", line):
            out.append("<ol>")
            while i < n and re.match(r"^\s*\d+\.\s+", lines[i]):
                out.append("<li>%s</li>" % inline(re.sub(r"^\s*\d+\.\s+", "", lines[i])))
                i += 1
            out.append("</ol>")
            continue

        if not line.strip():
            i += 1
            continue

        out.append("<p>%s</p>" % inline(line))
        i += 1
    return "\n".join(out)


md = open(SRC, encoding="utf-8").read()
h = convert(md)
open(DST, "w", encoding="utf-8").write(h)
print("OK", len(h), "tags:", h.count("<h3>"), h.count("<table>"), h.count("<pre>"), h.count("<ul>"))