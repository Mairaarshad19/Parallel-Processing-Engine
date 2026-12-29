#!/usr/bin/env bash
# Create a repeatable set of random text files for tests and benchmarks.
#
# Usage: scripts/generate_dataset.sh <output_dir> <num_files> <avg_size_kb> [seed]
#
# Examples:
#   scripts/generate_dataset.sh data 200 100        small preset for quick tests
#   scripts/generate_dataset.sh data 2000 200 42    large benchmark preset (about 400 MB)
#
# File sizes vary between 50% and 150% of the average so that size-based
# partitioning has something to balance. The words "error", "Error" and
# "ERROR" appear at a low, known rate so the search task has real matches.
# The same seed always produces the same files.

set -euo pipefail

if [ $# -lt 3 ] || [ $# -gt 4 ]; then
    echo "Usage: $0 <output_dir> <num_files> <avg_size_kb> [seed]" >&2
    exit 1
fi

out=$1
num=$2
avg_kb=$3
seed=${4:-42}

case "$num$avg_kb$seed" in
    *[!0-9]*) echo "num_files, avg_size_kb and seed must be whole numbers" >&2; exit 1 ;;
esac
if [ "$num" -lt 1 ] || [ "$avg_kb" -lt 1 ]; then
    echo "num_files and avg_size_kb must be at least 1" >&2
    exit 1
fi

# Spread the files over 10 sub folders so the recursive scan is exercised.
for d in 0 1 2 3 4 5 6 7 8 9; do
    mkdir -p "$out/d$d"
done

# awk's own rand() and srand() are not repeatable on every awk (mawk ignores the
# seed), so we use a tiny Park-Miller generator instead.
awk -v out="$out" -v num="$num" -v avg="$((avg_kb * 1024))" -v seed="$seed" '
function rnd() {
    state = (state * 16807) % 2147483647
    return state / 2147483647
}
BEGIN {
    state = (seed % 2147483646) + 1
    n = split("the of and to in is that for it as was with be by on not he this are or his from at which but have an had they you were their one all we can her has there been if more when will would who so no what up out about into than them only other new some could time these two may then do first any my now such like our over man me even most made after also did many before must through back years where much your way well down should because each just those people how too little state good very make world still own see men work long get here between both life being under never day same another know while last might us great old year off come since against go came right used take three", W, " ")
    nw = length(W)
    for (f = 1; f <= num; f++) {
        dir = out "/d" (f % 10)
        file = sprintf("%s/file_%05d.txt", dir, f)
        target = int(avg * (0.5 + rnd()))
        size = 0
        while (size < target) {
            words = 8 + int(rnd() * 8)
            line = ""
            for (j = 0; j < words; j++) {
                r = rnd()
                if (r < 0.004)      w = "error"
                else if (r < 0.006) w = "Error"
                else if (r < 0.007) w = "ERROR"
                else                w = W[1 + int(rnd() * nw)]
                line = (j == 0) ? w : line " " w
            }
            print line > file
            size += length(line) + 1
        }
        close(file)
    }
}'

echo "Created $num files (about ${avg_kb} KB each) in $out"
