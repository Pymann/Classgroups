#!/usr/bin/env bash
# Instruction counts (M5) for an existing WORKDIR of reproduce.sh: ./callgrind.sh WORKDIR compiler...
# Two tick counts per ROM: their difference divided by the ticks between them leaves out start-up.
set -eu
work=$1; shift
count() {
    valgrind --tool=callgrind --callgrind-out-file=/dev/null "$work/build-$1-$2/harness" time \
        "$work/before/scripts/test_roms/$3" "$4" 2>&1 | sed -n 's/.*Collected *: *//p'
}
valgrind --version
for c in "$@"; do for rom in "06-ld r,r.gb" "09-op r,r.gb"; do for v in before after; do
    a=$(count $v "$c" "$rom" 1000000); b=$(count $v "$c" "$rom" 3000000)
    echo "$c | $rom | $v | 1M ticks $a | 3M ticks $b | per tick $(python3 -I -c "print(f'{($b-$a)/2e6:.2f}')")"
done; done; done
