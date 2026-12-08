#!/usr/bin/env python3
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time


def capture(args, check=True):
    return subprocess.run(args, check=check, capture_output=True, text=True, timeout=30)


def inspect(args):
    result = capture(args)
    assert not result.stderr, (args, result.stderr)
    return result.stdout


def section(image, headers, name):
    found = re.search(
        rf"\]\s+{re.escape(name)}\s+PROGBITS\s+(\w+)\s+(\w+)\s+(\w+)\s+\w+\s+(\w+)",
        headers,
    )
    assert found, name
    address, offset, size = (int(field, 16) for field in found.groups()[:3])
    return address, image[offset:offset + size], found[4]


def verify_locations(output, text, arm):
    functions, locations = {}, []
    for row in output.splitlines():
        kind, *fields = row.split()
        if kind == "function":
            name, start, end, span = fields
            functions[name] = (int(start, 16), int(end, 16), span)
        elif kind == "location":
            start, end, *source = fields
            locations.append((int(start, 16), int(end, 16), source))
    assert functions["read_at"][2] == "leaf.inc:1:1", functions
    assert functions["recurse"][2] == "unwind.sc:17:1", functions
    assert all(0 <= start < end <= len(text) for start, end, _ in locations)
    assert all(a[1] <= b[0] for a, b in zip(locations, locations[1:]))

    # The same slice read has separate native locations in a full vector and
    # in the scalar tail. Check the actual opcodes at those source ranges.
    slice_reads = [text[start:end] for start, end, source in locations if source == ["unwind.sc:8:26"]]
    if arm:
        opcodes = [int.from_bytes(code, "little") for code in slice_reads]
        assert any(op & 0xffc00000 == 0x3dc00000 for op in opcodes), opcodes  # ldr q
        assert any(op & 0xffe00c00 == 0xb8600800 for op in opcodes), opcodes  # indexed ldr w
    else:
        assert any(re.match(b"\xf3[\x40-\x4f]?\x0f\x6f", code) for code in slice_reads), slice_reads
        assert any(re.match(b"[\x40-\x4f]?\x8b", code) for code in slice_reads), slice_reads

    nested = [(start, end) for start, end, source in locations if source == [
        "leaf.inc:2:12", "read_at", "unwind.sc:14:12", "forward", "unwind.sc:18:28",
    ]]
    assert nested, locations
    opcode = bytes.fromhex("000020d4" if arm else "0f0b")
    traps = [start for start, end in nested if text[start:end] == opcode]
    assert len(traps) == 1, nested
    return functions, nested[0][0], traps[0]


