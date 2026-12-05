#!/bin/sh
# Restructure check: rebuild every supported build and compare it with the baseline recorded in docs/DEV_NOTES.md
# ("Restructure"). Prints one line: "same", or the builds that differ (with the hash they gave).
# usage: sh src/tools/same.sh        (SH cross toolchain on PATH, or SH_PREFIX=<its bin directory>;
#                                     Roland's official file in official/sp404sx_up.bin)
cd "$(dirname "$0")/../.." || exit 2
[ -n "$SH_PREFIX" ] && PATH="$SH_PREFIX:$PATH" && export PATH
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
differ=""
# name, expected SHA-256, environment (the default build last: it leaves its products in the tree)
check() {
  name=$1; want=$2; shift 2
  if env "$@" python3 src/tools/build.py official/sp404sx_up.bin -o "$T/$name.bin" > "$T/$name.log" 2>&1; then
    got=$(python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$T/$name.bin")
  else
    got="build failed: $(tail -1 "$T/$name.log")"
  fi
  [ "$got" = "$want" ] || differ="$differ $name ($got)"
}
check CHOP_STAGE=A 552e339fec10dddf95a2b8fc805613f74937e468136222c91b19d60921e4b252 CHOP_STAGE=A
check CHROMA_STAGE=A d85d7174ac90e9d316b394a6026352ada14f4a98cb17333b2ff2bb99872b94b6 CHROMA_STAGE=A
check default eab8a03e8def74fc1b9e28782c0872f92815012dccaebe9995c5de69d5e1b279
if [ -z "$differ" ]; then echo same; else echo "differ:$differ"; exit 1; fi
