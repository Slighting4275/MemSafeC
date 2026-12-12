"""M19 native Mach-O loader and ABI checks on a Linux host."""
import hashlib
from pathlib import Path
import re
import resource
import signal
import struct
import subprocess
import sys
import tempfile


TARGETS = {"aarch64-macos": (0x100000C, 16384), "x86_64-macos": (0x1000007, 4096)}
RUNTIME = {"_open", "_read", "_write", "_close", "_mmap", "_munmap"}


def run(*args):
    result = subprocess.run(args, capture_output=True, text=True, timeout=60)
    assert result.returncode == 0 and not result.stderr, (args, result.returncode, result.stderr)
    return result.stdout


def read(data, fmt, offset):
    return struct.unpack_from(fmt, data, offset)


class Image:
    def __init__(self, path, target):
        self.path = path
        self.data = path.read_bytes()
        self.cpu, self.page = TARGETS[target]
        magic, cpu, _, kind, count, command_size, flags, _ = read(self.data, "<8I", 0)
        assert (magic, cpu, kind) == (0xFEEDFACF, self.cpu, 2)
        assert flags & 0x00200084 == 0x00200084
        position, end = 32, 32 + command_size
        assert end <= len(self.data)
        self.commands, self.segments, self.sections = {}, [], {}
        for _ in range(count):
            command, size = read(self.data, "<II", position)
            assert size >= 8 and size % 8 == 0 and position + size <= end
            body = self.data[position:position + size]
            if command == 0x19:
                name, vm, extent, offset, length, maximum, initial, nsects, _ = read(body, "<16s4Q4I", 8)
                name = name.rstrip(b"\0").decode()
                assert size == 72 + 80 * nsects and length <= extent
                assert vm % self.page == offset % self.page == 0 and offset + length <= len(self.data)
                _, _, _, prev_end, _, _ = self.segments[-1] if self.segments else ("", 0, 0, 0, 0, 0)
                assert vm >= prev_end and maximum == initial
                self.segments.append((name, offset, length, vm + extent, vm, initial))
                for i in range(nsects):
                    section, segment, addr, length, place, align = read(body, "<16s16sQQII", 72 + 80 * i)
                    assert segment.rstrip(b"\0").decode() == name
                    assert offset <= place and place + length <= offset + self.segments[-1][2]
                    assert addr == vm + place - offset and place % (1 << align) == 0
                    self.sections[section.rstrip(b"\0").decode()] = (addr, place, length)
            else:
                assert command not in self.commands
                self.commands[command] = body
            position += size
        assert position == end
        protections = {"__PAGEZERO": 0, "__TEXT": 5, "__DATA": 3, "__LINKEDIT": 1}
        names = [segment[0] for segment in self.segments]
        assert names in (["__PAGEZERO", "__TEXT", "__LINKEDIT"],
                         ["__PAGEZERO", "__TEXT", "__DATA", "__LINKEDIT"])
        for name, _, _, _, _, protection in self.segments:
            assert protections[name] == protection
        assert self.commands[0xC][24:].split(b"\0")[0] == b"/usr/lib/libSystem.B.dylib"
        assert self.commands[0xE][12:].split(b"\0")[0] == b"/usr/lib/dyld"
        self.entry, stack_size = read(self.commands[0x80000028], "<QQ", 8)
        _, text_off, text_size = self.sections["__text"]
        assert end <= text_off <= self.entry < text_off + text_size and stack_size == 0

    def linkedit(self, command):
        offset, length = read(self.commands[command], "<II", 8)
        _, start, size, _, _, _ = self.segments[-1]
        assert start <= offset and offset + length <= start + size
        return offset, self.data[offset:offset + length]

    def signed(self):
        start, blob = self.linkedit(0x1D)
        magic, length, count, kind, directory = read(blob, ">5I", 0)
        assert (magic, length, count, kind) == (0xFADE0CC0, len(blob), 1, 0)
        assert start % 16 == 0 and start + len(blob) == len(self.data)
        magic, length, _, flags, hashes, _, special, slots, limit = read(blob, ">9I", directory)
        assert magic == 0xFADE0C02 and directory + length <= len(blob)
        assert special == 0 and flags == 0x20002 and limit == start
        hash_size, hash_type, _, shift = read(blob, "4B", directory + 36)
        assert (hash_size, hash_type, 1 << shift) == (32, 2, self.page)
        assert slots == (limit + self.page - 1) // self.page and hashes + slots * 32 <= length
        for slot in range(slots):
            chunk = self.data[slot * self.page:min((slot + 1) * self.page, limit)]
            assert hashlib.sha256(chunk).digest() == blob[directory + hashes + 32 * slot:directory + hashes + 32 * (slot + 1)]

    def binds(self):
        offset, fixups = self.linkedit(0x80000034)
        exports, _ = self.linkedit(0x80000033)
        assert offset + len(fixups) <= exports
        version, starts, imports, strings, count, form, symbols_form = read(fixups, "<7I", 0)
        assert (version, form, symbols_form) == (0, 1, 0)
        assert count > 0, "expected libSystem symbol binds"
        assert 28 <= starts < imports <= strings <= len(fixups) and imports + 4 * count == strings
        names = []
        for i in range(count):
            word, = read(fixups, "<I", imports + i * 4)
            assert word & 0x1FF == 1   # library ordinal one, strong import
            name_start = strings + (word >> 9)
            names.append(fixups[name_start:fixups.index(0, name_start)].decode())
        assert len(set(names)) == count
        nsegs, = read(fixups, "<I", starts)
        assert nsegs == len(self.segments)
        binds = {}
        for i, segment in enumerate(self.segments):
            relative, = read(fixups, "<I", starts + 4 + 4 * i)
            if relative == 0:
                continue
            name, file_off, file_size, _, vm, protection = segment
            assert name == "__DATA" and protection == 3
            base = starts + relative
            size, page, form, segment_offset, maximum, pages = read(fixups, "<IHHQIH", base)
            assert (page, form, segment_offset, maximum) == (self.page, 6, vm - 0x100000000, 0)
            assert size == 22 + 2 * pages and base + size <= imports and pages * page == file_size
            for p in range(pages):
                at, = read(fixups, "<H", base + 22 + 2 * p)
                while at != 0xFFFF:
                    assert at % 8 == 0 and at + 8 <= page
                    address = file_off + p * page + at
                    bind, = read(self.data, "<Q", address)
                    assert bind >> 63 == 1 and (bind >> 24) & ((1 << 27) - 1) == 0
                    symbol = names[bind & 0xFFFFFF]
                    assert symbol not in binds
                    binds[symbol] = vm + p * page + at
                    stride = (bind >> 51) & 0xFFF
                    at = at + stride * 4 if stride else 0xFFFF
        assert set(binds) == set(names)
        return binds

    def disassemble(self):
        text = run("llvm-objdump", "--macho", "--disassemble", "--no-show-raw-insn", self.path)
        return [(int(pc, 16), insn) for pc, insn in re.findall(r"^([0-9a-f]+):\s+(.+)$", text, re.M)]


