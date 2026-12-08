"""Check vector boundaries and trap behavior against independent results."""

from itertools import zip_longest
import os
from pathlib import Path
import resource
import shutil
import signal
import subprocess


COMPILER = Path("build/safec23")
FIXTURES = Path("tests/m9c")
WORK = Path("build/m9c")
LENGTHS = range(34)
OFFSETS = range(8)
WINDOW = 42
CONFIGURATIONS = {
    "backend-a": ([], [], -signal.SIGILL, b""),
    "native-x64": (["--target=x86_64-linux-gnu"], [], -signal.SIGILL, b""),
    "native-a64": (["--target=aarch64-linux-gnu", "--static-syscall"],
                   ["qemu-aarch64"], -signal.SIGTRAP, b"uncaught target signal 5"),
    "native-win64": (["--target=x86_64-windows-msvc"],
                     ["env", "WINEDEBUG=-all", "WINEDLLOVERRIDES=winedbg.exe=d", "firejail", "--quiet",
                      "--deterministic-exit-code", "/usr/bin/wine"],
                     29, b"Unhandled illegal instruction"),  # STATUS_ILLEGAL_INSTRUCTION (0xc000001d)
    "filc": ([], [], -signal.SIGTRAP, b"filc safety error: llvm trap intrinsic"),
}


def simd_configurations():
    target = ["--target=x86_64-linux-gnu", "--cpu-features=avx2"]
    cpuinfo = Path("/proc/cpuinfo")
    flags = [line.split(":", 1)[1].split() for line in cpuinfo.read_text().splitlines()
             if line.startswith("flags") and ":" in line] if cpuinfo.exists() else []
    if flags and all("avx2" in cpu for cpu in flags):
        avx2 = (target, [], -signal.SIGILL, b"")
    elif shutil.which("qemu-x86_64"):
        avx2 = (target, ["qemu-x86_64", "-cpu", "max"], -signal.SIGILL, b"uncaught target signal 4")
    else:
        print("SKIP AVX2 execution: neither host AVX2 nor qemu-x86_64 is available", flush=True)
        return CONFIGURATIONS
    return {**CONFIGURATIONS, "native-avx2": avx2}


def build(configuration, target, source, output, trap_overflow=False):
    flags = ["--trap-overflow"] if trap_overflow else []
    if configuration == "backend-a":
        emitted = output.with_suffix(".c")
        subprocess.run([COMPILER, "emit-c", *flags, "-o", emitted, source], check=True)
        subprocess.run(["gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror",
                        "-Iinclude", "-Istdlib", "-o", output, emitted], check=True)
    elif configuration == "filc":
        subprocess.run([COMPILER, "verify-filc", *flags, "-o", output, source], check=True,
                       env={**os.environ, "SC_BACKEND_WERROR": "1"})
    else:
        subprocess.run([COMPILER, "build", "--backend=native", *target, *flags, "-o", output, source], check=True)


def bits(value, width):
    return value & ((1 << width) - 1)


def word(value):
    return f"0x{value:016x}"


def matrix_output():
    i32_min, i32_max, u32_max = -(1 << 31), (1 << 31) - 1, (1 << 32) - 1
    i64_min, i64_max, u64_max = -(1 << 63), (1 << 63) - 1, (1 << 64) - 1
    patterns = (
        (i32_max, i32_min, -1, 0, 1, i32_max, 7, -9),
        (u32_max, 0, 1 << 31, 1, i32_max, u32_max - 1, 5, 9),
        (i64_max, i64_min, -1, 0, 1, i64_max, (1 << 32) + 1, -9),
        (u64_max, 0, 1 << 63, 1, i64_max, u64_max - 1, (1 << 32) + 1, 9),
    )
    windows = [tuple(pattern[i % len(pattern)] for i in range(WINDOW)) for pattern in patterns]
    rows = []
    for length in LENGTHS:
        for offset in OFFSETS:
            row = [length, offset]
            hi = offset + length
            totals = [sum(values[offset:hi]) for values in windows]
            reductions = ([bits(i64_max + 3 * totals[0] + length, 64), bits(i32_max + totals[0], 32)],
                          [bits(u64_max + totals[1], 64), bits(u32_max + totals[1], 32)],
                          [bits(i64_min + totals[2], 64)], [bits(u64_max + totals[3], 64)])
            updates = (lambda x: x + 1, lambda x: (x ^ 3) + 5, lambda x: x - 1, lambda x: x + 0x100000001)
            for values, accumulators, update, width in zip(windows, reductions, updates, (32, 32, 64, 64)):
                row.extend(accumulators)
                row.extend(bits(update(value) if offset <= i < hi else value, width)
                           for i, value in enumerate(values))
            rows.append(" ".join(map(word, row)) + " \n")

    shared = [97, 17, 6, 2, 8, 9, 5, 14, 12, 3, 100]
    for i in range(1, 10):
        shared[i] = shared[1] + 1
    rows.append("overlap " + " ".join(map(word, shared)) + " \n")
    return "".join(rows).encode()


