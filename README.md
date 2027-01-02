# MemSafeC (`safec23`)

**MemSafeC** is a standalone compiler for **Safe C23**, a memory-safe dialect of ISO C23 written in strict C23 (`-std=c23`) and built itself with **Fil-C** (`/opt/fil/bin/filcc`). Twenty-five of its compiler modules—twenty-three standalone units (`semver`, `sha256`, `toml`, `index`, `resolve`, `target`, `bitset`, `lex`, `pp_eval`, `pp_expand`, `span`, `diag`, `pp`, `parse`, `layout`, `ctype`, `ast_query`, `checks`, `exits`, `typeck`, `lower`, `flowck`, and `lockck`) plus the frozen two-module `--lib-split` storage bundle (`arena.sc` and `intern.sc`, paired with C host adapters; `split == 1`, 11 proof routes)—are written in Safe C23 and compiled by MemSafeC during the build. It enforces ownership, Polonius non-lexical borrowing, lexical arena lifetimes, bounds, and deterministic cleanup at compile time, and compiles checked programs through two independent backends: **Backend A**, an optimizing C23 emitter verified under Fil-C's memory-safe InvisiCaps runtime (`--backend=filcc` / `--backend=cc`), and **Backend B**, a from-scratch native SSA cross-compiler (`--backend=native`) emitting ELF64, PE32+, and signed Mach-O executables directly with zero external assembler or linker dependencies. [Compiler specification](docs/SPEC.md) · [Diagnostics](docs/DIAGNOSTICS.md)

## At a Glance: Compile-Time Lifetime & Borrow Checking

Safe C23 catches stale arena references (`SC0406`) and aliasing-XOR-mutability violations (`SC0401`) before code generation:

```c
// demo.sc — stale pointer across arena reset
int main(void) {
    arena A {
        int *p = arena_alloc(A, int);
        *p = 42;
        arena reset A;
        return *p;
    }
}
```

```text
$ ./build/safec23 check demo.sc
error[SC0406]: reference was invalidated by an arena reset
  --> demo.sc:6:17
   |
  6 |         return *p;
   |                 ^
  --> demo.sc:2:5
   |
  2 |     arena A {
   |     --------- backing arena declared here
   = help: Finish using the view before resetting or freeing the arena, or allocate and borrow again.
```

Deferred reads keep borrows live through scope exit as well (`./build/safec23 check verification/gd8_defer.sc`):

```text
error[SC0401]: cannot use borrow because it was invalidated by a conflicting access
  --> verification/gd8_defer.sc:10:26
   |
 10 |     defer { sc_print_i64(*q); }
   |                          ^^
  --> verification/gd8_defer.sc:9:20
   |
  9 |     const int *q = &*p;
   |                    --- shared borrow created here
  --> verification/gd8_defer.sc:11:5
   |
 11 |     *p = 9;
   |     ------ parent borrow written here
   = note: Safe C23 enforces Aliasing XOR Mutability (Polonius NLL)
   = help: finish using the borrow before mutating or re-borrowing the underlying value
```

### Mutexes and borrows on `main` (unreleased)

- **Keep each mutex in place.** Initialize a local with `ScMutex m = {};`. A mutex or a record containing one cannot be copied, assigned, passed by value or stored in `thread_local` storage. Manual lock and unlock calls need a named address such as `&m` or `&object.mu`. Unlocking through a pointer parameter is `SC0703`.
- **Keep the mutex alive for the guard.** A helper taking `ScMutex *p` can acquire its own `ScLockGuard guard = sc_lock_acquire(p);`. Moving the guard carries the borrow with it. Returning a guard for a local mutex is `SC0402`.
- **Check aliases across the whole call.** Passing a writable record and an overlapping slice can give the callee two mutable paths to the same bytes (`SC0401`). A scoped worker retains its exclusive borrow until the scope ends, even if the caller copies the pointer.
- **Follow indirect references.** A call or destructor can use a reference through several fields. Finish those uses before resetting the arena. References stored behind a movable `_Owned` pointer require static lifetime.

[ADR 0010](docs/adr/0010-mutexes-and-borrows.md) explains the conservative cases. Compare the [rejected aliases](verification/summary_replacement.sc) with the [valid replacement through one argument](verification/summary_replace_one.sc).

## Quickstart

Requires the [pinned Fil-C 0.687 driver](docs/FILC_POLICY.md) installed at `/opt/fil/bin/filcc` on Linux x86-64.

```sh
# 1. Build the release compiler
make -j4

# 2. Type-, move-, borrow-, and lifetime-check a Safe C23 program
./build/safec23 check verification/gd12.sc

# 3. Compile natively (no LLVM / gcc / external linker) and run
./build/safec23 build --backend=native --target=x86_64-linux-gnu --static-syscall -o build/gd12 verification/gd12.sc
./build/gd12

# 4. Or compile and run through Fil-C InvisiCaps
./build/safec23 verify-filc -o build/gd12_filc verification/gd12.sc
./build/gd12_filc

# 5. Run the local Fil-C safety gate
make -j4 safety-validation
```

## Bulkheads Package Registry

**Bulkheads** is the built-in default static sparse package registry for `safec23 pkg`:

- **Primary catalog & sparse index (GitHub Pages):** https://slighting4275.github.io/bulkheads/
- **Mirror (GitLab Pages):** https://slighting4275.gitlab.io/bulkheads/

With zero configuration, `safec23 pkg` resolves dependencies against Bulkheads (precedence: explicit `[registries].<name>` in `safec23.toml` → `SAFEC23_REGISTRY_URL` for `"default"` → built-in `https://slighting4275.github.io/bulkheads`):

```sh
safec23 pkg init --bin && safec23 pkg add sc-frame && safec23 pkg build
```

Packages declare an explicit safety tier enforced transitively before download:

- **`[pure]`** — Checked Safe C23 source only (`[filc_c]` forbidden). Compiles on both `--backend=filcc` and `--backend=native`, and may depend only on other `[pure]` packages.
- **`[filc-c]`** — Safe C23 packages permitted to bridge C FFI sources under Fil-C's memory-safe InvisiCaps runtime (`--backend=filcc` only; rejected on `--backend=native` with `SC0906`). May depend on both `[pure]` and `[filc-c]` packages.

## Benchmarks (Plain C vs. Fil-C vs. Native SSE2 / AVX2)

On an AVX2 Linux x86-64 host, `SC_BENCH_AVX2=1 make bench` compares both native SIMD modes against Plain C `-O3` and Fil-C. At M14d (`d357b7e`), two sequential seven-run blocks pinned to logical CPU 1 verified checksum exit `76` every time. Ratios are medians of the paired comparisons against Plain C `-O3`.

