#!/bin/sh
set -eu

compiler=$1
fixtures=$2
mkdir -p build/m14b
work=$(mktemp -d build/m14b/parity.XXXXXX)
"$fixtures" "$work" > "$work/cases"

set -- tools/sc_wav/main.sc tools/sc_wav/riff.sc tools/sc_wav/dsp.sc
"$compiler" emit-c -o "$work/sc_wav.c" "$@"
gcc -std=c23 -O3 -fwrapv -Wall -Wextra -Werror -Iinclude -Istdlib \
    -o "$work/backend-a" "$work/sc_wav.c"
"$compiler" build --backend=native --target=x86_64-linux-gnu --cpu-features=sse2 -o "$work/sse2" "$@"
"$compiler" build --backend=native --target=x86_64-linux-gnu --cpu-features=avx2 -o "$work/avx2" "$@"
"$compiler" build --backend=native --target=aarch64-linux-gnu -o "$work/neon" "$@"
"$compiler" build --backend=native --target=x86_64-windows-msvc -o "$work/win64.exe" "$@"
"$compiler" verify-filc -o "$work/filc" "$@"

run() {
    case "$target" in
        neon) qemu-aarch64 "$work/neon" "$@" ;;
        win64) timeout -k 5 90 env WINEDEBUG=-all WINEDLLOVERRIDES=winedbg.exe=d \
            firejail --quiet --deterministic-exit-code /usr/bin/wine "$work/win64.exe" "$@" ;;
        avx2)
            if [ "$avx2" = native ]; then "$work/avx2" "$@"
            else qemu-x86_64 -cpu max "$work/avx2" "$@"; fi ;;
        *) "$work/$target" "$@" ;;
    esac
}

avx2=emulated
if [ "$(uname -m)" = x86_64 ] &&
    grep -Eq '^flags[[:space:]]*:.*[[:space:]]avx2([[:space:]]|$)' /proc/cpuinfo; then
    avx2=native
fi
printf 'configuration\tcase\texit\tstdout_sha256\n' > "$work/results.tsv"
for target in backend-a sse2 avx2 neon win64 filc; do
    valid=0
    rejected=0
    while read -r name gain expected; do
        set -- "$work/$name.in"
        if [ "$gain" != default ]; then set -- "$@" "$gain"; fi
        status=0
        run "$@" > "$work/$target.stdout" 2> "$work/$target.stderr" || status=$?
        # Wine or its wrapper can time out after the guest has written both
        # streams. Preserve that attempt and require an exact exit on retry.
        if [ "$target" = win64 ] && [ "$status" -eq 124 ] &&
            cmp -s "$work/$name.stdout" "$work/$target.stdout" &&
            cmp -s "$work/$name.stderr" "$work/$target.stderr"; then
            mv "$work/$target.stdout" "$work/$name.first-wine.stdout"
            mv "$work/$target.stderr" "$work/$name.first-wine.stderr"
            printf 'INFO [M14b] Wine timed out after matching both streams for %s, retrying once (%s)\n' \
                "$name" "$work" >&2
            status=0
            run "$@" > "$work/$target.stdout" 2> "$work/$target.stderr" || status=$?
        fi
        if [ "$status" != "$expected" ] ||
            ! cmp -s "$work/$name.stdout" "$work/$target.stdout" ||
            ! cmp -s "$work/$name.stderr" "$work/$target.stderr"; then
            printf 'FAIL [M14b] %s %s: exit %s (expected %s), logs in %s\n' \
                "$target" "$name" "$status" "$expected" "$work" >&2
            diff -u "$work/$name.stderr" "$work/$target.stderr" >&2 || true
            cmp "$work/$name.stdout" "$work/$target.stdout" >&2 || true
            exit 1
        fi
        checksum=$(sha256sum "$work/$target.stdout")
        printf '%s\t%s\t%s\t%s\n' "$target" "$name" "$status" "${checksum%% *}" >> "$work/results.tsv"
        if [ "$expected" -eq 0 ]; then valid=$((valid + 1)); else rejected=$((rejected + 1)); fi
    done < "$work/cases"
    mode=$target
    if [ "$target" = avx2 ]; then mode="avx2 ($avx2)"; fi
    printf 'PASS [M14b] %s: %d WAV outputs and reports, %d rejected cases\n' "$mode" "$valid" "$rejected"
done
printf 'M14b parity results and output SHA-256 checksums: %s/results.tsv\n' "$work"
