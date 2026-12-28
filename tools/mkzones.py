#!/usr/bin/env python3
"""Writes user/share/zones: every zone name with its rule in POSIX form, from the tzdata package.
A line /Europe says where the names behind it belong; a rule that is the same as in the line before is left out."""
import sys, zoneinfo, importlib.resources as res
out = []
for name in sorted(zoneinfo.available_timezones()):
    if '/' not in name and name not in ('UTC', 'GMT', 'CET', 'EET', 'MST'):
        continue
    if name.startswith(('posix/', 'right/', 'SystemV/', 'US/', 'Brazil/', 'Canada/', 'Chile/', 'Mexico/')):
        continue
    data = res.files('tzdata').joinpath('zoneinfo', *name.split('/')).read_bytes()
    out.append((name.rpartition('/')[0].split('/')[0], name, data.rstrip(bytes([10])).rsplit(bytes([10]), 1)[1].decode()))
text = ''; region = last = ''
for r, name, rule in sorted(out):
    if r != region: text += f'/{r}\n'
    text += (name[len(r) + 1:] if r else name) + (f' {rule}' if rule != last else '') + '\n'; region, last = r, rule
open(sys.argv[1], 'w').write(text)
print(len(out), 'zones,', len(text), 'bytes')
