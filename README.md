# MemSafeC (`safec23`)

A standalone, memory-safe **ISO C23** compiler written in strict C23 (`-std=c23`) and built with **Fil-C** (`/opt/fil/bin/filcc`).

MemSafeC delivers Rust-grade compile-time memory safety without being Rust. It preserves C23 ergonomics, requires zero garbage collection in generated safe binaries, maintains stock C ABI compatibility, and provides native from-scratch cross-compilation with zero dependency on LLVM, `zig cc`, MinGW, or `osxcross`.

- **GitHub:** `https://github.com/Slighting4275/MemSafeC`
- **GitLab:** `https://gitlab.com/Slighting4275/MemSafeC`
- **Specification:** [docs/SPEC.md](docs/SPEC.md) | **Diagnostics:** [docs/DIAGNOSTICS.md](docs/DIAGNOSTICS.md) | **Changelog:** [CHANGELOG.md](CHANGELOG.md)

---

## Core Safety Guarantees

- **Ownership & Deterministic Destruction:** `T *_Owned` destructive moves, `_Take(place)`, `[[sc::drop(fn)]]`, `[[sc::drop_ptr(fn)]]`, LIFO `defer`, and automatic scope-exit drop glue (`SC0301`–`SC0305`).
- **Rule-Based Forward Polonius Borrow Checker:** Aliasing XOR Mutability (AXM) with full Non-Lexical Lifetimes (NLL), field-level path splitting (`&pt.x` disjoint from `&pt.y`), implicit reborrowing, strict left-to-right call argument evaluation, two-phase borrows, dangling-return rejection, and explicit lifetime return verification (`SC0401`–`SC0404`).
- **Lexical Arena Regions & Interior Mutability:** Scoped `arena A { ... }` with `arena_alloc(A, T)` O(1) bulk deallocation and compile-time escape checking (`SC0403`), plus `[[sc::cell]]` interior mutability that prevents codegen from emitting `restrict` or `noalias`.
- **Spatial & Arithmetic Safety:** First-class slices (`T[_Slice]`, `const T[_Slice]`, `s[lo..hi]`), symmetric `[[sc::counted_by(n)]]`/`[[sc::sized_by(n)]]` locks (`SC0503`), VRP interval/symbolic bounds-check elimination (`SC0601`), C23 integer semantics identical in every backend (promotions, usual arithmetic conversions, literal typing; signed overflow wraps, or traps everywhere under `--trap-overflow`), traps on division by zero, `MIN / -1` and out-of-range shift counts, and target-aware zero-padding `sc_bit_cast` (`SC0209`).
- **Nullability & C-ABI Tagged Unions:** Non-null pointers by default with flow-sensitive `_Nullable` narrowing (`SC0501`), plus C-ABI transparent `[[sc::tagged_by(tag)]]` and `[[sc::when(ENUM_VAL)]]` tagged unions verified across `switch`/`if` branches (`SC0502`, `SC0504`).
- **Concurrency Safety:** Structural `Send`/`Sync` checking (`SC0702` rejects non-`Sync` `const` globals such as `[[sc::cell]]`), and `[[sc::guarded_by(mtx)]]` / `[[sc::requires_lock(mtx)]]` (`SC0703`).
- **Narrow `__unsafe` & Hardened FFI:** Rust-style narrow `__unsafe { ... }` blocks, safe-mode bans on unsafe libc (`gets`, `strcpy`, `sprintf`, etc.), VLAs, variadics, `setjmp`/`longjmp`, and `safec23 bindgen` draft FFI contract generation. A function with no body in the program is foreign: calling it or taking its address in safe code needs `__unsafe` or a reviewed `[[sc::ffi_contract("...")]]` (`SC0226`).
- **Audited Built-ins (M5c):** `(ptr, len)` built-ins (`sc_memcpy`, `sc_memset`, `sc_memcmp`, `sc_fnv1a64`, `sc_getrandom`, `sc_read_fd`, `sc_write_fd`, `sc_read_stdin`, `sc_write_stdout`) need a statically proven extent in safe code, NUL-string built-ins need string-literal provenance, and `sc_alloc_pages`/`sc_free_pages` are `__unsafe`-only (`SC0225`).