def read_frame_records(binary, headers, image, arm):
    frame_pc, frame, flags = section(image, headers, ".eh_frame")
    assert flags == "A" and frame_pc % 8 == 0 and frame.endswith(bytes(4))
    segments = [line.split() for line in headers.splitlines() if line.strip().startswith("LOAD ")]
    unwind_load = segments.pop()
    assert int(unwind_load[2], 16) == frame_pc and int(unwind_load[5], 16) == len(frame), headers
    assert unwind_load[6:-1] == ["R"], headers
    page = 0x10000 if arm else 0x1000
    assert frame_pc % page == int(unwind_load[1], 16) % page, headers
    assert all((int(ph[2], 16) + int(ph[5], 16) - 1) // page < frame_pc // page for ph in segments), headers
    frames = inspect(["readelf", "--debug-dump=frames", binary])
    interpreted = inspect(["readelf", "--debug-dump=frames-interp", binary])
    ret_reg = 30 if arm else 16
    assert re.search(r"^00000000 [0-9a-f]+ 00000000 CIE$", frames, re.M), frames
    assert f"Return address column: {ret_reg}" in frames and "ZERO terminator" in frames, frames

    entries = re.split(r"(?m)^\w+ \w+ \w+ FDE cie=00000000 pc=(\w+)\.\.(\w+)\n", interpreted)
    records = {}
    for i in range(1, len(entries), 3):
        start, end, rows = entries[i:i + 3]
        pc_range = (int(start, 16), int(end, 16))
        assert pc_range not in records, (binary, pc_range)
        records[pc_range] = rows
    assert records and len(re.findall(r"\bFDE\b", frames)) == len(records), frames
    return records


def verify_llvm_frames(binary, llvm, count):
    if llvm:
        dump = inspect([llvm, "--eh-frame", binary])
        assert ".eh_frame contents:" in dump and len(re.findall(r"\bFDE\b", dump)) == count, dump


def verify_frames(binary, headers, image, text_pc, functions, trap, arm):
    records = read_frame_records(binary, headers, image, arm)
    expected = {(text_pc + start, text_pc + end) for start, end, _ in functions.values()}
    assert len(records) == len(expected) + 1 and expected <= records.keys(), records
    entry = next(addresses for addresses in records if addresses not in expected)
    assert entry[0] == text_pc and records[entry].splitlines()[1].split()[-1] == "u", records[entry]

    start, end, _ = functions["recurse"]
    rows = records[text_pc + start, text_pc + end].splitlines()
    keys = rows[0].split()[1:]
    indexed = {}
    for row in rows[1:]:
        cols = row.split()
        if cols and len(cols) == len(keys) + 1 and re.fullmatch(r"[0-9a-f]{16}", cols[0]):
            indexed[int(cols[0], 16) - text_pc] = dict(zip(keys, cols[1:]))
    sp, fp, saved = ("sp", "x29", "x19") if arm else ("rsp", "rbp", "rbx")
    first, second = (4, 8) if arm else (1, 4)
    assert indexed[start]["CFA"] == f"{sp}+{0 if arm else 8}", rows
    assert indexed[start + first]["CFA"] == f"{sp}+16" and indexed[start + first][fp] == "c-16", rows
    assert indexed[start + second]["CFA"] == f"{fp}+16", rows
    assert any(row[saved] == "c-24" for row in indexed.values()), rows
    return_rows = [row for row in indexed.values() if row["CFA"] == f"{sp}+{0 if arm else 8}"]
    assert len(return_rows) >= 3 and all(row[fp] == row[saved] == "s" for row in return_rows), rows
    row = indexed[max(pc for pc in indexed if pc <= trap)]
    assert (row["CFA"], row[fp], row[saved], row["ra"]) == (f"{fp}+16", "c-16", "c-24", "c-8"), row
    print(f"PASS [M11a] readelf: {len(records)} FDEs, CFA {sp} → {fp}+16 → {sp}, "
          f"{saved} c-24, correct trap and epilogue rows")

    llvm = shutil.which("llvm-dwarfdump")
    if llvm:
        verify_llvm_frames(binary, llvm, len(records))
        print(f"PASS [M11a] llvm-dwarfdump: {len(records)} FDEs, zero parse errors")


def debugger_commands(gdb, binary, normal_pc, run_commands):
    cmd = [gdb, "-q", "-nx", "--batch", "-iex", "set debuginfod enabled off",
           "-ex", "set disable-randomization off"]
    for command in run_commands:
        cmd.extend(("-ex", command))
    if normal_pc is not None:
        cmd.extend(("-ex", f"tbreak *{normal_pc:#x}"))
    return cmd + ["-ex", "set debug frame 1", "-ex", "continue", "-ex", "bt", binary]


def run_remote(qemu, binary, inferior_args, debugger):
    with tempfile.TemporaryDirectory(prefix="sc-m11a-") as directory:
        endpoint = Path(directory) / "gdb.sock"
        args = [qemu, "-g", str(endpoint), binary, *inferior_args]
        process = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        try:
            for _ in range(100):
                if endpoint.exists():
                    break
                if process.poll() is not None:
                    raise RuntimeError(process.stderr.read())
                time.sleep(0.05)
            assert endpoint.exists(), args
            return capture(debugger(f"target remote {endpoint}"))
        finally:
            if process.poll() is None:
                process.kill()
            process.communicate(timeout=5)


def remote_trace(gdb, qemu, binary, normal_pc):
    args = ["trap"] if normal_pc is None else []
    return run_remote(qemu, binary, args, lambda connect: debugger_commands(gdb, binary, normal_pc, [connect]))


def verify_unwind(binary, text_pc, functions, normal_pc, trap, arm):
    gdb = (shutil.which("gdb-multiarch") if arm else None) or shutil.which("gdb")
    if gdb is None:
        print("SKIP [M11a] gdb unavailable")
        return
    qemu_name = "qemu-aarch64" if arm else "qemu-x86_64"
    remote = arm
    for stop in ("breakpoint", "trap"):
        expected_pc = text_pc + (normal_pc if stop == "breakpoint" else trap)
        breakpoint = expected_pc if stop == "breakpoint" else None
        if not remote:
            # starti establishes a live inferior before the common continue.
            run = "starti" if breakpoint is not None else "starti trap"
            result = capture(debugger_commands(gdb, binary, breakpoint, [run]), check=False)
            if "ptrace: Operation not permitted" in result.stderr:
                print("SKIP [M11a] native x86-64 GDB launch blocked by host ptrace policy")
                remote = True
        if remote:
            qemu = shutil.which(qemu_name)
            if qemu is None:
                print(f"SKIP [M11a] {qemu_name} unavailable")
                return
            result = remote_trace(gdb, qemu, binary, breakpoint)

        assert result.returncode == 0, result.stderr
        debug = result.stdout + result.stderr
        assert 'unwinder="dwarf2"' in debug or 'unwinder "dwarf2" accepted' in debug, debug
        pcs = [int(pc, 16) for pc in re.findall(r"^#\d+\s+(0x[0-9a-f]+)\b", result.stdout, re.M)]
        start, end, _ = functions["recurse"]
        main, main_end, _ = functions["main"]
        assert len(pcs) == 5 and pcs[0] == expected_pc, debug
        assert all(start <= pc - text_pc < end for pc in pcs[:3]), pcs
        assert main <= pcs[3] - text_pc < main_end and text_pc <= pcs[4] < text_pc + functions["read_at"][0], pcs
        if stop == "trap":
            assert ("SIGTRAP" if arm else "SIGILL") in result.stdout, result.stdout
        mode = qemu_name if remote else "native x86-64"
        print(f"PASS [M11a] GDB {mode} {stop}: recurse ×3 → main → _start "
              f"({', '.join(hex(pc) for pc in pcs)}, DWARF unwinder)")


def main():
    compiler, location_probe = sys.argv[1:]
    os.environ["LC_ALL"] = "C"
    directory = Path("build/tests/m11a")
    directory.mkdir(parents=True, exist_ok=True)
    for arch in ("x86_64", "aarch64"):
        target = f"{arch}-linux-gnu"
        binary = str(directory / arch)
        capture([compiler, "build", "--backend=native", f"--target={target}", "--static-syscall",
                 "-o", binary, "tests/m11a/unwind.sc"])
        image = Path(binary).read_bytes()
        headers = inspect(["readelf", "-SWl", binary])
        text_pc, text, _ = section(image, headers, ".text")
        arm = arch == "aarch64"
        functions, normal, trap = verify_locations(inspect([location_probe, target]), text, arm)
        print(f"PASS [M11a] {target} source spans through nested inlining, SIMD, scalar tail, and trap")
        verify_frames(binary, headers, image, text_pc, functions, trap, arm)
        verify_unwind(binary, text_pc, functions, normal, trap, arm)


if __name__ == "__main__":
    main()
