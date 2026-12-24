#!/usr/bin/env python3
"""Entry point of the packaged builder: a window without arguments, the command line (same as build.py) with arguments.
The packaged program is made from this file by owlboybuilder.spec."""
import multiprocessing, sys

if __name__ == "__main__":
    multiprocessing.freeze_support()
    if len(sys.argv) > 1 and sys.argv[1] == "--selftest":
        from owlbuild import gui
        sys.exit(gui.selftest(sys.argv[2:]))
    elif len(sys.argv) > 1:
        import build
        build.main()
    else:
        from owlbuild import gui
        sys.exit(gui.main())
