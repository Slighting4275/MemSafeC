"""Check native inlining against observable side effects and trap order."""

from pathlib import Path
import resource
import subprocess

from run_m9c_tests import CONFIGURATIONS, build


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    work = Path("build/m10a")
    work.mkdir(parents=True, exist_ok=True)
    source = Path("tests/m10a/inlining.sc")
    for configuration in ("native-x64", "native-a64", "native-win64"):
        target, runner, trap_exit, trap_message = CONFIGURATIONS[configuration]
        output = work / f"{configuration}.exe"
        build(configuration, target, source, output, trap_overflow=True)
        cases = (
            ([], 0, b"", False),
            (["s"], 3, b"ABODF\n", False),
            (["b"], trap_exit, b"AB", True),
            (["o"], trap_exit, b"ABO", True),
            (["d"], trap_exit, b"ABOD", True),
        )
        for args, status, stdout, traps in cases:
            result = subprocess.run([*runner, output, *args], capture_output=True, timeout=90)
            stderr_ok = trap_message in result.stderr if traps and trap_message else not result.stderr
            if (result.returncode, result.stdout) != (status, stdout) or not stderr_ok:
                raise SystemExit(f"FAIL [M10a] {configuration} {args}: expected {(status, stdout)!r}, "
                                 f"got {(result.returncode, result.stdout, result.stderr)!r}")
        print(f"PASS [M10a] {configuration}: 2 normal runs and 3 ordered traps", flush=True)


if __name__ == "__main__":
    main()
