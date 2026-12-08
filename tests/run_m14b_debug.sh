#!/bin/sh
set -eu
export LC_ALL=C

compiler=$1
fixtures=$2
mkdir -p build/m14b
work=$(mktemp -d build/m14b/debug.XXXXXX)
"$fixtures" "$work" > "$work/fixtures"
fixture="$work/stereo-double-clipping.in"

source_line() {
    awk -v needle="$2" '
        index($0, needle) { line = NR; ++count }
        END { if (count != 1) exit 1; print line }
    ' "$1"
}

{
    riff=tools/sc_wav/riff.sc
    dsp=tools/sc_wav/dsp.sc
    printf 'tbreak %s:%s\n' "$riff" "$(source_line "$riff" 'input->channels = channels;')"
    printf 'tbreak %s:%s\n' "$dsp" "$(source_line "$dsp" 'return (int16_t)bits;')"
    printf 'tbreak %s:%s\n' "$dsp" "$(source_line "$dsp" 'apply_gain(channel->scaled, gain);')"
} > "$work/breakpoints.gdb"

check_dwarf() {
    readelf --debug-dump=info,decodedline,frames "$debug" > "$debug.readelf" 2> "$debug.readelf.stderr"
    test ! -s "$debug.readelf.stderr"
    grep -Eq '^[[:space:]]*Version:[[:space:]]+4$' "$debug.readelf"
    grep -q 'riff\.sc' "$debug.readelf"
    grep -q 'dsp\.sc' "$debug.readelf"
    grep -q 'FDE cie=' "$debug.readelf"

    llvm-dwarfdump --verify "$debug" > "$debug.dwarf" 2> "$debug.dwarf.stderr"
    test ! -s "$debug.dwarf.stderr"
    grep -q 'No errors\.' "$debug.dwarf"
    if grep -q 'warning:' "$debug.dwarf"; then cat "$debug.dwarf" >&2; return 1; fi

    for section in .text .eh_frame; do
        llvm-objcopy --dump-section "$section=$plain$section" "$plain" "$work/objcopy"
        llvm-objcopy --dump-section "$section=$debug$section" "$debug" "$work/objcopy"
        test -s "$debug$section"
        cmp "$plain$section" "$debug$section"
    done
    printf 'PASS [M14b] %s: readelf and LLVM DWARF 4, .text/.eh_frame byte-identical with and without -g\n' "$isa"
}

gdb_run() {
    timeout -k 5 30 "$gdb" -q -nx --batch -iex 'set debuginfod enabled off' \
        -ex 'set disable-randomization off' -x "$work/breakpoints.gdb" \
        "$@" -x tests/m14b/wav.gdb "$debug"
}

remote_debug() (
    emulator=$1
    shift
    socket="$work/$isa.sock"
    "$emulator" "$@" -g "$socket" "$debug" "$fixture" double \
        > "$debug.inferior.stdout" 2> "$debug.inferior.stderr" &
    guest=$!
    trap 'kill "$guest" 2>/dev/null || true; wait "$guest" 2>/dev/null || true' EXIT
    trap 'exit 1' HUP INT TERM
    tries=0
    while [ ! -S "$socket" ] && kill -0 "$guest" 2>/dev/null && [ "$tries" -lt 100 ]; do
        tries=$((tries + 1))
        sleep 0.05
    done
    if [ ! -S "$socket" ]; then cat "$debug.inferior.stderr" >&2; return 1; fi
    gdb_run -ex "target remote $socket" -ex continue
)

check_gdb() {
    gdb=$(command -v gdb)
    runner='native x86-64'
    if [ "$isa" = neon ]; then
        gdb=$(command -v gdb-multiarch || command -v gdb)
        runner=qemu-aarch64
    else
        status=0
        gdb_run -ex "run $fixture double > $debug.inferior.stdout 2> $debug.inferior.stderr" \
            > "$debug.native.gdb" 2>&1 || status=$?
        if [ "$status" -ne 0 ]; then
            if grep -qi 'ptrace: Operation not permitted' "$debug.native.gdb" ||
               { [ "$isa" = avx2 ] && ! grep -Eq '^flags[[:space:]]*:.*[[:space:]]avx2([[:space:]]|$)' /proc/cpuinfo; }; then
                runner=qemu-x86_64
            else
                cat "$debug.native.gdb" >&2
                return "$status"
            fi
        else
            cp "$debug.native.gdb" "$debug.gdb"
        fi
    fi

    case "$runner" in
        qemu-aarch64) remote_debug "$runner" > "$debug.gdb" 2>&1 || { cat "$debug.gdb" >&2; return 1; } ;;
        qemu-x86_64) remote_debug "$runner" -cpu max > "$debug.gdb" 2>&1 || { cat "$debug.gdb" >&2; return 1; } ;;
    esac
    LC_ALL=C awk '
        /^M14B / { stop = $2 }
        /^#0 +read_format .* at tools\/sc_wav\/riff\.sc:/ && stop == "parser" { parser = 1 }
        /^#1 +.*wav_read_header .* at tools\/sc_wav\/riff\.sc:/ && stop == "parser" { parser += 1 }
        /^#2 +.*main .* at tools\/sc_wav\/main\.sc:/ && stop == "parser" { parser += 1 }
        /^#0 +pcm16_sample .* at tools\/sc_wav\/dsp\.sc:/ && stop == "decode" { decode = 1 }
        /^#1 +.*wav_process_block .* at tools\/sc_wav\/dsp\.sc:/ && stop == "decode" { decode_caller = 1 }
        /^#2 +.*filter .* at tools\/sc_wav\/main\.sc:/ && stop == "decode" { decode_filter = 1 }
        /^#3 +.*main .* at tools\/sc_wav\/main\.sc:/ && stop == "decode" { decode_main = 1 }
        /^#0 +finish_channel .* at tools\/sc_wav\/dsp\.sc:/ && stop == "finish" { finish = 1 }
        END { exit !(parser == 3 && decode == 1 && decode_caller && decode_filter && decode_main && finish == 1) }
    ' "$debug.gdb" || { cat "$debug.gdb" >&2; return 1; }
    grep -qx 'parser channels=2 rate=44100 frame_bytes=4' "$debug.gdb"
    grep -Eq '^decode ptr=0x[1-9a-f][0-9a-f]* len=36 frame_bytes=4 first=0,128$' "$debug.gdb"
    grep -Eq '^finish gain=2 ptr=0x[1-9a-f][0-9a-f]* len=9 first=-32768$' "$debug.gdb"
    printf 'PASS [M14b] %s GDB (%s): parser and inline DSP frames, local scalars, byte and float slice values\n' "$isa" "$runner"
}

for isa in sse2 avx2 neon; do
    set -- tools/sc_wav/main.sc tools/sc_wav/riff.sc tools/sc_wav/dsp.sc
    case "$isa" in
        neon) set -- --target=aarch64-linux-gnu "$@" ;;
        *) set -- --target=x86_64-linux-gnu "--cpu-features=$isa" "$@" ;;
    esac
    plain="$work/$isa"
    debug="$plain-g"
    "$compiler" build --backend=native -o "$plain" "$@"
    "$compiler" build --backend=native -g -o "$debug" "$@"
    check_dwarf
    check_gdb
done
printf 'M14b sc_wav debug logs: %s\n' "$work"
