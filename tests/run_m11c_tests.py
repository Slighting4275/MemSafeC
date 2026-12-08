"""Verify DWARF and unwind coverage, then debug multi-file native builds."""

import os
from pathlib import Path
import re
import shlex
import shutil
import sys

from run_m11a_tests import capture, inspect, read_frame_records, run_remote, section, verify_llvm_frames
from run_m11b_tests import CONFIGS, gdb_commands, verify_llvm_dwarf, verify_sections
from sc_inspect_parity import DEBUG_WORK, SOURCES, TOOL, fnv1a, inspector_path


WORK = Path("build/tests/m11c")
CALLER = Path("tests/m11c/caller.sc")
CHECKS = Path("tests/m11c/checks.sc")


def build_pair(compiler, config, name, sources, *, debug_binary=None, extra=()):
    target, cpu = CONFIGS[config]
    command = [compiler, "build", "--backend=native", f"--target={target}", cpu, *extra]
    plain = WORK / f"{config}-{name}"
    capture([*command, "-o", plain, *sources])
    if debug_binary is None:
        debug_binary = WORK / f"{config}-{name}-g"
        capture([*command, "-g", "-o", debug_binary, *sources])
    return plain, debug_binary


def subprogram_ranges(dump):
    # Abstract and inlined DIEs have no low/high PC pair. The native linker
    # contributes one additional FDE for the entry trampoline.
    parts = re.split(r"(?m)^\s*<\d+><[0-9a-f]+>: Abbrev Number: \d+(?: \((\w+)\))?\s*$", dump)
    ranges = set()
    for tag, body in zip(parts[1::2], parts[2::2]):
        if tag == "DW_TAG_subprogram":
            low = re.search(r"DW_AT_low_pc\s*:\s*(0x[0-9a-f]+)", body)
            high = re.search(r"DW_AT_high_pc\s*:\s*(0x[0-9a-f]+)", body)
            assert bool(low) == bool(high), body
            if low:
                start = int(low[1], 16)
                ranges.add((start, start + int(high[1], 16)))
    assert ranges, dump
    return ranges


def verify_pair(plain, debug, arm, llvm):
    headers, dump = verify_sections(debug)
    verify_llvm_dwarf(debug, llvm)
    plain_headers = inspect(["readelf", "-SWl", plain])
    plain_image, debug_image = plain.read_bytes(), debug.read_bytes()
    for name in (".text", ".eh_frame"):
        assert section(plain_image, plain_headers, name) == section(debug_image, headers, name), (debug, name)

    text_pc, text, _ = section(debug_image, headers, ".text")
    frames = read_frame_records(debug, headers, debug_image, arm)
    verify_llvm_frames(debug, llvm, len(frames))
    spans = subprogram_ranges(dump)
    entry = set(frames) - spans
    assert spans <= frames.keys() and len(entry) == 1, (debug, spans, list(frames))
    assert next(iter(entry))[0] == text_pc, (debug, entry)
    end = text_pc
    for first, last in frames:
        assert end <= first < last <= text_pc + len(text), (debug, first, last)
        end = last
    assert end == text_pc + len(text), (debug, end)
    methods = "readelf and LLVM" if llvm else "readelf"
    print(f"PASS [M11c] {debug.name}: {methods}, {len(frames)} FDEs, .text/.eh_frame byte-identical")


class GdbRunner:
    def __init__(self, arm):
        self.gdb = (shutil.which("gdb-multiarch") if arm else None) or shutil.which("gdb")
        self.arm = arm
        self.remote = arm
        self.emulator = "qemu-aarch64" if arm else "qemu-x86_64"

    @property
    def name(self):
        return self.emulator if self.remote else "native x86-64"

    def run(self, binary, args, setup, commands, name):
        log = WORK / f"{'neon' if self.arm else 'x86-64'}-{name}.gdb.log"
        if not self.remote:
            result = capture(gdb_commands(self.gdb, binary, None, [
                *setup, shlex.join(["run", *map(str, args)]), *commands,
            ]), check=False)
            if "ptrace: Operation not permitted" in result.stderr:
                log.with_suffix(".native.log").write_text(result.stdout + result.stderr)
                self.remote = True
                print("INFO [M11c] native x86-64 ptrace blocked, using qemu-x86_64 -g")
        if self.remote:
            qemu = shutil.which(self.emulator)
            assert qemu, f"{self.emulator} required for {name} GDB session"
            result = run_remote(qemu, binary, args, lambda connect: gdb_commands(
                self.gdb, binary, connect, [*setup, "continue", *commands]))

        log.write_text(result.stdout + result.stderr)
        assert result.returncode == 0 and not result.stderr, (log, result.stdout, result.stderr)
        return result.stdout


def source_line(path, marker):
    matches = [n for n, text in enumerate(path.read_text().splitlines(), 1) if marker in text]
    assert len(matches) == 1, (path, marker, matches)
    return f"{path}:{matches[0]}"


def breakpoint_at(location):
    return f"tbreak {location}"


def stop_output(name):
    return [f"echo M11C {name}\\n", "bt"]


def stops(output):
    parts = re.split(r"(?m)^M11C (\w+)\n", output)
    return dict(zip(parts[1::2], parts[2::2]))


def verify_trace(output, expected):
    frames = re.findall(r"(?m)^#\d+\s+(?:0x[0-9a-f]+ in )?(\w+) \(.*?\) at ([^\n]+)$", output)
    assert frames[:len(expected)] == expected, (expected, output)


def print_values(output):
    return [int(value, 0) for value in re.findall(r"(?m)^\$\d+ = (0x[0-9a-f]+|-?\d+)$", output)]