def require_matrix(configuration, result, expected):
    if result.returncode != 0 or result.stderr:
        raise SystemExit(f"FAIL [M9c] {configuration} matrix exited {result.returncode}: {result.stderr!r}")
    if result.stdout == expected:
        return
    for row, (want, actual) in enumerate(zip_longest(expected.splitlines(), result.stdout.splitlines(), fillvalue=b"")):
        if want == actual:
            continue
        label = (f"length={LENGTHS[row // len(OFFSETS)]}, offset={row % len(OFFSETS)}"
                 if row < len(LENGTHS) * len(OFFSETS) else "dependent overlap")
        for col, (a, b) in enumerate(zip_longest(want.split(), actual.split())):
            if a != b:
                raise SystemExit(f"FAIL [M9c] {configuration} {label}, word {col}: expected {a!r}, got {b!r}")
        raise SystemExit(f"FAIL [M9c] {configuration} {label}: wrong output framing")
    raise SystemExit(f"FAIL [M9c] {configuration}: missing final newline")


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    WORK.mkdir(parents=True, exist_ok=True)
    expected = matrix_output()
    (WORK / "expected.stdout").write_bytes(expected)
    probes = {
        "i32-reduction": ("i", 0x80000000, True),
        "i64-reduction": ("l", 0x7fffffffffffffff, True),
        "widened-reduction": ("w", 0x8000000000000000, True),
        "i32-update": ("u", 0x80000000, True),
        "checked-control": ("s", 0x7fffffffffffffff, False),
        "unsigned-control": ("c", 1, False),
        "bounds-control": ("v", 15, False),
        "unproven-bounds": ("b", None, False),
    }
    with (WORK / "results.tsv").open("w") as log:
        print("configuration\tcase\tmode\texit", file=log)
        for configuration, (target, runner, trap_exit, trap_message) in simd_configurations().items():
            matrix = WORK / f"{configuration}-matrix.exe"
            build(configuration, target, FIXTURES / "vector_edges.sc", matrix)
            result = subprocess.run([*runner, matrix], capture_output=True, timeout=90)
            (WORK / f"{configuration}.stdout").write_bytes(result.stdout)
            require_matrix(configuration, result, expected)
            print(configuration, "matrix", "wrap", result.returncode, sep="\t", file=log, flush=True)

            trap_count = 0
            for checked in (False, True):
                mode = "trap-overflow" if checked else "wrap"
                binary = WORK / f"{configuration}-{mode}.exe"
                build(configuration, target, FIXTURES / "vector_traps.sc", binary, checked)
                for name, (arg, value, signed_overflow) in probes.items():
                    run = subprocess.run([*runner, binary, arg], capture_output=True, timeout=90)
                    print(configuration, name, mode, run.returncode, sep="\t", file=log, flush=True)
                    traps = value is None or (checked and signed_overflow)
                    if traps:
                        trap_count += 1
                        ok = run.returncode == trap_exit and run.stdout == b"entered\n"
                        ok = ok and (trap_message in run.stderr if trap_message else not run.stderr)
                    else:
                        output = f"entered\n{word(value)}\ncompleted\n".encode()
                        ok = (run.returncode, run.stdout, run.stderr) == (0, output, b"")
                    if not ok:
                        raise SystemExit(f"FAIL [M9c] {configuration} {mode} {name}: expected "
                                         f"{'a trap' if traps else 'successful completion'}, got "
                                         f"{(run.returncode, run.stdout, run.stderr)!r}")

            print(f"PASS [M9c] {configuration}: {len(LENGTHS) * len(OFFSETS)} length/offset pairs × 10 kernels, "
                  f"sequential overlap, {2 * len(probes) - trap_count} wrap/control runs and "
                  f"{trap_count} traps (exit {trap_exit})", flush=True)


if __name__ == "__main__":
    main()