| Configuration | First block wall time | First block ns/op | First block paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 6.39 ms | 0.1248 | 1.0000× | 6.30 ms | 0.1230 | 1.0000× |
| Backend A `-O3` | 6.49 ms | 0.1267 | 1.0226× | 6.37 ms | 0.1245 | 1.0040× |
| `--verify-filc` | 47.22 ms | 0.9222 | 7.3866× | 47.40 ms | 0.9258 | 7.4694× |
| Native x86-64 SSE2 | 8.47 ms | 0.1654 | 1.3601× | 8.36 ms | 0.1633 | 1.3439× |
| Native x86-64 AVX2 | 3.91 ms | 0.0763 | 0.6142× | 3.90 ms | 0.0763 | 0.6244× |

Both blocks met the native limits of 1.50× for SSE2 and 1.00× for AVX2. Backend A exceeded its 1.00× limit in both blocks; release review granted a host timer jitter waiver based on byte-identical emitted benchmark C and compiled `.text` against v13.0.0.

## Verification & `MSC-024` Status

**Honest status:** `MSC-024` (full release-safety qualification across both backends, runtimes, and all five targets) remains **partial**. Written structural inductions and automated Fil-C / native harnesses are **not** mechanized theorem-prover proofs (Coq/Lean/Isabelle); zero whole-compiler invariants claim machine-checked end-to-end proofs, and independent external review has not yet been recorded.

