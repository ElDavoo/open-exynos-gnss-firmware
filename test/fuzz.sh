#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# usage: fuzz.sh [SECONDS] [SEEDS...]   - random input for the firmware's lists and data bits, on the PC; needs clang with libFuzzer. JOBS=N processes
cd "$(dirname "$(realpath "$0")")/.."; S=${1:-60}; shift; O=out/fuzz; mkdir -p $O/corpus
${CLANG:-clang} -O2 -g -w -Ifw -fno-builtin -fwrapv -fsanitize=fuzzer,address,bounds,integer-divide-by-zero,null -fno-sanitize-recover=all test/fuzz-host.c test/div-pc.c fw/num.c fw/sig.c -o $O/fuzz || exit 1
for j in $(seq ${JOBS:-1}); do $O/fuzz -max_total_time=$S -max_len=6000 -timeout=5 -reload=5 -print_final_stats=1 -artifact_prefix=$O/ $O/corpus "$@" > $O/log$j 2>&1 & done; wait
grep -hE 'runtime error|ERROR: |SUMMARY' $O/log* | sort | uniq -c | sort -rn | head -20
echo "$(cat $O/log* | grep -oE 'executed_units: [0-9]+' | awk '{n += $2} END {print n + 0}') inputs, $(cat $O/log* | grep -oE 'cov: [0-9]+' | cut -d' ' -f2 | sort -n | tail -1) places reached"
