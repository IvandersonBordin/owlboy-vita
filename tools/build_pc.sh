#!/bin/bash
# Translate (unless -n), compile and summarise. Prints only the summary. Usage: build_pc.sh [-n] [target] [max error lines]
cd "$(dirname "$0")/.."; if [ "$1" = -n ]; then shift; else tools/translate.sh > build/gen/translate.log 2>&1 || { grep -E "error|Error" build/gen/translate.log | head; exit 1; }; tail -1 build/gen/translate.log; fi
python3 -I tools/mkninja.py; rm -f build/pc/pch/*.log
(cd build/pc && ninja -j 12 -k 0 ${1:-objs} > ninja.log 2>&1); rc=$?
grep -E "error:" build/pc/ninja.log | sort -u | cut -c1-230 | head -15
[ $rc = 0 ] && { echo "build ok"; exit 0; }
grep -q "pch/types.h.gch" build/pc/ninja.log && grep -q "^FAILED: pch" build/pc/ninja.log && { echo "header failed"; exit 1; }
tools/errs.sh ${2:-40} | sed -E 's/Microsoft::Xna::Framework::/MXF::/g;s/System::Collections::Generic::/SCG::/g;s/Owlboy::GameMovements::/OG::/g' | cut -c1-190
