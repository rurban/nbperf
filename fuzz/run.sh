#!/bin/sh
# Run the libFuzzer targets: fuzz/run.sh [seconds-per-target] [target...]
# Corpora persist in fuzz/corpus/<target>, crashes land in fuzz/artifacts/.
set -e
cd "$(dirname "$0")"
TIME=${1:-60}
[ $# -gt 0 ] && shift
TARGETS=${*:-"fuzz_nbperf fuzz_hash"}
WORDS=${WORDS:-/usr/share/dict/words}
mkdir -p artifacts corpus/fuzz_nbperf corpus/fuzz_hash

# seeds: every algorithm/hash combination on a few word and int sets
seed_nbperf() {
    d=corpus/fuzz_nbperf
    [ -n "$(ls -A $d)" ] && return
    i=0
    for o0 in 0 1 2 8 9 10 16 24 32 40 41 42 4 5 6 72 137 200; do
        for o1 in 0 1 4 9 14; do
            for n in 5 100 900; do
                {
                    printf "\\$(printf %o $o0)\\$(printf %o $o1)\\001"
                    if [ $((o0 & 4)) -ne 0 ]; then
                        head -c $((n * 8)) /dev/urandom
                    else
                        head -n $n "$WORDS"
                    fi
                } > $d/seed$i
                i=$((i + 1))
            done
        done
    done
}
seed_hash() {
    d=corpus/fuzz_hash
    [ -n "$(ls -A $d)" ] && return
    for len in 0 1 3 7 8 15 16 17 31 48 100; do
        for off in 0 1 5; do
            { printf "\\$(printf %o $off)"; head -c $((8 + len)) /dev/urandom; } \
                > $d/seed_${len}_$off
        done
    done
}

for t in $TARGETS; do
    seed_${t#fuzz_}
    echo "== $t (${TIME}s)"
    ./$t -max_total_time="$TIME" -max_len=65536 -timeout=20 \
        -print_final_stats=1 -artifact_prefix=artifacts/$t- corpus/$t
done
