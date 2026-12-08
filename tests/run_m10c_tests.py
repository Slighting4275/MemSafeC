"""Check the native CPU feature gate and AVX2 call boundaries."""

from pathlib import Path
import re
import subprocess

from run_m9c_tests import COMPILER, simd_configurations


SOURCE = Path("tests/m10c/boundaries.sc")
WORK = Path("build/m10c")


def build(name, *flags):
    output = WORK / name
    subprocess.run([COMPILER, "build", "--backend=native", *flags, "-o", output, SOURCE], check=True)
    return output


def instructions(binary):
    disassembly = subprocess.check_output(["llvm-objdump", "-d", "--no-show-raw-insn", binary], text=True)
    return re.findall(r"^\s*[0-9a-f]+:\s+(\S+)[^\S\n]*(.*)$", disassembly, re.M)


def check_cli():
    native = ("build", "--backend=native")
    bad = (
        (*native, "--cpu-features=avx512"),
        (*native, "--cpu-features=sse2,avx2"),
        (*native, "--cpu-features="),
        (*native, "--cpu-features"),
        (*native, "--cpu-features=sse2", "--cpu-features=avx2"),
        (*native, "--cpu-features=avx2", "--target=aarch64-linux-gnu"),
        (*native, "--target=aarch64-macos", "--cpu-features=sse2"),
        ("build", "--cpu-features=avx2"),
        ("build", "--backend=filcc", "--cpu-features=avx2"),
        ("check", "--cpu-features=avx2"),
        ("emit-c", "--cpu-features=avx2"),
        ("verify-filc", "--cpu-features=avx2"),
    )
    output = WORK / "rejected-output"
    output.unlink(missing_ok=True)
    for flags in bad:
        run = subprocess.run([COMPILER, *flags, "-o", output, SOURCE], capture_output=True)
        if run.returncode != 2 or b"error[SC0012]" not in run.stderr or output.exists():
            raise SystemExit(f"FAIL [M10c] expected feature diagnostic for {flags}: {run.stderr!r}")
    default = build("boundaries-default", "--target=x86_64-linux-gnu")
    sse2 = build("boundaries-sse2", "--target=x86_64-linux-gnu", "--cpu-features=sse2")
    if default.read_bytes() != sse2.read_bytes() or any("%ymm" in args or op == "vzeroupper"
                                                        for op, args in instructions(default)):
        raise SystemExit("FAIL [M10c] the default and explicit SSE2 builds must be identical and use SSE2")
    print(f"PASS [M10c] {len(bad)} invalid options rejected and portable x86-64 default verified", flush=True)


def check_call_boundaries():
    avx2 = build("boundaries-avx2", "--cpu-features=avx2", "--target=x86_64-linux-gnu")
    instructions_list = instructions(avx2)
    starts = [i for i, (op, args) in enumerate(instructions_list) if op == "pushq" and args == "%rbp"]
    if len(starts) < 2:
        raise SystemExit("FAIL [M10c] could not locate the call-boundary probe")
    # `run` is the first emitted function. The entry stub and later scalar
    # functions are outside these two function prologues.
    body = instructions_list[starts[0]:starts[1]]
    vzu = None
    calls = []
    returns = 0
    for op, args in body:
        if op == "vzeroupper":
            vzu = True
        elif "%ymm" in args:
            vzu = False
        elif op in ("callq", "retq"):
            if not vzu:
                raise SystemExit(f"FAIL [M10c] {op} with uncleared YMM state")
            if op == "callq":
                calls.append(args)
            else:
                returns += 1
            vzu = None
    cleanup = next((i for i, (op, _) in enumerate(body) if op == "vextracti128"), None)
    if cleanup is None:
        raise SystemExit("FAIL [M10c] expected an AVX2 horizontal reduction")
    exit_index = next((i for i in range(cleanup + 1, len(body))
                       if body[i][0] in ("jmp", "jmpq", "callq", "retq")), len(body))
    if (len(calls) != 2 or not calls[0].startswith("*") or calls[1].startswith("*") or returns != 1 or
            not any(op == "vzeroupper" for op, _ in body[cleanup + 1:exit_index])):
        raise SystemExit("FAIL [M10c] expected AVX2 reduction, cleanup, direct and indirect call, and return")
    configurations = simd_configurations()
    if "native-avx2" in configurations:
        runner = configurations["native-avx2"][1]
        run = subprocess.run([*runner, avx2], capture_output=True, timeout=30)
        if (run.returncode, run.stdout, run.stderr) != (82, b"", b""):
            raise SystemExit(f"FAIL [M10c] AVX2 boundary execution: {run!r}")
    print("PASS [M10c] YMM reduction and vzeroupper at vector exit, both calls and return", flush=True)


if __name__ == "__main__":
    WORK.mkdir(parents=True, exist_ok=True)
    check_cli()
    check_call_boundaries()
