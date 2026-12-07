"""Build the standalone inspector and compare five configurations with golden results."""

import os
from pathlib import Path
import struct
import subprocess


COMPILER = "./build/safec23"
WORK = Path("build/sc-inspect-parity")
TOOL = Path("tools/sc_inspect")
SOURCES = [TOOL / name for name in ("report.sc", "elf64.sc", "pe32plus.sc", "macho64.sc", "main.sc")]
NATIVE_TARGETS = {
    "linux-x64": "x86_64-linux-gnu",
    "linux-a64": "aarch64-linux-gnu",
    "win64": "x86_64-windows-msvc",
}


def build(*command, env=None):
    subprocess.run(command, check=True, env=env)


def build_native(source, target, output):
    build(COMPILER, "build", "--backend=native", f"--target={target}", "-o", output, *source)


def fnv1a(data):
    digest = 0xCBF29CE484222325
    for byte in data:
        digest = ((digest ^ byte) * 0x100000001B3) & ((1 << 64) - 1)
    return digest


def binary_report(data):
    """Independent header reads for the compiler-produced fixture files."""
    if data.startswith(b"\x7fELF"):
        kind, machine = struct.unpack_from("<HH", data, 16)
        entry = struct.unpack_from("<Q", data, 24)[0]
        phnum, _, shnum = struct.unpack_from("<HHH", data, 56)
        header = f"ELF64 machine={machine} type={kind} entry={entry:#018x} phnum={phnum} shnum={shnum}"
    elif data.startswith(b"MZ"):
        offset = struct.unpack_from("<I", data, 60)[0]
        machine, sections = struct.unpack_from("<HH", data, offset + 4)
        characteristics = struct.unpack_from("<H", data, offset + 22)[0]
        entry = struct.unpack_from("<I", data, offset + 40)[0]
        base = struct.unpack_from("<Q", data, offset + 48)[0]
        header = (f"PE32+ machine={machine} sections={sections} entry-rva={entry:#018x} "
                  f"image-base={base:#018x} characteristics={characteristics:#018x}")
    else:
        assert data.startswith(b"\xcf\xfa\xed\xfe")
        cpu, _, kind, commands, _, flags = struct.unpack_from("<IIIIII", data, 4)
        header = f"Mach-O 64 cpu={cpu} filetype={kind} commands={commands} flags={flags:#018x}"
    return f"{header}\nbytes={len(data)}\nfnv1a64={fnv1a(data):#018x}\n".encode()


def late_pe_header(data):
    """Extend the DOS stub so the NT header crosses the reader's chunk boundary."""
    offset = struct.unpack_from("<I", data, 60)[0]
    optional_size = struct.unpack_from("<H", data, offset + 20)[0]
    sections = struct.unpack_from("<H", data, offset + 6)[0]
    old_headers_size = struct.unpack_from("<I", data, offset + 84)[0]
    size = old_headers_size + 4096
    late = 4096 - 8
    result = bytearray(size)
    result[:offset] = data[:offset]
    result[late:late + old_headers_size - offset] = data[offset:old_headers_size]
    result.extend(data[old_headers_size:])
    struct.pack_into("<I", result, 60, late)
    struct.pack_into("<I", result, late + 84, size)
    first_section = late + 24 + optional_size
    for section in range(sections):
        field = first_section + section * 40 + 20
        raw = struct.unpack_from("<I", result, field)[0]
        if raw != 0:
            struct.pack_into("<I", result, field, raw + 4096)
    return result