def build(compiler, target, output, *sources, debug=False):
    args = [compiler, "build", "--backend=native", "--target=" + target]
    if debug:
        args.append("-g")
    run(*args, "-o", output, *sources)
    return Image(output, target)


def run_entry(image, work, label, args, expected, bindings=None, map_failed=False, data=()):
    """Execute the actual linked text at the same segment-relative addresses.

    The Linux ELF adapter replaces only the dyld bind slots with local test
    functions. It calls LC_MAIN as a normal function, like dyld does.
    """
    arm = image.cpu == TARGETS["aarch64-macos"][0]
    source = work / f"{image.path.name}-{label}.S"
    binary = source.with_suffix(".elf")
    _, off, size, _, _, _ = image.segments[1]
    asm = ['.section .m19_text,"ax",@progbits', 'image_base:',
           f'.incbin "{image.path}",{off},{size}']
    if bindings:
        _, off, size, _, vm, _ = image.segments[2]
        asm += ['.section .m19_data,"aw",@progbits']
        pos = off
        for name, addr in sorted(bindings.items(), key=lambda bind: bind[1]):
            slot = off + addr - vm
            if slot != pos:
                asm.append(f'.incbin "{image.path}",{pos},{slot - pos}')
            asm.append(f'.quad stub{name}')
            pos = slot + 8
        asm.append(f'.incbin "{image.path}",{pos},{off + size - pos}')
    asm += [f'.set app_main,image_base+{image.entry}', '.text', '.globl _start', '_start:', *args]
    if arm:
        asm += ['bl app_main', 'mov x8, #93', 'svc #0']
    else:
        asm += ['call app_main', 'mov %eax, %edi', 'mov $60, %eax', 'syscall']
    source.write_text("\n".join([*asm, *data]) + "\n")
    triple = "aarch64-linux-gnu" if arm else "x86_64-linux-gnu"
    command = ["clang", "--target=" + triple, "-fuse-ld=lld", "-nostdlib", "-static", "-ffreestanding",
               "-fno-stack-protector", "-Wl,-T,tests/m19/linux-image.ld", "-o", binary, source]
    if bindings:
        command += [f"-DM19_MAP_FAILED={int(map_failed)}", "tests/m19/open-stub.S", "tests/m19/runtime-stubs.c"]
    run(*command)
    launcher = ["qemu-aarch64", binary] if arm else [binary]
    result = subprocess.run(launcher, capture_output=True, timeout=5, cwd=work)
    assert result.returncode == expected, (label, launcher, result.returncode, expected, result.stderr)


