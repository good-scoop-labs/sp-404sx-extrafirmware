#!/bin/sh
# Host tests for the firmware C code (no SP-404 or cross toolchain needed, just a C compiler).
# usage: sh src/tests/run_tests.sh
set -e
cd "$(dirname "$0")"
FW=../firmware
OUT=${TMPDIR:-/tmp}/sp404sx-extrafirmware-tests
mkdir -p "$OUT"
(cd "$FW" && python3 gen_ratio.py)
CC=${CC:-gcc}
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
for t in test_ui test_resampler test_persist test_chroma test_stream test_mute test_pan test_chop test_boot test_poly; do
  $CC -O1 -w $SAN -I"$FW" -o "$OUT/$t" $t.c -lm
  printf '%-16s ' "$t"
  "$OUT/$t" > "$OUT/$t.log" || { cat "$OUT/$t.log"; echo "FAILED: $t"; exit 1; }
  tail -1 "$OUT/$t.log"
done
# chop mode's test build A (its menu only): the same menu tests must pass without the rest
$CC -O1 -w $SAN -DCHOP_FULL=0 -I"$FW" -o "$OUT/test_mute_a" test_mute.c -lm
printf '%-16s ' "test_mute (A)"; "$OUT/test_mute_a" > "$OUT/test_mute_a.log" || { cat "$OUT/test_mute_a.log"; echo "FAILED: test_mute (A)"; exit 1; }
tail -1 "$OUT/test_mute_a.log"
$CC -O1 -w $SAN -DCHOP_FULL=0 -I"$FW" -o "$OUT/test_boot_a" test_boot.c -lm
printf '%-16s ' "test_boot (A)"; "$OUT/test_boot_a" > "$OUT/test_boot_a.log" || { cat "$OUT/test_boot_a.log"; echo "FAILED: test_boot (A)"; exit 1; }
tail -1 "$OUT/test_boot_a.log"
# chromatic poly's test build A (POL plays as MON)
$CC -O1 -w $SAN -DCHR_POL=0 -I"$FW" -o "$OUT/test_chroma_a" test_chroma.c -lm
printf '%-16s ' "test_chroma (A)"; "$OUT/test_chroma_a" > "$OUT/test_chroma_a.log" || { cat "$OUT/test_chroma_a.log"; echo "FAILED: test_chroma (A)"; exit 1; }
tail -1 "$OUT/test_chroma_a.log"
$CC -O1 -g -w $SAN -I"$FW" -o "$OUT/test_stress" test_stress.c
printf '%-16s ' test_stress; "$OUT/test_stress"
echo "all host tests passed"