---

## Dual Backends & Native Cross-Compilation

1. **Backend A: Optimizing C23 Emitter (`--backend=cc` / `--backend=filcc` / `emit-c` / `verify-filc`):**
   Emits clean ISO C23 with automatic `restrict` on exclusive mutable borrows (never on interior-mutable types), VRP-elided bounds checks, deterministic drop glue, and seamless differential verification under Fil-C (`filcc`).
2. **Backend B: Native From-Scratch Cross-Compiler (`--backend=native`):**
   Compact SSA LIR with constant folding, constant-branch folding, CFG unreachable-block pruning, algebraic peepholes, shift-scaled power-of-two indexing, copy propagation, DCE, loop-aware linear-scan register allocation (`x86_64`: `rbx, r12..r15`; `aarch64`: `x19..x26`), safe function pointers & indirect calls (`call r11` / `blr x11`), ABI stack-passed function arguments (>6 x86-64 / >4 Win64 / >8 AArch64), first-class `T[_Slice]` (locals, sub-slices, parameters, 2-register return values, and re-assignment), multi-byte `struct` copy/assignment, C23 bitfields with target-exact SysV, AAPCS64 and MSVC layout (M5b), full C-ABI by-value `struct` parameters/returns of any size (SysV AMD64 eightbyte classification, Win64, AAPCS64 HFA; M5a), `--link-obj` merging of freestanding host Clang/GCC objects, C-ABI tagged-union overlay layout, C23 `{}` zero-initialization, `mmap`-backed lexical `arena A` + `arena_alloc(A, T)`, `sizeof`, IEEE-754 double floating-point (SSE2 & ARMv8-A FP/SIMD, including `sc_sqrt`/`sc_fabs`), unsigned arithmetic & zero-extending loads, `<stdckdint.h>` (`ckd_add`/`ckd_sub`/`ckd_mul`), hardware bit intrinsics (`sc_clz64`/`sc_ctz64`/`sc_popcount64`/`sc_bswap64`/`sc_rotl64`/`sc_rotr64`), branchless `sc_min_i64`/`sc_max_i64`/`sc_clamp_i64`/`sc_abs_i64` (`cmov` / `csel`), `sc_fnv1a64` hashing, `--trap-overflow`, `do-while`, ternary `?:`, short-circuit `&&`/`||`, LIFO `defer`, `goto`/`label`, `enum` / `constexpr` globals, `.data` globals and `static` locals, `.rodata` string literals, built-in `sc_print` / `sc_print_i64` / `sc_print_u64` / `sc_print_hex64` / `sc_print_f64` / `sc_strlen` / `sc_str_eq` / `sc_parse_i64` / `sc_memcpy` / `sc_memset` / `sc_memcmp` / `sc_write_stdout` / `sc_write_stderr` / `sc_read_stdin` / `sc_open_read` / `sc_open_write` / `sc_read_fd` / `sc_write_fd` / `sc_close_fd` / `sc_rename` / `sc_unlink` / `sc_alloc_pages` / `sc_free_pages` / `sc_clock_ns` / `sc_getpid` / `sc_getrandom` / `sc_sleep_ms` / `sc_exit`, direct machine-code encoders (`x86_64`, `aarch64`), and three built-in cross-linkers:
   - **`x86_64-linux-gnu` / `aarch64-linux-gnu`:** ELF64 executable linker (`.text` + `.rodata` + W^X RW `.data` globals, `--static-syscall` Linux CRT with `main(argc, argv)` and direct Linux syscalls)
   - **`x86_64-windows-msvc`:** PE32+ `.exe` linker with `.idata` (`kernel32.dll` + `ucrtbase.dll`), `.rdata` string literals, `.data` globals, `.pdata`/`.xdata` unwind info, and inline 4 KB `__chkstk` stack probes
   - **`aarch64-macos` / `x86_64-macos`:** Mach-O 64-bit PIE linker (`__TEXT,__text` + `__TEXT,__cstring` + `__DATA,__data`) with `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, and a built-in FIPS 180-4 SHA-256 ad-hoc `LC_CODE_SIGNATURE` signer

---

## Building & Testing

Requires Fil-C (`/opt/fil/bin/filcc`) on Linux `x86_64`.

```sh
make          # Build release compiler (filcc -std=c23 -O2 -g -Wall -Wextra -Werror)
make debug    # Build debug compiler   (filcc -std=c23 -O0 -g -fno-inline)
make test     # Run unit, pass/fail, Fil-C oracle, cross-compilation, C-ABI, bitfield and M5c audit gates
make bench    # Run Fil-C C23 performance benchmark vs plain C (-O3) and Fil-C
make fuzz     # Run 2,000-iteration Fil-C mutation fuzzer over the full pipeline
SC_M5C_SEED=7 ./build/tests/run_m5c_audit_tests   # re-run the M5c integer differential with another program set
```

### Measured Performance (`make bench`: 51.2M slice ops, Linux `x86_64`)

| Build | Time | Relative |
|---|---:|---:|
| Plain C (`cc -O3`) | `6.13 ms` | `1.00x` baseline |
| **MemSafeC Backend A (`emit-c` -> `cc -O3`, VRP elided)** | **`6.17 ms`** | **`1.01x`** |
| MemSafeC Fil-C Hardened (`verify-filc`) | `52.09 ms` | `8.50x` |

### CLI Usage

```sh
# Static safety verification (typeck, VRP, threadck, moveck, Polonius borrowck, flowck)
./build/safec23 check program.sc