def assert_abi(image, binds):
    """Identify each import call from the actual PC-relative reference."""
    insns = image.disassemble()
    assert insns
    assert all(insn.split()[0] not in ("svc", "syscall") for _, insn in insns)
    arm = image.cpu == TARGETS["aarch64-macos"][0]
    text_addr, text_off, _ = image.sections["__text"]
    by_slot = {slot: name for name, slot in binds.items()}
    windows = {name: [] for name in binds}
    for i, (pc, insn) in enumerate(insns):
        place = text_off + pc - text_addr
        if arm and insn.startswith("blr\tx16"):
            adrp, load = read(image.data, "<II", place - 8)
            if adrp & 0x9F00001F != 0x90000010 or load & 0xFFC003FF != 0xF9400210:
                continue
            pages = ((adrp >> 29) & 3) | ((adrp >> 5) & 0x7FFFF) << 2
            if pages & 0x100000:
                pages -= 0x200000
            slot = ((pc - 8) & ~0xFFF) + pages * 4096 + ((load >> 10) & 0xFFF) * 8
        elif not arm and image.data[place:place + 2] == b"\xff\x15":
            delta, = read(image.data, "<i", place + 2)
            slot = pc + 6 + delta
        else:
            continue
        assert slot in by_slot, (image.path, pc, slot)
        windows[by_slot[slot]].append([op.replace("\t", " ") for _, op in insns[max(0, i - 9):i + 4]])
    assert all(windows.values()), (image.path, windows)
    return windows


def assert_runtime_disassembly(image, windows, writes=True):
    arm = image.cpu == TARGETS["aarch64-macos"][0]
    for call in windows["_open"]:
        text = "\n".join(call)
        if arm:
            assert re.search(r"sub sp, sp, #0x10\nmov x9, #0x1a4\nstr x9, \[sp\]", text), text
            assert re.search(r"blr x16\nadd sp, sp, #0x10\nsxtw x0, w0", text), text
        else:
            assert re.search(r"movl \$0x1a4, %edx\nxorl %eax, %eax\ncallq", text), text
    flags = "0x601" if writes else "0x0"
    open_flags = f"mov x1, #{flags}" if arm else f"movl ${flags}, %esi"
    assert any(open_flags in call for call in windows["_open"])
    for call in windows["_mmap"]:
        text = "\n".join(call)
        if arm:
            assert all(item in text for item in ("mov x2, #0x3", "mov x3, #0x1002",
                       "mov x4, #-0x1", "mov x5, #0x0", "cmn x0, #0x1", "csel x0, xzr, x0, eq")), text
        else:
            assert all(item in text for item in ("$0x3, %edx", "$0x1002, %ecx",
                       "$-0x1, %r8", "$0x0, %r9d", "cmpq $-0x1, %rax", "cmoveq %rdx, %rax")), text


