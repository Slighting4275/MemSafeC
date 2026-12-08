"""Check native DWARF 4, debugger values, and code/unwind byte identity."""

import os
from pathlib import Path
import re
import shutil
import sys

from run_m11a_tests import capture, inspect, run_remote, section


WORK = Path("build/tests/m11b")
VARIABLES = Path("tests/m11b/variables.sc")
UNWIND = Path("tests/m11a/unwind.sc")
DEBUG = ("info", "abbrev", "line", "str", "ranges", "loc")
CONFIGS = {
    "sse2": ("x86_64-linux-gnu", "--cpu-features=sse2"),
    "avx2": ("x86_64-linux-gnu", "--cpu-features=avx2"),
    "neon": ("aarch64-linux-gnu", "--static-syscall"),
}


def verify_sections(binary):
    headers = inspect(["readelf", "-SWl", binary])
    for name in DEBUG:
        # No flags, and the address is zero. The section is only in the file.
        pattern = rf"\]\s+\.debug_{name}\s+PROGBITS\s+0+\s+\w+\s+\w+\s+\w+\s+0\s+0\s+1\s*$"
        assert re.search(pattern, headers, re.M), (name, headers)
    segment_map = headers.partition("Section to Segment mapping:")[2]
    assert ".debug_" not in segment_map, segment_map
    dump = inspect(["readelf", "--debug-dump=info,abbrev,line,str,loc,ranges", binary])
    for required in ("DW_TAG_compile_unit", "DW_AT_stmt_list", "DW_AT_low_pc", "DW_AT_high_pc",
                     "DW_TAG_subprogram", "DW_OP_call_frame_cfa", "DW_TAG_formal_parameter",
                     "DW_TAG_variable", "DW_TAG_base_type", "DW_TAG_structure_type"):
        assert required in dump, (required, binary)
    return headers, dump


def verify_lines(binary, target, location_probe, text_pc, llvm):
    table = inspect([llvm, "--debug-line", binary])
    files = {int(n): Path(name).name for n, name in re.findall(r'file_names\[\s*(\d+)\]:\s+name: "([^"]+)"', table)}
    rows = {}
    for row in table.splitlines():
        if row.startswith("0x") and "end_sequence" not in row:
            pc, line, column, file = row.split()[:4]
            rows[int(pc, 16)] = (files[int(file)], int(line), int(column))
    count = 0
    for row in inspect([location_probe, target]).splitlines():
        if row.startswith("location "):
            _, start, _, span, *_ = row.split()
            file, line, col = span.split(":")
            assert rows[text_pc + int(start, 16)] == (file, int(line), int(col)), row
            count += 1
    assert count > 100, count
    return count


def gdb_commands(gdb, binary, connection, actions):
    args = [gdb, "-q", "-nx", "--batch", "-iex", "set debuginfod enabled off",
            "-ex", "set disable-randomization off"]
    if connection is not None:
        args.extend(("-ex", connection))
    for command in actions:
        args.extend(("-ex", command))
    return [*args, binary]


def verify_debugger(variables, unwind, config):
    arm = config == "neon"
    gdb = (shutil.which("gdb-multiarch") if arm else None) or shutil.which("gdb")
    if gdb is None:
        print("SKIP [M11b] gdb unavailable")
        return
    breakpoint = next(i for i, line in enumerate(VARIABLES.read_text().splitlines(), 1) if "DWARF_BREAK" in line)
    stop = f"break {VARIABLES.name}:{breakpoint}"
    values = ["print scalar", "print narrow", "print view", "print view.ptr[0]",
              "print input", "print inner", "continue"]
    backend = "native x86-64"
    if not arm:
        result = capture(gdb_commands(gdb, variables, None, [stop, "run", *values]), check=False)
        if "ptrace: Operation not permitted" in result.stderr:
            print("SKIP [M11b] native x86-64 GDB launch blocked by host ptrace policy")
        else:
            trap = capture(gdb_commands(gdb, unwind, None, ["run trap", "bt"]))
            verify_debugger_output(result, trap, breakpoint)
            print(f"PASS [M11b] GDB {backend} source breakpoint, values, and inline trap")
            return

    backend = "qemu-aarch64" if arm else "qemu-x86_64"
    qemu = shutil.which(backend)
    if qemu is None:
        print(f"SKIP [M11b] {backend} unavailable")
        return
    result = run_remote(qemu, variables, [], lambda connect: gdb_commands(
        gdb, variables, connect, [stop, "continue", *values]))
    trap = run_remote(qemu, unwind, ["trap"], lambda connect: gdb_commands(
        gdb, unwind, connect, ["continue", "bt"]))
    verify_debugger_output(result, trap, breakpoint)
    print(f"PASS [M11b] GDB {backend} variables.sc:{breakpoint}: scalar=41, narrow=41, "
          "view.len=4, view.ptr[0]=20, input.len=5, inner=42")
    print(f"PASS [M11b] GDB {backend} trap backtrace: read_at (leaf.inc:2) → forward → recurse → main")


