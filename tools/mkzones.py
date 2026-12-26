#!/usr/bin/env python3
"""Writes user/share/zones: every zone name with its rule in POSIX form, from the tzdata package."""
import sys, zoneinfo, importlib.resources as res
out = []
for name in sorted(zoneinfo.available_timezones()):
    if '/' not in name and name not in ('UTC', 'GMT', 'CET', 'EET', 'MST'):
        continue
    if name.startswith(('posix/', 'right/', 'SystemV/', 'US/', 'Brazil/', 'Canada/', 'Chile/', 'Mexico/')):
        continue
    data = res.files('tzdata').joinpath('zoneinfo', *name.split('/')).read_bytes()
    out.append(f"{name} {data.rstrip(bytes([10])).rsplit(bytes([10]), 1)[1].decode()}\n")
open(sys.argv[1], 'w').writelines(out)
print(len(out), 'zones,', sum(map(len, out)), 'bytes')
