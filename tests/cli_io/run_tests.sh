#!/bin/sh
set -eu

compiler=$1
fixtures=tests/cli_io
work=$(mktemp -d build/cli-io.XXXXXX)
trap 'rm -rf "$work"' EXIT
ulimit -c 0

printf 'read X\n' > "$work/expected"
"$compiler" emit-c -o "$work/round-trip.c" "$fixtures/round_trip.sc"
gcc -std=c23 -O3 -fwrapv -Wall -Wextra -Werror -Iinclude -Istdlib \
    -o "$work/gcc" "$work/round-trip.c"
"$compiler" verify-filc -o "$work/filc" "$fixtures/round_trip.sc"
"$compiler" build --backend=native --target=x86_64-linux-gnu -o "$work/x64" "$fixtures/round_trip.sc"
"$compiler" build --backend=native --target=aarch64-linux-gnu -o "$work/a64" "$fixtures/round_trip.sc"
"$compiler" build --backend=native --target=x86_64-windows-msvc -o "$work/win.exe" "$fixtures/round_trip.sc"

check_round_trip() {
    label=$1
    shift
    if ! "$@" "$work/data" "$work/missing-file" > "$work/out" 2> "$work/err" ||
       ! cmp -s "$work/expected" "$work/out" || [ -s "$work/err" ]; then
        printf 'FAIL [M7 CLI I/O] %s round trip\n' "$label" >&2
        cat "$work/out" "$work/err" >&2
        exit 1
    fi
    printf 'PASS [M7 CLI I/O] %s write, read, EOF, close, and invalid descriptors\n' "$label"
}

check_round_trip 'GCC -O3' "$work/gcc"
check_round_trip 'native x86-64' "$work/x64"
check_round_trip 'native AArch64' qemu-aarch64 "$work/a64"
check_round_trip 'native Win64' timeout -k 5 90 env WINEDEBUG=-all \
    firejail --quiet --deterministic-exit-code /usr/bin/wine "$work/win.exe"
check_round_trip 'Fil-C' "$work/filc"

expect_rejected() {
    printf '%s\n' "$1" > "$work/rejected.sc"
    if "$compiler" check "$work/rejected.sc" > "$work/out" 2> "$work/err" ||
       ! grep -Fq "$2" "$work/err"; then
        printf 'FAIL [M7 CLI I/O] expected %s for %s\n' "$2" "$1" >&2
        cat "$work/err" >&2
        exit 1
    fi
}

expect_rejected 'int probe(char **args) { return sc_strlen(args[0]); }' 'SC0202'
expect_rejected 'int main(int count, char **args) { count += 1; return sc_strlen(args[1]); }' 'unmodified'
expect_rejected 'int main(int count, char **args) { char **alias = args; return sc_strlen(args[0]); }' 'only be subscripted'
expect_rejected 'int main(int count, char **args) { return sc_strlen(args[0]); } int again(char **args) { return main(1, args); }' 'CRT entry point only'
expect_rejected 'int main(int count, char **args) { args[0] = "other"; return 0; }' 'SC0229'
expect_rejected "int main(int count, char **args) { args[0][0] = 'x'; return 0; }" 'SC0229'

"$compiler" build --backend=native -o "$work/trap" "$fixtures/argv_trap.sc"
for scenario in past-end negative string-end; do
    status=0
    case "$scenario" in
        past-end) set -- ;;
        negative) set -- negative ;;
        string-end) set -- string end ;;
    esac
    { "$work/trap" "$@" > "$work/out" 2> "$work/err" || status=$?; } 2>/dev/null
    if [ "$status" -ne 132 ]; then
        printf 'FAIL [M7 CLI I/O] expected SIGILL on argv bounds, got %s\n' "$status" >&2
        exit 1
    fi
done
printf 'PASS [M7 CLI I/O] unsafe argv origins rejected and signed bounds trap\n'