def verify_debugger_output(result, trap, breakpoint):
    assert result.returncode == 0 and not result.stderr, (result.stdout, result.stderr)
    assert f"file {VARIABLES}, line {breakpoint}" in result.stdout, result.stdout
    expected = (r"41", r"41", r"\{ptr = 0x[0-9a-f]+, len = 4\}", r"20",
                r"\{ptr = 0x[0-9a-f]+, len = 5\}", r"42")
    for index, value in enumerate(expected, 1):
        assert re.search(rf"^\${index} = {value}$", result.stdout, re.M), result.stdout
    assert "exited normally" in result.stdout, result.stdout
    assert "Program received signal SIG" in trap.stdout, trap.stdout
    for frame in ("#0  read_at () at tests/m11a/leaf.inc:2", "#1  forward () at tests/m11a/unwind.sc:14",
                  "#2  recurse", " in main "):
        assert frame in trap.stdout, trap.stdout


def verify_cli(compiler):
    binary = WORK / "backend-a"
    capture([compiler, "build", "-g", "-o", binary, VARIABLES])
    capture([binary])
    assert ".debug_info" in inspect(["readelf", "-SW", binary])
    bad = [["check"], ["emit-c"], ["verify-filc"]]
    bad.extend(["build", "--backend=native", f"--target={target}"] for target in
               ("x86_64-windows-msvc", "aarch64-macos", "x86_64-macos"))
    for flags in bad:
        result = capture([compiler, *flags, "-g", "-o", WORK / "rejected", VARIABLES], check=False)
        assert result.returncode == 2 and "SC0013" in result.stderr and not (WORK / "rejected").exists(), result
    print("PASS [M11b] Backend A -g passthrough and six unsupported commands/targets diagnosed")


def main():
    compiler, location_probe = sys.argv[1:]
    os.environ["LC_ALL"] = "C"
    WORK.mkdir(parents=True, exist_ok=True)
    verify_cli(compiler)
    llvm = shutil.which("llvm-dwarfdump")
    inputs = {"variables": [VARIABLES], "unwind": [UNWIND],
              "inspect": sorted(Path("tools/sc_inspect").glob("*.sc"))}
    for config, (target, cpu) in CONFIGS.items():
        binaries = {}
        for name, sources in inputs.items():
            native = [compiler, "build", "--backend=native", f"--target={target}", cpu]
            regular, debug = WORK / f"{config}-{name}", WORK / f"{config}-{name}-g"
            capture([*native, "-o", regular, *sources])
            capture([*native, "-g", "-o", debug, *sources])
            binaries[name] = str(debug)
            headers, dump = verify_sections(debug)
            regular_headers = inspect(["readelf", "-SWl", regular])
            assert ".debug_" not in regular_headers, regular_headers
            for section_name in (".text", ".eh_frame"):
                assert section(regular.read_bytes(), regular_headers, section_name) == section(
                    debug.read_bytes(), headers, section_name), (config, name, section_name)
            if llvm:
                verification = inspect([llvm, "--verify", debug])
                assert "No errors." in verification and "warning:" not in verification, verification
            if name == "variables":
                for op in ("DW_OP_fbreg", "DW_OP_reg", "DW_OP_piece", "DW_TAG_lexical_block"):
                    assert op in dump, (op, debug)
            elif name == "unwind":
                for attr in ("DW_TAG_inlined_subroutine", "DW_AT_abstract_origin", "DW_AT_call_file", "DW_AT_call_line"):
                    assert attr in dump, (attr, debug)
                if llvm and config != "avx2":
                    text_pc = section(debug.read_bytes(), headers, ".text")[0]
                    count = verify_lines(debug, target, location_probe, text_pc, llvm)
                    print(f"PASS [M11b] {config}: {count} exact native line/column rows, including SIMD and traps")
        print(f"PASS [M11b] {config}: three .text/.eh_frame byte-identical pairs and clean DWARF reads")
        if config != "avx2":
            verify_debugger(binaries["variables"], binaries["unwind"], config)


if __name__ == "__main__":
    main()
