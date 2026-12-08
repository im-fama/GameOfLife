"""Embed the PNG graphs from ../results into parallel-game-of-life.html.

Run after plot.py:   python presentation/embed_graphs.py
Every <img data-graph="NAME"> gets src="data:image/png;base64,..." from
results/NAME.png, so the HTML stays a single file that works anywhere.
"""
import base64, pathlib, re

here = pathlib.Path(__file__).resolve().parent
page = here / "parallel-game-of-life.html"
results = here.parent / "results"
html = page.read_text(encoding="utf-8")

def embed(m):
    name = m.group(1)
    data = base64.b64encode((results / f"{name}.png").read_bytes()).decode()
    return f'<img data-graph="{name}" src="data:image/png;base64,{data}"'

# replace the tag start, dropping any src that was embedded before
html, n = re.subn(r'<img data-graph="([\w-]+)"(?: src="[^"]*")?', embed, html)
page.write_text(html, encoding="utf-8")
print(f"embedded {n} graphs into {page.name}")
