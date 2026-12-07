#!/bin/sh
set -eu

compiler=$1
object_root=$2
shift 2
fixtures=tests/native_coverage

build() {
    "$compiler" build --backend=native --target="$target" "$@"
}

expect_exit_42() {
    label=$1
    shift
    case "$target" in
        x86_64-linux-gnu) ;;
        aarch64-linux-gnu) set -- qemu-aarch64 "$@" ;;
        x86_64-windows-msvc)
            set -- timeout -k 5 120 env WINEDEBUG=-all firejail --quiet \
                --deterministic-exit-code /usr/bin/wine "$@"
            ;;
        *) printf 'FAIL [M6c] unsupported test target %s\n' "$target" >&2; exit 1 ;;
    esac
    rc=0
    "$@" || rc=$?
    if [ "$rc" -ne 42 ]; then
        printf 'FAIL [M6c %s] %s exited %s, expected 42\n' "$target" "$label" "$rc" >&2
        exit 1
    fi
    printf 'PASS [M6c %s] %s exited 42\n' "$target" "$label"
}

expect_resolution_error() {
    expected=$1
    shift
    rc=0
    output=$(build -o "$objects/m6c-rejected.exe" "$@" 2>&1) || rc=$?
    if [ "$rc" -ne 1 ] || ! printf '%s\n' "$output" | grep -Fq "error[SC0805]: $expected"; then
        printf 'FAIL [M6c %s] expected "%s" (exit 1), got exit %s\n%s\n' \
            "$target" "$expected" "$rc" "$output" >&2
        exit 1
    fi
    printf 'PASS [M6c %s] %s\n' "$target" "$expected"
}

for target do
    objects=$object_root/$target
    entry=$objects/m6c-entry.exe
    allocator=$objects/m6c-allocator.exe

    build --link-obj="$objects/entry.o" -o "$entry" "$fixtures/fragment.sc"
    expect_exit_42 'external main with argc and argv' "$entry" main

    expect_resolution_error "executable entry 'main' is defined in a non-executable section" \
        --link-obj="$objects/entry_data.o" "$fixtures/fragment.sc"
    expect_resolution_error "function 'm6c_data' is defined in a non-executable section" \
        --link-obj="$objects/entry.o" "$fixtures/call_data.sc"

    expect_resolution_error "undefined function 'malloc'" \
        "$fixtures/alloc_user.sc" "$fixtures/alloc_bridge.sc"
    build --link-obj="$objects/alloc.o" -o "$allocator" \
        "$fixtures/alloc_user.sc" "$fixtures/alloc_bridge.sc"
    expect_exit_42 'external malloc and free' "$allocator"
done
