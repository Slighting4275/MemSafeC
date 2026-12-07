# Safe C23 Compiler — Formal Engineering Specification

> **Status:** Architecture locked (Design Tree Q1–Q22 closed).
> **Repository:** `~/src/safec23`
> **Host Compiler:** Fil-C (`/opt/fil/bin/filcc`, `clang 20.1.8` / Fil-C `0.687`, `x86_64-unknown-linux-gnu`)
> **Baseline Language:** ISO/IEC 9899:2024 (C23, `__STDC_VERSION__ == 202311L`)

---

## 1. Mission & Non-Negotiable Principles

`safec23` is a standalone, production-grade **memory-safe C23 compiler** written in strict ISO C23 (`-std=c23`) and compiled with **Fil-C (`filcc`)**. It delivers Rust-grade compile-time memory safety without being Rust—preserving C23 ergonomics, zero garbage collection in generated safe binaries, stock C ABI compatibility, native from-scratch cross-compilation (zero dependency on `zig cc`, LLVM, MinGW, or `osxcross`), and equal-or-better performance than plain C.

### Three Roles of Fil-C
1. **Memory-Safe Host Compiler:** Every source file of `safec23` compiles with `filcc -std=c23 -Wall -Wextra -Werror`, guaranteeing zero buffer overflows, UAF, or pointer corruption in the compiler itself via InvisiCaps and FUGC.
2. **Safety Specification Benchmark (GIMSO):** Fil-C's *Garbage In, Memory Safety Out* standard defines complete memory safety: spatial bounds, temporal validity (UAF / double-free), pointer provenance & type confusion, function-pointer integrity, null safety, uninitialized reads, and concurrency/data-race freedom.
3. **Differential Oracle & Unsafe Verifier:** Every test suite and `__unsafe` / FFI boundary test is cross-verified under `filcc` (`--filc-verify` / `--backend=filcc`) so no memory-safety violation slips past static analysis.

### Hard Engineering Rules
- **Standalone:** Do NOT fork Clang/LLVM and do NOT depend on `zig cc`, MinGW, or `osxcross` for cross-compilation. Keep the compiler lean, modular, and fast to build under `filcc`.
- **C23 First:** ISO C23 baseline—no K&R declarations, trigraphs, implicit `int`, or non-two's-complement assumptions.
- **No Unsound Shortcuts:** Reject any construct that cannot be statically proven safe with an exact diagnostic span and conflict chain, unless explicitly isolated in `__unsafe`.
- **Zero-Cost Safe Output:** Native safe binaries require no GC and no runtime capability table.

---

## 2. Locked Architectural Decisions (Design Tree Q1–Q15)

### Q1 — Repo & Vertical Milestones
- Greenfield repository at `~/src/safec23`.
- Executed in strict end-to-end vertical milestones (**M0 → M1 → M1.5 → M2 → M3 → M4a/b/c**), where every milestone compiles cleanly under `filcc -std=c23 -Wall -Wextra -Werror` and passes positive, negative (must-fail), and Fil-C oracle tests.
- Checked array and `T[_Slice]` bounds are included from **M1** so spatial safety is exercised end-to-end immediately.

### Q2 — Dialect Surface & `safec23.h`
- Safe C23 is a **true C23 superset dialect** supporting first-class ergonomic syntax:
  - Explicit lifetimes `'a` and `struct Slice<'a>`
  - Lexical arena blocks `arena A { ... }` and region pointers `T *'A`
  - First-class slices `T[_Slice]` and sub-slicing `s[lo..hi]`
- **Parsing Disambiguation Rule:** `<'a>` lifetime-parameter syntax is restricted strictly to **declaration and type positions** (never arbitrary expressions), preventing C++-style `<`/`>` parsing ambiguity.
- `include/safec23.h` provides macro-degradable compatibility for the attribute/qualifier subset, while `--emit-c23` is the universal lowering bridge to stock C23 compilers (`filcc`, `clang`, `gcc`).

### Q3 — Preprocessor & System Headers
- Standalone C23 preprocessor (`src/front/pp.c`) for Safe C23 sources, our `stdlib/`, and curated annotated libc shim headers.
- External host preprocessor (`filcc -E` / `clang -E`) is used only in `sc-bindgen` when importing arbitrary third-party C headers, keeping GNU-extension bloat out of the core compiler.