| Area | Status | Evidence & Scope | Details |
|---|---|---|---|
| Preprocessor macro expansion & directives (`P03`, `P05`, `P06a`, `P07`, `P09`, `P12`) | **Discharged (written induction)** | Monotonic `ScPpArena`, pure `sc_pp_text`, transactional `sc_pp_expand_arg`, zero interior pointers, lexicographic directive/include measure & typed `ScPpCondStack`; `make pp-wf-test` + `make codegen-identity`. Breaks the GD35–GD44 5-row cycle and closes `P07`. | [pp-wf-induction.md](docs/verification/pp-wf-induction.md) |
| Parser (`P10` in `src/front/parse.sc` + `src/front/parse_host.c`; Stage 0 `src/front/parse.c` twin untouched) | **Discharged (written induction)** | EOF-sentinel & wrap-safe cursor guards, recursion depth budgets across all cycles, `ckd_mul` scratch growth, strict loop progress, enum overflow guards, transactional `out_tu`; `make parse-wf-test`. | [parse-wf-induction.md](docs/verification/parse-wf-induction.md) |
| String interner (`06b` / `P06`) | **Discharged (written induction)** | Checked capacity/byte-size guards, widened load factor, transactional publication order; `make intern-wf-test`. | [intern-wf-induction.md](docs/verification/intern-wf-induction.md) |
| Runtime & native failure contracts (MSC-024 Rank #1) | **Closed (tested parity & fault injection)** | Win64 `SC0802` syscall gate & CRT guards, Linux `-errno -> -1` parity, single-write `sc_print_f64`, stdio/clock/sleep/fd-table/arena hardening; `make runtime-contract-test`. | [runtime-contracts-wf.md](docs/verification/runtime-contracts-wf.md) |
| Native arena & exit-plan lowering (MSC-024 Rank #2) | **Closed (LIR invariants & cross-backend)** | Control-flow-closed `defer` & `goto`-across-`defer` Q9 check, closed-arena invariant on `arena free`, fail-closed `SC0807`, pass-by-pass `WF_exit`/`WF_arena`/`WF_barrier` checks; `make arena-exit-wf-test`. | [arena-exit-wf.md](docs/verification/arena-exit-wf.md) |
| Concurrency, interior mutability & lock discipline (`MSC-017/019/020/021`) | **Closed (static CFG & Fil-C runtime)** | `[[sc::cell]]` Copy-only encapsulation & `flowck.c` tag invalidation, fail-closed structural `Send`/`Sync`, `ScMutex`/`ScLockGuard` CFG lock-state & guarded-loan dataflow, TLS confinement, and atomic pin-counted `stdlib/sync.h`; `make thread-wf-test`. | [PARTIAL_INVARIANT_RESULTS.md](docs/PARTIAL_INVARIANT_RESULTS.md) |
| Builtin contracts, FD concurrency & stdlib parity (`MSC-023/024`) | **Closed (differential & Fil-C stress)** | Lock-free refcounted FD slots (Backend A & Win64), exact C23 `ckd_*` 128-bit lowering, 10 length-bounded `EXTENT` guards, `sc_memcpy` aliasing & lexical shadowing, hardened `stdlib/{vec,slice,str,arena}.h`, and POSIX `sc_write_stdout`/`sc_unlink` parity; `make builtins-wf-test`. | [PARTIAL_INVARIANT_RESULTS.md](docs/PARTIAL_INVARIANT_RESULTS.md) |
| Optimizer, `volatile` & VRP soundness (`MSC-025`) | **Closed (differential & trap parity)** | `volatile` VRP/`LIR_ALLOCA` stack-promotion soundness, out-of-range shift fold guard, `SC_OP_EFFECT` on memory SIMD ops, strict `idx < len` in `vrp.c`, 3-way trap-preservation oracle, and batched 144-function SplitMix64 sweep; `make opt-wf-test`. | [PARTIAL_INVARIANT_RESULTS.md](docs/PARTIAL_INVARIANT_RESULTS.md) |
| `bindgen` (`P08`, `P11`, bindgen `P10`) | **Separated from binary TCB** | Draft-only `__unsafe extern` generator; checked builds reject `__unsafe` (`MSC-022`). Standalone tool remains unproved. | [ADR 0007](docs/adr/0007-pp-monotonic-state-and-bindgen-tcb.md) · [TCB](docs/TRUSTED_COMPUTING_BASE.md#concrete-interfaces) |
| Open `MSC-024` obligations | **Open** | Full translation validation beyond modeled fragments, native Backend B atomic/TLS/lock lowering, physical hardware runs on Linux AArch64 / Win64 / macOS x86-64 & arm64, mechanized proofs, and independent external review. | [VERIFICATION_STATUS.md](docs/VERIFICATION_STATUS.md) |
| Historical GD1–GD44 archive | **Archived intact** | Full chronological record of GD1–GD44 increments and earlier pre-refactor milestones (opt-in replay via `VERIFY_HISTORICAL_ARCHIVE=1`). | [VERIFICATION_LOG.md](docs/VERIFICATION_LOG.md) |

---

## Repositories and Releases

- **GitHub:** [Repository](https://github.com/Slighting4275/MemSafeC) · [Wiki](https://github.com/Slighting4275/MemSafeC/wiki)
- **GitLab:** [Repository](https://gitlab.com/Slighting4275/MemSafeC) · [Wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/home)
- **Specification:** [docs/SPEC.md](docs/SPEC.md) | **Diagnostics:** [docs/DIAGNOSTICS.md](docs/DIAGNOSTICS.md) | **Changelog:** [CHANGELOG.md](CHANGELOG.md)

**v21.0.0** is commit `e264a9aca87263e70ab7120913eb0209ba927d7b`. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v21.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v21.0.0) · [Changelog](CHANGELOG.md#2100---2026-12-28)

```text
archive  safec23-e264a9aca87263e70ab7120913eb0209ba927d7b.tar.gz
sha256   2a0973cda8d58cd48a55dd24f16f813095308294a003310e5bb7753c8803bc33
```

It refuses data races and stale borrows that v20.7.0 let through: guarded data used after its lock was given away, and borrows of globals used after a call through a pointer or a destructor had changed the global. It also fixes `sc_cell_set` in native code, which could lose a field. Some programs that v20.7.0 accepted need changes. A `//` comment that ends in `\` now takes in the next line, as in C, and the warning `SC0106` points to it. [Programs to update](CHANGELOG.md#programs-to-update). The archive builds a compiler reporting `21.0.0` through `--version`, `-V`, and `--help`. That build is self-hosted in two stages and needs no prebuilt compiler or checked-in generated C. [Building](#building--testing)

**v20.0.1** fixes cleanup when an owned field moves out of a temporary struct. Both backends drop the remaining fields once at the end of the full expression. [Changelog](CHANGELOG.md)

**v20.0.0** requires checked source. Code that used `__unsafe` or linked unchecked objects with `--link-obj` can migrate to checked source files and lexical arenas. Interactive builds offer verified edits for supported safety errors. The freeze on new built-ins and intrinsics continues. [Migration guide and runnable example](docs/MIGRATE-v20.0.0.md) · [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.0)

The safety tests cover control flow and arena lifetimes across source files. They compare Fil-C, optimized native, and a scalar native build that retains bounds checks at each access. [Testing and replay](#building--testing)

Both backends use shared decisions for guarded byte-slice calls, checked subscripts, brace-initializer destinations, and drop actions. C arithmetic uses one conversion rule for nominal and machine types. A conditional with two `float` arms stays binary32, and native mixed integer–`float` expressions round integer operands to binary32 when the common type is `float`. [v20.0.0 changes](CHANGELOG.md)

`_Generic` selects an expression at compile time and can supply a `case` label when the selected expression is an integer constant. Both backends support target-specific alignment queries and checked fixed array bounds such as `2 * alignof(uint64_t)`. Standalone `struct` and `union` declarations introduce incomplete tags that can be used through borrowed pointers. Function-like macros support variadic arguments, `__VA_OPT__`, stringification, and token pasting. They also expand in `#if`, `#elif`, and `#include`. [C23 coverage](docs/SPEC.md#q2--dialect-surface--safec23h)

[`sc_pack`](tools/sc_pack/) compresses and decompresses independent 16 KiB blocks using a byte-oriented LZ77-style codec and IEEE CRC32. The CLI streams binary stdout and reports deterministic metrics on stderr. `make bench-sc-pack` compares native SSE2, AVX2, and QEMU AArch64 against an independent Plain C `-O3` implementation. The verification matrix covers stored and compressed blocks, nine overlap distances, malformed frames, and deliberate bounds traps across six backends. [CLI and frame format](tools/sc_pack/README.md)

---

## Core Safety Guarantees

- **Ownership & Deterministic Destruction:** `T *_Owned` destructive moves, `_Take(place)`, `[[sc::drop(fn)]]`, `[[sc::drop_ptr(fn)]]`, LIFO `defer`, and automatic scope-exit drop glue (`SC0301`–`SC0305`).
- **Rule-Based Forward Polonius Borrow Checker:** Aliasing XOR Mutability (AXM) with full Non-Lexical Lifetimes (NLL), field-level path splitting (`&pt.x` disjoint from `&pt.y`), implicit reborrowing, strict left-to-right call argument evaluation, two-phase borrows, dangling-return rejection, and explicit lifetime return verification (`SC0401`–`SC0404`).
- **Lexical Arena Regions & Interior Mutability:** Scoped `arena A { ... }` with `arena_alloc(A, T)` provides bulk cleanup at scope exit and compile-time escape checking (`SC0403`). `[[sc::cell]]` interior mutability prevents codegen from emitting `restrict` or `noalias`.
- **Spatial & Arithmetic Safety:** First-class slices (`T[_Slice]`, `const T[_Slice]`, `s[lo..hi]`), symmetric `[[sc::counted_by(n)]]`/`[[sc::sized_by(n)]]` locks (`SC0503`), VRP interval/symbolic bounds-check elimination (`SC0601`), C23 integer semantics identical in every backend (promotions, usual arithmetic conversions, literal typing; signed overflow wraps, or traps everywhere under `--trap-overflow`), traps on division by zero, `MIN / -1` and out-of-range shift counts, and target-aware scalar `sc_bit_cast` (`SC0209`).
- **Nullability & C-ABI Tagged Unions:** Non-null pointers by default with flow-sensitive `_Nullable` narrowing (`SC0501`), plus C-ABI transparent `[[sc::tagged_by(tag)]]` and `[[sc::when(ENUM_VAL)]]` tagged unions verified across `switch`/`if` branches (`SC0502`, `SC0504`).
- **Concurrency Safety:** Structural `Send`/`Sync` checking (`SC0702` rejects non-`Sync` `const` globals such as `[[sc::cell]]`), and `[[sc::guarded_by(mtx)]]` / `[[sc::requires_lock(mtx)]]` (`SC0703`).
- **Checked source only.** The compiler rejects `__unsafe`, unchecked foreign calls, and the `--link-obj` option. Build all source modules together so MemSafeC can check their calls and ownership. FFI annotations from `safec23 bindgen` document the interface.
- **Audited built-ins.** Buffer operations such as `sc_memcpy` and `sc_write_stdout` require a proven byte extent. For `sc_memcpy`, `sc_memset`, `sc_memcmp`, `sc_write_stdout`, and `sc_read_fd`, both backends also check the remaining extent of each byte-slice argument passed as `&view[i]`. String operations require NUL-terminated string provenance. Use `arena_alloc` in an `arena` block for checked dynamic allocation.

---

## Dual Backends & Native Cross-Compilation

1. **Backend A: Optimizing C23 Emitter (`--backend=cc` / `--backend=filcc` / `emit-c` / `verify-filc`):**
   Emits C23 for GCC and Fil-C, using statement expressions and compiler intrinsics where needed. It adds `restrict` to exclusive mutable borrows of types without interior mutability, elides proven bounds checks, and generates deterministic drop glue.
2. **Backend B: Native From-Scratch Cross-Compiler (`--backend=native`):**
   Compact SSA LIR with constant folding, constant-branch folding, CFG unreachable-block pruning, algebraic peepholes, shift-scaled power-of-two indexing, copy propagation, DCE, loop-weighted register allocation with CFG liveness and copy coalescing (`x86_64` uses `rbx`, `r12`–`r15`, plus `r8`–`r11` in eligible leaf functions, and AArch64 uses `x19`–`x28` plus `x12`–`x15` for values that do not live across calls), safe function pointers & indirect calls (`call r11` / `blr x11`), ABI stack-passed function arguments (>6 x86-64 / >4 Win64 / >8 AArch64), first-class `T[_Slice]` (locals, sub-slices, parameters, 2-register return values, and re-assignment), multi-byte `struct` copy/assignment, C23 bitfields with target-exact SysV, AAPCS64 and MSVC layout (M5b), full C-ABI by-value `struct` parameters/returns of any size (SysV AMD64 eightbyte classification, Win64, AAPCS64 HFA; M5a), C-ABI tagged-union overlay layout, C23 `{}` zero-initialization, `mmap`-backed lexical `arena A` + `arena_alloc(A, T)`, `sizeof`, IEEE-754 double floating-point (SSE2 & ARMv8-A FP/SIMD, including `sc_sqrt`/`sc_fabs`), unsigned arithmetic & zero-extending loads, `<stdckdint.h>` (`ckd_add`/`ckd_sub`/`ckd_mul`), hardware bit intrinsics (`sc_clz64`/`sc_ctz64`/`sc_popcount64`/`sc_bswap64`/`sc_rotl64`/`sc_rotr64`), branchless `sc_min_i64`/`sc_max_i64`/`sc_clamp_i64`/`sc_abs_i64` (`cmov` / `csel`), `sc_fnv1a64` hashing, `--trap-overflow`, `do-while`, ternary `?:`, short-circuit `&&`/`||`, LIFO `defer`, `goto`/`label`, `enum` / `constexpr` globals, `.data` globals and `static` locals, `.rodata` string literals, built-in `sc_print` / `sc_print_i64` / `sc_print_u64` / `sc_print_hex64` / `sc_print_f64` / `sc_strlen` / `sc_str_eq` / `sc_parse_i64` / `sc_memcpy` / `sc_memset` / `sc_memcmp` / `sc_write_stdout` / `sc_write_stderr` / `sc_read_stdin` / `sc_open_read` / `sc_open_write` / `sc_read_fd` / `sc_write_fd` / `sc_close_fd` / `sc_rename` / `sc_unlink` / `sc_clock_ns` / `sc_getpid` / `sc_getrandom` / `sc_sleep_ms` / `sc_exit`, direct machine-code encoders (`x86_64`, `aarch64`), and three built-in cross-linkers:
   - **`x86_64-linux-gnu` / `aarch64-linux-gnu`:** ELF64 executable linker (`.text` + `.rodata` + W^X RW `.data` globals, read-only `.eh_frame` unwind tables, optional DWARF 5, `--static-syscall` Linux CRT with `main(argc, argv)` and direct Linux syscalls)
   - **`x86_64-windows-msvc`:** PE32+ `.exe` linker with `.idata` (`kernel32.dll` + `ucrtbase.dll`), `.rdata` string literals, `.data` globals, `.pdata`/`.xdata` unwind info, and inline 4 KB `__chkstk` stack probes
   - **`aarch64-macos` / `x86_64-macos`:** Mach-O 64-bit PIE linker (`__TEXT,__text` + `__TEXT,__cstring` + `__DATA,__data`) with `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, and a built-in FIPS 180-4 SHA-256 ad-hoc `LC_CODE_SIGNATURE` signer

v11.0.0 completed M11 with native Linux unwind tables and opt-in DWARF 4. Source locations survive nested inlining, SIMD bodies, scalar tails, and traps. GDB can show inline and ordinary frames and inspect typed parameters, locals, and slices. The freeze on new built-ins and intrinsics stayed active throughout M11. [M11 specification](docs/SPEC.md#49-m11--native-dwarf--g-debuginfo--eh_frame-unwind)

M10 introduced cost-bounded small-function inlining, SIMD for VRP-proven unit-stride elementwise operations and widening dot products, and opt-in AVX2. Multi-slice writes use byte-range guards when read and write slices may overlap. Bounds and overflow traps keep their scalar behavior. [M10 specification](docs/SPEC.md#48-m10--general-purpose-native-optimization-inlining-multi-slice-simd--feature-gated-avx2)

---

## M12 Lifetime and Escape Checks

`safec23 check` tracks backing storage through sub-slices, nested struct fields, and calls across supplied source files. Stack-backed returns report `SC0402`, lexical arena escapes report `SC0403`, and stores into longer-lived storage report `SC0405`. A struct can contain references with different lifetimes, and you can extract a longer-lived field on its own.

Inside an arena block, `arena reset A;` invalidates existing references and keeps `A` open for fresh allocations. `arena free A;` also closes the binding until the next time execution enters its arena block. Using a stale reference reports `SC0406`. Allocating, resetting, or freeing an already closed binding reports `SC0407`. The built-in freeze stayed active throughout M12. [M12 specification](docs/SPEC.md#410-m12--compile-time-lifetime--escape-hardening)

`make test` passed through M12c at the M12d checkpoint, including 135/135 `sc_inspect` runs in each of the baseline and `-g` matrices. [M12d verification and benchmarks](CHANGELOG.md#m12d-verification)

---

## M13 Floating-Point SIMD

Native builds auto-vectorize elementwise `+`, `-`, `*`, and `/` over one or more `float` or `double` slices when the loop has unit stride and proven bounds. SSE2 and NEON use 128-bit vectors. `--cpu-features=avx2` enables 256-bit vectors on x86-64 with verified `vzeroupper` transitions. M10b's full byte-range guard sends overlap or address wrap through the original scalar loop. Scalar and packed `float` both round to binary32. At the M13a checkpoint, 33 inspected bodies had zero inner-loop spills, reloads, or bounds-trap branches and 11/11 Linux/macOS NEON pairs matched byte-for-byte.

Sums and dot products keep scalar source order by default. Native `build --fp-reassociate` enables deterministic lane-order SIMD sums and dot products on SSE2, AVX2, and NEON. Extra accumulator lanes start with `-0.0`. Dot products use separate rounded multiplies and adds, without FMA contraction. Invalid or duplicate flag uses report `SC0014`. [M13 specification](docs/SPEC.md#411-m13--floating-point-floatdouble-simd-auto-vectorization)

One Fil-C-compiled C23 runner in `make test` covers lengths 0–33 across eight element offsets, with `-0.0`, `±Inf`, quiet and signaling NaNs, subnormals, and cancellation. Each of six configurations passed 3,264 bit-exact elementwise and 8,840 strict sum/dot comparisons, along with 32 overlap cases, two adjacent-range controls, and bounds-trap checks. SSE2, AVX2, and NEON each passed another 8,840 opt-in comparisons. The runner passed 66 range-guard probes overall and verified exact DWARF spans and `-g` byte-identity on all three ISAs.

At M13d (`2bcd440`), full `make -j4 test` passed through M13c, including 135/135 `sc_inspect` runs each with and without `-g`. All 18 integer image pairs matched v12.0.0 in `.text` and `.eh_frame`. The seed-0 Fil-C run completed 10,020 mutations plus 20 corpus seeds per target, and replay resolved all 321 external-dependency cases. [M13d verification](CHANGELOG.md#m13d-verification) · [M13 paired FP benchmarks](CHANGELOG.md#m13d-paired-fp-benchmarks)

## Streaming WAV Tool

[`sc_wav`](tools/sc_wav/) is a portable Safe C23 CLI for Linux x86-64, Linux AArch64, and Win64. Its three translation units (`main.sc`, `riff.sc`, and `dsp.sc`) stream mono or stereo PCM16 in 1,024-frame blocks. The tool uses M12 arenas and cross-TU slice returns, M10a helper inlining, M13 binary32 gain SIMD, and M9/M10 widening integer SIMD for per-channel sum of squares. [Build and usage guide](tools/sc_wav/README.md)

`make test` checks WAV SHA-256, stderr, stdout, and exit status in 174/174 parity executions across Backend A with `-O3 -Wall -Wextra -Werror`, native SSE2 and AVX2, QEMU AArch64, Wine Win64, and `--verify-filc`. DWARF 4 and GDB check `riff.sc` and the inlined `pcm16_sample` helper. `.text` and `.eh_frame` match with and without `-g` across SSE2, AVX2, and NEON. Dogfooding led to three compiler fixes with targeted regressions for shared record and enum declarations and DWARF file indices (`SC0227`), proven byte extents on audited I/O (`SC0225`), and disjoint array fields through arena pointers. [Compiler fixes](tools/sc_wav/FRICTION.md)

M16 vectorizes little-endian stereo PCM16 interleaving on SSE2, AVX2 and NEON. Full-range guards preserve scalar execution for output overlap and address wrap. `make bench-sc-wav` checks WAV SHA-256 and stderr in 66 alternating pairs against Plain C `-O3` on approximately 16 MiB PCM16 workloads. [M16 benchmarks and verification](docs/RELEASE-v16.0.0.md)

M14d (`d357b7e`) passed full `make -j4 test` through M14c, including both 135/135 `sc_inspect` matrices and Mach-O SHA-256 verification. All 18 integer and six FP benchmark image pairs matched v13.0.0 (`4d68d11`) in `.text` and `.eh_frame` with and without `-g`. The Fil-C seed-0 suite ran 10,020 mutations and 20 corpus seeds per target with zero traps, crashes, or panics. All 303 checked cases per target reached machine encoding and call resolution, and replay resolved 321/321 external-dependency cases. M14b's duplicate `IntView` rejection accounts for the one-case drop per target. [M14d verification and per-target counts](CHANGELOG.md#m14d-verification)

## M16 Streaming Image Tool

[`sc_img`](tools/sc_img/) reads binary P6 PPM and uncompressed 24/32-bit TGA. It processes bounded scanline tiles and writes image bytes to stdout and pixel count, peak luma, and luma sum to stderr. The three Safe C23 translation units cover format handling, the CLI, and the pixel pipeline. [Build and usage guide](tools/sc_img/README.md)

Native SSE2, AVX2 and NEON builds vectorize RGB/BGRA unpacking, planar color transforms, guarded byte packing, and luma metrics. An exceptional conversion returns control to the scalar loop at the first pixel of its packet, after merging the completed vector prefix into the scalar metrics. `make bench-sc-img` pairs image runs against a Plain C `-O3` reference and verifies output SHA-256 and stderr on each pair. [Benchmarks and verification](docs/RELEASE-v16.0.0.md)

## Building & Testing

The compiler, validation tools and archive packager build with [Fil-C 0.687](docs/FILC_POLICY.md) on Linux x86-64. The `.sc` fixtures are inputs to MemSafeC. Use `make safety-validation` for the [seven local gates](docs/SAFETY_VALIDATION.md).

**Host build inputs.** The Makefile maps the checkout root to `.` with `-ffile-prefix-map`, `-fdebug-prefix-map` and `-fmacro-prefix-map`. It applies the macro map when preprocessing source. `-Wdate-time` makes uses of `__DATE__`, `__TIME__` and `__TIMESTAMP__` errors under `-Werror`. Set `SOURCE_DATE_EPOCH` to supply a timestamp. Otherwise Make exports the result of `git log -1 --format=%ct`, or `0` for a source archive without Git metadata.

```sh
make          # Build release compiler (filcc -std=c23 -O2 -g -Wall -Wextra -Werror)
make debug    # Build debug compiler   (filcc -std=c23 -O0 -g -fno-inline)
make safety-validation  # Run the Fil-C-only gates and save verification reports
VERIFY_CROSS=1 make safety-validation  # Include the existing QEMU and Wine runners
make safety-test  # Verify rejected programs, runtime bounds traps, and sc_pack round trips
make verify-filc-policy  # Check the driver, required flags and implicit rule guards
make pp-wf-test parse-wf-test intern-wf-test runtime-contract-test arena-exit-wf-test thread-wf-test builtins-wf-test opt-wf-test  # Focused WF & MSC-017..025 suites
make bench    # Compare plain and generated C through Fil-C
make selfhost-wf-test  # Check the Safe C23 compiler modules and the stage 0/1 fixed point
make fuzz     # Run compiler mutation fuzzing and generated runtime cases
make fuzz-runtime  # Compare generated runtime cases on Fil-C and native
make codegen-identity   # Compare every test program's output with a saved baseline compiler, byte for byte
SC_M5C_SEED=7 ./build/tests/run_m5c_audit_tests   # re-run the M5c integer differential with another program set
```

`make` needs only `filcc`. It first builds `build/safec23-stage0` from the C23 sources. Stage 0 checks the compiler's 25 Safe C23 modules—the 23 standalone modules (`src/pkg/semver.sc`, `src/backend/sha256.sc`, `src/pkg/toml.sc`, `src/pkg/index.sc`, `src/pkg/resolve.sc`, `src/common/target.sc`, `src/common/bitset.sc`, `src/front/lex.sc`, `src/front/pp_eval.sc`, `src/front/pp_expand.sc`, `src/common/span.sc`, `src/common/diag.sc`, `src/front/pp.sc`, `src/front/parse.sc`, `src/sema/layout.sc` + `src/sema/layout_host.c`, `src/sema/ctype.sc` + `src/sema/ctype_host.c`, `src/sema/ast_query.sc` + `src/sema/ast_query_host.c`, `src/sema/checks.sc` + `src/sema/checks_host.c`, `src/sema/exits.sc` + `src/sema/exits_host.c`, `src/sema/typeck.sc` + `src/sema/typeck_host.c` [expanded across its Tier 1 + Tier 2 semantic decision core at 2,082 lines and 56 exported `tc_*` functions], `src/mir/lower.sc` + `src/mir/lower_host.c` [expanded across its Tier 1 + Tier 2 iterative cores at 1,333 lines and 36 exported `mir_*` functions], `src/check/flowck.sc` + `src/check/flowck_host.c` [448 lines, 7 exports], and `src/check/lockck.sc` + `src/check/lockck_host.c` [975 lines, 12 exports]) plus the frozen two-module `--lib-split` storage bundle (`src/common/arena.sc` and `src/common/intern.sc`, paired with C host adapters `src/common/arena_host.c` and `src/common/intern_host.c`; `split == 1`, 11 proved `.i -> .o` routes)—and emits them as C23, which `filcc` compiles into `build/safec23`. `make selfhost-wf-test` requires the finished compiler to emit the same bytes for all 23 standalone modules (46 `.c`/`.h` files) and all 6 `--lib-split` storage bundle outputs across the host and all five `--target` triples. Stage 0 preserves its untouched C23 twins for the target table, bit sets, lexer, `#if` evaluator, macro expander, spans, diagnostics, preprocessor, parser, target layout, C type rules, AST query, safety checks, scope exits, type checker, MIR lowerer, flow checker, lock checker, arena, and interner (`src/common/target.c`, `src/common/bitset.c`, `src/front/lex.c`, `src/front/pp_eval.c`, `src/front/pp_expand.c`, `src/common/span.c`, `src/common/diag.c`, `src/front/pp.c`, `src/front/parse.c`, `src/sema/layout.c`, `src/sema/ctype.c`, `src/sema/ast_query.c`, `src/sema/checks.c`, `src/sema/exits.c`, `src/sema/typeck.c`, `src/mir/lower.c`, `src/check/flowck.c`, `src/check/lockck.c`, `src/common/arena.c`, and `src/common/intern.c`), while `src/sema/builtins.c` stays in C as a static read-only table and `src/mir/mir.h` / `src/mir/lower.h` remain untouched header-only contracts. Stages 16b, 17a–17e, 18a (Run #208, `d060d92`), 18b (`0fe80903` -> `76ae67c`), and 19a (`37a541f6` -> `bf5f47e4`, Run #212 `53277950718`, 7/7 PASS, `40m 9s`) are on `main`; Stage 19b (`src/check/lockck.sc` + `src/check/lockck_host.c`, code commit `b97a109c`) passed local dual-toolchain 8/8 qualification (glibc `36f07a2` `798.20s` / `13m18s` + musl `e7947f0` `669.99s` / `11m10s`, `0` omitted cases) with GitHub Actions musl `safety.yml` pending dispatch for this docs HEAD. v20.6.0 is the first release with the first four, and v20.7.0 is the first with all ten. [Self-hosting stages](docs/SELF_HOSTING_ASSESSMENT.md#stage-1-the-semver-core)

`tests/test_plan.c` lists the steps for `make safety-test`, `make test`, `make pre-tag`, and `make fuzz`, plus every `filcc_workflows` mode. After building the test runner, use `build/tests/filcc_workflows suite list safety` to inspect the safety gate or `build/tests/filcc_workflows suite check` to validate the plan.

GitHub Actions runs `make safety-validation` on Linux for pull requests and pushes to `main`. It saves the source manifest, environment, gate logs, and Markdown and JSON reports as a workflow artifact. [Linux safety workflow](.github/workflows/safety.yml) · [Package verification](.github/workflows/release-package.yml)

**Local validation.** All seven Linux safety gates and `verify-filc-policy` passed at `f72cf1b`.

**Native macOS validation.** [Run #52419336936](https://github.com/Slighting4275/MemSafeC/actions/runs/52419336936) of `macos-smoke.yml` passed at `f72cf1b`. The `ubuntu-24.04` cross-build took 1m 45s. Native checks passed on Apple Silicon (`macos-26`, 25s) and Intel (`macos-15-intel`, 39s).

Both architectures passed `macho-runtime` (`runtime_probe`), `macho-argv` (`argv_probe`) and `macho-owned-arrays` (`owned_0`, `owned_1`) in default and debug builds. The runners checked signatures with `codesign --verify --strict` and debug symbols with `xcrun dwarfdump --verify`. Batch LLDB sessions injected runtime failures and checked the expected traps.

**Linux limitation.** The foreign Mach-O trampoline remains unfinished. Linux `make pre-tag` still exits with status 2. The run at `c68746c` recorded zero failures and three unsupported checks, all covered by the native macOS run above.

**Legacy inputs.** The separate `make test` suite still lacks [eight legacy ABI rejection fixtures](verification/gd5_rejection.sha256) locally, four each in `m5a_abi/` and `m5b_bf/`. These gaps predate the mutex changes. The native coverage objects were also unavailable. The [legacy matrix](docs/verification/gd3-legacy.tsv) records earlier results, including 60 of 321 saved cases that failed strict encoding replay. See the [legacy input contract](docs/FILC_POLICY.md#legacy-rejection-inputs) and [release requirements](docs/SPEC.md#1-mission--non-negotiable-principles).

`make fuzz-runtime` defaults to 132 cases starting at case 0 with seed 0. The baseline suite checks slice reads and writes, fixed arrays with computed bounds, arena lifetimes, and owned-value cleanup. Select `SC_RUNTIME_FUZZ_SUITE=control-flow` to check tagged-union dispatch and fallthrough, arena resets on one branch, conditional moves and drops, and slice loops whose guards can become stale. Select `SC_RUNTIME_FUZZ_SUITE=lifetime` to check arena-backed borrows passed across source files through returns and conditional out-parameter writes. `make fuzz` runs all three suites.

The control-flow and lifetime suites compare Fil-C, optimized native, and a native reference build. Build that reference with `safec23 build --backend=native --retain-bounds-checks`. The option uses scalar loop lowering and keeps per-access bounds checks even when range analysis proves the access safe. [Safety verification rules](docs/SPEC.md#hard-engineering-rules)

The lifetime model tracks which arena generation each borrow came from. Each generated pair has a refreshed case that must match the expected output and a stale case that must report `SC0406` before execution. `make safety-test` runs 16 pairs.

Replay a case by passing its suite, seed, and case number. In the lifetime suite, start at an even case number and set the count to two to replay both members of a pair. A failure saves the source files, results, and replay details under `build/runtime-fuzz.*`.

```sh
make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=control-flow SC_RUNTIME_FUZZ_SEED=42 SC_RUNTIME_FUZZ_COUNT=1 SC_RUNTIME_FUZZ_START=17
make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=lifetime SC_RUNTIME_FUZZ_SEED=42 SC_RUNTIME_FUZZ_COUNT=2 SC_RUNTIME_FUZZ_START=18
```

`make codegen-identity` compiles every `.sc` test program and multi-file tool with a baseline compiler and with `build/safec23` in 16 configurations. It compares status, stdout, stderr, and every output byte. Run `make codegen-identity IDENTITY_BASELINE_REV=1e45e6c` to build a baseline from that Git revision in an isolated directory. Keep the pinned `/opt/fil/bin/filcc` driver. The log records the baseline commit and candidate HEAD and indicates whether the candidate uses working-tree changes. A failed comparison retains its files in the directory printed by the target.

For a saved baseline compiler, use `IDENTITY_BASELINE=/path/to/safec23` or the default `build/arch/safec23-baseline`. Keep the compiler's matching `include/` and `stdlib/` available beside its build directory. When generated output changes intentionally, record the baseline revision in the changelog.

**Fil-C 0.687 reproducibility.** The upstream toolchain exhibits ASLR-sensitive code generation. With normal ASLR, two `-O2` compilations of the same preprocessed [ABI source](src/backend/abi.c) matched through 271 IR dumps. Dump 272, `FilPizlonatorPass` on the module, first changed the order of access-check origin records. The resulting machine code differed. A fixed LLVM seed and two check-scheduling options each produced three distinct objects in three runs. Two fresh paths produced identical objects with ASLR disabled, a fixed environment and prefix maps. Normal builds keep ASLR and all safety checks enabled.

At `354868d`, two independent `build/safec23` builds still differed in `.text`. Their compiler outputs matched in **3,360/3,360 comparisons** (210 units × 16 configurations), including matching failures. The same matrix matched the saved compilers from the previous `main` tip (`4213d97`) and the revision before the Makefile change (`c68746c`). The pass comparison isolates the ABI case. Other object differences have not been traced individually.

`make bench-sc-wav`, `make bench-sc-img`, and `make bench-sc-pack` run each pair as three verified runs in rotating order: the reference, the Safe C23 build, and the reference again. The `median_control` column reports the reference against itself, measured under the same conditions as the paired ratio. Treat a ratio change within that band as measurement noise.

### Install and Package

`make install` defaults to `PREFIX=/usr/local`. It installs `bin/safec23` and the runtime headers in `share/safec23/include/` and `share/safec23/stdlib/` under that prefix. The compiler locates these headers relative to the installed binary, so you can build from another directory. `verify-filc` uses `/opt/fil/bin/filcc`.

```sh
make install PREFIX="$HOME/.local"
make install PREFIX=/usr/local DESTDIR="$PWD/build/stage"
```

`make dist` packages the committed source tree into `build/safec23-<commit>.tar.gz`. It uses Git, GNU tar, and gzip. The archive uses sorted paths, numeric UID and GID `0:0`, one timestamp, and `gzip -n`. `DIST_REV` defaults to `HEAD`. The timestamp defaults to the selected commit's committer time. Set `SOURCE_DATE_EPOCH` to override it in seconds since the Unix epoch.

```sh
make dist
make dist DIST_REV=HEAD SOURCE_DATE_EPOCH=1700000000
```

Alongside the archive, `make dist` writes `safec23-<commit>.tar.gz.sha256` and the release record `safec23-<commit>.release`. The record holds the commit, archive name, byte count, and SHA-256 digest.

Before publishing, take the archive and checksum from the `memsafec-release-package` artifact in the [Verify release package workflow](.github/workflows/release-package.yml) for the tag. The workflow makes the artifact available only after building the compiler from that archive and checking that `--version`, `-V`, and `--help` all report the tagged version. When packaging locally, run the same check before uploading either asset.

```sh
make dist DIST_REV=v21.0.0
make check-release DIST_REV=v21.0.0
```

Use the release record for the release notes, both wikis, and the download check after publication.

```sh
make release-facts DIST_REV=v21.0.0      # Markdown commit, archive, and digest lines
make verify-release DIST_REV=v21.0.0 RELEASE_URLS="\
  https://github.com/Slighting4275/MemSafeC/releases/download/v21.0.0 \
  <gitlab-archive-url>,<gitlab-checksum-url>"
```

`verify-release` downloads both assets from each host. It accepts a base URL that serves both files, or an `ARCHIVE_URL,CHECKSUM_URL` pair when GitLab stores each upload under its own path. The check passes only if each download matches the recorded digest and both files match the local originals byte-for-byte.

Use the canonical `make dist` archive and matching `.sha256` checksum from either release page. GitHub and GitLab distribute the same bytes. These assets are authoritative and supersede the hosts' auto-generated source tarballs. [GitHub releases](https://github.com/Slighting4275/MemSafeC/releases) · [GitLab releases](https://gitlab.com/Slighting4275/MemSafeC/-/releases)

### CLI Usage

`build` and `verify-filc` compile generated C23 with `/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror` by default. Select `--backend=cc` for the external C compiler or `--backend=native` for direct native code generation.

When either command finds a memory safety error in an interactive terminal, use **Up** and **Down** to move through the suggestions and **Enter** to choose one. Selecting a verified edit saves the source and continues the same build after checking the updated files. **Reject suggestions** leaves the source untouched and ends the build. Edit the code and start a fresh build to try again. Noninteractive builds and builds using `--no-review` report diagnostics without opening the menu. [Safety suggestions](docs/DIAGNOSTICS.md#reviewing-memory-safety-suggestions)

Native x86-64 builds accept `--cpu-features=sse2` and `--cpu-features=avx2`. SSE2 is the default. Use AVX2 when the deployment CPU supports it and the OS supports AVX register state.

`build --backend=native --fp-reassociate` opts in to a different floating-point accumulation order for eligible sums and dot products. The flag takes no value and may appear once.

`build -g` emits DWARF 5 on native Linux and macOS, on both x86-64 and AArch64. Linux executables contain the debug sections. Native macOS builds write a matching `<output>.dSYM` bundle alongside the signed executable. Backend A forwards `-g` to the C compiler. Native Win64 builds and commands other than `build` report `SC0013` when given `-g`.

Use GDB's `info args` and `info locals` to inspect values in a frame, or `frame 1` to select its caller. A Safe C23 slice appears as a 16-byte record with `ptr` and `len`. Use `p view.len` for its extent and `p view.ptr[0]@view.len` to inspect its elements while both fields are available. A value or slice field with no valid location at the current PC reports `<optimized out>`. Native Linux `.text` and `.eh_frame` are byte-identical with and without `-g`.

GDB can inspect parameters and locals with stack homes or live register locations, including array elements, struct fields, and slice descriptors. For a slice `s`, use `p s.len` and `p s.ptr[0]@s.len`. A split slice can show one field as `<optimized out>` while the other remains available.

```sh
# Static safety verification (typeck, VRP, threadck, lockck, moveck, Polonius borrowck, flowck)
./build/safec23 check program.sc

# Emit lowered optimizing C23
./build/safec23 emit-c -o program.c program.sc

# Emit a library unit (no main) and its C header, to link into a C program
./build/safec23 emit-c --lib --lib-header=unit.h -o unit.c unit.sc

# Compile and verify through Fil-C InvisiCaps
./build/safec23 verify-filc -o build/program_filc program.sc

# Native from-scratch cross-compilation (no LLVM / zig cc / MinGW / osxcross)
./build/safec23 build --backend=native --target=x86_64-linux-gnu --static-syscall -o build/app_x64 program.sc
./build/safec23 build --backend=native --target=x86_64-linux-gnu --cpu-features=avx2 -o build/app_x64_avx2 program.sc
./build/safec23 build --backend=native --target=aarch64-linux-gnu --static-syscall -o build/app_arm64 program.sc
./build/safec23 build --backend=native --target=x86_64-windows-msvc -o build/app_win64.exe program.sc
./build/safec23 build --backend=native --target=aarch64-macos -o build/app_macos_arm64 program.sc

# Native Linux ELF64 with source-level debugging
./build/safec23 build -g --backend=native --target=x86_64-linux-gnu -o build/app_debug program.sc
gdb ./build/app_debug

# Multi-file whole-program compilation
./build/safec23 build --backend=native -o build/app lib.sc main.sc

# Generate draft FFI contracts from a C23 header
./build/safec23 bindgen path/to/header.h
```

## `sc_inspect` Binary Inspector

`sc_inspect` is a multi-file Safe C23 CLI that reads ELF64, PE32+, and Mach-O headers and computes a streaming FNV-1a checksum. Its report includes the format, selected header fields, file size, and checksum. To verify an expected checksum, pass 16 hexadecimal digits as the second argument, optionally prefixed with `0x`. [Inspector source](tools/sc_inspect/)

```sh
make
./build/safec23 build --backend=native --target=x86_64-linux-gnu --static-syscall \
  -o build/sc_inspect tools/sc_inspect/report.sc tools/sc_inspect/elf64.sc \
  tools/sc_inspect/pe32plus.sc tools/sc_inspect/macho64.sc tools/sc_inspect/main.sc
./build/sc_inspect ./build/sc_inspect
```

### Verified Target Matrix

`make test` combines native format and ABI checks with two `sc_inspect` parity matrices that each pass 135/135 runs. The Fil-C runner compares stdout, stderr, and exit status against golden results for 27 cases in each of five execution configurations, including malformed files and checksum mismatches. After `make release build/tests/filcc_workflows`, run `build/tests/filcc_workflows inspect ./build/safec23` for baseline or use `inspect-debug` to enable `-g` for native ELF64 and Backend A. Results go to `build/sc-inspect-parity/results.tsv` and `build/sc-inspect-parity-debug/results.tsv` respectively.

| Target or backend | Execution or structural verification |
|---|---|
| `x86_64-linux-gnu` | Direct native execution and inspector parity. `readelf -h -l -S` checks ELF headers, segments, and sections. |
| `aarch64-linux-gnu` | `qemu-aarch64` runs the native binaries and inspector parity. `llvm-readobj -h -l` checks the ELF headers and segments. |
| `x86_64-windows-msvc` | `timeout -k 5 90 env WINEDEBUG=-all firejail --quiet --deterministic-exit-code /usr/bin/wine` runs the inspector parity cases. `llvm-readobj --coff-imports --unwind` checks DLL imports and PE32+ unwind records. |
| `aarch64-macos` | Structural checks on Linux. `llvm-readobj -h --macho-segment` checks `__PAGEZERO`, `__TEXT`, and `__LINKEDIT`. `llvm-objdump --macho --private-headers` checks `LC_DYLD_CHAINED_FIXUPS` and `LC_CODE_SIGNATURE`. The signature verifier recomputes SHA-256 code hashes over 16 KiB pages. |
| `x86_64-macos` | The same Mach-O structural checks, with SHA-256 code hashes recomputed over 4 KiB pages. |
| Backend A `-Werror` | `safec23 emit-c` generates C23. The parity runner compiles it with `gcc -std=c23 -O3 -fwrapv -Wall -Wextra -Werror -Iinclude -Istdlib` and executes the result directly. |
| `verify-filc` | `SC_BACKEND_WERROR=1 safec23 verify-filc` compiles through `/opt/fil/bin/filcc`. The parity runner executes the Fil-C binary directly. |

The two Mach-O binaries are inputs to the inspector parity runs. The separate macOS smoke runs the full `sc_inspect`, `sc_wav`, `sc_img`, and `sc_pack` CLIs on arm64 and x86-64 with checked CRT arguments. It verifies signatures and dSYMs on macOS and checks I/O results and expected traps. [Inspector parity runner](tests/filcc_inspector.c) · [Native format checks](tests/run_m4_tests.c) · [Stress and signature checks](tests/run_m5d_stress_tests.c) · [macOS smoke run #1](https://github.com/Slighting4275/MemSafeC/actions/runs/48919087247)

The M11 verification suite checks DWARF and `.eh_frame` with `readelf` and `llvm-dwarfdump`. The GDB tests check source breakpoints, backtraces, trap locations, and scalar and slice inspection on both Linux architectures. All 18 release-gate pairs had identical `.text` and `.eh_frame` with and without `-g`. [Debugger suite](tests/filcc_debug.c) · [Release changelog](CHANGELOG.md)

The M10 gate also checks SIMD at every slice length from 0 to 33 across Backend A, Linux x86-64 SSE2 and AVX2, QEMU AArch64, Wine Win64, and `verify-filc`. It compares wraparound and overlapping-slice results against a scalar reference and verifies the expected `--trap-overflow` and unproven-bounds traps.

---

## Repository Layout

```text
├── Makefile
├── include/safec23.h          # Macro-degradable safety header & portability shims
├── stdlib/                    # Zero-cost Safe C23 stdlib headers (arena.h, slice.h, vec.h, str.h, sync.h)
├── src/
│   ├── main.c                 # CLI entry: parse options, run the front end, dispatch to a backend
│   ├── stage0.c               # Bootstrap compiler: emits the .sc modules in pkg/ and backend/
│   ├── driver/                # Options, front-end pass pipeline, Backend A compiler command
│   ├── common/                # Arena, interner, spans, diagnostics, bitsets, union-find, TargetInfo
│   ├── front/                 # C23 lexer, standalone preprocessor, recursive-descent parser, AST
│   ├── sema/                  # Stage 17 complete: self-hosted layout, ctype, ast_query, checks, exits, and expanded typeck (2,082L, 56 tc_* exports; untouched Stage 0 twins), plus static C builtins.c table and type.h
│   ├── mir/                   # Stage 18 complete (merged on main at 76ae67c): standalone lower.sc (1,333L, 36 mir_* exports across Tier 1 + Tier 2 iterative cores) + lower_host.c (3,153L); Stage 0 lower.c and header-only mir.h/lower.h untouched
│   ├── check/                 # Stage 19a verified on main (`bf5f47e4`, Run #212): standalone flowck.sc (448L, 7 exports) + flowck_host.c (255L); Stage 19b (local dual-toolchain 8/8 PASS on `b97a109c`, musl CI pending): standalone lockck.sc (975L, 12 exports) + lockck_host.c (769L; Stage 0 flowck.c/lockck.c untouched); vrp, moveck, Polonius borrowck, regionck, threadck
│   ├── codegen/               # Backend A: Optimizing C23 emitter
│   ├── backend/               # Backend B: SSA LIR, opt, regalloc, x86_64/aarch64 encoders, ELF/PE/Mach-O linkers, SHA-256
│   ├── pkg/                   # Package manager: manifests, SemVer, lockfiles, registry client and publisher
│   └── tools/                 # sc-bindgen header contract generator
├── tests/                     # Unit, integration, parity, fuzz, and benchmark suites
├── tools/sc_inspect/          # Multi-file binary inspector and checksum verifier
└── docs/                      # SPEC.md, DIAGNOSTICS.md, VERIFICATION_STATUS.md, VERIFICATION_LOG.md
```

---

## License

Licensed under the [MIT License](LICENSE).
