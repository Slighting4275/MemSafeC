#!/bin/sh
set -eu
export LC_ALL=C

compiler=$1
mkdir -p build/m14c
work=$(mktemp -d build/m14c/audit.XXXXXX)

for isa in sse2 avx2 neon-linux neon-macos; do
    image="$work/$isa"
    set -- tools/sc_wav/main.sc tools/sc_wav/riff.sc tools/sc_wav/dsp.sc
    case "$isa" in
        neon-macos)
            set -- --target=aarch64-macos tests/m14c/macho-entry.sc tools/sc_wav/dsp.sc ;;
        neon-linux) set -- --target=aarch64-linux-gnu "$@" ;;
        *) set -- --target=x86_64-linux-gnu "--cpu-features=$isa" -g "$@" ;;
    esac
    "$compiler" build --backend=native -o "$image" "$@"
    llvm-objdump -d --print-imm-hex "$image" > "$image.dis"
    if [ "$isa" = avx2 ]; then
        llvm-dwarfdump --name=apply_gain --name=sum_squares --name=decode_pcm16 --name=decode_stereo_pcm16 \
            --name=quantize_pcm16 --name=peak_pcm16 --name=serialize_pcm16 "$image" > "$image.dwarf"
        awk '
            /DW_AT_name/ { name = $2; gsub(/["()]/, "", name) }
            /DW_AT_low_pc/ { start = $2; gsub(/[()]/, "", start) }
            /DW_AT_high_pc/ { end = $2; gsub(/[()]/, "", end); print name, start, end }
        ' "$image.dwarf" > "$image.ranges"
    fi
    awk -v "isa=$isa" -v "body_file=$image.bodies" -v "ranges=$image.ranges" \
        -f tests/m14c/hot_loops.awk "$image.dis" > "$image.loops"
    cat "$image.loops"
done
cmp "$work/neon-linux.bodies" "$work/neon-macos.bodies"
printf 'PASS [M14c] 12 vector bodies with one load each, no spills, reloads or bounds branches, 3/3 identical ELF/Mach-O NEON bodies\n'
printf 'Production DSP disassembly and loop bytes: %s\n' "$work"
