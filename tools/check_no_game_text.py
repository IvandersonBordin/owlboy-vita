#!/usr/bin/env python3
"""Check before publishing: no line of the given files holds a run of 40 or more characters (whitespace at the ends of the run
not counted) that is also in the decompiled sources. Usage: check_no_game_text.py [-n N] [file or dir ...] (default src/port/edits).
Names listed in tools/check_no_game_text.allow are left out. The decompiled sources are read from build/decomp and build/decomp_old (local only). Exit status 1 if a copy is found."""
import os, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
N = 40
if args[:1] == ["-n"]:
    N, args = int(args[1]), args[2:]
W = N // 2  # windows of W chars every W chars: any common run of 2W-1 chars or more contains one whole


def files(paths):
    for p in paths:
        if os.path.isdir(p):
            for d, _, fs in os.walk(p):
                yield from (os.path.join(d, f) for f in sorted(fs))
        else:
            yield p


corpus, names = [], []
for d in ("build/decomp", "build/decomp_old"):
    for f in files([os.path.join(root, d)]):
        if f.endswith(".cs"):
            with open(f, encoding="utf-8-sig", errors="replace") as fi:
                corpus.append(fi.read().replace("\r\n", "\n")); names.append(os.path.relpath(f, os.path.join(root, d)))
if not corpus:
    sys.exit("no decompiled sources in build/decomp: nothing to compare with")
text = "\0".join(corpus)
print(f"compared with {len(corpus)} decompiled files, {len(text) // 1000000} M characters; runs of {N}+ characters")

with open(os.path.join(root, "tools/check_no_game_text.allow"), encoding="utf-8") as fa:
    allow = [l.rstrip("\n") for l in fa if l.strip() and not l.startswith("#")]
bad = 0
for f in files(args or [os.path.join(root, "src/port/edits")]):
    with open(f, encoding="utf-8", errors="replace") as fi:
        lines = fi.read().split("\n")
    if os.path.abspath(f) == os.path.join(root, "tools/check_no_game_text.allow"):
        continue
    for no, line in enumerate(lines, 1):
        for a in allow:
            line = line.replace(a, "\x01")
        best = ""
        for s in range(0, len(line) - W + 1, W):
            win, at, seen = line[s:s + W], text.find(line[s:s + W]), 0
            while at >= 0 and seen < 2000:
                a, b = s, s + W  # extend the common run both ways
                while a > 0 and at - (s - a) > 0 and line[a - 1] == text[at - (s - a) - 1]:
                    a -= 1
                while b < len(line) and at + (b - s) < len(text) and line[b] == text[at + (b - s)]:
                    b += 1
                run = line[a:b].strip()
                if len(run) > len(best):
                    best, where = run, at
                at, seen = text.find(win, at + 1), seen + 1
        if len(best) >= N:
            owners = sorted({names[i].split("/")[0] for i, c in enumerate(corpus) if best in c})
            fna = owners == ["FNA"]  # FNA is public (MS-PL); still listed, but not counted as game code
            bad += not fna
            print(f"{os.path.relpath(f, root)}:{no}: {len(best)} characters also in {'/'.join(owners)}: {best[:30]}...")
print("ok: no runs copied from the game (Owlboy, GamedevUtility, TimSort, SharpFont)" if not bad else f"FAILED: {bad} lines")
sys.exit(1 if bad else 0)