def runtime(compiler, work):
    for target in TARGETS:
        image = build(compiler, target, work / target, "tests/m19/runtime.sc")
        image.signed()
        binds = image.binds()
        assert set(binds) == RUNTIME
        assert_runtime_disassembly(image, assert_abi(image, binds))
        run_entry(image, work, "mapped", [], 42, binds)
        run_entry(image, work, "map-failed", [], 43, binds, map_failed=True)
        print(f"PASS [M19 runtime] {target} binds, signature, Darwin call ABI and POSIX failure returns")


def checked_argv(compiler, work):
    restrictions = {
        "modified-count": ('int main(int argc, char *argv[]) { argc = 1; return argv[0][0]; }',
                           "checked argv access requires argc to remain unmodified"),
        "escaped-vector": ('int main(int argc, char *argv[]) { char **v = argv; return argv[0][0]; }',
                           "argv may only be subscripted"),
        "called-main": ('int main(int argc, char *argv[]) { return argv[0][0]; }\n'
                        'int call_main(int n, char **v) { return main(n, v); }',
                        "main with checked argv access is a CRT entry point only"),
    }
    argv_work = work / "argv"
    argv_work.mkdir()
    for target in TARGETS:
        arm = target == "aarch64-macos"
        image = build(compiler, target, argv_work / target, "tests/m19/argv.sc")
        image.signed()
        data = ('.p2align 3', 'argument_vector:', '.quad argument_text, argument_text, argument_text, 0',
                'argument_text:', '.asciz "A"')
        trap = -signal.SIGTRAP if arm else -signal.SIGILL
        for label, count, expected in (("valid", 1, 42), ("negative", 2, trap),
                                       ("equal-count", 3, trap), ("zero-null", 0, trap)):
            args = [f"mov w0, #{count}"] if arm else [f"mov ${count}, %edi"]
            if arm:
                args.append("adr x1, argument_vector" if count else "mov x1, xzr")
            else:
                args.append("lea argument_vector(%rip), %rsi" if count else "xor %esi, %esi")
            run_entry(image, argv_work, label, args, expected, data=data)
        for label, (source, message) in restrictions.items():
            probe = argv_work / f"{label}.sc"
            probe.write_text(source + "\n")
            result = subprocess.run([compiler, "check", "--target=" + target, probe],
                                    capture_output=True, text=True, timeout=30)
            assert result.returncode == 1 and "SC0202" in result.stderr and message in result.stderr, result.stderr
        print(f"PASS [M19 argv] {target} valid, negative, equal-count, zero/null and CRT restrictions")


def dsym(image):
    return Path(str(image.path) + ".dSYM") / "Contents/Resources/DWARF" / image.path.name


def dwarf_bounds(companion, name):
    dump = run("llvm-dwarfdump", "--name=" + name, companion)
    low, high = (int(re.search(r"DW_AT_" + key + r"_pc\s+\((0x[0-9a-f]+)\)", dump).group(1), 16)
                 for key in ("low", "high"))
    return low, high if high > low else low + high


def pack_traps(image, companion):
    source = Path("tools/sc_pack/codec.sc")
    lines = source.read_text().splitlines()
    cases = (
        ("pack_find_matches", 4, "while (length < limit &&", ("ldrb", "ldrb", "cmp", "b.eq", "b")),
        ("pack_decode_tokens", 1, "output[pos + i] = output[source + i]", ("ldrb", "strb", "add", "b")),
    )
    insns = image.disassemble()
    for function, count, marker, body_ops in cases:
        low, high = dwarf_bounds(companion, function)
        body = {pc: op for pc, op in insns if low <= pc < high}
        traps = [pc for pc, op in body.items() if op.split()[0] == "brk"]
        assert len(traps) == count, (image.path, function, traps)
        line, = (i for i, text in enumerate(lines, 1) if marker in text)
        cold, = (pc for pc in traps if f"Line info: file '{source}', line {line}," in
                 run("llvm-dwarfdump", f"--lookup={pc:#x}", companion))
        jump, = (pc for pc, op in body.items() if op == f"b\t{cold:#x}")
        assert body[jump - 8].startswith("cmp\t") and body[jump - 4].startswith("b.eq\t")
        exhaustion, = (pc for pc, op in body.items() if op == f"b\t{jump - 8:#x}")
        assert body[exhaustion - 8].startswith("cmp\t") and body[exhaustion - 4].startswith("b.lo\t")
        hot = int(body[exhaustion - 4].split()[1], 16)
        assert tuple(body[hot + 4 * i].split()[0] for i in range(len(body_ops))) == body_ops
    print("PASS [M19 pack] AArch64 Mach-O trap floors 4/1, shared cold exhaustion and unchecked inner byte ops")


