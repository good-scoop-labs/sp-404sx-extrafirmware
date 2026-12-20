#!/bin/sh
# Restructure check: rebuild every supported build (today: the default build) and compare it with the baseline
# recorded in docs/DEV_NOTES.md. Prints one line: "same", the builds that differ (with the hash they gave), or, while
# a build has no confirmed baseline, "unconfirmed" with its hash.
# The default build's baseline: release v2.40 = v2.40 test build H, confirmed on hardware by the owner 2026-12-20
# (patterns while resampling test build B's, 3b98841d4c7c3751..., before it). build.py checks the fixed items, patch sites and audio bytes against
# src/tools/baseline.json.
# usage: sh src/tools/same.sh        (SH cross toolchain on PATH, or SH_PREFIX=<its bin directory>;
#                                     Roland's official file in official/sp404sx_up.bin)
cd "$(dirname "$0")/../.." || exit 2
[ -n "$SH_PREFIX" ] && PATH="$SH_PREFIX:$PATH" && export PATH
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
differ=""; unconfirmed=""
# name, expected SHA-256 ("": no confirmed baseline yet), environment
check() {
  name=$1; want=$2; shift 2
  if env "$@" python3 src/tools/build.py official/sp404sx_up.bin -o "$T/$name.bin" > "$T/$name.log" 2>&1; then
    got=$(python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$T/$name.bin")
  else
    differ="$differ $name (build failed: $(tail -1 "$T/$name.log"))"; return
  fi
  if [ -z "$want" ]; then unconfirmed="$unconfirmed $name ($got)"
  elif [ "$got" != "$want" ]; then differ="$differ $name ($got)"; fi
}
check default 961e76b0c24f47208c082e7f853b4a5aa3d08e98c3c21e349a75e361bc44a757
if [ -n "$differ" ]; then echo "differ:$differ"; exit 1; fi
if [ -n "$unconfirmed" ]; then echo "unconfirmed (no baseline until the hardware OK):$unconfirmed"; else echo same; fi
