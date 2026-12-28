#!/usr/bin/env bash
# Instructions per step for each variant, counted by Callgrind as the difference
# between a run of 3 million and a run of 1 million steps.
#   bench/instructions.sh build/bench
set -eu
count() { valgrind --tool=callgrind --callgrind-out-file=/dev/null "$1" "$2" "$3" 2>&1 |
          sed -n 's/.*Collected : \([0-9]*\).*/\1/p'; }
for k in group hand owner inplace virtual; do
    a=$(count "$1" $k 1000000); b=$(count "$1" $k 3000000)
    echo "$k $(( (b - a) / 20000 ))e-2" | awk '{ printf "%-8s %.3f\n", $1, $2 }'
done