### Q4 — Dual-Backend Architecture (Backend A C23 + Backend B Native Cross-Compiler)
- **Backend A (Optimizing C23 Emitter)** is primary through M1–M3 and remains permanent for `--verify-filc` differential verification, portability, and external `.o`/`.a` archive linking.
  - Emits `restrict` on exclusive mutable borrows (never on interior-mutable types; see Q7), `__attribute__((nonnull))` / `T p[static 1]` on non-null parameters, and `__builtin_assume(cond)` strictly for proven side-effect-free MIR facts.
- **Backend B (Native From-Scratch Backend & Built-in Cross-Linkers)** replaces LLVM IR emission in M4 (see Q16–Q22).

### Q5 — Hierarchical Ownership & Deterministic Drop Glue
1. **Value Destructors vs. Opaque Handle Destructors:**
   - `[[sc::drop(fn)]]` on a struct/type runs `fn(p)` to clean up `*p` and then frees `p` when dropping `T *_Owned`.
   - `[[sc::drop_ptr(fn)]]` (e.g., `FILE *_Owned` → `fclose(p)`) runs `fn(p)` to consume the handle directly with **no** `free(p)`.
2. **Recursive Field Drop:** Structs without a custom destructor automatically receive compiler-generated recursive field-by-field drop glue (in reverse declaration order) if any field is `_Owned` or droppable.
3. **Default Heap Deallocator:** Plain `T *_Owned` pointers default to `SC_FREE_SIZED(p, sizeof(T))`, a portability shim macro that calls C23 `free_sized(p, size)` where exported (verified present in Fil-C glibc 2.43 as `pizlonated_free_sized`) and falls back to `free(p)` otherwise.
4. **Ad-hoc Cleanup:** `defer { ... }` integrates into the same MIR scope-exit drop-edge mechanism.
5. **`_Take(place)`:** Atomically moves an `_Owned` pointer out of a struct field or nullable slot, replacing the slot with `nullptr`.