def owned_arrays(compiler, work):
    sources = ("tests/owned_arrays/take.sc", "tests/pass/20_owned_array_field.sc")
    for target in TARGETS:
        for source in sources:
            output = work / f"{target}-{Path(source).stem}"
            plain = build(compiler, target, output, source)
            debug = build(compiler, target, output.with_suffix(".debug"), source, debug=True)
            for image in (plain, debug):
                image.signed()
                run_entry(image, work, image.path.name, [], 0)
            _, off, size = plain.sections["__text"]
            assert plain.sections["__text"] == debug.sections["__text"]
            assert plain.data[off:off + size] == debug.data[off:off + size]
            companion = dsym(debug)
            verification = run("llvm-dwarfdump", "--verify", companion)
            assert "No errors." in verification and "warning:" not in verification.lower()
            if source == sources[1]:
                for name in ("_sc_i0", "_sc_i1"):
                    die = run("llvm-dwarfdump", "--show-parents", f"--name={name}", companion)
                    assert "DW_TAG_lexical_block" in die and re.search(r"DW_AT_artificial\s+\(true\)", die)
                user = run("llvm-dwarfdump", "--name=values", "--name=variants", companion)
                assert '"values"' in user and '"variants"' in user and "DW_AT_artificial" not in user
        print(f"PASS [owned arrays] {target} indexed take, reverse drops, signature, DWARF and text parity")


def shipping(compiler, work):
    cli_sources = {
        "sc_inspect": ["report", "elf64", "pe32plus", "macho64", "main"],
        "sc_wav": ["main", "riff", "dsp"],
        "sc_img": ["main", "codec", "pixels"],
        "sc_pack": ["main", "frame", "codec", "crc"],
    }
    for target in TARGETS:
        for cli, parts in cli_sources.items():
            sources = [Path("tools") / cli / (part + ".sc") for part in parts]
            image = {}
            for variant in ("plain", "plain-repeat", "debug", "debug-repeat"):
                path = work / target / variant / cli
                path.parent.mkdir(parents=True, exist_ok=True)
                image[variant] = build(compiler, target, path, *sources, debug=variant.startswith("debug"))
            plain, debug = image["plain"], image["debug"]
            for output in (plain, debug):
                output.signed()
                binds = output.binds()
                assert set(binds) == RUNTIME
                assert_runtime_disassembly(output, assert_abi(output, binds), writes=False)
            assert plain.entry == debug.entry
            _, off, size = plain.sections["__text"]
            assert plain.sections["__text"] == debug.sections["__text"]
            assert plain.data[off:off + size] == debug.data[off:off + size]
            assert plain.data == image["plain-repeat"].data and debug.data == image["debug-repeat"].data
            companion = dsym(debug)
            assert companion.read_bytes() == dsym(image["debug-repeat"]).read_bytes()
            uuids = re.findall(r"^UUID: ([-A-Fa-f0-9]+)", run("llvm-dwarfdump", "--uuid", debug.path, companion), re.M)
            assert len(uuids) == 2 and uuids[0] == uuids[1]
            verification = run("llvm-dwarfdump", "--verify", companion)
            assert "No errors." in verification and "warning:" not in verification.lower()
            low, _ = dwarf_bounds(companion, "main")
            assert low == 0x100000000 + debug.entry
            if target == "aarch64-macos" and cli == "sc_pack":
                pack_traps(debug, companion)
            print(f"PASS [M19 CLI] {target} {cli} entry, binds, ABI, signature, dSYM and reproducibility")


if __name__ == "__main__":
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    root = Path("build/tests").resolve()
    root.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="m19-", dir=root))
    mode = sys.argv[2] if len(sys.argv) == 3 else "runtime"
    {"runtime": runtime, "argv": checked_argv, "shipping": shipping,
     "owned-arrays": owned_arrays}[mode](sys.argv[1], work)