def make_cases():
    tiny = WORK / "fixture.sc"
    tiny.write_text("int main(void) { return 0; }\n")
    fixtures = {}
    for key, target in {**NATIVE_TARGETS, "mac-x64": "x86_64-macos", "mac-a64": "aarch64-macos"}.items():
        path = WORK / f"fixture-{key}.bin"
        build_native([tiny], target, path)
        fixtures[key] = path

    cases = []
    for name, path in fixtures.items():
        data = path.read_bytes()
        report = binary_report(data)
        cases.append((name, [path], (0, report, b"")))
        checksum = f"{fnv1a(data):016X}" if name == "win64" else f"{fnv1a(data):#018x}"
        cases.append((f"{name}-verify", [path, checksum], (0, report, b"")))

    elf = fixtures["linux-x64"].read_bytes()
    pe = fixtures["win64"].read_bytes()
    macho = fixtures["mac-a64"].read_bytes()
    late = WORK / "late-pe.bin"
    data = late_pe_header(pe)
    late.write_bytes(data)
    cases.append(("pe-header-crosses-chunk", [late], (0, binary_report(data), b"")))
    spaced = WORK / "fixture with spaces.bin"
    spaced.write_bytes(elf)
    cases.append(("path-with-spaces", [spaced], (0, binary_report(elf), b"")))
    pe_offset = struct.unpack_from("<I", pe, 60)[0]
    malformed = {
        "truncated-elf": elf[:40],
        "truncated-pe": pe[:pe_offset + 40],
        "truncated-macho": macho[:24],
        "corrupt-elf-class": elf[:4] + b"\x01" + elf[5:],
        "corrupt-pe-signature": pe[:pe_offset] + b"Q" + pe[pe_offset + 1:],
        "corrupt-pe-offset": pe[:60] + b"\xff" * 4 + pe[64:],
        "corrupt-macho-command-size": macho[:20] + b"\xff" * 4 + macho[24:],
        "unknown-format": b"This is a text file.\n",
    }
    for name, data in malformed.items():
        path = WORK / f"{name}.bin"
        path.write_bytes(data)
        cases.append((name, [path], (4, b"", b"invalid or unsupported binary header\n")))

    usage = (2, b"", b"usage: sc_inspect FILE [FNV1A64]\n")
    bad_checksum = (2, b"", b"invalid FNV-1a checksum\n")
    elf_path = fixtures["linux-x64"]
    cases.extend([
        ("checksum-mismatch", [elf_path, "0000000000000000"],
         (5, binary_report(elf), b"FNV-1a checksum mismatch\n")),
        ("missing-file", [WORK / "never-created.bin"], (3, b"", b"cannot open input file\n")),
        ("no-arguments", [], usage),
        ("empty-path", [""], usage),
        ("too-many-arguments", [elf_path, "0000000000000000", "extra"], usage),
        ("bad-checksum-length", [elf_path, "beef"], bad_checksum),
        ("bad-checksum-digit", [elf_path, "z000000000000000"], bad_checksum),
    ])
    return cases


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    c_source = WORK / "inspect.c"
    gcc = WORK / "inspect-gcc"
    filc = WORK / "inspect-filc"
    build(COMPILER, "emit-c", "-o", c_source, *SOURCES)
    build("gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror",
          "-Iinclude", "-Istdlib", "-o", gcc, c_source)
    build(COMPILER, "verify-filc", "-o", filc, *SOURCES, env={**os.environ, "SC_BACKEND_WERROR": "1"})
    paths = {key: WORK / f"inspect-{key}.exe" for key in NATIVE_TARGETS}
    for key, target in NATIVE_TARGETS.items():
        build_native(SOURCES, target, paths[key])

    runners = {
        "gcc": [gcc],
        "native-x64": [paths["linux-x64"]],
        "native-a64": ["qemu-aarch64", paths["linux-a64"]],
        "native-win64": ["timeout", "-k", "5", "90", "env", "WINEDEBUG=-all", "firejail", "--quiet",
                         "--deterministic-exit-code", "/usr/bin/wine", paths["win64"]],
        "filc": [filc],
    }
    cases = make_cases()
    log = WORK / "results.tsv"
    with log.open("w") as table:
        print("case\tconfiguration\texit\tstdout\tstderr", file=table)
        for name, args, expected in cases:
            for configuration, command in runners.items():
                run = subprocess.run([*command, *args], capture_output=True, timeout=120)
                actual = (run.returncode, run.stdout, run.stderr)
                print(name, configuration, actual[0], repr(actual[1]), repr(actual[2]), sep="\t", file=table, flush=True)
                if actual != expected:
                    raise SystemExit(f"FAIL {name} / {configuration}\nexpected {expected!r}\nactual   {actual!r}")
            print(f"PASS {name} on all five configurations", flush=True)
    print(f"PASS {len(cases)} cases, {len(cases) * len(runners)} runs")


if __name__ == "__main__":
    main()
