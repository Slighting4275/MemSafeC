#!/bin/sh
set -eu

compiler=$1
mkdir -p build/m14b
work=$(mktemp -d build/m14b/friction.XXXXXX)

check_pass() {
    label=$1
    shift
    "$compiler" emit-c -o "$work/$label.c" "$@"
    gcc -std=c23 -O3 -fwrapv -Wall -Wextra -Werror -Iinclude -Istdlib \
        -o "$work/$label-c" "$work/$label.c"
    "$work/$label-c"
    "$compiler" build --backend=native --target=x86_64-linux-gnu -o "$work/$label" "$@"
    "$work/$label"
}

check_fail() {
    label=$1 code=$2
    shift 2
    status=0
    "$compiler" check "$@" > "$work/$label.log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "error[$code]" "$work/$label.log"; then
        cat "$work/$label.log" >&2
        printf 'FAIL [M14b] %s: expected %s, compiler exit %s\n' "$label" "$code" "$status" >&2
        exit 1
    fi
}

check_pass shared tests/m14b/shared-main.sc tests/m14b/shared-helper.sc
check_fail shared-incompatible SC0227 tests/m14b/shared-main.sc tests/m14b/shared-incompatible.sc
printf '%s\n' 'struct Repeat { int x; };' 'struct Repeat { int x; };' > "$work/repeated.sc"
check_fail repeated SC0227 "$work/repeated.sc"
check_pass slice-io tests/m14b/slice-io.sc
check_fail slice-io-invalid SC0225 tests/m14b/slice-io-invalid.sc
check_pass disjoint-fields tests/m14b/disjoint-fields.sc
check_fail overlapping-fields SC0401 tests/m14b/overlapping-fields.sc
check_fail tagged-fields SC0401 tests/m14b/tagged-fields.sc
check_fail nullable-fields SC0501 tests/m14b/nullable-fields.sc
printf 'PASS [M14b] shared tags, slice extents, disjoint fields and their rejection controls (%s)\n' "$work"
