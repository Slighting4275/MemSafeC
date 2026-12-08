"""Compare multi-slice SIMD and scalar paths against modular arithmetic."""

from operator import add, mul, sub, xor
from pathlib import Path
import resource
import subprocess

from run_m9c_tests import LENGTHS, OFFSETS, WINDOW, bits, build, simd_configurations, word


U32 = (1 << 32) - 1
U64 = (1 << 64) - 1
A32 = (1 << 31, (1 << 31) - 1, U32, 0, 1, 3, (1 << 31) + 1, 7)
B32 = (U32, 2, 1 << 31, (1 << 31) - 1, 0, (1 << 31) + 2, 5, 11)
A64 = (1 << 63, (1 << 63) - 1, U64, 0, 1, 3, (1 << 63) + 1, 7)
B64 = (U64, 2, 1 << 63, (1 << 63) - 1, 0, 0x8000000200000001, 5, 11)


def signed32(value):
    return value - (1 << 32) if value >= 1 << 31 else value


def folded_update(pairs, operation, width, offset):
    values = [170] * WINDOW
    values[offset:offset + len(pairs)] = [bits(operation(a, b), width) for a, b in pairs]
    state = 0
    for value in values:
        state = bits((state ^ value) * 1099511628211, 64)
    return state


def matrix_output():
    rows = []
    a32, b32, a64, b64 = (pattern * 6 for pattern in (A32, B32, A64, B64))
    for n in LENGTHS:
        for offset in OFFSETS:
            a, b = (offset + 1) % len(OFFSETS), (offset + 2) % len(OFFSETS)
            pairs32 = list(zip(a32[a:a+n], b32[b:b+n]))
            pairs64 = list(zip(a64[a:a+n], b64[b:b+n]))
            mixed = list(zip(map(signed32, a32[a:a+n]), b64[b:b+n]))
            row = [n, offset, folded_update(pairs32, add, 32, offset),
                   folded_update(pairs32, xor, 32, offset),
                   folded_update(pairs32, mul, 32, offset),
                   folded_update(pairs64, sub, 64, offset),
                   folded_update(pairs64, mul, 64, offset),
                   folded_update(mixed, add, 64, offset),
                   bits(sum(x*y for x, y in pairs32), 32),
                   bits(sum(signed32(x)*signed32(y) for x, y in pairs32), 64),
                   bits(sum(x*y for x, y in pairs32), 64)]
            rows.append(" ".join(map(word, row)) + " \n")
    sequential = list(range(7, 27))
    for i in range(17):
        sequential[i + 1] = sequential[i] + i + 1
    for label in ("overlap-a", "overlap-b"):
        rows.append(label + " " + " ".join(map(word, sequential)) + " \n")
    adjacent = list(range(7, 27))
    adjacent[8:16] = [2*x for x in adjacent[:8]]
    rows.append("adjacent " + " ".join(map(word, adjacent)) + " \n")
    return "".join(rows).encode()


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    work = Path("build/m10b")
    work.mkdir(parents=True, exist_ok=True)
    fixture = Path("tests/m10b/edges.sc")
    expected = matrix_output()
    (work / "expected.stdout").write_bytes(expected)
    low, high = -(1 << 31), (1 << 31) - 1
    probes = {
        "m": (bits(high * 2, 32), True),
        "d": (bits(high * 2 + 2 * low * low + 19 * 3 + 7 * 11, 32), True),
        "w": (bits(2 * low * low + 19 * 3 + 7 * 11, 64), True),
        "b": (None, False),
        "u": (bits(2 * U32 * U32, 64), False),
    }
    with (work / "results.tsv").open("w") as log:
        print("configuration\tmode\tcase\texit", file=log)
        for config, (target, runner, trap_exit, trap_message) in simd_configurations().items():
            for checked in (False, True):
                mode = "checked" if checked else "wrap"
                binary = work / f"{config}-{mode}.exe"
                build(config, target, fixture, binary, trap_overflow=checked)
                if not checked:
                    result = subprocess.run([*runner, binary], capture_output=True, timeout=90)
                    (work / f"{config}.stdout").write_bytes(result.stdout)
                    if (result.returncode, result.stdout, result.stderr) != (0, expected, b""):
                        raise SystemExit(f"FAIL [M10b] {config} matrix exited {result.returncode}; "
                                         f"compare {work / f'{config}.stdout'} against expected.stdout; "
                                         f"stderr={result.stderr!r}")
                    print(config, mode, "matrix", result.returncode, sep="\t", file=log, flush=True)
                for case, (value, overflow) in probes.items():
                    result = subprocess.run([*runner, binary, case], capture_output=True, timeout=90)
                    print(config, mode, case, result.returncode, sep="\t", file=log, flush=True)
                    if value is None or (overflow and checked):
                        stderr_ok = trap_message in result.stderr if trap_message else not result.stderr
                        ok = (result.returncode, result.stdout) == (trap_exit, b"entered\n") and stderr_ok
                    else:
                        stdout = f"entered\n{word(value)} done\n".encode()
                        ok = (result.returncode, result.stdout, result.stderr) == (0, stdout, b"")
                    if not ok:
                        raise SystemExit(f"FAIL [M10b] {config} {mode} {case}: "
                                         f"{(result.returncode, result.stdout, result.stderr)!r}")
            print(f"PASS [M10b] {config}: {len(LENGTHS) * len(OFFSETS) * 9} kernel cases, "
                  "3 alias checks, 5 wrap/control runs and 5 traps",
                  flush=True)


if __name__ == "__main__":
    main()
