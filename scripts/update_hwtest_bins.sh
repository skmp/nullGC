#!/bin/sh
#rebuilds the hw-tests DOLs from source into hw-tests/bins (the nullgc-hwtest-bins submodule)
#reproducible w/ ubuntu 24.04 gcc-powerpc64-linux-gnu 13.x , commit + bump the submodule after
#usage: update_hwtest_bins.sh [out dir]
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/hw-tests/bins}
[ -d "$out" ] || { echo "update_hwtest_bins: no $out (git submodule update --init hw-tests/bins)"; exit 1; }
out=$(cd "$out" && pwd)
cd "$root"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cmake -S hw-tests -B "$tmp" -DNGC_PPC_QEMU=OFF >/dev/null
cmake --build "$tmp" >/dev/null
ls "$tmp"/*.dol >/dev/null
rm -f "$out"/*.dol
cp "$tmp"/*.dol "$out"/
ls -l "$out"/*.dol
