"""Check AVX2 FP encodings, strict scalar reductions, and the opt-in lane order."""

from itertools import zip_longest
from pathlib import Path
import re
import resource
import struct
import subprocess

from run_m9c_tests import COMPILER, LENGTHS, OFFSETS, build, simd_configurations, word
from run_m13a_tests import DIFFERENTIAL, decode_instructions, loop_bodies, packed_op, write_excerpts


WORK = Path("build/m13b")
FIXTURES = Path("tests/m13b")
TARGETS = {
    "sse2": ("--target=x86_64-linux-gnu", "--cpu-features=sse2"),
    "avx2": ("--target=x86_64-linux-gnu", "--cpu-features=avx2"),
    "neon-elf": ("--target=aarch64-linux-gnu",),
    "neon-macho": ("--target=aarch64-macos",),
}
OPT_IN = "--fp-reassociate"
REDUCTIONS = [("add32",), ("add64",), ("mul32", "add32"), ("mul64", "add64")]
SEEDS = (-0.0, 1.0, -7.0, 0.25)
WEIGHTS = (1.0, -0.0, 0.5, 3.0, -1.0, -0.5, -2.0, 1.25,
           0.25, 2.0, 1.5, -1.25, -0.25, 4.0, -3.0, 0.75)


def pattern(bits):
    limit = float(2 ** (24 if bits == 32 else 53))
    subnormal = 2.0 ** (-148 if bits == 32 else -1073)
    return (limit, 1.0, -limit, 1.0, 3.25, -2.5, subnormal, -0.0,
            -0.0, -subnormal, -11.0, 7.5, -limit, 0.5, limit, 1.5)


def make_source():
    source = WORK / "matrix.sc"
    with source.open("w") as out:
        print('#include "../../tests/m13b/kernels.sc"', file=out)
        for bits, ty in ((32, "float"), (64, "double")):
            for name, values in (("pattern", pattern(bits)), ("weights", WEIGHTS), ("seeds", SEEDS)):
                joined = ", ".join(map(repr, values))
                print(f"static const {ty} {name}{bits}[{len(values)}] = {{{joined}}};", file=out)
        print('#include "../../tests/m13b/matrix.inc"', file=out)
    return source


def reference(bits, lanes, seed, left, right=None):
    fmt = "<f" if bits == 32 else "<d"

    def rounded(value):
        return struct.unpack(fmt, struct.pack(fmt, value))[0]

    terms = left if right is None else [rounded(a * b) for a, b in zip(left, right)]
    full = len(terms) // lanes * lanes if lanes else 0
    if full:
        sums = [seed] + [-0.0] * (lanes - 1)
        for i, value in enumerate(terms[:full]):
            lane = i % lanes
            sums[lane] = rounded(sums[lane] + value)
        if lanes * bits == 256:
            half = lanes // 2
            sums = [rounded(sums[i] + sums[i + half]) for i in range(half)]
        while len(sums) > 1:
            sums = [rounded(a + b) for a, b in zip(sums[::2], sums[1::2])]
        seed = sums[0]
    for value in terms[full:]:
        seed = rounded(seed + value)
    return word(int.from_bytes(struct.pack(fmt, seed), "little"))


