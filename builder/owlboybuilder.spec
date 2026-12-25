# PyInstaller spec of the one-file builder (same file for Windows and Linux; build it on the target OS, from the builder/ folder:
#   python -m PyInstaller --noconfirm owlboybuilder.spec).
# It holds only this repository's own code: the builder package, build.py and tools/vita_icons.py. The game, the toolchains and our
# prebuilt kit/pctools archives are never included (downloaded or passed on the command line at run time).
import pathlib
name = "OwlboyVitaBuilder"
here = pathlib.Path(SPECPATH)
a = Analysis([str(here / "OwlboyVitaBuilder.py")],
             pathex=[str(here)],
             datas=[(str(here.parent / "tools" / "vita_icons.py"), "tools")],
             # the kit's scripts (link_vita.py, check_vpk.py, vita_icons.py) run inside this process and need these
             hiddenimports=["__future__", "build", "owlbuild.core", "owlbuild.gui", "owlbuild.strings", "owlbuild.pins", "owlbuild.art",
                            "argparse", "struct", "re", "zlib", "zipfile", "tarfile", "lzma", "hashlib", "subprocess", "shlex",
                            "xml.dom.minidom", "pathlib", "json", "collections", "dataclasses", "tempfile", "glob", "fnmatch", "binascii"],
             excludes=["numpy", "PIL", "matplotlib"])
pyz = PYZ(a.pure)
exe = EXE(pyz, a.scripts, a.binaries, a.datas, [], name=name, console=False, upx=False)
