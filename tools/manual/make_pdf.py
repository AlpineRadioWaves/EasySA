#!/usr/bin/env python3
"""Builds doc/EasySA-User-Manual.pdf from doc/EasySA-User-Manual.md.

    python3 tools/manual/make_pdf.py

Needs: python3 markdown, playwright with a Chromium browser.
"""
import os, re, sys, markdown
from playwright.sync_api import sync_playwright

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SRC = os.path.join(ROOT, 'doc', 'EasySA-User-Manual.md')
OUT = os.path.join(ROOT, 'doc', 'EasySA-User-Manual.pdf')

CSS = """
@page { size: A4; margin: 18mm 17mm 20mm 17mm; }
body { font-family: 'DejaVu Sans', Arial, sans-serif; font-size: 10.5pt; line-height: 1.45; color: #1a1a1a; }
h1 { font-size: 26pt; margin: 0 0 4mm 0; color: #111; }
h1 + p strong { color: #e07800; }
h2 { font-size: 16pt; color: #d06e00; border-bottom: 2px solid #ff8c00; padding-bottom: 1.5mm;
     margin-top: 9mm; break-after: avoid; }
h2.newpage { break-before: page; margin-top: 0; }
h3 { font-size: 12pt; break-after: avoid; }
p, li { orphans: 3; widows: 3; }
p:has(+ table), p:has(+ ul) { break-after: avoid; }
img { width: 90mm; display: block; margin: 3mm 0 4mm 0; border: 1px solid #999; break-inside: avoid; }
p img { display: inline-block; margin-right: 3mm; }
p:has(img + img) img { width: 76mm; }
table { border-collapse: collapse; margin: 2mm 0 4mm 0; break-inside: avoid; font-size: 9.5pt; width: 100%; }
th, td { border: 1px solid #bbb; padding: 1.4mm 2.2mm; vertical-align: top; text-align: left; }
th { background: #fff1e0; }
code { font-family: 'DejaVu Sans Mono', monospace; font-size: 8.8pt; background: #f3f3f3; padding: 0 1mm; }
pre { background: #f3f3f3; padding: 2.5mm 3mm; border-radius: 1.5mm; font-size: 8.8pt; white-space: pre-wrap;
      break-inside: avoid; }
pre code { padding: 0; }
blockquote { border-left: 4px solid #e03a2a; background: #fdecea; margin: 3mm 0; padding: 2mm 4mm; break-inside: avoid; }
hr { display: none; }
a { color: #b35c00; text-decoration: none; }
.cover { height: 250mm; display: flex; flex-direction: column; justify-content: center; }
.cover h1 { font-size: 40pt; }
.cover .sub { font-size: 15pt; color: #555; margin-bottom: 10mm; }
.cover img { width: 150mm; border: none; }
.cover .by { font-size: 13pt; color: #d06e00; font-weight: bold; margin-top: 8mm; }
"""

md = open(SRC, encoding='utf-8').read()
# The cover replaces the first heading and its byline
md = re.sub(r'\A# EasySA User Manual\n\n\*\*.*?\*\*\n', '', md, flags=re.S)
html = markdown.markdown(md, extensions=['tables', 'fenced_code', 'toc', 'sane_lists'])
# Each numbered chapter on a new page, except where the previous one is short
html = re.sub(r'<h2 id="(\d+-[^"]*)">', r'<h2 class="newpage" id="\1">', html)
cover = """<div class="cover">
<h1>EasySA</h1>
<div class="sub">User Manual &mdash; task screens for the tinySA Ultra<br>Version 0.8.1</div>
<img src="manual/01-main-menu.png">
<div class="by">by OE4JHW</div>
</div>"""
doc = f"""<!DOCTYPE html><html><head><meta charset="utf-8"><title>EasySA User Manual</title>
<style>{CSS}</style></head><body>{cover}<h2 class="newpage" id="about">About this manual</h2>{html}</body></html>"""
tmp = os.path.join(ROOT, 'doc', '.manual.html')
open(tmp, 'w', encoding='utf-8').write(doc)
try:
    with sync_playwright() as p:
        exe = '/usr/bin/google-chrome' if os.path.exists('/usr/bin/google-chrome') else None
        b = p.chromium.launch(executable_path=exe, args=['--no-sandbox'])
        page = b.new_page()
        page.goto('file://' + tmp)
        page.wait_for_load_state('networkidle')
        page.pdf(path=OUT, format='A4', print_background=True, display_header_footer=True,
                 header_template='<span></span>',
                 footer_template='<div style="font-size:8pt;color:#888;width:100%;text-align:center;">'
                                 'EasySA 0.8.1 User Manual &middot; <span class="pageNumber"></span> / <span class="totalPages"></span></div>',
                 margin={'top': '18mm', 'bottom': '20mm', 'left': '17mm', 'right': '17mm'})
        b.close()
finally:
    os.remove(tmp)
print(OUT)
