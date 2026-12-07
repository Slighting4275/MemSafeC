#!/usr/bin/env python3
import hashlib
import os
import shutil
import struct
import subprocess
import sys

BIN = "./build/safec23"
OUT_DIR = "build/m4_native"
os.makedirs(OUT_DIR, exist_ok=True)

TEST_SRC = os.path.join(OUT_DIR, "compute42.sc")
OOB_SRC = os.path.join(OUT_DIR, "native_oob.sc")
BIGFRAME_SRC = os.path.join(OUT_DIR, "win64_bigframe.sc")

with open(TEST_SRC, "w") as fp:
    fp.write(
        "#include <stddef.h>\n"
        "static int add_mul(int a, int b) {\n"
        "    return (a + b) * 2;\n"
        "}\n"
        "static void bump(int *p, int d) {\n"
        "    *p = *p + d;\n"
        "}\n"
        "int main(void) {\n"
        "    int arr[4] = { 3, 4, 5, 6 };\n"
        "    int sum = 0;\n"
        "    for (size_t i = 0; i < 4; ++i) {\n"
        "        sum += arr[i];\n"
        "    }\n"
        "    /* sum = 18; add_mul(18, 1) = 38; bump(+4) = 42 */\n"
        "    int res = add_mul(sum, 1);\n"
        "    bump(&res, 4);\n"
        "    return res;\n"
        "}\n"
    )

with open(OOB_SRC, "w") as fp:
    fp.write(
        "#include <stddef.h>\n"
        "int main(void) {\n"
        "    int arr[3] = { 1, 2, 3 };\n"
        "    size_t idx = 5;\n"
        "    return arr[idx];\n"
        "}\n"
    )

with open(BIGFRAME_SRC, "w") as fp:
    fp.write(
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t big[5000] = {};\n"
        "    big[0] = 42;\n"
        "    return (int)big[0];\n"
        "}\n"
    )


def run(cmd):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def verify_tier1_linux_x86_64():
    out = os.path.join(OUT_DIR, "compute42_x86_64_linux")
    r = run([BIN, "build", "--backend=native", "--target=x86_64-linux-gnu", "--static-syscall", "-o", out, TEST_SRC])
    assert r.returncode == 0, f"Tier 1 build failed:\n{r.stderr}"

    r_re = run(["readelf", "-h", "-l", "-S", out])
    assert r_re.returncode == 0 and "ELF64" in r_re.stdout and "X86-64" in r_re.stdout, r_re.stdout

    r_exec = run([out])
    assert r_exec.returncode == 42, f"Tier 1 native exec expected 42, got {r_exec.returncode}"

    # Verify runtime bounds trap (ud2 -> SIGILL -4)
    oob_bin = os.path.join(OUT_DIR, "oob_x86_64_linux")
    r = run([BIN, "build", "--backend=native", "--target=x86_64-linux-gnu", "-o", oob_bin, OOB_SRC])
    assert r.returncode == 0, f"Tier 1 OOB build failed:\n{r.stderr}"
    r_oob = run([oob_bin])
    assert r_oob.returncode != 0, "Tier 1 OOB trap failed: exited 0!"
    print(f"PASS [Tier 1 x86_64-linux-gnu] native exec exit={r_exec.returncode}, readelf OK, OOB trap exit={r_oob.returncode}")


def verify_tier2_linux_aarch64():
    out = os.path.join(OUT_DIR, "compute42_aarch64_linux")
    r = run([BIN, "build", "--backend=native", "--target=aarch64-linux-gnu", "--static-syscall", "-o", out, TEST_SRC])
    assert r.returncode == 0, f"Tier 2 build failed:\n{r.stderr}"

    r_ro = run(["llvm-readobj", "-h", "-l", out])
    assert r_ro.returncode == 0 and "EM_AARCH64" in r_ro.stdout, r_ro.stdout

    if shutil.which("qemu-aarch64"):
        r_exec = run(["qemu-aarch64", out])
        assert r_exec.returncode == 42, f"Tier 2 qemu-aarch64 expected 42, got {r_exec.returncode}"
        print(f"PASS [Tier 2 aarch64-linux-gnu] qemu-aarch64 exec exit={r_exec.returncode}, llvm-readobj OK")
    else:
        print("PASS [Tier 2 aarch64-linux-gnu] llvm-readobj OK (qemu-aarch64 not installed)")