def expected_matrix(vector_bits):
    result = []
    for n in LENGTHS:
        for offset in OFFSETS:
            start_b = (offset + 1) & 7
            row = []
            for dot in (False, True):
                for bits in (32, 64):
                    a = (pattern(bits) * 3)[offset:offset + n]
                    b = [WEIGHTS[(5 * i + 1) & 15] for i in range(start_b, start_b + n)]
                    row.append(reference(bits, vector_bits // bits, SEEDS[offset & 3], a, b if dot else None))
            result.append(" ".join(row) + " \n")
        zeros = [reference(bits, vector_bits // bits, -0.0, [-0.0] * n, [1.0] * n if dot else None)
                 for dot in (False, True) for bits in (32, 64)]
        result.append(" ".join(zeros) + " \n")
    return "".join(result).encode()


def check_cli(source):
    native = ("build", "--backend=native")
    rejected = (
        (*native, OPT_IN, OPT_IN),
        (*native, f"{OPT_IN}=true"),
        (*native, f"{OPT_IN}="),
        ("build", OPT_IN),
        ("build", "--backend=filcc", OPT_IN),
        ("check", OPT_IN),
        ("emit-c", OPT_IN),
        ("verify-filc", OPT_IN),
    )
    output = WORK / "rejected"
    output.unlink(missing_ok=True)
    for args in rejected:
        run = subprocess.run([COMPILER, *args, "-o", output, source], capture_output=True)
        assert run.returncode == 2 and b"error[SC0014]" in run.stderr and not output.exists(), (args, run)
    help_text = subprocess.check_output([COMPILER, "--help"])
    assert OPT_IN.encode() in help_text
    print(f"PASS [M13b] help and {len(rejected)} rejected CLI forms", flush=True)


def native_build(source, binary, *flags):
    subprocess.run([COMPILER, "build", "--backend=native", *flags, "-o", binary, source], check=True)


def check_reduction_loops(binary, name):
    x86 = name in ("sse2", "avx2")
    decoded = decode_instructions(binary, x86)
    positions = {row[0]: i for i, row in enumerate(decoded)}
    parts, bodies, signatures = [], [], []
    backedge = "jb" if x86 else "b.lo"
    for end, (pc, _, op, args) in enumerate(decoded):
        if op != backedge:
            continue
        head = int(args.split()[0], 16)
        if head >= pc:
            continue
        body = decoded[positions[head]:end + 1]
        signature = tuple(p for _, _, op, args in body if (p := packed_op(op, args)))
        if not signature:
            continue
        bits = int(signature[-1][-2:])
        assert not any("fma" in op for _, _, op, _ in body), (binary, body)
        loads = 0
        for _, _, op, args in body[:-1]:
            if packed_op(op, args):
                if x86:
                    assert ("%ymm" if name == "avx2" else "%xmm") in args, (binary, op, args)
                continue
            if x86 and "(" in args:
                mnemonic = ("v" if name == "avx2" else "") + ("movups" if bits == 32 else "movupd")
                assert op == mnemonic and ")" in args.split(", %")[0], (binary, op, args)
                assert "%rbp" not in args and "%rsp" not in args, (binary, op, args)
                loads += 1
            elif not x86 and "[" in args:
                assert op == "ldr" and re.match(r"q\d+, \[x(?!29\b)", args), (binary, op, args)
                loads += 1
            else:
                assert op in (("movdqa", "addq", "cmpq") if x86 else ("add", "cmp")), (binary, op, args)
        assert loads == len(signature), (binary, body)
        lanes = (256 if name == "avx2" else 128) // bits
        assert any((op == "addq" and args.startswith(f"$0x{lanes:x},")) if x86
                   else (op == "add" and args.split(", ")[-1] == f"#0x{lanes:x}")
                   for _, _, op, args in body), (binary, body)
        join_end = next(i for i in range(end + 1, end + 20) if decoded[i][2] in ("jmp", "b"))
        join = decoded[end + 1:join_end]
        ops = [op.split(".")[0] for _, _, op, _ in join]
        if name == "avx2":
            assert ops.count("vextractf128") == 1 and ops[-1] == "vzeroupper", (binary, join)
            assert ("vaddss" if bits == 32 else "vaddsd") in ops and "vunpckhpd" in ops, (binary, join)
        elif name == "sse2":
            assert ("addss" if bits == 32 else "addsd") in ops and "unpckhpd" in ops, (binary, join)
            assert ("shufps" in ops) == (bits == 32), (binary, join)
        else:
            assert ops.count("faddp") == (2 if bits == 32 else 1), (binary, join)
        signatures.append(signature)
        label = "/".join(signature)
        parts.extend(((label, body), (label + " horizontal reduction", join)))
        bodies.append(b"".join(row[1] for row in body))
    assert signatures == REDUCTIONS, (binary, signatures)
    write_excerpts(binary.with_suffix(".loops.txt"), parts)
    return bodies


def check_encodings():
    element_source = WORK / "element-encoding.sc"
    element_source.write_text('#include "../../tests/m13a/kernels.sc"\nint main(void) { return 0; }\n')
    binary = WORK / "element-avx2"
    native_build(element_source, binary, *TARGETS["avx2"])
    elements = loop_bodies(binary, x86=True, avx=True)
    source = WORK / "reduction-encoding.sc"
    source.write_text('#include "../../tests/m13b/kernels.sc"\nint main(void) { return 0; }\n')
    loops = {}
    for name, target in TARGETS.items():
        scalar = WORK / f"strict-{name}"
        native_build(source, scalar, *target)
        instructions = decode_instructions(scalar, name in ("avx2", "sse2"))
        assert not any(packed_op(op, args) or "%ymm" in args for _, _, op, args in instructions), scalar
        binary = WORK / f"reassociate-{name}"
        native_build(source, binary, *target, OPT_IN)
        loops[name] = check_reduction_loops(binary, name)
    assert loops["neon-elf"] == loops["neon-macho"], "Linux and Mach-O reduction loop bytes differ"
    print(f"PASS [M13b] {len(elements)} AVX2 elementwise and {sum(map(len, loops.values()))} opt-in reduction "
          f"loop bodies without spills, reloads or bounds-trap branches, {len(REDUCTIONS)} identical NEON pairs",
          flush=True)


def check_boundaries(configs):
    binary = WORK / "boundaries"
    native_build(FIXTURES / "boundaries.sc", binary, *TARGETS["avx2"], OPT_IN)
    decoded = decode_instructions(binary, x86=True)
    starts = [i for i, (_, _, op, args) in enumerate(decoded) if op == "pushq" and args == "%rbp"]
    parts = []
    for index, (label, vector_op) in enumerate((("elementwise", "vmulps"), ("reduction", "vaddps"))):
        function = decoded[starts[index]:starts[index + 1]]
        loop = next(i for i, (_, _, op, args) in enumerate(function) if op == vector_op and "%ymm" in args)
        backedge = next(i for i in range(loop, len(function)) if function[i][2] == "jb")
        join_end = next(i for i in range(backedge + 1, len(function)) if function[i][2] == "jmp")
        join = function[backedge + 1:join_end + 1]
        if label == "reduction":
            assert any(op == "vextractf128" for _, _, op, _ in join), join
        assert [op for _, _, op, _ in join][-2:] == ["vzeroupper", "jmp"], join
        parts.append((label + " vector exit", join))
        cleanup = None
        calls, returns = [], 0
        for i, (_, _, op, args) in enumerate(function):
            if op == "vzeroupper":
                cleanup = i
            elif "%ymm" in args:
                cleanup = None
            elif op in ("callq", "retq"):
                assert cleanup is not None, (label, op, args)
                parts.append((label + " " + op, function[cleanup:i + 1]))
                cleanup = None
                if op == "callq":
                    calls.append(args.startswith("*"))
                else:
                    returns += 1
        assert calls == [True, False] and returns == 1, (label, calls, returns)
    write_excerpts(binary.with_suffix(".transitions.txt"), parts)
    if "native-avx2" in configs:
        run = subprocess.run([*configs["native-avx2"][1], binary], capture_output=True, timeout=90)
        assert (run.returncode, run.stdout, run.stderr) == (89, b"", b""), run
    print("PASS [M13b] vzeroupper at two FP vector exits and before each indirect call, direct call and return",
          flush=True)


def compare_matrix(result, expected, config, mode):
    assert result.returncode == 0 and not result.stderr, (config, mode, result)
    if result.stdout != expected:
        for i, (want, actual) in enumerate(zip_longest(expected.splitlines(), result.stdout.splitlines())):
            if actual != want:
                n, offset = divmod(i, len(OFFSETS) + 1)
                raise AssertionError((config, mode, n, offset, want, actual))
        raise AssertionError((config, mode, "incorrect output framing"))


def check_matrix(source, configs):
    with (WORK / "results.tsv").open("w") as log:
        print("configuration\tmode\tcase\texit", file=log)
        for config, (target, runner, trap_exit, trap_message) in configs.items():
            modes = [("strict", 0)]
            if config in ("native-x64", "native-avx2", "native-a64"):
                modes.append(("reassociate", 256 if config == "native-avx2" else 128))
            for mode, vector_bits in modes:
                binary = WORK / f"matrix-{config}-{mode}.exe"
                if vector_bits:
                    native_build(source, binary, *target, OPT_IN)
                else:
                    build(config, target, source, binary)
                run = subprocess.run([*runner, binary], capture_output=True, timeout=90)
                compare_matrix(run, expected_matrix(vector_bits), config, mode)
                print(config, mode, "matrix", run.returncode, sep="\t", file=log, flush=True)
                for arg, status, stdout in (("f", trap_exit, b"entered\n"), ("d", trap_exit, b"entered\n"),
                                            ("v", 0, b"entered\ndone\n")):
                    run = subprocess.run([*runner, binary, arg], capture_output=True, timeout=90)
                    stderr_ok = trap_message in run.stderr if status and trap_message else not run.stderr
                    assert (run.returncode, run.stdout) == (status, stdout) and stderr_ok, (config, mode, arg, run)
                    print(config, mode, arg, run.returncode, sep="\t", file=log, flush=True)
                count = len(LENGTHS) * (len(OFFSETS) + 1) * 4
                print(f"PASS [M13b] {config} {mode}: {count} exact sums/dots, 1 bounds control, "
                      "2 unproven-bounds traps", flush=True)

        if "native-avx2" in configs:
            config = "native-avx2"
            target, runner, trap_exit, trap_message = configs[config]
            binary = WORK / "element-avx2.exe"
            build(config, target, DIFFERENTIAL, binary)
            for args, status, stdout in (([], 0, b"matrix and overlap passed\n"),
                                         (["r"], trap_exit, b"entered\n"), (["w"], trap_exit, b"entered\n"),
                                         (["v"], 0, b"entered\ndone\n")):
                run = subprocess.run([*runner, binary, *args], capture_output=True, timeout=90)
                stderr_ok = trap_message in run.stderr if status and trap_message else not run.stderr
                assert (run.returncode, run.stdout) == (status, stdout) and stderr_ok, (config, args, run)
                print(config, "elementwise", args[0] if args else "matrix", run.returncode, sep="\t", file=log)
            print("PASS [M13b] AVX2 elementwise: 2992 bit-exact cases, 32 overlaps, 2 adjacent ranges, "
                  "1 rounding probe, 1 bounds control, 2 unproven-bounds traps", flush=True)


if __name__ == "__main__":
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    WORK.mkdir(parents=True, exist_ok=True)
    configs = simd_configurations()
    source = make_source()
    check_cli(source)
    check_encodings()
    check_boundaries(configs)
    check_matrix(source, configs)
