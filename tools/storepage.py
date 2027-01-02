#!/usr/bin/env python3
"""The packages of the store as a page for people, docs/store.html, out of the signed list docs/packages/index: storepage.py
Run it after the list has changed."""
import html, os, re
D = os.path.join(os.path.dirname(os.path.realpath(__file__)), '..', 'docs') + '/'
KIND = (('game', 'Games'), ('ai', 'AI'), ('robot', 'Robots'), ('web', 'For the browser and the network'), ('home', 'Home and measuring'), ('tool', 'Tools'))
rows = [l.rstrip('\n').split('|') for l in open(D + 'packages/index', encoding='ascii') if l.count('|') >= 9 and l[0] != '#']
rows = [r for r in rows if not r[0].startswith('picolinux')]; e = html.escape; groups = ''
size = lambda n: f'{max(1, round(int(n) / 1024))} KB'
for k, title in KIND:
    some = [r for r in rows if r[7] == k]
    if some: groups += f'<h2>{title}</h2><ul class="list">' + ''.join(f'<li id="{e(r[0])}"><h3>{e(r[0])}<small>{e(r[1])}, {size(r[2])}</small></h3><p><b>{e(r[6])}.</b> {e(r[9])}</p>'
        + (f'<p class="needs">Brings {e(r[5].replace(" ", ", "))} with it.</p>' if r[5] else '') + f'<p class="get"><code>pkg install {e(r[0])}</code><a href="https://github.com/andrei-staicu/picolinux/tree/main/packages/{e(r[0])}">Source</a></p></li>' for r in some) + '</ul>'
head = re.search(r'<style>\n@font-face.*?</style>', open(D + 'index.html', encoding='utf-8').read(), re.S)[0]
open(D + 'store.html', 'w', encoding='utf-8').write(f'''<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>The store of PicoLinux</title><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="{len(rows)} packages for PicoLinux on the Raspberry Pi Pico 2 W."><link rel="icon" href="logo/icon.svg" type="image/svg+xml">
{head}
<style>
header{{background:var(--berry);color:#fff}}nav{{display:flex;align-items:center;gap:8px 28px;padding-block:20px;flex-wrap:wrap}}nav a{{text-decoration:none;font-weight:600;padding-block:10px}}nav a:hover{{text-decoration:underline;text-underline-offset:5px}}
nav .brand{{display:flex;align-items:center;gap:12px;font:400 38px/1 Jersey;margin-right:auto}}nav .brand img{{width:44px}}
h1{{font-size:clamp(56px,8vw,100px)}}.lead{{padding-block:clamp(20px,4vw,48px) clamp(40px,5vw,64px)}}.lead p{{margin-top:20px;font-size:20px}}.lead code{{background:var(--plum);padding:4px 10px;border-radius:4px}}
main{{padding-block:clamp(40px,6vw,72px)}}main h2{{font-size:clamp(36px,4vw,48px);color:var(--berry);margin:56px 0 20px}}main h2:first-child{{margin-top:0}}
.list{{list-style:none;margin:0;padding:0;display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,340px),1fr));gap:20px}}
.list li{{display:flex;flex-direction:column;background:var(--blush);border-radius:10px;padding:22px 24px}}.list h3 small{{font-weight:500;font-size:15px;margin-left:10px}}.list p{{margin-top:10px}}.list .needs{{font-size:15px}}
.list .get{{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:8px;margin-top:auto;padding-top:16px}}.list code{{background:var(--plum);color:#fff;padding:7px 12px;border-radius:5px}}
footer{{background:var(--plum);color:var(--blush);padding-block:36px;font-size:15px}}
</style></head><body>
<header><div class="in"><nav><a class="brand" href="./"><img src="logo/symbol.svg" alt="">PicoLinux</a><a href="./#install">Install</a><a href="news.html">News</a><a href="https://github.com/andrei-staicu/picolinux#readme">Manual</a><a href="https://github.com/andrei-staicu/picolinux">Code</a></nav>
<div class="lead"><h1>The store</h1><p>{len(rows)} packages, most of them only a few KB. On the board, type <code>store</code> or open Store on the desktop: Enter installs a package and then opens it. It needs PicoLinux 1.14, for the newest packages 1.16, and Wi-Fi; nothing has to be set up.</p></div></div></header>
<main class="in">{groups}</main>
<footer><div class="in"><p>The list of packages is signed; the board refuses one that somebody has changed. For a package of your own, see the <a href="https://github.com/andrei-staicu/picolinux#packages-and-a-store-for-them">manual</a>.</p></div></footer>
</body></html>
''')
print(len(rows), 'packages in docs/store.html')
