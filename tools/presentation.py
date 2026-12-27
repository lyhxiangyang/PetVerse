"""Offline, self-contained HTML and a plain Markdown counterpart from the same statistics."""
import base64
import html
import io
import math
import re
import statistics
import zipfile
from pathlib import Path

esc = html.escape
POSES = [(0, "静止"), (11, "待机眨眼"), (16, "准备起跳"), (46, "落地前")]


def markdown(sections, table):
    lines = []
    for kind, value in sections:
        if kind in ("title", "h"):
            lines.append(("# " if kind == "title" else "## ") + value)
        elif kind in ("table", "rounds"):
            if kind == "rounds":
                lines.append("## 各次运行实测值")
            lines.append(table(*value))
        elif kind == "proof":
            lines.append(table([name for i, name in POSES],
                               [[f"![{name}](verification/native/tile-{i:02d}.png)" for i, name in POSES]]))
        else:
            lines.append(value)
    return "\n\n".join(lines) + "\n"


def b64(content):
    return base64.b64encode(content).decode("ascii")


def evidence(directory):
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for path in sorted(directory.rglob("*")):
            if path.is_file() and path.suffix in (".png", ".json", ".jsonl", ".csv", ".md"):
                relative = path.relative_to(directory).as_posix()
                # No absolute paths, temporary logs, filesystem metadata or UI state.
                archive.writestr(zipfile.ZipInfo(relative), path.read_bytes(), zipfile.ZIP_DEFLATED)
    return b64(data.getvalue())


def img(directory, tile):
    path = directory / "verification" / "native" / f"tile-{tile:02d}.png"
    return "data:image/png;base64," + b64(path.read_bytes())


def inline(value):
    text = re.sub(r"`([^`]+)`", r"<code>\1</code>", esc(value))
    return re.sub(r"\[([^]]+)\]\((https://[^)]+)\)", r'<a href="\2">\1</a>', text)


def grid(headers, rows):
    top = "".join(f'<th scope="col">{esc(s)}</th>' for s in headers)
    body = []
    for row in rows:
        cells = "".join(f"<td>{esc(str(v))}</td>" for v in row[1:])
        cls = ' class="subtotal"' if str(row[0]).endswith("合计") else ""
        body.append(f'<tr{cls}><th scope="row">{esc(str(row[0]))}</th>{cells}</tr>')
    return ('<div class="scroll" tabindex="0" role="region" aria-label="可横向滚动的数据表">'
            f'<table><thead><tr>{top}</tr></thead><tbody>{"".join(body)}</tbody></table></div>')


def plot(results, metric, scene, name):
    values = {a: [r["roles"]["total"][metric] for r in results if r["scene"] == scene and r["app"] == a]
              for a in ("native", "tauri")}
    maximum = max(max(v) for v in values.values()) or 1.0
    unit = "%" if metric == "cpu" else " MiB"
    digits = 3 if metric == "cpu" else 1
    scale = 10 ** (math.floor(math.log10(maximum)) - 1)
    hi = math.ceil(1.06 * maximum / scale) * scale
    chart = [f'<figure><figcaption>{name}</figcaption>']
    for key, label in [("native", "A"), ("tauri", "B")]:
        values_for_app = values[key]
        avg = statistics.mean(values_for_app)
        x = avg * 100 / hi
        title = "，".join(f'第{i}轮 {v:.{digits}f}{unit}' for i, v in enumerate(values_for_app, 1))
        dots = "".join(f'<i style="left:{100*v/hi:.4f}%;top:{(i+1)*100/7:.2f}%"></i>'
                       for i, v in enumerate(values_for_app))
        chart.append(f'<div class="plot {key}" title="{title}" aria-label="{label}，{title}">'
                     f'<b>{label}</b><div class="track"><span style="width:{x:.4f}%"></span>{dots}</div>'
                     f'<strong>{avg:.{digits}f}{unit}</strong></div>')
    chart.append(f'<div class="axis"><span>0</span><span>{hi:g}{unit}</span></div></figure>')
    return "".join(chart)


def charts(results):
    panels = []
    for metric in ["cpu", "footprint"]:
        figures = "".join(plot(results, metric, scene, name) for scene, name in
                          [("still", "静止"), ("idle", "待机"), ("active", "活跃")])
        panels.append(f'<div class="panel {metric}">{figures}</div>')
    return ('<fieldset class="compare"><legend>六轮实测分布</legend>'
            '<input type="radio" name="measure" id="cpu" checked><label for="cpu">CPU</label>'
            '<input type="radio" name="measure" id="footprint"><label for="footprint">物理内存</label>'
            + "".join(panels) + '<small>横条表示均值，圆点从上到下为第 1 至第 6 轮。每组从零起算，横轴范围按场景标注。</small></fieldset>')


def proof_strip(directory):
    photos = "".join(f'<figure><img width="192" height="192" alt="{label}" src="{img(directory, tile)}">'
                     f'<figcaption>{label} · {tile:02d}</figcaption></figure>' for tile, label in POSES)
    return ('<fieldset class="proof"><legend>应用内导出的透明帧</legend>'
            '<input type="radio" name="surface" id="moon" checked><label for="moon">浅色背景</label>'
            '<input type="radio" name="surface" id="night"><label for="night">深色背景</label>'
            f'<div class="poses">{photos}</div></fieldset>')


def html_report(directory, sections, results):
    top, content = [], []
    section = False
    for kind, value in sections:
        if kind == "title":
            top.append("<h1>" + esc(value) + "</h1>")
        elif kind == "date":
            top.append("<time>" + esc(value) + "</time>")
        elif kind == "lead":
            top.append("<p>" + esc(value) + "</p>")
        elif kind == "h":
            if section:
                content.append("</section>")
            section = True
            content.append("<section><h2>" + esc(value) + "</h2>")
            if value == "按场景比较":
                content.append(charts(results))
        elif kind == "p":
            (content if section else top).append("<p>" + inline(value) + "</p>")
        elif kind == "proof":
            content.append(proof_strip(directory))
        elif kind == "table":
            content.append(grid(*value))
        elif kind == "rounds":
            content.append('<details><summary>查看每次运行的实测值</summary>' + grid(*value) + '</details>')
    css = Path(__file__).with_name("report.css").read_text()
    return f'''<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; img-src data:; base-uri 'none'">
<title>星月龙猫的桌面开销 · macOS 实测</title>
<style>{css}</style>
</head>
<body>
<main>
<header><div>{"".join(top)}</div><img src="{img(directory, 36)}" width="192" height="192" alt="星月龙猫的活跃帧"></header>
{"".join(content)}
<a class="save" download="star-moon-evidence.zip" href="data:application/zip;base64,{evidence(directory)}">保存原始观测、画面和 CSV 表格（ZIP）</a>
</section></main>
</body></html>
'''
