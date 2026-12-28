#!/usr/bin/env bash
# Instruction counts (M5) for an existing WORKDIR of reproduce.sh: ./callgrind.sh WORKDIR compiler...
set -eu
work=$1; shift
for c in "$@"; do for rom in "06-ld r,r.gb" "09-op r,r.gb"; do for v in before after; do
    n=$(valgrind --tool=callgrind --callgrind-out-file=/dev/null "$work/build-$v-$c/harness" time \
        "$work/before/scripts/test_roms/$rom" 1000000 2>&1 | sed -n 's/.*Collected *: *//p')
    echo "$c | $rom | $v | $n instructions for 1000000 ticks"
done; done; done