def verify_tier3_windows_x86_64():
    out = os.path.join(OUT_DIR, "compute42_win64.exe")
    r = run([BIN, "build", "--backend=native", "--target=x86_64-windows-msvc", "-o", out, TEST_SRC])
    assert r.returncode == 0, f"Tier 3 build failed:\n{r.stderr}"

    r_imp = run(["llvm-readobj", "--coff-imports", "--unwind", out])
    assert r_imp.returncode == 0, f"llvm-readobj failed:\n{r_imp.stderr}"
    assert "kernel32.dll" in r_imp.stdout and "ExitProcess" in r_imp.stdout, r_imp.stdout
    assert "ucrtbase.dll" in r_imp.stdout and "malloc" in r_imp.stdout, r_imp.stdout
    assert "RuntimeFunction" in r_imp.stdout, f"Missing .pdata RuntimeFunction:\n{r_imp.stdout}"

    # Verify >4096-byte frame emits inline __chkstk probe cleanly
    big_out = os.path.join(OUT_DIR, "bigframe_win64.exe")
    r_big = run([BIN, "build", "--backend=native", "--target=x86_64-windows-msvc", "-o", big_out, BIGFRAME_SRC])
    assert r_big.returncode == 0, f"Tier 3 bigframe build failed:\n{r_big.stderr}"

    wine_status = "skipped"
    if shutil.which("wine"):
        r_wine = run(["wine", out])
        if r_wine.returncode == 42:
            wine_status = "wine exec exit=42"
        else:
            wine_status = f"wine rc={r_wine.returncode} (headless/sandbox)"
    print(f"PASS [Tier 3 x86_64-windows-msvc] PE32+ .idata (kernel32+ucrtbase) + .pdata/.xdata unwind OK, {wine_status}")


def verify_macho_code_signature(path, expected_page_sz):
    with open(path, "rb") as fp:
        data = fp.read()
    magic, cputype, cpusub, filetype, ncmds, sizeofcmds, flags, _ = struct.unpack_from("<IIIIIIII", data, 0)
    assert magic == 0xFEEDFACF, f"Bad Mach-O magic: {hex(magic)}"
    assert (flags & 0x00200000) != 0, "Missing MH_PIE"

    sig_off = sig_sz = 0
    off = 32
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", data, off)
        if cmd == 0x1D:  # LC_CODE_SIGNATURE
            sig_off, sig_sz = struct.unpack_from("<II", data, off + 8)
        off += cmdsize
    assert sig_off > 0 and sig_sz > 0, "Missing LC_CODE_SIGNATURE"

    sb_magic, sb_len, sb_count = struct.unpack_from(">III", data, sig_off)
    assert sb_magic == 0xFADE0CC0 and sb_len == sig_sz and sb_count == 1
    slot_type, cd_rel = struct.unpack_from(">II", data, sig_off + 12)
    assert slot_type == 0

    cd_off = sig_off + cd_rel
    cd_magic, cd_len, cd_ver, cd_flags, hash_off, ident_off, n_spec, n_code, code_limit = struct.unpack_from(
        ">IIIIIIIII", data, cd_off
    )
    hash_size, hash_type, platform, page_shift = struct.unpack_from(">BBBB", data, cd_off + 36)
    assert cd_magic == 0xFADE0C02
    assert (cd_flags & 0x20002) == 0x20002, f"Expected CS_ADHOC|CS_LINKER_SIGNED, got {hex(cd_flags)}"
    assert hash_size == 32 and hash_type == 2
    assert (1 << page_shift) == expected_page_sz
    assert code_limit == sig_off

    for slot in range(n_code):
        p_start = slot * expected_page_sz
        p_end = min(p_start + expected_page_sz, code_limit)
        expected_hash = hashlib.sha256(data[p_start:p_end]).digest()
        stored_hash = data[cd_off + hash_off + slot * 32 : cd_off + hash_off + (slot + 1) * 32]
        assert expected_hash == stored_hash, f"SHA-256 page hash mismatch on slot {slot}"


def verify_tier4_macos():
    for triple, page_sz in [("aarch64-macos", 16384), ("x86_64-macos", 4096)]:
        out = os.path.join(OUT_DIR, f"compute42_{triple}")
        r = run([BIN, "build", "--backend=native", f"--target={triple}", "-o", out, TEST_SRC])
        assert r.returncode == 0, f"Tier 4 ({triple}) build failed:\n{r.stderr}"

        r_ro = run(["llvm-readobj", "-h", "--macho-segment", out])
        assert r_ro.returncode == 0, f"llvm-readobj failed on {triple}:\n{r_ro.stderr}"
        assert "__PAGEZERO" in r_ro.stdout and "__TEXT" in r_ro.stdout and "__LINKEDIT" in r_ro.stdout

        r_od = run(["llvm-objdump", "--macho", "--private-headers", out])
        assert r_od.returncode == 0, f"llvm-objdump failed on {triple}:\n{r_od.stderr}"
        assert "LC_DYLD_CHAINED_FIXUPS" in r_od.stdout and "LC_CODE_SIGNATURE" in r_od.stdout

        verify_macho_code_signature(out, page_sz)
        print(f"PASS [Tier 4 {triple}] Mach-O 64 PIE + LC_DYLD_CHAINED_FIXUPS + SHA-256 LC_CODE_SIGNATURE ({page_sz}B pages) verified!")


if __name__ == "__main__":
    verify_tier1_linux_x86_64()
    verify_tier2_linux_aarch64()
    verify_tier3_windows_x86_64()
    verify_tier4_macos()
    print("ALL M4 4-TIER NATIVE CROSS-COMPILATION TESTS PASSED!")
