#!/bin/sh
# Restructure check: rebuild every supported build (the default build, and ADDON=1) and compare it with the baseline
# recorded in docs/DEV_NOTES.md. Prints one line: "same", the builds that differ (with the hash they gave), or, while
# a build has no confirmed baseline, "unconfirmed" with its hash.
# The default build's baseline: release v2.42 = v2.42 test build C, confirmed on hardware by the owner 2026-12-23
# ( release v2.41, cda27cfce5a5618b..., and v2.40, 961e76b0c24f4720..., before it; patterns while resampling test build B's, 3b98841d4c7c3751..., before it). build.py checks the fixed items, patch sites and audio bytes against
# src/tools/baseline.json.
# usage: sh src/tools/same.sh        (SH cross toolchain on PATH, or SH_PREFIX=<its bin directory>;
#                                     Roland's official file in official/sp404sx_up.bin)
cd "$(dirname "$0")/../.." || exit 2
[ -n "$SH_PREFIX" ] && PATH="$SH_PREFIX:$PATH" && export PATH
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
# name, expected SHA-256 ("": no confirmed baseline yet), environment -> its line in $T/name.differ or .unconfirmed.
# Each has its own build folder, so they can run side by side.
check() {
  name=$1; want=$2; shift 2
  if env "$@" BUILD_DIR="$T/$name" python3 src/tools/build.py official/sp404sx_up.bin -o "$T/$name.bin" > "$T/$name.log" 2>&1; then
    got=$(python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$T/$name.bin")
  else
    echo "$name (build failed: $(tail -1 "$T/$name.log"))" > "$T/$name.differ"; return
  fi
  if [ -z "$want" ]; then echo "$name ($got)" > "$T/$name.unconfirmed"
  elif [ "$got" != "$want" ]; then echo "$name ($got)" > "$T/$name.differ"
  else touch "$T/$name.same"; fi
}
check default 7f3eb2654bf3ea71e5e5081152444d942b8ae93dda80b79b33b3cb689a3c7f49 &
check addon 691b3fcfcfa381fcf1a5bb012ce7fb38576acd8393a98a8cd17c3d13f45970d2 ADDON=1 &   # the add-on host: test build B, confirmed on hardware by the owner 2026-12-23
wait
[ "$(ls "$T" | grep -cE '[.](same|differ|unconfirmed)$')" = 2 ] || { echo "differ: a check gave no result"; exit 1; }
differ=$(cd "$T" && cat -- *.differ 2>/dev/null | sed 's/^/ /'); unconfirmed=$(cd "$T" && cat -- *.unconfirmed 2>/dev/null | sed 's/^/ /')
if [ -n "$differ" ]; then echo "differ:$differ"; exit 1; fi
ok=$(cd "$T" && ls *.same 2>/dev/null | sed "s/[.]same//")
if [ -n "$unconfirmed" ]; then echo "same: $ok; unconfirmed (no baseline until the hardware OK):$unconfirmed"; else echo same; fi