# Emit lowered optimizing C23
./build/safec23 emit-c -o program.c program.sc

# Compile and verify through Fil-C InvisiCaps
./build/safec23 verify-filc -o build/program_filc program.sc

# Native from-scratch cross-compilation (no LLVM / zig cc / MinGW / osxcross)
./build/safec23 build --backend=native --target=x86_64-linux-gnu --static-syscall -o build/app_x64 program.sc
./build/safec23 build --backend=native --target=aarch64-linux-gnu --static-syscall -o build/app_arm64 program.sc
./build/safec23 build --backend=native --target=x86_64-windows-msvc -o build/app_win64.exe program.sc
./build/safec23 build --backend=native --target=aarch64-macos -o build/app_macos_arm64 program.sc

# Multi-file whole-program compilation
./build/safec23 build --backend=native -o build/app lib.sc main.sc

# Generate draft FFI contracts from a C23 header
./build/safec23 bindgen path/to/header.h
```

---

## Repository Layout

```text
├── Makefile
├── include/safec23.h          # Macro-degradable safety header & portability shims
├── stdlib/                    # Zero-cost Safe C23 stdlib headers (arena.h, slice.h, vec.h, str.h, sync.h)
├── src/
│   ├── main.c                 # CLI driver (multi-TU whole-program support)
│   ├── common/                # Arena, interner, spans, diagnostics, bitsets, union-find, TargetInfo
│   ├── front/                 # C23 lexer, standalone preprocessor, recursive-descent parser, AST
│   ├── sema/                  # Target-driven struct layout engine & type/safe-mode checker
│   ├── mir/                   # CFG MIR & AST->MIR lowering
│   ├── check/                 # moveck, Polonius borrowck, flowck, VRP, threadck
│   ├── codegen/               # Backend A: Optimizing C23 emitter
│   ├── backend/               # Backend B: SSA LIR, opt, regalloc, x86_64/aarch64 encoders, ELF/PE/Mach-O linkers, SHA-256
│   └── tools/                 # sc-bindgen header contract generator
├── tests/                     # Unit tests, pass/, fail/, filc_oracle/, fuzz_m3.c, Fil-C C23 M1-M4 runners, bench/
└── docs/                      # SPEC.md & DIAGNOSTICS.md
```

---

## License

Licensed under the [MIT License](LICENSE).
