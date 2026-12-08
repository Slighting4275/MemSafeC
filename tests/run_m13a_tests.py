"""Check FP SIMD loop bodies and compare each execution backend with scalar."""

from pathlib import Path
import re
import resource
import subprocess

from run_m9c_tests import COMPILER, CONFIGURATIONS, LENGTHS, OFFSETS, build


WORK = Path("build/m13a")
DIFFERENTIAL = Path("tests/m13a/differential.sc")
ENCODINGS = {
    "sse2": "x86_64-linux-gnu",
    "neon-elf": "aarch64-linux-gnu",
    "neon-macho": "aarch64-macos",
}
EXPECTED_LOOPS = [
    *((f"{operation}{bits}",) for bits in (32, 64) for operation in ("add", "sub", "mul", "div")),
    ("add32", "sub32"), ("mul32",), ("div64",),
]


def packed_op(mnemonic, operands):
    x86 = re.fullmatch(r"v?(add|sub|mul|div)p([sd])", mnemonic)
    if x86:
        return x86[1] + {"s": "32", "d": "64"}[x86[2]]
    arm = re.fullmatch(r"f(add|sub|mul|div)(?:\.(4s|2d))?", mnemonic)
    if arm:
        operand_lanes = re.match(r"v\d+\.(4s|2d),", operands)
        arrangement = arm[2] or (operand_lanes[1] if operand_lanes else None)
        if arrangement:
            return arm[1] + {"4s": "32", "2d": "64"}[arrangement]
    return None


def decode_instructions(binary, x86):
    disassembly = subprocess.check_output(["llvm-objdump", "-d", binary], text=True)
    binary.with_suffix(".disasm").write_text(disassembly)
    instruction = re.compile(r"\s*([0-9a-f]+):\s+((?:[0-9a-f]{2}\s+)+|[0-9a-f]{8}\s+)([\w.]+)\s*(.*)")
    decoded = []
    for line in disassembly.splitlines():
        if match := instruction.fullmatch(line):
            code = bytes.fromhex(match[2]) if x86 else int(match[2], 16).to_bytes(4, "little")
            decoded.append((int(match[1], 16), code, match[3], match[4]))
    return decoded


def write_excerpts(path, parts):
    with path.open("w") as out:
        for label, instructions in parts:
            print(label, file=out)
            for pc, code, mnemonic, operands in instructions:
                print(f"  {pc:x}: {code.hex(' '):24} {mnemonic:8} {operands}", file=out)
            print(file=out)


def loop_bodies(binary, x86, avx=False):
    decoded = decode_instructions(binary, x86)
    heads = {row[0]: i for i, row in enumerate(decoded)}
    backedge = "jb" if x86 else "b.lo"
    loops = {}
    for i, (pc, _, op, operands) in enumerate(decoded):
        if packed_op(op, operands) is None:
            continue
        for j in range(i + 1, min(len(decoded), i + 16)):
            if decoded[j][2] == backedge:
                head = int(decoded[j][3].split()[0], 16)
                if head <= pc:
                    loops[head] = decoded[heads[head]:j + 1]
                    break
        else:
            raise AssertionError((binary, hex(pc), "packed arithmetic without a loop backedge"))

    signatures = [tuple(p for _, _, op, args in loop if (p := packed_op(op, args)))
                  for loop in loops.values()]
    assert signatures == EXPECTED_LOOPS, (binary, signatures)
    for k, (signature, loop) in enumerate(zip(signatures, loops.values())):
        memory = []
        for _, _, op, args in loop[:-1]:
            assert packed_op(op, args) or op in (
                ("movups", "movupd", "vmovups", "vmovupd", "movdqa", "addq", "cmpq") if x86
                else ("ldr", "str", "add", "cmp")
            ), (binary, op, args)
            if x86 and "(" in args:
                move = ("v" if avx else "") + ("movups" if signature[0].endswith("32") else "movupd")
                assert op == move and ("%ymm" if avx else "%xmm") in args, (binary, op, args)
                assert "%rsp" not in args and "%rbp" not in args, (binary, op, args)
                memory.append("load" if args.startswith("(") or re.match(r"-?0x[\da-f]+\(", args) else "store")
            if not x86 and "[" in args:
                assert op in ("ldr", "str") and re.match(r"q\d+, \[x(?!29\b)", args), (binary, op, args)
                memory.append("load" if op == "ldr" else "store")
        assert memory == (["load"] * (2 if k < 9 else 1) + ["store"]), (binary, signature, memory)
        if avx:
            step = "$0x8," if signature[0].endswith("32") else "$0x4,"
            assert any(op == "addq" and args.startswith(step) for _, _, op, args in loop), (binary, signature)

    write_excerpts(binary.with_suffix(".loops.txt"),
                   [("/".join(signature), loop) for signature, loop in zip(signatures, loops.values())])
    return [b"".join(row[1] for row in loop) for loop in loops.values()]


def check_encodings():
    source = WORK / "encoding.sc"
    source.write_text('#include "../../tests/m13a/kernels.sc"\nint main(void) { return 0; }\n')
    bodies = {}
    for name, target in ENCODINGS.items():
        binary = WORK / name
        subprocess.run([COMPILER, "build", "--backend=native", f"--target={target}", "-o", binary, source],
                       check=True)
        bodies[name] = loop_bodies(binary, name == "sse2")
    assert bodies["neon-elf"] == bodies["neon-macho"], "Linux and Mach-O NEON loop bytes differ"
    print(f"PASS [M13a] {len(EXPECTED_LOOPS) * len(ENCODINGS)} loop bodies without spills, "
          f"reloads or bounds-trap branches, {len(EXPECTED_LOOPS)} byte-identical NEON pairs", flush=True)


def check_differential():
    with (WORK / "results.tsv").open("w") as log:
        print("configuration\tcase\texit", file=log)
        for config, (target, runner, trap_exit, trap_message) in CONFIGURATIONS.items():
            binary = WORK / f"{config}.exe"
            build(config, target, DIFFERENTIAL, binary)
            for args, output, status in (
                ([], b"matrix and overlap passed\n", 0),
                (["v"], b"entered\ndone\n", 0),
                (["r"], b"entered\n", trap_exit),
                (["w"], b"entered\n", trap_exit),
            ):
                run = subprocess.run([*runner, binary, *args], capture_output=True, timeout=90)
                print(config, args[0] if args else "matrix", run.returncode, sep="\t", file=log, flush=True)
                stderr_ok = trap_message in run.stderr if status and trap_message else not run.stderr
                assert (run.returncode, run.stdout) == (status, output) and stderr_ok, (config, args, run)
            print(f"PASS [M13a] {config}: {len(LENGTHS) * len(OFFSETS) * len(EXPECTED_LOOPS)} bit-exact "
                  f"kernel cases, 32 overlaps, 2 adjacent ranges, 1 binary32 rounding probe, "
                  f"1 bounds control, 2 expected traps (exit {trap_exit})", flush=True)


if __name__ == "__main__":
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    WORK.mkdir(parents=True, exist_ok=True)
    check_encodings()
    check_differential()
