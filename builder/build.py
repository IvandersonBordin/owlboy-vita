#!/usr/bin/env python3
"""Build your own Owlboy for the PS Vita from your own copy of the game (command line).

    python3 build.py --game "/path/to/Owlboy" --out ./out [--cache ./cache] [--jobs N]

Nothing from the game is distributed: the game is read on this computer, translated to C++, compiled with a pinned VitaSDK downloaded into the
cache folder, and the result is written to the output folder: owlboy.vpk, the folder `owlboy` for ux0:data/ and INSTALL.txt.
Works on Linux x86-64 and 64-bit Windows with plain Python 3.9 or newer (standard library only). Needs about 4 GB of free disk space (2.5 GB measured) and
internet on the first run; the first build takes a while (the game's code is compiled on this computer). Re-running skips finished steps.
Until the releases of our prebuilt libraries (kit) and programs (pctools) are published, pass them with --kit and --pctools.
"""
import argparse, pathlib, sys, time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from owlbuild import core, strings   # noqa: E402
from owlbuild.strings import t        # noqa: E402


def main():
    strings.detect()
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game", required=True, help="folder that contains Owlboy.exe")
    ap.add_argument("--out", default=str(core.default_out()), help="output folder (default: Owlboy-Vita on your Desktop)")
    ap.add_argument("--cache", default=str(core.default_cache()), help="folder for downloads and intermediate files")
    ap.add_argument("--kit", help="owlboy-vita-kit.tar.xz (local file; default: the published release)")
    ap.add_argument("--pctools", help="owlboy-vita-pctools.tar.xz (local file; default: the published release)")
    ap.add_argument("--jobs", type=int, help="compiler jobs (default: number of processors)")
    ap.add_argument("--clean", action="store_true", help="forget the intermediate files and start the translation again")
    ap.add_argument("--allow-unknown-version", action="store_true", help="go on even if the game files are not a known edition (may fail)")
    ap.add_argument("--lang", choices=["en", "pt"], help="language of the messages")
    a = ap.parse_args()
    if a.lang:
        strings.detect(a.lang)
    t0 = time.time()
    last = [""]

    def cb(ev, **d):
        if ev == "status" and d["text"] != last[0] and "/" not in d["text"].rsplit("(", 1)[-1]:
            last[0] = d["text"]
            print(f"[{time.time() - t0:7.1f}s] {d['text']}", flush=True)
        elif ev == "log":
            print(d["line"], flush=True)
    b = core.Builder(a.cache, a.out, cb, a.jobs)
    try:
        out = b.build(a.game, a.kit, a.pctools, a.allow_unknown_version, a.clean)
    except core.BuildError as e:
        print(f"\nERROR: {e}", file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        b.cancel()
        print("\n" + t("err_cancel"), file=sys.stderr)
        sys.exit(130)
    for name, secs in b.timings:
        print(f"  {name:10s} {secs:7.1f} s")
    print(f"{t('cli_done')}\n  {out}\n{t('cli_time', s=f'{time.time() - t0:.0f}')}  (downloaded {b.downloaded / 1e6:.0f} MB)")


if __name__ == "__main__":
    main()