def verify_fixture(gdb, binary):
    entry = ("main", source_line(CALLER, "GDB_ENTRY"))
    dispatch = ("dispatch", source_line(CALLER, "GDB_DISPATCH"))
    read = ("read_element", source_line(CHECKS, "GDB_BOUNDS"))
    relay = ("relay", source_line(CHECKS, "GDB_RELAY"))
    call = ("checked_probe", source_line(CHECKS, "GDB_INLINE_CALL"))
    values = ("checked_probe", source_line(CHECKS, "GDB_VALUES"))
    normal = gdb.run(binary, [], [breakpoint_at(entry[1])], [
        *stop_output("entry"), "print argc",
        breakpoint_at(read[1]), "continue", *stop_output("inline"),
        "frame 1", "print index", "frame 0",
        breakpoint_at(values[1]), "continue", *stop_output("values"),
        "print scalar", "print quotient", "print saved", "print input.len",
        "print input.ptr[0]", "print view.len", "print view.ptr - input.ptr",
        "print view.ptr[0]", "print/x input.ptr", "print/x view.ptr", "continue",
    ], "fixture")
    sections = stops(normal)
    verify_trace(sections["entry"], [entry])
    assert print_values(sections["entry"]) == [1], sections["entry"]
    verify_trace(sections["inline"], [read, relay, call, dispatch, entry])
    assert print_values(sections["inline"]) == [1], sections["inline"]
    verify_trace(sections["values"], [values, dispatch, entry])
    printed = print_values(sections["values"])
    assert len(printed) == 10 and printed[:8] == [30, 10, 20, 4, 7, 3, 1, 20], sections["values"]
    input_ptr, view_ptr = printed[-2:]
    assert input_ptr != 0 and view_ptr == input_ptr + 4, sections["values"]
    assert "exited normally" in normal, normal
    print(f"PASS [M11c] {gdb.name}: caller and inline breakpoints, argc=1, index=1, "
          "scalar=30, quotient=10, saved=20, input.len=4, input[0]=7, "
          "view.len=3, view.ptr=input.ptr+1, view[0]=20")

    signal = "SIGTRAP" if gdb.arm else "SIGILL"
    for mode, name, frames in (
        ("b", "bounds", [read, relay, call, dispatch, entry]),
        ("o", "overflow", [("checked_probe", source_line(CHECKS, "GDB_OVERFLOW")), dispatch, entry]),
        ("d", "division-by-zero", [("checked_probe", source_line(CHECKS, "GDB_DIVZERO")), dispatch, entry]),
    ):
        output = gdb.run(binary, [mode], [], ["bt"], name)
        assert f"Program received signal {signal}," in output, output
        verify_trace(output, frames)
        chain = " → ".join(frame for frame, _ in frames)
        print(f"PASS [M11c] {gdb.name}: {name} {signal} at {frames[0][1]}, {chain}")


def verify_inspector(gdb, binary):
    fixture = DEBUG_WORK / "fixture-linux-x64.bin"
    data = fixture.read_bytes()
    main = ("main", source_line(TOOL / "main.sc", "bool read_ok = read_headers("))
    elf = ("inspect_elf64", source_line(TOOL / "elf64.sc", "if (header.len < 64"))
    report = ("inspect_print", source_line(TOOL / "report.sc", "sc_print_u64(bytes)"))
    call_elf = ("inspect_headers", source_line(TOOL / "main.sc", "return inspect_elf64("))
    inspect_call = ("main", source_line(TOOL / "main.sc", "if (!inspect_headers("))
    report_call = ("main", source_line(TOOL / "main.sc", "inspect_print(report,"))

    output = gdb.run(binary, [fixture], [breakpoint_at(main[1])], [
        *stop_output("main"), "print argc",
        breakpoint_at(elf[1]), "continue", *stop_output("elf"),
        "print header.len", "print (unsigned int)header.ptr[0]", "print size",
        breakpoint_at(report[1]), "continue", *stop_output("report"), "print bytes", "print/x digest", "continue",
    ], "sc-inspect")
    sections = stops(output)
    verify_trace(sections["main"], [main])
    verify_trace(sections["elf"], [elf, call_elf, inspect_call])
    verify_trace(sections["report"], [report, report_call])
    assert print_values(sections["main"]) == [2], sections["main"]
    assert print_values(sections["elf"]) == [64, 0x7f, len(data)], sections["elf"]
    digest = fnv1a(data)
    assert print_values(sections["report"]) == [len(data), digest], sections["report"]
    assert "exited normally" in output, output
    print(f"PASS [M11c] {gdb.name}: sc_inspect main.sc → elf64.sc → report.sc, "
          f"argc=2, header.len=64, header[0]=127, bytes={len(data)}, digest={digest:#018x}")


def main():
    compiler, = sys.argv[1:]
    os.environ["LC_ALL"] = "C"
    WORK.mkdir(parents=True, exist_ok=True)
    llvm = shutil.which("llvm-dwarfdump")
    assert ".debug_info" in inspect(["readelf", "-SW", DEBUG_WORK / "inspect-gcc"])
    for config in CONFIGS:
        arm = config == "neon"
        parity_inspector = None if config == "avx2" else inspector_path(
            DEBUG_WORK, "linux-a64" if arm else "linux-x64")
        inspector = build_pair(compiler, config, "sc-inspect", SOURCES, debug_binary=parity_inspector)
        fixture = build_pair(compiler, config, "fixture", [CALLER, CHECKS], extra=("--trap-overflow",))
        for pair in (inspector, fixture):
            verify_pair(*pair, arm, llvm)
        if config != "avx2":
            gdb = GdbRunner(arm)
            if gdb.gdb is None:
                print(f"SKIP [M11c] {config} GDB unavailable")
                continue
            verify_fixture(gdb, fixture[1])
            verify_inspector(gdb, inspector[1])


if __name__ == "__main__":
    main()
