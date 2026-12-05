#!/usr/bin/env python3
# Copyright (c) 2026 SP9TKN, MIT license (see COPYING).
#
# Makes the web configurator (docs/index.html) a single file for offline use
# on a PC: fonts and icon embedded, no web app manifest (the installable app
# is the hosted page). Attached to every release as t-echo-configurator.html.
#
#   make_offline_page.py [docs/index.html] [t-echo-configurator.html]
import base64
import os
import re
import sys

here = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', 'docs', 'index.html')
dst = sys.argv[2] if len(sys.argv) > 2 else 't-echo-configurator.html'
docs = os.path.dirname(os.path.abspath(src))
html = open(src, encoding='utf-8').read()


def data_uri(rel, mime):
    with open(os.path.join(docs, rel), 'rb') as f:
        return f'data:{mime};base64,' + base64.b64encode(f.read()).decode('ascii')


fonts = sorted(set(re.findall(r'url\((fonts/[\w.-]+\.woff2)\)', html)))
if not fonts:
    sys.exit('no fonts found in ' + src)
for rel in fonts:
    html = html.replace(f'url({rel})', f'url({data_uri(rel, "font/woff2")})')

for old, new in (('<link rel="manifest" href="manifest.webmanifest">\n', ''),
                 ('href="icon-192.png"', f'href="{data_uri("icon-192.png", "image/png")}"')):
    if html.count(old) != 1:
        sys.exit(f'expected exactly one {old.strip()!r} in {src}')
    html = html.replace(old, new)

# SIL OFL 1.1: every copy of the fonts carries their copyright notices and the license
ofl = open(os.path.join(docs, 'fonts', 'OFL-inter.txt'), encoding='utf-8').read()
space_grotesk = open(os.path.join(docs, 'fonts', 'OFL-space-grotesk.txt'), encoding='utf-8').readline().strip()
ofl = re.sub(r'-{3,}', lambda m: '=' * len(m.group()), ofl.replace('\r\n', '\n')).strip()
notice = ('<!--\nThis file contains the fonts Inter and Space Grotesk.\n'
          f'{space_grotesk}\n{ofl}\n-->\n')
if not html.startswith('<!DOCTYPE html>\n'):
    sys.exit('unexpected start of ' + src)
html = html.replace('<!DOCTYPE html>\n', '<!DOCTYPE html>\n' + notice, 1)

for ref in ('url(fonts/', 'icon-192.png"', 'manifest.webmanifest'):
    if ref in html:
        sys.exit(f'still refers to {ref} - the single file would not be complete')

open(dst, 'w', encoding='utf-8', newline='\n').write(html)
print(f'{dst}: {len(html.encode("utf-8")) // 1024} kB, {len(fonts)} fonts embedded')
