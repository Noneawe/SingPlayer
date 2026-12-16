#!/bin/sh
# Regression check from scratch: clean configure + build of three configurations (normal, ASan+UBSan, dev capture), ctest in each, and the
# golden-signature check against a disc or ISO you supply (read-only; nothing is written next to it). Build trees go to ./build-regress-*.
# usage: tools/regress.sh [--source <iso|/dev/srN>]   (without --source the golden check is skipped)
set -eu
cd "$(dirname "$0")/.."
SRC=""; [ "${1:-}" = "--source" ] && SRC="$2"
fail=0
for cfg in normal san dev; do
  d="build-regress-$cfg"; rm -rf "./$d"
  case $cfg in
    normal) opts="-DCMAKE_BUILD_TYPE=Debug" ;;
    san)    opts="-DCMAKE_BUILD_TYPE=Debug -DKC_SANITIZE=ON" ;;
    dev)    opts="-DCMAKE_BUILD_TYPE=Debug -DKC_DEV_CAPTURE=ON" ;;
  esac
  echo "== $cfg: configure + build"
  cmake -S . -B "$d" -G Ninja $opts >/dev/null && cmake --build "$d" -j 2>&1 | grep -E "warning|error" || true
  echo "== $cfg: ctest"; ctest --test-dir "$d" 2>&1 | grep -E "tests passed|Failed|\*\*\*" || fail=1
  if [ -n "$SRC" ]; then echo "== $cfg: golden"; "./$d/karaoke-golden" --source "$SRC" --file tests/golden/SINGSTAR_SP_POL.golden 2>&1 | tail -3 || fail=1; fi
done
echo "done (fail=$fail); build trees: build-regress-normal build-regress-san build-regress-dev"
exit $fail