### Q6 — MIR Place Model, Evaluation Order & Polonius Borrow Checking
- **Field-Level Path Splitting:** Disjoint struct fields (`s.a` vs. `s.b`) are tracked as independent MIR places.
- **Coarse Slice/Array Elements:** `slice[*]` / `arr[*]` is treated as a single place; splitting mutable slices uses safe stdlib helpers (`sc_split_at_mut`).
- **Implicit Reborrowing:** Passing a mutable borrow `T *` to a callee reborrows it for the call duration without consuming the caller's borrow.
- **Strict Left-to-Right Evaluation Order:** Function arguments and sub-expressions with side effects evaluate strictly left-to-right in Safe C23 (eliminating C's unspecified evaluation order).
- **Two-Phase Borrows:** MIR call lowering separates borrow reservation from activation so patterns like `vec_push(&v, vec_len(&v))` work cleanly.

### Q7 — Lexical Arena Regions (`arena A`) & Interior Mutability
- `arena A { ... }` allocates objects tied to lexical region `'A`; the entire arena frees in O(1) at `ArenaExit(A)`.
- **Strict AXM Inside Arenas:** `const T *'A` aliases freely; `T *'A` still obeys Aliasing XOR Mutability.
- Cyclic mutable graphs use arena index/handles or single-threaded `Cell<T>` interior mutability (for `Copy` payloads).
- **Critical Codegen Soundness Rule:** `Cell` (and any struct transitively containing a `Cell`) is marked **interior-mutable** in the type system. Codegen **must never** emit `restrict` or `noalias` on pointers into an interior-mutable type.

### Q8 — Safe-by-Default & Narrow `__unsafe`
- Every Safe C23 translation unit defaults to **Safe Mode**.
- `__unsafe { ... }` blocks and `__unsafe` functions follow **Rust-style narrow `unsafe`**: `moveck`, Polonius `borrowck`, and deterministic drop glue **continue running** on safe-typed locals inside `__unsafe`.
- **Complete Safe-Mode Ban List** (gated behind `__unsafe`):
  - Raw pointer arithmetic (`p + k`, `p++`, `p - q`) and unchecked pointer casts
  - Dereferencing nullable/raw pointers without flow-sensitive narrowing
  - Calling `__unsafe` or unannotated FFI functions, or unchecked function-pointer casts
  - Reading/writing untagged C `union`s
  - Accessing unsynchronized mutable `static`/global variables
  - `setjmp` / `longjmp`, C variadics (`...` / `va_list`), VLAs, `alloca`, inline `asm`
  - Non-reentrant/unsafe libc functions (`gets`, `strcpy`, `strcat`, `sprintf`, `strtok`, `rand`, `localtime`, `strerror`, `tmpnam`)

### Q9 — Structured `goto` and `switch`
- **`goto`:** Permitted for forward/outward jumps and backward jumps that do not cross any variable declaration or `arena` boundary. Jumps *into* a block, `arena`, or past an initializer are rejected. Exited scopes automatically run drop glue and `defer` blocks.
- **`switch`:** Structured only—`case`/`default` labels only at the top level of the `switch` body; explicit `[[fallthrough]];` required for non-empty fallthrough.

### Q10 — Slices (`T[_Slice]`) & `counted_by` / `sized_by` Invariants
- **Orthogonal Slice Qualifiers:** `const T[_Slice]`, `T[_Slice]`, `T[_Slice] _Owned`.
- **Owned Slice Base Integrity:** Re-slicing cannot overwrite the base pointer of a `T[_Slice] _Owned`; borrowing sub-slices `s[lo..hi]` yields non-owning slices.
- **Symmetric `counted_by` / `sized_by` Lock:** Outside `__unsafe`, independent mutation of **either** the pointer field or the count/size field is forbidden (whole-struct/bundled replacement only).

### Q11 — Lifetime Elision & Safe Function Pointers
- **3-Rule Lifetime Elision** + `_Noescape` + `_Static`.
- **Higher-Ranked Safe Function Pointers** by default (`for<'a>`), with unchecked function-pointer casts banned in safe mode.

### Q12 — C-ABI Transparent Tagged Unions (`tagged_by` / `when`)
- Direct tag-field writes (`u.tag = ...`) are forbidden in safe mode; variant switches require atomic whole-value assignment (emitting a switch-drop of the old active variant).
- **No Partial Moves Out of Tagged Unions:** `_Take` or partial moves out of an active payload are forbidden unless the entire tagged union `u` is consumed or atomically replaced in the same operation.

### Q13 — Arithmetic, Conversions, and `sc_bit_cast` (Zero UB)
- Signed overflow is two's-complement wrapping by default (`-fwrapv` in Backend A, native wrapping instructions in Backend B), plus `<stdckdint.h>` and `--trap-overflow`.
- Trap on division/modulo by zero, signed `INT_MIN / -1` (`INT_MIN % -1`), and out-of-range shift counts (`shift < 0` or `shift >= bit_width`).
- Reject implicit sign-changing/narrowing slice/array indices unless VRP proves non-negativity and range.
- Safe `sc_bit_cast(To, from)` restricted strictly to equal-size, zero-padding, all-bit-patterns-valid plain numeric/byte types (verified via `TargetInfo` + `layout.c`).

### Q14 — Concurrency (`Send` + `Sync`) & Global State
- Structurally auto-derive **both** `Send` and `Sync` (`Cell<T>` is `Send` when `T: Send` and never `Sync`; `_Atomic T` and mutex-guarded wrappers are `Sync`).
- `const` globals require `Sync`; mutable globals require `_Atomic T`, `[[sc::guarded_by(mtx)]]`, or `thread_local`.
- Lexical lock-guard borrows are tied to the guard's lifetime in Polonius.

---

## 3. Native From-Scratch Cross-Compilation Architecture (Design Tree Q16–Q22)

### Q16 — `TargetInfo` From Day 1 (M1.5 Onward)
- Never hardcode host `sizeof()` or ABI assumptions in `typeck`, `constexpr`, `sc_bit_cast`, or `vrp`.
- `SC_PRIM_LONG`/`SC_PRIM_ULONG` are distinct from `SC_PRIM_LLONG`/`SC_PRIM_ULLONG`.
- `src/common/target.h/.c` provides `ScTargetInfo` selected via `--target=<triple>`:

| Target Triple | Data Model | `long` | `wchar_t` | `char` Signed | Calling Conv | Page Size | Format | PIE |
|---|---|---:|---:|---|---|---:|---|---|
| `x86_64-linux-gnu` | LP64 | 8 | 4 | signed | SysV AMD64 | 4 KB | ELF64 | optional |
| `aarch64-linux-gnu` | LP64 | 8 | 4 | **unsigned** | AAPCS64 | 4 KB | ELF64 | optional |
| `x86_64-windows-msvc` | **LLP64** | **4** | **2** | signed | Win64 (+32B shadow) | 4 KB | PE32+ | optional |
| `aarch64-macos` | LP64 | 8 | 4 | signed | Apple AAPCS64 | **16 KB** | Mach-O 64 | **mandatory** |
| `x86_64-macos` | LP64 | 8 | 4 | signed | SysV AMD64 | 4 KB | Mach-O 64 | **mandatory** |

- OS primitives (`sync.h`, `arena.h`) in `stdlib/` are isolated behind thin `_WIN32` / `__APPLE__` / `__linux__` shims.

### Q17 — Target-Driven Struct Layout Engine (`src/sema/layout.c`)
- Computes exact target-specific `size`, `align`, field byte offsets, and `has_padding` for every type and struct (supporting `alignas(N)` and `[[sc::packed]]`; C bitfields deferred).
- `has_padding` checks **interior alignment gaps**, **trailing tail padding**, AND **recursive field padding**, making `sc_bit_cast` soundness airtight across all 5 targets.

### Q18 — M4a/M4b SSA LIR, Direct Encoders & Calling-Convention Staging
- **M4a (`src/backend/lir.c`, `opt.c`, `regalloc.c`):** Lower MIR to compact QBE-style SSA-CFG LIR with SCCP, DCE, copy elimination, stack-slot registerization, and loop-aware linear-scan register allocation with hinting (retaining MIR `noalias`/`nonnull` facts).
- **M4b (`enc_x86_64.c`, `enc_aarch64.c`):** Emit raw machine-code bytes and internal relocations directly into section buffers (zero external assembler).
  - **M4b.1:** Scalars, pointers, and slices—explicitly following **Win64 hidden-pointer (`sret`) lowering** for 16-byte `{ptr, len}` slices on `x86_64-windows-msvc` (any struct >8 bytes in Win64 C ABI uses hidden pointer), and 2-register pairs on SysV AMD64 / AAPCS64.
  - **M4b.2:** Full C ABI struct-by-value classification (SysV eightbyte `INTEGER`/`SSE` splitting, Win64 >8B hidden pointer, AAPCS64 HFA/16B register pairs) verified differentially against host `clang`/`gcc`.

### Q19 — M4c Whole-Program Direct Cross-Linking
- `link_elf.c`, `link_pe.c`, and `link_macho.c` compile one or more Safe C23 translation units directly into runnable executables with built-in OS dynamic import tables (no `.o`/`.a` object reader needed in M4c; arbitrary static C archive linking uses Backend A `--emit-c23`).

### Q20 — Mach-O 64-Bit Linker (`src/backend/link_macho.c`)
- Emits modern **`LC_DYLD_CHAINED_FIXUPS`** + **`LC_DYLD_EXPORTS_TRIE`** + `__PAGEZERO` (4 GB) + `__TEXT` / `__DATA_CONST` / `__LINKEDIT` importing `/usr/lib/libSystem.B.dylib` via built-in `.tbd`-style symbol tables.
- Includes a built-in **SHA-256 ad-hoc code signer** emitting `LC_CODE_SIGNATURE` (`CS_SuperBlob` + `CodeDirectory` with `CS_ADHOC | CS_LINKER_SIGNED`, 16 KB page hashes on `aarch64-macos`, 4 KB on `x86_64-macos`) so Apple Silicon binaries execute out of the box without Xcode.

### Q21 — Windows PE32+ Linker (`src/backend/link_pe.c`)
- Emits runnable `.exe` binaries with zero Windows SDK dependency:
  - Built-in minimal `mainCRTStartup` entry stub calling `main()` and exiting via `kernel32.dll!ExitProcess`.
  - `.idata` (IAT/ILT) importing actual `ucrtbase.dll` exports (`puts`, `fwrite`, `malloc`, `free`, `__acrt_iob_func`, `__stdio_common_vfprintf` — never non-existent `printf`/`fprintf` exports) and `kernel32.dll` (`GetStdHandle`, `WriteFile`, `ExitProcess`).
  - Full `.pdata`/`.xdata` `RUNTIME_FUNCTION` unwind tables for every function.
  - Inline **`__chkstk` stack-probe loop** touching every 4 KB guard page in Win64 prologues whenever a function's stack frame exceeds 4096 bytes.

### Q22 — Four-Tier Cross-Target Verification Matrix
1. **`x86_64-linux-gnu`:** Native execution + `readelf` structural validation + Fil-C differential check.
2. **`aarch64-linux-gnu`:** `llvm-readobj`/`llvm-objdump` validation + `qemu-aarch64` execution; supports **`--static-syscall` Linux CRT mode** (`write`/`mmap`/`exit_group` syscalls) alongside dynamic `libc.so.6` PLT/GOT so `qemu-aarch64` executes binaries without requiring a foreign dynamic sysroot.
3. **`x86_64-windows-msvc`:** `llvm-readobj --coff-imports --unwind` validation + `wine` execution.
4. **`aarch64-macos` / `x86_64-macos`:** `llvm-readobj` Mach-O segment/fixup validation + independent Python verifier checking `LC_CODE_SIGNATURE` `CS_SuperBlob` and SHA-256 page hashes.

---

## 4. Execution Roadmap (M0 → M4c)

- **M0 (Bootstrap — DONE):** Fil-C smoke/OOB verification, `Makefile`, `src/common/`, `include/safec23.h`, CLI skeleton.
- **M1 (Core Vertical Slice — DONE):** Lexer, standalone C23 PP, parser, typeck, MIR lowering, `moveck`, Polonius `borrowck`, `flowck`, checked arrays & `T[_Slice]` bounds, C23 emitter (`restrict`, drop glue, bounds traps), pass/fail/Fil-C tests.
- **M1.5 (TargetInfo & Layout Retrofit — IN PROGRESS):** `src/common/target.h/.c`, `--target=<triple>`, distinct `long`/`long long` prims, `src/sema/layout.h/.c` (interior + tail + recursive `has_padding`), target-aware `sc_bit_cast` tests.
- **M2 (Full Safe Data & Regions):** Explicit lifetimes `'a` / `struct S<'a>`, lexical `arena A` + handles + `Cell` (with no-`restrict` tainting), tagged unions (`tagged_by`/`when`), `counted_by`/`sized_by`, `defer`, `[[sc::drop]]`/`[[sc::drop_ptr]]`, `stdlib/` (`slice.h`, `vec.h`, `str.h`, `arena.h` with OS shims).
- **M3 (VRP, Concurrency, Full C23 & Tooling):** Interval/symbolic VRP bounds-check eliminator, `threadck` (`Send`/`Sync`, `guarded_by`, `requires_lock`, `sync.h`), remaining C23 features (`typeof`, `auto`, `constexpr`, `_BitInt`, `#embed`, `<stdckdint.h>`), `sc-bindgen`, `make fuzz`, benchmarks.
- **M4a (SSA LIR & Optimizer):** `src/backend/lir.c`, `opt.c`, `regalloc.c`.
- **M4b (Direct Encoders & ABIs):** `enc_x86_64.c`, `enc_aarch64.c` (M4b.1 scalars/pointers/slices + Win64 `sret` + `__chkstk`; M4b.2 full struct-by-value ABI classification).
- **M4c (Three Concrete Cross-Linkers):** `link_elf.c` (dynamic `libc.so.6` + `--static-syscall`), `link_pe.c` (`.idata` + `.pdata`/`.xdata` + `mainCRTStartup`), `link_macho.c` (`LC_DYLD_CHAINED_FIXUPS` + SHA-256 `LC_CODE_SIGNATURE`), verified via the 4-tier matrix.

---

## 5. Verified Host Environment Facts
- **Fil-C:** `/opt/fil/bin/filcc` (`clang 20.1.8`, Fil-C `0.687`, glibc `2.43` exporting `pizlonated_free_sized` and `pizlonated_memset_explicit`).
- **Host Compilers & Inspectors:** `clang`/`opt`/`llc`/`llvm-readobj`/`llvm-objdump` `23.1.5`, `gcc` `16.2.1`, `readelf`/`objdump` `2.47`, `make` `4.4.1`, `/lib64/ld-linux-x86-64.so.2`.
- **Cross-Emulators:** `qemu-aarch64` `11.1.4`, `wine` `11.23 (Staging)`.
- **Filesystem:** `/tmp` is mounted `noexec`; all compiled binaries live under `build/`.
