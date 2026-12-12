"""Build the shipping Mach-O CLIs and smoke-test them on the matching Mac."""
import argparse
from pathlib import Path
import platform
import resource
import signal
import stat
import struct
import subprocess
import tempfile
import wave


TARGETS = {
    "aarch64-macos": ("arm64", 0x0100000C, signal.SIGTRAP),
    "x86_64-macos": ("x86_64", 0x01000007, signal.SIGILL),
}
SOURCES = {
    "sc_inspect": ("tools/sc_inspect/report.sc", "tools/sc_inspect/elf64.sc",
                   "tools/sc_inspect/pe32plus.sc", "tools/sc_inspect/macho64.sc", "tools/sc_inspect/main.sc"),
    "sc_wav": ("tools/sc_wav/main.sc", "tools/sc_wav/riff.sc", "tools/sc_wav/dsp.sc"),
    "sc_img": ("tools/sc_img/main.sc", "tools/sc_img/codec.sc", "tools/sc_img/pixels.sc"),
    "sc_pack": ("tools/sc_pack/main.sc", "tools/sc_pack/frame.sc", "tools/sc_pack/codec.sc", "tools/sc_pack/crc.sc"),
    "argv_probe": ("tests/m19/argv.sc",),
    "file_probe": ("tests/cli_io/round_trip.sc",),
}
MODES = {"default": (), "debug": ("-g",)}


def build(compiler, target, directory):
    for mode, flags in MODES.items():
        output = directory / mode
        output.mkdir(parents=True, exist_ok=True)
        for name, sources in SOURCES.items():
            subprocess.run([compiler, "build", "--backend=native", "--target=" + target,
                            *flags, "-o", output / name, *sources], check=True, timeout=60)


def run(*args, expected=0, executable=None):
    result = subprocess.run(args, executable=executable, capture_output=True, timeout=30, umask=0o022)
    if result.returncode != expected:
        raise RuntimeError(f"{args} exited {result.returncode}, expected {expected}\n"
                           f"{result.stderr.decode(errors='replace')}")
    return result.stdout


def equal_bytes(label, actual, expected):
    if actual != expected:
        raise RuntimeError(f"{label} byte mismatch. Got {len(actual)} bytes starting {actual[:100]!r}, "
                           f"expected {len(expected)} bytes starting {expected[:100]!r}")


def inspect_report(image, cpu):
    contents = image.read_bytes()
    magic, machine, _, file_type, commands, _, flags, _ = struct.unpack_from("<8I", contents)
    if (magic, machine, file_type) != (0xFEEDFACF, cpu, 2):
        raise RuntimeError(f"{image} is not a Mach-O executable for the expected CPU")
    checksum = 0xCBF29CE484222325
    for byte in contents:
        checksum = ((checksum ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    digest = f"0x{checksum:016x}"
    report = (f"Mach-O 64 cpu={cpu} filetype={file_type} commands={commands} flags=0x{flags:016x}\n"
              f"bytes={len(contents)}\nfnv1a64={digest}\n")
    return digest, report.encode()


def exercise(binaries, work, image, cpu, trap):
    probe = binaries / "argv_probe"
    # The synthetic argv[0] controls the known valid return from the existing probe.
    run("Argv probe", expected=42, executable=probe)
    run("Argv probe", "unused", "unused", expected=-trap, executable=probe)
    print("PASS checked argv valid access and bounds trap")

    reopened = work / "round trip.dat"
    for existing in (False, True):
        if existing:
            reopened.write_bytes(b"contents that must be truncated")
        equal_bytes("file probe output", run(binaries / "file_probe", reopened, work / "missing"), b"read X\n")
        equal_bytes("file probe read-back", reopened.read_bytes(), b"X")
    if stat.S_IMODE(reopened.stat().st_mode) != 0o644:
        raise RuntimeError(f"{reopened} was not created with mode 0644")
    print("PASS file creation, truncation, read-back and POSIX errors")

    digest, report = inspect_report(image, cpu)
    equal_bytes("sc_inspect stdout", run(binaries / "sc_inspect", image, digest), report)

    wav = work / "stereo input.wav"
    with wave.open(str(wav), "wb") as stream:
        stream.setparams((2, 2, 8000, 0, "NONE", "not compressed"))
        stream.writeframes(struct.pack("<8h", 0, 4096, -2048, 16384, -32768, 32767, 1234, -4567))
    equal_bytes("sc_wav unity", run(binaries / "sc_wav", wav, "unity"), wav.read_bytes())

    ppm = work / "color input.ppm"
    header = b"P6\n2 1\n255\n"
    ppm.write_bytes(header + b"\x12\x34\x56\xde\xad\x00")
    # Color mode applies exposure, truncation, and saturation to each channel.
    equal_bytes("sc_img color", run(binaries / "sc_img", ppm, "color"), header + b"\x06\x31\x5b\xff\xc8\x00")

    original = work / "pack input.bin"
    data = (bytes(range(256)) + b"MemSafeC\x00") * 32
    original.write_bytes(data)
    packed = work / "packed output.scp"
    frame = run(binaries / "sc_pack", "compress", original)
    if not frame.startswith(b"SCPK"):
        raise RuntimeError("sc_pack did not write an SCPK frame")
    packed.write_bytes(frame)
    equal_bytes("sc_pack round trip", run(binaries / "sc_pack", "decompress", packed), data)
    print("PASS byte checks for sc_inspect, sc_wav, sc_img, and sc_pack")


def smoke(target, directory):
    arch, cpu, trap = TARGETS[target]
    if (platform.system(), platform.machine()) != ("Darwin", arch):
        raise RuntimeError(f"{target} requires a native macOS {arch} runner")
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    for mode in MODES:
        print(f"Checking {target} {mode}", flush=True)
        binaries = directory / mode
        for name in SOURCES:
            binary = binaries / name
            subprocess.run(["codesign", "--verify", "--strict", "--verbose=4", binary], check=True, timeout=60)
            if mode == "debug":
                subprocess.run(["xcrun", "dwarfdump", "--verify", str(binary) + ".dSYM"], check=True, timeout=60)
        with tempfile.TemporaryDirectory(prefix="fixtures-", dir=directory) as temp:
            exercise(binaries, Path(temp), binaries / "sc_pack", cpu, trap)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("build", "smoke"))
    parser.add_argument("target", choices=TARGETS)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--compiler", type=Path, default=Path("build/safec23"))
    args = parser.parse_args()
    if args.mode == "build":
        build(args.compiler.resolve(), args.target, args.directory.resolve())
    else:
        smoke(args.target, args.directory.resolve())
