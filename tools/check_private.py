#!/usr/bin/env python3
"""Fails (exit 1) when a file, or a file inside a .tar/.tar.xz/.tgz/.zip, holds this machine's home folder, the user name path or the git e-mail.
Usage: check_private.py <file or dir> ...   Extra strings: OWL_PRIVATE_EXTRA="a,b". Nothing personal is written in this file: the strings are
read from $HOME and `git config user.email` at run time. Binary files are scanned as bytes (debug sections, .pdb paths, .dll strings)."""
import os, subprocess, sys, tarfile, zipfile

def needles():
    out = set()
    home = os.path.expanduser("~")
    if len(home) > 4:
        out.add(home)
    for var in ("USER", "LOGNAME"):
        if os.environ.get(var) and len(os.environ[var]) > 3:
            out.add("/home/" + os.environ[var])
    try:
        mail = subprocess.run(["git", "config", "user.email"], capture_output=True, text=True).stdout.strip()
    except OSError:
        mail = ""
    if mail:
        out.add(mail)
    out.update(x for x in os.environ.get("OWL_PRIVATE_EXTRA", "").split(",") if len(x) > 3)
    return sorted(out)

def scan(name, data, nd, bad):
    for n in nd:
        if n.encode() in data or n.encode() in name.encode():
            bad.append("%s: contains %s" % (name, "<private string %d>" % (nd.index(n) + 1)))

def walk(path, nd, bad, label=None):
    label = label or os.path.basename(path.rstrip("/")) or path   # the folder's own location is not part of the content
    if os.path.isdir(path):
        for d, ds, fs in os.walk(path):
            if ".git" in ds:
                ds.remove(".git")
            for f in sorted(fs):
                walk(os.path.join(d, f), nd, bad, os.path.join(label, os.path.relpath(os.path.join(d, f), path)))
        return
    if path.endswith((".tar", ".tar.xz", ".tar.gz", ".tgz", ".tar.bz2")):
        with tarfile.open(path) as t:
            for m in t:
                if m.isfile():
                    scan(label + "!" + m.name, t.extractfile(m).read(), nd, bad)
                else:
                    scan(label + "!" + m.name, (m.linkname or "").encode(), nd, bad)
        return
    if path.endswith(".zip"):
        with zipfile.ZipFile(path) as z:
            for i in z.infolist():
                scan(label + "!" + i.filename, z.read(i), nd, bad)
        return
    with open(path, "rb") as f:
        scan(label, f.read(), nd, bad)

nd = needles()
if not nd:
    sys.exit("check_private: no strings to look for (HOME unset?)")
bad = []
for p in sys.argv[1:]:
    walk(p, nd, bad)
if bad:
    print("PRIVATE DATA FOUND:\n  " + "\n  ".join(sorted(set(bad))[:40]), file=sys.stderr)
    sys.exit(1)
print("check_private: ok (%d strings, %d paths)" % (len(nd), len(sys.argv) - 1))
