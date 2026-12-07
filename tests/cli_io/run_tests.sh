#!/bin/sh
set -eu

compiler=$1
fixtures=tests/cli_io
work=$(mktemp -d build/cli-io.XXXXXX)
trap 'rm -rf "$work"' EXIT
ulimit -c 0

build_gcc() {
    "$compiler" emit-c -o "$1.c" "$2"
    gcc -std=c23 -O3 -fwrapv -Wall -Wextra -Werror -Iinclude -Istdlib -o "$1" "$1.c"
}

wine_run() {
    timeout -k 5 90 env WINEDEBUG=-all firejail --quiet --deterministic-exit-code /usr/bin/wine "$@"
}

printf 'read X\n' > "$work/expected"
build_gcc "$work/gcc" "$fixtures/round_trip.sc"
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
check_round_trip 'native Win64' wine_run "$work/win.exe"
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
expect_rejected 'int main(int count, int *args[]) { return 0; }' 'array-form argv requires char pointer elements'
expect_rejected 'int main(int count, char *args[]) { { size_t count = sc_strlen(args[0]); return (int)count; } }' 'original argc and argv'
expect_rejected 'int main(int count, char **args) { const char *arg = args[0]; const char *path = arg; arg = "changed"; return sc_open_read(path); }' 'SC0225'
expect_rejected 'int main(int count, char **args) { const char *arg = args[0]; const char *path = arg; (void)&arg; return sc_open_read(path); }' 'SC0225'
expect_rejected 'int main(int count, char **args) { const char *path = args[0]; { const char *path = path; return sc_open_read(path); } }' 'SC0225'
expect_rejected 'int main(int count, char **args) { const char *text = args[0]; const char *copy = text; (void)&text; return copy[0]; }' 'SC0225'
expect_rejected 'int byte(const char *text) { return text[0]; }' 'SC0202'

expect_bounds_trap() {
    status=0
    { "$@" > "$work/out" 2> "$work/err" || status=$?; } 2>/dev/null
    if [ "$status" -ne 132 ]; then
        printf 'FAIL [M7 CLI I/O] expected SIGILL, got %s for %s\n' "$status" "$1" >&2
        exit 1
    fi
}

"$compiler" build --backend=native -o "$work/trap" "$fixtures/argv_trap.sc"
expect_bounds_trap "$work/trap"
expect_bounds_trap "$work/trap" negative
expect_bounds_trap "$work/trap" string end
printf 'PASS [M7 CLI I/O] unsafe argv origins rejected and signed bounds trap\n'

build_gcc "$work/array-gcc" "$fixtures/argv_array.sc"
if grep -Fq '_sc_argi' "$work/array-gcc.c"; then
    printf 'FAIL [M7 CLI I/O] the proven argv bound was not elided\n' >&2
    exit 1
fi
"$work/array-gcc" X
"$compiler" build --backend=native -o "$work/array-native" "$fixtures/argv_array.sc"
"$work/array-native" X
printf 'PASS [M7 CLI I/O] array-form argv uses the CRT bound and elides a proven check\n'

build_gcc "$work/path-copy" "$fixtures/path_copy.sc"
"$work/path-copy" "$work/data"
"$compiler" build --backend=native -o "$work/path-copy-native" "$fixtures/path_copy.sc"
"$work/path-copy-native" "$work/data"
printf 'PASS [M7 CLI I/O] stable argument copies retain path provenance\n'

build_gcc "$work/byte-gcc" "$fixtures/argument_byte.sc"
"$work/byte-gcc" X
expect_bounds_trap "$work/byte-gcc" ''
"$compiler" build --backend=native -o "$work/byte-native" "$fixtures/argument_byte.sc"
"$work/byte-native" X
expect_bounds_trap "$work/byte-native" ''
printf 'PASS [M7 CLI I/O] named argument bytes are readable and trap at string end\n'

for case in file_mode fd_capacity; do
    build_gcc "$work/$case-gcc" "$fixtures/$case.sc"
    "$compiler" build --backend=native --target=x86_64-windows-msvc \
        -o "$work/$case.exe" "$fixtures/$case.sc"
done
"$work/file_mode-gcc" "$work/mode-gcc"
wine_run "$work/file_mode.exe" "$work/mode-win"
printf 'keep contents\n' > "$work/untouched"
for configuration in gcc wine; do
    cp "$work/untouched" "$work/capacity-$configuration"
    if [ "$configuration" = gcc ]; then set -- "$work/fd_capacity-gcc"
    else set -- wine_run "$work/fd_capacity.exe"
    fi
    "$@" "$work/data" "$work/capacity-$configuration" "$work/missing-file"
    cmp "$work/untouched" "$work/capacity-$configuration"
done
printf 'PASS [M7 CLI I/O] wrong-mode I/O errors and full descriptor tables preserve file contents\n'
