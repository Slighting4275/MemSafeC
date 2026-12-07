#!/usr/bin/env python3
import glob
import os
import subprocess
import sys

BIN = "./build/safec23"
OUT_DIR = "build/m1_tests"
os.makedirs(OUT_DIR, exist_ok=True)


def run(cmd):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def test_pass():
    files = sorted(glob.glob("tests/pass/*.sc"))
    assert files, "No pass tests found"
    for f in files:
        base = os.path.splitext(os.path.basename(f))[0]
        # 1. safec23 check
        r = run([BIN, "check", f])
        if r.returncode != 0:
            print(f"FAIL [check] {f}:\n{r.stderr}")
            sys.exit(1)

        # 2. safec23 emit-c (verify restrict on exclusive mut borrow in 02)
        c_out = os.path.join(OUT_DIR, f"{base}.emitted.c")
        r = run([BIN, "emit-c", "-o", c_out, f])
        if r.returncode != 0:
            print(f"FAIL [emit-c] {f}:\n{r.stderr}")
            sys.exit(1)
        if base == "02_polonius_nll_fields":
            with open(c_out) as fp:
                code = fp.read()
            if "restrict" not in code:
                print(f"FAIL [emit-c] expected `restrict` on exclusive mut borrow in {f}")
                sys.exit(1)
        if base == "05_lifetimes_and_cell":
            with open(c_out) as fp:
                code = fp.read()
            if "struct IntCell *restrict" in code:
                print(f"FAIL [emit-c] Q7 soundness violation: `restrict` emitted on [[sc::cell]] pointer in {f}")
                sys.exit(1)
        if base == "08_vrp_elision_and_c23":
            with open(c_out) as fp:
                code = fp.read()
            fn_start = code.find("sum_fast")
            fn_end = code.find("int32_t main", fn_start)
            if "SC_TRAP" in code[fn_start:fn_end]:
                print(f"FAIL [VRP] expected bounds check to be elided in sum_fast() in {f}")
                sys.exit(1)

        # 3. Native build & run (host clang/cc)
        nat_bin = os.path.join(OUT_DIR, f"{base}_native")
        r = run([BIN, "build", "-o", nat_bin, f])
        if r.returncode != 0:
            print(f"FAIL [build native] {f}:\n{r.stderr}")
            sys.exit(1)
        r = run([nat_bin])
        if r.returncode != 0:
            print(f"FAIL [run native] {f}: exit {r.returncode}\n{r.stderr}")
            sys.exit(1)

        # 4. Fil-C verify-filc build & run (differential memory-safety oracle)
        fil_bin = os.path.join(OUT_DIR, f"{base}_filc")
        r = run([BIN, "verify-filc", "-o", fil_bin, f])
        if r.returncode != 0:
            print(f"FAIL [verify-filc] {f}:\n{r.stderr}")
            sys.exit(1)
        r = run([fil_bin])
        if r.returncode != 0:
            print(f"FAIL [run filc] {f}: exit {r.returncode}\n{r.stderr}")
            sys.exit(1)

        print(f"PASS [pass + native + filc] {f}")


def test_fail():
    files = sorted(glob.glob("tests/fail/*.sc"))
    assert files, "No fail tests found"
    for f in files:
        with open(f) as fp:
            first_line = fp.readline().strip()
        assert first_line.startswith("// EXPECT:"), f"Missing // EXPECT: header in {f}"
        expected_code = first_line.split(":", 1)[1].strip()

        r = run([BIN, "check", f])
        if r.returncode == 0:
            print(f"FAIL [expected rejection {expected_code}] {f}: compiler succeeded!")
            sys.exit(1)
        if expected_code not in r.stderr:
            print(f"FAIL [wrong diagnostic] {f}: expected {expected_code}, got:\n{r.stderr}")
            sys.exit(1)
        print(f"PASS [rejected {expected_code}] {f}")


def test_slice_oob_trap():
    f = "tests/filc_oracle/slice_oob_trap.sc"
    for mode, suffix in [("build", "native"), ("verify-filc", "filc")]:
        out_bin = os.path.join(OUT_DIR, f"slice_oob_trap_{suffix}")
        r = run([BIN, mode, "-o", out_bin, f])
        if r.returncode != 0:
            print(f"FAIL [{mode}] {f}:\n{r.stderr}")
            sys.exit(1)
        r = run([out_bin])
        if r.returncode == 0:
            print(f"FAIL [oob trap {suffix}] {f}: expected trap, got exit 0!")
            sys.exit(1)
        print(f"PASS [oob trap {suffix} exit={r.returncode}] {f}")


def test_target_abi_bit_cast():
    """Verify --target=x86_64-windows-msvc (long=4) vs x86_64-linux-gnu (long=8)."""
    src_path = os.path.join(OUT_DIR, "target_long_bitcast.sc")
    with open(src_path, "w") as fp:
        fp.write(
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int32_t x = 42;\n"
            "    long y = sc_bit_cast(long, x);\n"
            "    return (int)y - 42;\n"
            "}\n"
        )
    r_win = run([BIN, "check", "--target=x86_64-windows-msvc", src_path])
    if r_win.returncode != 0:
        print(f"FAIL [target win64 bit_cast]:\n{r_win.stderr}")
        sys.exit(1)
    r_lin = run([BIN, "check", "--target=x86_64-linux-gnu", src_path])
    if r_lin.returncode == 0 or "SC0209" not in r_lin.stderr:
        print(f"FAIL [target linux64 bit_cast expected SC0209]: rc={r_lin.returncode}\n{r_lin.stderr}")
        sys.exit(1)
    print("PASS [target ABI --target=x86_64-windows-msvc vs x86_64-linux-gnu] sc_bit_cast(long, int32_t)")


def test_bindgen():
    hdr_path = os.path.join(OUT_DIR, "sample_c.h")
    with open(hdr_path, "w") as fp:
        fp.write("extern int c_sum(const int *buf, size_t n);\nextern void *c_open(const char *path);\n")
    r = run([BIN, "bindgen", hdr_path])
    if r.returncode != 0 or "sc::ffi_contract" not in r.stdout or "_Nullable" not in r.stdout:
        print(f"FAIL [bindgen]: rc={r.returncode}\nout={r.stdout}\nerr={r.stderr}")
        sys.exit(1)
    print("PASS [bindgen] generated draft FFI contracts from C23 header")


if __name__ == "__main__":
    test_pass()
    test_fail()
    test_slice_oob_trap()
    test_target_abi_bit_cast()
    test_bindgen()
    print("ALL M1/M1.5/M2/M3 END-TO-END TESTS PASSED!")
