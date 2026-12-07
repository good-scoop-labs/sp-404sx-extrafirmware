#!/bin/sh
# Host tests for the firmware C code (no SP-404 or cross toolchain needed, just a C compiler).
# usage: sh src/tests/run_tests.sh
set -e
cd "$(dirname "$0")"
FW=../firmware
OUT=${TMPDIR:-/tmp}/sp404sx-extrafirmware-tests
mkdir -p "$OUT"
B=../../build                     # build products (ratio.c, generated)
mkdir -p "$B"
python3 "$FW/gen_ratio.py" "$B"
CC=${CC:-gcc}
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
for t in test_ui test_resampler test_persist test_chroma test_stream test_mute test_pan test_chop test_boot test_poly; do
  $CC -O1 -w $SAN -I"$FW" -I"$B" -o "$OUT/$t" $t.c -lm
  printf '%-16s ' "$t"
  "$OUT/$t" > "$OUT/$t.log" || { cat "$OUT/$t.log"; echo "FAILED: $t"; exit 1; }
  tail -1 "$OUT/$t.log"
done
# the diagnostics recorder (DIAG=1 builds): its test, its file image decoded by src/tools/diag.py as expected, a file
# of another format refused; and without DIAG not one byte of it (no diag symbol in an object built without it)
$CC -O1 -w $SAN -DDIAG=1 -I"$FW" -I"$B" -o "$OUT/test_diag" test_diag.c -lm
printf '%-16s ' test_diag
"$OUT/test_diag" "$OUT/DIAG.BIN" > "$OUT/test_diag.log" || { cat "$OUT/test_diag.log"; echo "FAILED: test_diag"; exit 1; }
tail -1 "$OUT/test_diag.log"
python3 ../tools/diag.py "$OUT/DIAG.BIN" | diff diag_expected.txt - > "$OUT/diag.diff" || { cat "$OUT/diag.diff"; echo "FAILED: diag.py report"; exit 1; }
python3 ../tools/diag.py "$OUT/DIAG.BIN" --csv > /dev/null
python3 -c 'import sys; d = bytearray(open(sys.argv[1], "rb").read()); d[6] = 2; open(sys.argv[2], "wb").write(d)' "$OUT/DIAG.BIN" "$OUT/DIAG2.BIN"
if python3 ../tools/diag.py "$OUT/DIAG2.BIN" > /dev/null 2>&1; then echo "FAILED: diag.py read format 2"; exit 1; fi
$CC -O1 -w -I"$FW" -I"$B" -c -o "$OUT/nodiag.o" test_ui.c
if nm "$OUT/nodiag.o" | grep -q -i diag; then echo "FAILED: recorder code built without DIAG"; exit 1; fi
printf '%-16s %s\n' diag.py "report as expected, format 2 refused, nothing built without DIAG"
$CC -O1 -g -w $SAN -I"$FW" -I"$B" -o "$OUT/test_stress" test_stress.c
printf '%-16s ' test_stress; "$OUT/test_stress"
echo "all host tests passed"
