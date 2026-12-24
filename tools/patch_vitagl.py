#!/usr/bin/env python3
"""Our edits to a copy of vitaGL's sources. Usage: patch_vitagl.py <source dir>. Each anchor must occur exactly once."""
import sys
EDITS = [
    # Empty since vitaGL 0346b5f: the one edit we had (a texture counts as used when it is drawn INTO, otherwise it was freed while the GPU
    # still wrote to it: crash of 2026-12-20 in the owl temple) is now in upstream's gxm.c, which sets last_frame unless TEXTURES_SPEEDHACK is
    # defined (we do not define it). Add edits here as (path, anchor that occurs exactly once, replacement).
]
for path, old, new in EDITS:
    p = f'{sys.argv[1]}/{path}'; s = open(p).read()
    if s.count(old) != 1: sys.exit(f'{path}: anchor found {s.count(old)} times: {old!r}')
    open(p, 'w').write(s.replace(old, new))
