#!/bin/sh
set -eu
export LC_ALL=C

compiler=$1
fixtures=$2
bench=$3
mkdir -p build/m14c
work=$(mktemp -d build/m14c/bench.XXXXXX)
printf 'sc_wav benchmark directory: %s\n' "$work"

set -- tools/sc_wav/main.sc tools/sc_wav/riff.sc tools/sc_wav/dsp.sc
"$compiler" build --backend=native --target=x86_64-linux-gnu --cpu-features=sse2 -o "$work/sse2" "$@"
"$compiler" build --backend=native --target=x86_64-linux-gnu --cpu-features=avx2 -o "$work/avx2" "$@"
"$compiler" build --backend=native --target=aarch64-linux-gnu -o "$work/neon" "$@"

set -- -std=c23 -O3 -ffp-contract=off -Wall -Wextra -Werror tests/bench/sc_wav_reference.c
gcc -march=x86-64 -o "$work/plain-x64" "$@"
if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
    aarch64-linux-gnu-gcc -static -o "$work/plain-a64" "$@"
    aarch64-linux-gnu-gcc --version > "$work/plain-a64-toolchain.txt"
else
    zig cc -target aarch64-linux-musl -static -o "$work/plain-a64" "$@"
    zig version > "$work/plain-a64-toolchain.txt"
fi
gcc --version > "$work/plain-x64-toolchain.txt"

"$fixtures" "$work" > "$work/cases"
for arch in x64 a64; do
    checks=0
    while read -r name gain expected; do
        set -- "$work/plain-$arch" "$work/$name.in"
        if [ "$gain" != default ]; then set -- "$@" "$gain"; fi
        if [ "$arch" = a64 ]; then set -- qemu-aarch64 "$@"; fi
        status=0
        "$@" > "$work/reference-check.stdout" 2> "$work/reference-check.stderr" || status=$?
        if [ "$status" != "$expected" ] ||
            ! cmp -s "$work/$name.stdout" "$work/reference-check.stdout" ||
            ! cmp -s "$work/$name.stderr" "$work/reference-check.stderr"; then
            printf 'Plain C reference %s failed %s, exit %s (expected %s)\n' "$arch" "$name" "$status" "$expected" >&2
            exit 1
        fi
        checks=$((checks + 1))
    done < "$work/cases"
    printf 'Plain C reference %s matched %s fixtures\n' "$arch" "$checks"
done

timeout -k 5 600 taskset -c 1 "$bench" "$work" > "$work/summary.tsv"
cat "$work/summary.tsv"
printf 'Raw CPU 1 pairs, checksums, and stderr metrics: %s\n' "$work"
