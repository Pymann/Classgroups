#!/usr/bin/env bash
# Reproduces the case study: before and after builds of gbemu, and measures M1-M8.
#   ./reproduce.sh WORKDIR [compiler...]     (default compilers: g++ clang++)
# Environment: RUNS=11 TICKS=30000000 MAXLOAD=2 (waits until the machine is this quiet)
# Only for WORKDIRs that do not exist yet. Needs git, cmake, make, python3; valgrind is optional.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
work=${1:?usage: reproduce.sh WORKDIR [compiler...]}; shift
[ -e "$work" ] && { echo "$work exists already" >&2; exit 2; }
mkdir -p "$work"; work=$(cd "$work" && pwd)
[ $# -gt 0 ] || set -- g++ clang++
pin=26fbc1f5e265a221a7ede09f242b2353b44ff150
git clone -q https://github.com/jgilchrist/gbemu "$work/before"
git -C "$work/before" checkout -q $pin
cp -r "$work/before" "$work/after"
git -C "$work/after" apply "$here/gbemu.patch"
exec python3 -I "$here/measure.py" "$here" "$work" "$@"
