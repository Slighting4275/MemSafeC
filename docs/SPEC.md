# Safe C23 Compiler — Formal Engineering Specification

> **Status:** Architecture locked (Design Tree Q1–Q22 closed). Roadmap M0 through M17d complete in v17.0.0.
> **Repository:** `~/src/safec23`
> **Host Compiler:** Fil-C (`/opt/fil/bin/filcc`, `clang 20.1.8` / Fil-C `0.687`, `x86_64-unknown-linux-gnu`)
> **Baseline Language:** ISO/IEC 9899:2024 (C23, `__STDC_VERSION__ == 202311L`)

---

## 1. Mission & Non-Negotiable Principles

`safec23` is a standalone compiler for the **Safe C23** dialect, written in C23 and built with **Fil-C (`filcc`)**. It checks ownership, borrowing, lifetimes, and bounds. The native backend emits executables directly, and the C backend lowers checked programs to C23.

### Three Roles of Fil-C
1. **Host compiler.** Build `safec23` with `filcc -std=c23 -Wall -Wextra -Werror`. The host executable relies on Fil-C's runtime safety mechanisms and their trusted dependencies.
2. **Safety Specification Benchmark (GIMSO):** Fil-C's *Garbage In, Memory Safety Out* standard defines complete memory safety: spatial bounds, temporal validity (UAF / double-free), pointer provenance & type confusion, function-pointer integrity, null safety, uninitialized reads, and concurrency/data-race freedom.
3. **Differential oracle.** Use Fil-C to run emitted C23 and compare behavior with native output.

### Hard Engineering Rules
- **Fil-C project policy.** Implement executable compiler, runtime, validation, proof, benchmark, build, packaging and automation code in strict C23. Build exclusively with Fil-C, using `/opt/fil/bin/filcc` by default and `-std=c23 -Wall -Wextra -Werror`. Keep CI and build configuration declarative. Safe C23 fixtures exercise the checked compiler. Native output remains a first-class backend. [Repository instructions](../AGENTS.md) · [Contribution policy](../CONTRIBUTING.md)
- **Standalone:** Do NOT fork Clang/LLVM and do NOT depend on `zig cc`, MinGW, or `osxcross` for cross-compilation. Keep the compiler lean, modular, and fast to build under `filcc`.
- **C23 First:** ISO C23 baseline with digraphs, and no K&R declarations, trigraphs, implicit `int`, or non-two's-complement assumptions.
- Native safe binaries use deterministic destruction. Static proofs can eliminate redundant runtime checks.

Memory safety for every accepted program is a release requirement. Add C23
features only when both backends can prove their memory operations safe, check
them at runtime before access, or reject programs for which neither is possible.
Apply the same rule at library and FFI boundaries. The compiler rejects
`__unsafe` source and unanalyzed linked objects at every public build entry
point. The pre-tag gate includes the Fil-C C23 safety regression runner.
Both backends accept `sc_bit_cast` only between equal-size scalar types for
which all bit patterns are valid. Aggregate bit casts are rejected until
both backends support copying their representation safely. Static
initializers that use bit casts are also rejected until both backends can
materialize their values consistently.

Each new feature that touches memory must specify what the compiler proves,
what is checked before runtime access, and what it rejects. Add matching
positive and negative regressions for both backends. The bounds tests must
cover any optimization that removes a check, and lifetime tests must cross
any allocation, cleanup, library, or FFI boundary the feature uses.

`make safety-test` runs the focused safety regressions, including byte
views and the `sc_pack` round trip, with test helpers built using Fil-C.
`make pre-tag` also runs the cross-target safety probes and Linux-hosted
Mach-O checks. `make test` runs the complete Linux-hosted matrix. Live
macOS execution and platform signature verification run in the macOS
smoke workflow for both native architectures before a release.

The runtime fuzzer generates repeatable slice, arena, and ownership cases.
Both backends must independently match the expected output, bounds trap,
or compile-time diagnostic. On a mismatch it preserves the source, input,
seed, case number, and results.

The control-flow suite also checks tagged-union dispatch and fallthrough,
arena borrows that meet a reset branch, conditional moves and drops, and
array-backed slices shortened by an assignment or call after a loop guard.
Each case must match its expected outcome in Fil-C, optimized native, and
a native reference build with `--retain-bounds-checks`. That option retains
per-access checks even when range analysis proves a subscript safe. It uses
scalar loop lowering and skips the LIR optimizer. The frontend
still checks ownership, borrowing, and bounds. Replay a control-flow case
with `make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=control-flow SC_RUNTIME_FUZZ_SEED=0 SC_RUNTIME_FUZZ_COUNT=1 SC_RUNTIME_FUZZ_START=0`.

The lifetime suite uses an independent model of arena generations to predict
whether a borrow remains valid on every path. Paired programs pass slices
through a second source file by return or by conditional out-parameter write,
including nested struct fields. An arena reset followed by a fresh allocation
leaves the old borrow stale. The compiler must reject any path to a stale use
with `SC0406`. Refreshing the borrow on every reset path must compile and read
the expected value in all three backend configurations. The fixed safety gate
covers 16 pairs. Use `SC_RUNTIME_FUZZ_SUITE=lifetime` to replay or extend them.

Both backends guard byte-slice arguments passed as `&view[i]` to
`sc_write_stdout`, `sc_read_fd`, `sc_memcpy`, `sc_memset`, and `sc_memcmp`.
They evaluate arguments once in source order, capture each view's pointer
and length together, and check `i < view.len` before forming the pointer.
After evaluating the byte count, they require it to fit in `view.len - i`
for each slice before invoking the built-in. Each subscript still needs a
valid index for a zero-byte operation. Unproved byte extents report
`SC0225` during compilation. Overlapping copies still report `SC0401`.

| Reviewed path | Release evidence |
|---|---|
| [Byte-slice I/O checks](../src/sema/checks.c) | [I/O extent gate](../tests/io_extent_test.c) checks exact fit, zero length, argument order, and a transfer past the view that remains within the backing array. |
| [Value-range bounds proofs](../src/check/vrp.c) and [native access lowering](../src/backend/lir.c) | [Scalar probes](../tests/m18b/scalar.sc) and [generated loop cases](../tests/runtime_fuzz.c) cover wrapped cursors and guards invalidated by shortening a slice. Invalid reads and writes must trap before completing the access. |
| [Native byte-window lowering](../src/backend/lir_loops.c) | [Window probes](../tests/m18c/windows.sc) cover early mismatch, zero iterations, overlapping copies, and first invalid access. The loop executes only over the minimum proven extent and reaches an exhaustion trap if the source loop would access an invalid element. |
| [Arena invalidation](../src/check/regionck.c) before either backend runs | [Safety gate cases](../tests/no_unsafe.c) require rejection of pre-reset and pre-free views at the byte-output boundary. A fresh allocation after reset must produce the expected bytes and clean up successfully. |
| [Move checking](../src/check/moveck.c) and [scope exit](../src/sema/exits.c) | [Safety gate cases](../tests/no_unsafe.c) require rejection of use-after-move and jumps across initialization. A valid move and a jump out of an owned scope must each drop the value exactly once. |

---

## 2. Locked Architectural Decisions (Design Tree Q1–Q15)

### Q1 — Repo & Vertical Milestones
- Greenfield repository at `~/src/safec23`.
- Executed in strict end-to-end vertical milestones (**M0 → M1 → M1.5 → M2 → M3 → M4a/b/c**), where every milestone compiles cleanly under `filcc -std=c23 -Wall -Wextra -Werror` and passes positive, negative (must-fail), and Fil-C oracle tests.
- Checked array and `T[_Slice]` bounds are included from **M1** so spatial safety is exercised end-to-end immediately.

### Q2 — Dialect Surface & `safec23.h`
- Safe C23 extends its supported ISO C23 subset with:
  - Explicit lifetimes `'a` and `struct Slice<'a>`
  - Lexical arena blocks `arena A { ... }` and region pointers `T *'A`
  - First-class slices `T[_Slice]` and sub-slicing `s[lo..hi]`, where either bound may be left out
- **Parsing Disambiguation Rule:** `<'a>` lifetime-parameter syntax is restricted strictly to **declaration and type positions** (never arbitrary expressions), preventing C++-style `<`/`>` parsing ambiguity.
- `include/safec23.h` provides macro-degradable compatibility for the attribute/qualifier subset, while `--emit-c23` is the universal lowering bridge to stock C23 compilers (`filcc`, `clang`, `gcc`).
- `emit-c --lib --lib-header=<path>` declares the unit's non-`static` functions and defines only the types their signatures reach, directly or through fields and slice elements, in source order. Other types stay private to the emitted C file. Each slice type has its own guard, so one C file can include several such headers.
- `alignof(type)` and its older spelling `_Alignof(type)` yield the target alignment as a `size_t` constant. The compiler rejects expression operands and types without a complete object layout. Both backends use the same target layout result in expressions, static assertions, bitfield widths, and static integer initializers.
- Fixed arrays can use integer constant expressions built from integer literals, enumerators, foldable integer `constexpr` values, `sizeof`, `alignof`, and supported integer operators. Each bound must evaluate to a positive length without signed arithmetic overflow. Defined unsigned arithmetic retains its C23 behavior. Both backends use the resolved length for layout and bounds checks. The checker validates nested extents and complete record sizes before lowering. Object layouts must fit signed 32-bit native offsets, and native lowering also checks the combined frame and static data layout.
- `_Generic(expression, type: result, default: fallback)` selects a compatible association using the target's types. Matching applies the controlling expression's lvalue, array, or function conversion. Pointee qualifiers, ownership, and nullability remain part of matching. The compiler type-checks every association, rejects duplicates and missing matches, and replaces the selection with the chosen expression before runtime safety analysis. The controller and other arms have no runtime effects. A selected place or function designator retains its original safety checks. In a `case` label the selected expression must fold to an integer constant. Both backends compare the label after conversion to the promoted switch type and reject labels that duplicate a converted value.
- Type matching preserves `restrict` on nested pointer types. Compiler alias assumptions still come from verified exclusive borrows.
- `struct Tag;` and `union Tag;` declare incomplete record tags. A file-scope struct can be completed by a later definition. A block-scope declaration introduces an opaque tag in that block and can shadow an outer tag. Opaque records can be named through borrowed pointers. Operations requiring their layout, such as member access, storage by value, array elements, `sizeof`, and arena allocation, require a complete definition. Untagged union definitions remain forbidden by the safety policy.
- Variable-length arrays remain prohibited by the safety policy.

### Q3 — Preprocessor & System Headers

The [GD37 argument relation](verification/gd37/argument.md) distinguishes an occurrence from the current slot holding its value. A suspended read loan must rejoin on the same live event. Disposing of the backing additionally requires last use, complete authority and absence of retained interiors. These verification rules leave original production payload validity open.

The [GD35 vector relation](verification/gd35/correspondence.md) distinguishes a live descriptor from its current backing and the initialized sequence. A copied descriptor carries only the permissions transferred by its caller. Observation of a length field and safe retirement of a backing are separate judgments. The [paste rule](verification/gd35/operands.md) requires a compacted left occurrence and an untouched right occurrence in the same active heap, with current permissions and spelling histories.

The [GD33 expansion contract](verification/gd33/rules.md) requires an ordered output prefix, distinct occurrences, current storage and surviving references at each rescan. Returning failure can leave committed tokens in a marked argument cache. Only a successful expansion authorizes later selection. These are verification obligations for the existing implementation. The general recursive caller proof remains open.

The [GD34 cleanup contract](verification/gd34/rules.md) requires every use to follow its occurrence producer. Reuse of an interned key does not establish that occurrence. A surviving token must retain its authorized spelling and hide history through each intervening write, relocation and free. The checker must account for all future references, including interior aliases. Coverage of an observed graph alone leaves the general production correspondence open.

The [GD31 verification contract](verification/gd31/rules.md) requires a paste to consume initialized operands, preserve the unread suffix and retain valid spellings and hide histories through rescan. Replacement of a backing allocation invalidates its old views even when its address is reused. A mutable symbol table may change representation while preserving earlier symbol meanings. The [caller ledger](verification/gd31/obligations.tsv) identifies the remaining proof obligations for private bindgen.

- Standalone C23 preprocessor (`src/front/pp.c`) for Safe C23 sources, our `stdlib/`, and curated annotated libc shim headers.
- Function-like macros support nested arguments, rescanning, `#` stringification, `##` token pasting, and variadic `__VA_ARGS__` and `__VA_OPT__`. Macro invocations may span source lines and can supply expressions to `#if` and `#elif` or names to `#include`. The frontend verifies the expanded tokens before either backend runs.
- A character literal in `#if`, `#elif` or `#embed limit(...)` has the value it has in code. `'\x80'` to `'\xff'` are negative where `char` is signed, which is every target but `aarch64-linux-gnu`.
- A quoted `#include` looks beside the file that names it first, which for a source path without a slash is the working directory. Then come the package's own include directories, the `-I` directories and the name as it is. The headers `stdint.h`, `stddef.h`, `stdbool.h`, `stdlib.h`, `stdio.h`, `string.h`, `stdckdint.h`, `assert.h` and `limits.h` are built in. A quoted one yields only to a file of that name beside the including file, and `<...>` always means the built-in one. `safec23.h` is always built in. A directory is not a header.
- `#include <stdint.h>`, or `safec23.h`, which includes it, defines `INT8/16/32/64_MIN` and `_MAX`, `UINT8/16/32/64_MAX`, `SIZE_MAX`, `PTRDIFF_MIN` and `PTRDIFF_MAX` for both backends. Each has the type C23 gives it on the target after integer promotion, so `INT64_MAX` is `long` on Linux and `long long` on Windows and macOS. The minimums of `int` width and wider are written as `(-MAX - 1)`, because the literal `9223372036854775808` has no signed type. That expression does not overflow, so `--trap-overflow` accepts it. They can be used in `#if`, `static_assert`, enumerators, case labels and static initializers. A program that defined one of these names first keeps its own definition. `<limits.h>` and `<stddef.h>` do not define them.
  - External header processing belongs to `sc-bindgen`. Build include paths apply to the Safe C23 frontend. The C backend uses the compiler's runtime headers and standard library headers.

### Q4 — Dual-Backend Architecture (Backend A C23 + Backend B Native Cross-Compiler)
- **Backend A (Optimizing C23 Emitter)** supports `verify-filc` differential verification and portability.
  - Emits `restrict` on exclusive mutable borrows (never on interior-mutable types; see Q7), `__attribute__((nonnull))` / `T p[static 1]` on non-null parameters, and `__builtin_assume(cond)` strictly for proven side-effect-free MIR facts.
- **Backend B (Native From-Scratch Backend & Built-in Cross-Linkers)** replaces LLVM IR emission in M4 (see Q16–Q22).
- **Direct LLVM IR `.ll` emitter: SUPERSEDED / DROPPED (M5 decision).** The originally planned direct `.ll` emitter will not be built. The zero-LLVM native Backend B covers zero-dependency cross-compilation, and Backend A (`--emit-c23` into Clang/GCC `-O3`) already delivers peak LLVM optimization. A third backend would add maintenance cost with no unique capability.

### Q5 — Hierarchical Ownership & Deterministic Drop Glue
1. **Value Destructors vs. Opaque Handle Destructors:**
   - `[[sc::drop(fn)]]` on a struct/type runs `fn(p)` to clean up `*p` and then frees `p` when dropping `T *_Owned`.
   - `[[sc::drop_ptr(fn)]]` (e.g., `FILE *_Owned` → `fclose(p)`) runs `fn(p)` to consume the handle directly with **no** `free(p)`.
2. **Recursive Field Drop:** Structs without a custom destructor automatically receive compiler-generated recursive field-by-field drop glue (in reverse declaration order) if any field is `_Owned` or droppable. Implemented after v18.0.0 ([ADR 0001](adr/0001-recursive-drop-glue.md)):
   - A custom destructor takes over all cleanup: only it runs, and the compiler drops none of its fields. Its owned fields must therefore be `_Nullable` owned pointers or owned slices (`SC0238`), released with `_Take`.
   - Dropping a `T *_Owned` drops `*p` first (destructor or glue), then frees `p`, except under a handle destructor, which releases the memory itself. An owned slice drops its elements from `len - 1` down to `0`, then frees its buffer. Every release sits behind a null check, so a slot `_Take` emptied is skipped.
   - A tagged union drops only its active variant.
   - Moving an owned field out of a named owner or moving an owned array element is rejected (`SC0306`). A field can move out of a temporary struct with compiler-generated drop glue, such as a call result or compound literal. At the end of the full expression, the compiler drops the remaining fields in reverse declaration order. Bind the temporary to a name before using `_Take` on one of its fields. A field governed by a custom destructor requires a named owner and `_Take`. Fixed arrays drop elements in reverse index order, including within nested arrays and struct fields. [ADR 0001](adr/0001-recursive-drop-glue.md) · [ADR 0006](adr/0006-owned-fixed-arrays.md)
   - Native code (Backend B) has no `free`. Its glue calls every value and handle destructor it reaches and releases no heap memory.
3. **Default Heap Deallocator:** Plain `T *_Owned` pointers default to `SC_FREE_SIZED(p, sizeof(T))`, a portability shim macro that calls C23 `free_sized(p, size)` where exported (verified present in Fil-C glibc 2.43 as `pizlonated_free_sized`) and falls back to `free(p)` otherwise.
4. **Ad-hoc Cleanup:** `defer { ... }` integrates into the same MIR scope-exit drop-edge mechanism.
5. **`_Take(place)`:** Atomically moves an `_Owned` pointer out of a `_Nullable` struct field or slot, replacing it with `nullptr`. The place must be `_Nullable` (`SC0237`).
6. **Owners and borrows never convert implicitly**, in either direction (`SC0214`), wherever a value fills a slot: a variable initializer, an assignment, a call argument, a brace-initializer item and a return value.
   - A borrow into an `_Owned` pointer or slice would free memory the pointer does not own, a stack slot or another owner's.
   - An `_Owned` value into a borrow would hand the only reference to a slot that nothing drops, so the value leaks. To lend it, borrow it explicitly: `&*p` for a pointer, `s[0..s.len]` for a slice. The owner keeps the value and drops it at scope exit, and the borrow checker tracks the explicit borrow like any other (Q6).

### Q6 — MIR Place Model, Evaluation Order & Polonius Borrow Checking
- **Field-Level Path Splitting:** Disjoint struct fields (`s.a` vs. `s.b`) are tracked as independent MIR places.
- **Coarse Slice/Array Elements:** `slice[*]` / `arr[*]` is treated as a single place; splitting mutable slices uses safe stdlib helpers (`sc_split_at_mut`).
- **Implicit Reborrowing:** Passing a mutable borrow `T *` to a callee reborrows it for the call duration without consuming the caller's borrow.
- **Call arguments.** A mutable borrow must be exclusive at the call. This includes passing a record together with a slice of it, passing copies of a pointer and passing overlapping references reached through fields. The checker accounts for the effects of evaluating later arguments on earlier ones.
- **Explicit Borrows of Owners:** an `_Owned` value is never reborrowed implicitly (Q5 item 6). An explicit borrow `&*p` of an owner is tracked like any borrow: consuming, moving or overwriting `p` while it lives is `SC0401`, and returning it, since `p` is dropped at return, is `SC0402`.
- **Strict Left-to-Right Evaluation Order:** Function arguments and sub-expressions with side effects evaluate strictly left-to-right in Safe C23 (eliminating C's unspecified evaluation order). This includes a function pointer before its arguments and the base of a subscript before its index. An assignment evaluates its value and then its target, so that the value cannot invalidate the target's address ([ADR 0002](adr/0002-drop-on-overwrite.md)). A target with side effects of its own, as in `a[i++] = f()`, is evaluated first.
- **Temporaries end with their full expression:** An owned value that a call, compound literal, `?:` or `_Take` creates and nothing takes over is dropped where the full expression ends, in reverse order of creation. A borrow of it must end there too ([ADR 0008](adr/0008-temporaries-end-with-their-full-expression.md)).
- **Two-Phase Borrows:** MIR call lowering separates borrow reservation from activation so patterns like `vec_push(&v, vec_len(&v))` work cleanly.

### Q7 — Lexical Arena Regions (`arena A`) & Interior Mutability
- `arena A { ... }` allocates objects tied to lexical region `'A`. An exit from the region frees every backing chunk in O(number of chunks), independent of the object count.
- **Strict AXM Inside Arenas:** `const T *'A` aliases freely; `T *'A` still obeys Aliasing XOR Mutability.
- Cyclic mutable graphs use arena index/handles or single-threaded `Cell<T>` interior mutability (for `Copy` payloads).
- **Critical Codegen Soundness Rule:** `Cell` (and any struct transitively containing a `Cell`) is marked **interior-mutable** in the type system. Codegen **must never** emit `restrict` or `noalias` on pointers into an interior-mutable type.

### Q8 — Checked source and foreign boundaries
- Every translation unit goes through the same checks. `__unsafe` is a reserved keyword that the parser rejects after macro expansion (`SC0241`).
- Both backends accept checked Safe C23 source modules. `--link-obj` is disabled (`SC0008`). Foreign annotations only document interfaces. The compiler and its runtime are the trusted implementation boundary.
- Rejected operations include
  - Raw pointer arithmetic (`p + k`, `p++`, `p - q`) and unchecked pointer casts
  - Dereferencing nullable/raw pointers without flow-sensitive narrowing
  - Calling unchecked foreign functions or casting to a function pointer
  - Reading/writing untagged C `union`s
  - Accessing unsynchronized mutable `static`/global variables
  - `setjmp` / `longjmp`, C variadics (`...` / `va_list`), VLAs, `alloca`, inline `asm`
  - Non-reentrant/unsafe libc functions (`gets`, `strcpy`, `strcat`, `sprintf`, `strtok`, `rand`, `localtime`, `strerror`, `tmpnam`)

### Q9 — Structured `goto` and `switch`
- A `goto` runs drop glue and `defer` blocks in the scopes it exits. A jump may target the current block or an enclosing scope. It cannot enter a sibling block, nested block or arena, or skip or repeat an owned variable's declaration in a scope that survives the jump (`SC0221`). The rule protects the variable and its implicit drop flag.
- **`switch`:** Structured only—`case`/`default` labels only at the top level of the `switch` body; explicit `[[fallthrough]];` required for non-empty fallthrough.

### Q10 — Slices (`T[_Slice]`) & `counted_by` / `sized_by` Invariants
- **Orthogonal Slice Qualifiers:** `const T[_Slice]`, `T[_Slice]`, `T[_Slice] _Owned`. The `const` before `T` is that of the elements. The slots of `const T[_Slice] a[N]` can be assigned, and so can a record that holds them, as for `const T *a[N]`. A static or global array of slices is `const` in its slots too.
- **Owned Slice Base Integrity:** Re-slicing cannot overwrite the base pointer of a `T[_Slice] _Owned`; borrowing sub-slices `s[lo..hi]` yields non-owning slices.
- **Open-ended sub-slices:** `s[lo..]`, `s[..hi]` and `s[..]` mean `s[lo..s.len]`, `s[0..hi]` and `s[0..s.len]`, also for a fixed array. `s` is evaluated once. Bounds, `const` and lifetime rules are those of `s[lo..hi]`: `lo > s.len` is an error where both are known (`SC0601`) and traps otherwise.
- **Equal lengths:** Where `a.len == b.len` is known from a condition or an early exit, bounds proven for `a` also hold for `b`, and the reverse. Assigning to `a` or `b` ends this.
- **String literals as byte slices:** A string literal is a `const uint8_t[_Slice]` where one is expected: initializing or assigning a variable, field or array element, passing an argument, returning, and as an arm of `?:` beside a byte slice. `sc_bytes("...")` gives the same value where nothing else sets the type, as in `sc_bytes("abc").len`. A program that declares its own `sc_bytes` keeps it.
  - The slice covers the decoded bytes without the terminating NUL: `""` has length 0 and a valid pointer, and `"a\0b"` has length 3. Each `\x` escape must fit a byte, and octal escapes other than `\0` are rejected (`SC0214`).
  - The bytes are read-only and static, so the slice may be returned or stored anywhere. It never converts to a mutable or `_Owned` slice (`SC0214`), its elements cannot be assigned (`SC0229`), and indexing and sub-slicing are bounds-checked as usual.
  - Elsewhere a string literal is still a `const char *`, as for `sc_print("...")`. A slice with static storage cannot be initialized from a literal.
- **Program arguments as byte slices:** In a `main` with checked `argv` access, `argv[i]` is a `const uint8_t[_Slice]` in the same places as a string literal, and `sc_bytes(argv[i])` gives the same value elsewhere. `i` is checked against `argc` and traps if it is out of range.
  - The slice covers the argument's bytes without the terminating NUL and copies nothing. An empty argument has length 0.
  - The bytes are read-only and live as long as the program, so the slice may be passed, returned or stored anywhere a literal's may.
  - Only `argv[i]` itself converts. A `const char *` copy of it stays a string.
- **Symmetric `counted_by` / `sized_by` lock.** Replace the pointer and its count or size together.

### Q11 — Lifetime Elision & Safe Function Pointers
- **3-Rule Lifetime Elision** + `_Noescape` + `_Static`.
- **Higher-Ranked Safe Function Pointers** by default (`for<'a>`), with unchecked function-pointer casts banned in safe mode.

### Q12 — C-ABI Transparent Tagged Unions (`tagged_by` / `when`)
- Direct tag-field writes (`u.tag = ...`) are forbidden in safe mode; variant switches require atomic whole-value assignment (emitting a switch-drop of the old active variant).
- **No Partial Moves Out of Tagged Unions:** `_Take` or partial moves out of an active payload are forbidden unless the entire tagged union `u` is consumed or atomically replaced in the same operation.

### Q13 — Arithmetic, Conversions, and `sc_bit_cast` (Zero UB)
- Integer arithmetic follows C23 exactly in every backend: integer promotion (`bool`, `char`, 8/16-bit types and bitfields narrower than `int` promote to `int`), the usual arithmetic conversions (`u16 * u16` is `int`; `int < unsigned` compares unsigned; `int64_t < uint32_t` compares signed), literal types by value, radix and suffix (6.4.4.1), and per-target plain `char` signedness (unsigned on AArch64 Linux). A bitfield declared with a type wider than 32 bits has its declared type (Clang's rule; Backend A casts such reads so GCC agrees). *(M5c: native Backend B had drifted from all of these; fixed in v5.2.0.)*
- Signed overflow is two's-complement wrapping by default (`-fwrapv` in Backend A, native wrapping instructions in Backend B, with 32-bit results re-wrapped to 32 bits), plus `<stdckdint.h>` and `--trap-overflow`.
- `--trap-overflow`: `+ - *`, `op=`, `++`/`--` and unary `-` trap when the signed result of the promoted type does not fit; unsigned arithmetic still wraps. Backend A emits explicit `SC_OVF_ADD`/`SUB`/`MUL` calls (`__builtin_*_overflow`, which accept the bit-precise operands that C23 `ckd_*` rejects) instead of relying on `-ftrapv`, which GCC skips for some multiplications at `-O2`.
- Trap on division/modulo by zero, signed `MIN / -1` (`MIN % -1`) at the promoted width, and out-of-range shift counts (`shift < 0` or `shift >= ` the promoted left operand's width), in binary and compound forms. Float division by zero does not trap (IEEE-754 result).
- Reject implicit sign-changing/narrowing slice/array indices unless VRP proves non-negativity and range.
- Safe `sc_bit_cast(To, from)` restricted strictly to equal-size, zero-padding, all-bit-patterns-valid plain numeric/byte types (verified via `TargetInfo` + `layout.c`).

### Q14 — Concurrency (`Send` + `Sync`) & Global State
- Structurally auto-derive **both** `Send` and `Sync` (`Cell<T>` is `Send` when `T: Send` and never `Sync`; `_Atomic T` and mutex-guarded wrappers are `Sync`).
- A `const` global requires `Sync`. An ordinary mutable global requires `_Atomic T`, `[[sc::guarded_by(mtx)]]` or `thread_local`. A global `ScMutex` is itself a synchronization primitive.
- Initialize a mutex in place with `{}` or use static zero initialization. A mutex or an aggregate containing one cannot be copied, moved, overwritten, passed by value or declared `thread_local`.
- A `ScMutex *` is a shared borrow. Manual `sc_mutex_lock` and `sc_mutex_unlock` take the address of a named mutex or mutex member. A helper with a pointer can use `sc_lock_acquire(p)`. The resulting guard borrows the mutex until release or drop. A reference to guarded data requires the lock for as long as that reference is used.
- A scoped thread retains its borrows until the scope ends. During that time the caller must respect exclusive access even through copies of the argument or its fields. See [ADR 0010](adr/0010-mutexes-and-borrows.md).

---

## 3. Native From-Scratch Cross-Compilation Architecture (Design Tree Q16–Q22)

### Q16 — `TargetInfo` From Day 1 (M1.5 Onward)
- Never hardcode host `sizeof()` or ABI assumptions in `typeck`, `constexpr`, `sc_bit_cast`, or `vrp`.
- `SC_PRIM_LONG`/`SC_PRIM_ULONG` are distinct from `SC_PRIM_LLONG`/`SC_PRIM_ULLONG`.
- `src/common/target.h` provides `ScTargetInfo` from `src/common/target.sc` (stage 0 uses `target.c`), selected via `--target=<triple>`:

| Target Triple | Data Model | `long` | `wchar_t` | `char` Signed | Calling Conv | Page Size | Format | PIE |
|---|---|---:|---:|---|---|---:|---|---|
| `x86_64-linux-gnu` | LP64 | 8 | 4 | signed | SysV AMD64 | 4 KB | ELF64 | optional |
| `aarch64-linux-gnu` | LP64 | 8 | 4 | **unsigned** | AAPCS64 | 4 KB | ELF64 | optional |
| `x86_64-windows-msvc` | **LLP64** | **4** | **2** | signed | Win64 (+32B shadow) | 4 KB | PE32+ | optional |
| `aarch64-macos` | LP64 | 8 | 4 | signed | Apple AAPCS64 | **16 KB** | Mach-O 64 | **mandatory** |
| `x86_64-macos` | LP64 | 8 | 4 | signed | SysV AMD64 | 4 KB | Mach-O 64 | **mandatory** |

- OS primitives (`sync.h`, `arena.h`) in `stdlib/` are isolated behind thin `_WIN32` / `__APPLE__` / `__linux__` shims.

### Q17 — Target-Driven Struct Layout Engine (`src/sema/layout.c`)
- Computes target-specific `size`, `align`, field byte offsets, and `has_padding`. Supported `[[sc::packed]]` definitions have one-byte record and effective member alignment. Both backends preserve the resulting offsets and stride. The frontend rejects unsupported packed member representations and borrows that would require stronger alignment. C23 bitfield layout follows the selected Itanium/SysV, AAPCS64, Apple arm64 or Microsoft x64 allocation rules. [Packed representation and qualification](PACKED_LAYOUT.md)
- `has_padding` checks **interior alignment gaps**, **trailing tail padding**, AND **recursive field padding**, making `sc_bit_cast` soundness airtight across all 5 targets.

### Q18 — M4a/M4b SSA LIR, Direct Encoders & Calling-Convention Staging
- **M4a (`src/backend/lir.c`, `opt.c`, `regalloc.c`):** Lower MIR to compact QBE-style SSA-CFG LIR with SCCP, DCE, copy elimination, stack-slot registerization, and loop-aware linear-scan register allocation with hinting (retaining MIR `noalias`/`nonnull` facts).
- **M4b (`enc_x86_64.c`, `enc_aarch64.c`):** Emit raw machine-code bytes and internal relocations directly into section buffers (zero external assembler).
  - **M4b.1:** Scalars, pointers, and slices—explicitly following **Win64 hidden-pointer (`sret`) lowering** for 16-byte `{ptr, len}` slices on `x86_64-windows-msvc` (any struct >8 bytes in Win64 C ABI uses hidden pointer), and 2-register pairs on SysV AMD64 / AAPCS64.
  - **M4b.2:** Full C ABI struct-by-value classification (SysV eightbyte `INTEGER`/`SSE` splitting, Win64 >8B hidden pointer, AAPCS64 HFA/16B register pairs) verified differentially against host `clang`/`gcc`. **Status:** DONE in v5.0.0 as **M5a** (v3.3.0 had only a private 16-byte-or-less convention).

### Q19 — M4c Whole-Program Direct Cross-Linking
- `link_elf.c`, `link_pe.c`, and `link_macho.c` compile one or more Safe C23 translation units directly into runnable executables with built-in OS dynamic import tables (no `.o`/`.a` object reader needed in M4c; arbitrary static C archive linking uses Backend A `--emit-c23`).

### Q20 — Mach-O 64-Bit Linker (`src/backend/link_macho.c`)
- Emits **`LC_DYLD_CHAINED_FIXUPS`**, **`LC_DYLD_EXPORTS_TRIE`**, `__PAGEZERO` (4 GB), `__TEXT`, and `__LINKEDIT`. Used runtime symbols bind to `/usr/lib/libSystem.B.dylib` at ordinal 1 through deterministic pointer slots in `__DATA`. [ADR 0005](adr/0005-macho-runtime-and-argv.md)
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
4. **`aarch64-macos` / `x86_64-macos`:** `llvm-readobj` Mach-O segment and fixup validation and independent SHA-256 verification on Linux. The macOS smoke verifies signatures and dSYMs, checks bounds traps, and executes all four shipping CLIs. [macOS smoke run #1](https://github.com/Slighting4275/MemSafeC/actions/runs/48919087247)

---

## 4. Execution Roadmap (M0 to M15)

### 4.1 Completed Milestones (v0.1.0 to v0.4.0)

| Milestone | Status | Release |
|---|---|---|
| M0 Bootstrap | DONE | v0.1.0 |
| M1 Core Vertical Slice | DONE | v0.1.0 |
| M1.5 TargetInfo & Layout Retrofit | DONE | v0.1.5 |
| M2 Full Safe Data & Regions | DONE | v0.2.0 |
| M3 VRP, Concurrency, Full C23 & Tooling | DONE | v0.3.0 |
| M4a SSA LIR & Optimizer | DONE | v0.4.0 |
| M4b Direct Encoders & ABIs | DONE (M4b.2 completed by M5a in v5.0.0) | v0.4.0, v5.0.0 |
| M4c Three Concrete Cross-Linkers | DONE | v0.4.0 |

- **M0 (Bootstrap):** Fil-C smoke/OOB verification, `Makefile`, `src/common/`, `include/safec23.h`, CLI skeleton.
- **M1 (Core Vertical Slice):** Lexer, standalone C23 PP, parser, typeck, MIR lowering, `moveck`, Polonius `borrowck`, `flowck`, checked arrays & `T[_Slice]` bounds, C23 emitter (`restrict`, drop glue, bounds traps), pass/fail/Fil-C tests.
- **M1.5 (TargetInfo & Layout Retrofit):** `src/common/target.h/.c`, `--target=<triple>`, distinct `long`/`long long` prims, `src/sema/layout.h/.c` (interior + tail + recursive `has_padding`), target-aware `sc_bit_cast` tests.
- **M2 (Full Safe Data & Regions):** Explicit lifetimes `'a` / `struct S<'a>`, lexical `arena A` + handles + `Cell` (with no-`restrict` tainting), tagged unions (`tagged_by`/`when`), `counted_by`/`sized_by`, `defer`, `[[sc::drop]]`/`[[sc::drop_ptr]]`, `stdlib/` (`slice.h`, `vec.h`, `str.h`, `arena.h` with OS shims).
- **M3 (VRP, Concurrency, Full C23 & Tooling):** Interval/symbolic VRP bounds-check eliminator, `threadck` and `lockck` (`Send`/`Sync`, `guarded_by`, `requires_lock`, `sync.h`), remaining C23 features (`typeof`, `auto`, `constexpr`, `_BitInt`, `#embed`, `<stdckdint.h>`), `sc-bindgen`, `make fuzz`, benchmarks.
- **M4a (SSA LIR & Optimizer):** `src/backend/lir.c`, `opt.c`, `regalloc.c`.
- **M4b (Direct Encoders & ABIs):** `enc_x86_64.c`, `enc_aarch64.c` (M4b.1 scalars/pointers/slices + Win64 `sret` + `__chkstk`; M4b.2 full struct-by-value ABI classification).
- **M4c (Three Concrete Cross-Linkers):** `link_elf.c` (dynamic `libc.so.6` + `--static-syscall`), `link_pe.c` (`.idata` + `.pdata`/`.xdata` + `mainCRTStartup`), `link_macho.c` (`LC_DYLD_CHAINED_FIXUPS` + SHA-256 `LC_CODE_SIGNATURE`), verified via the 4-tier matrix.

### 4.2 Post-Roadmap Additions (v0.5.0 to v4.7.0, unplanned)

These releases were not in the M0 to M4c roadmap. They extend native Backend B toward parity with Backend A and add zero-libc built-ins. **M5c (v5.2.0) audited all of them; the per-item verdicts are in 4.3 under M5c.**

- **Native code generation & optimizer:** full native slices/structs/`switch` (v0.5.0); loop-aware linear-scan register allocation on x86-64 (`rbx`, `r12..r15`) and AArch64 (`x19..x26`), peepholes and copy propagation (v0.6.0, v0.7.0); multi-TU whole-program compilation (v0.6.0); constant-branch folding and CFG unreachable-block pruning (v1.6.0, v2.4.0); shift-scaled indexing (v2.5.0); expanded unary/div/bit constant folding and identity peepholes (v4.5.0).
- **Native language coverage:** IEEE-754 `double` on SSE2 and ARMv8-A FP (v0.9.0); short-circuit `&&`/`||`, LIFO `defer`, `enum` and `constexpr` globals (v1.2.0); compound assignment, `~`, structured `goto` (v1.4.0); `sizeof` and `mmap`-backed `arena A` (v1.5.0); unsigned arithmetic, zero-extending loads, `_Take` (v1.7.0); `--trap-overflow` (v1.8.0); `do`/`while` and `?:` (v1.9.0); first-class `T[_Slice]` parameters, returns and re-assignment (v2.0.0 to v2.2.0); struct copy (v2.2.0); tagged-union overlay layout and `{}` zero-init (v2.3.0); stack-passed arguments beyond register limits (v2.7.0); `<stdckdint.h>` (v2.8.0); safe function pointers and indirect calls (v3.0.0); by-value structs of 16 bytes or less (v3.3.0); `main(argc, argv)` CRT (v3.6.0); W^X `.data` globals on ELF, PE32+ and Mach-O (v4.0.0, v4.1.0); `static` locals and `const` array propagation (v4.2.0).
- **Cross-target linking:** `.rodata` string literals in ELF, PE32+ `.rdata` and Mach-O `__cstring` (v0.8.0, v1.1.0).
- **Zero-libc built-ins (syscalls):** `sc_write_stdout`/`sc_write_stderr`/`sc_read_stdin` (v0.8.0, v1.6.0); `sc_alloc_pages`/`sc_free_pages` (v1.3.0); `sc_exit` (v2.4.0); `sc_clock_ns` (v2.6.0); `sc_open_read`/`sc_open_write`/`sc_read_fd`/`sc_write_fd`/`sc_close_fd` (v3.4.0); `sc_getpid`/`sc_getrandom`/`sc_sleep_ms` (v3.9.0); `sc_rename`/`sc_unlink` (v4.6.0).
- **Zero-libc built-ins (compute & formatting):** `sc_strlen`/`sc_print` (v2.9.0); `sc_print_i64`/`sc_print_u64` (v3.1.0); `sc_memcpy`/`sc_memset`/`sc_memcmp` (v3.2.0); `sc_clz64`/`sc_ctz64`/`sc_popcount64`/`sc_bswap64` (v3.5.0); `sc_sqrt`/`sc_fabs` (v3.7.0); `sc_str_eq`/`sc_parse_i64` (v3.8.0); `sc_print_hex64`/`sc_print_f64` (v4.3.0); `sc_rotl64`/`sc_rotr64`/`sc_fnv1a64` (v4.4.0); `sc_min_i64`/`sc_max_i64`/`sc_clamp_i64`/`sc_abs_i64` (v4.7.0).
- **Note on version numbers:** v1.0.0 was labeled "Production Release" before M4b.2, bitfields, or any audit of the built-ins above. M5 treats the codebase as pre-hardening regardless of the version number.

### 4.3 M5: Hardening, ABI Completion & Drift Audit (COMPLETE)

**Decision:** the direct LLVM IR `.ll` emitter is **Superseded / Dropped** (see Q4). M5 contains no third backend.

- **M5a: Full Struct-by-Value ABI (completes M4b.2).**
  - Remove the 16-byte limit on native by-value struct parameters and return values.
  - **SysV AMD64:** eightbyte classification into `INTEGER` / `SSE` (including mixed structs split across GPR and XMM), `MEMORY` class passed on the stack, and `sret` hidden pointer (returned in `rax`) for `MEMORY` returns.
  - **Win64:** structs of exactly 1, 2, 4 or 8 bytes in a register; all other sizes passed by hidden pointer to a caller-owned copy, and returned via `sret` (returned in `rax`).
  - **AAPCS64 / Apple AAPCS64:** Homogeneous Floating-point Aggregates (HFA, up to 4 `float`/`double` members) in `v0..v7`; composites of 16 bytes or less in GPR pairs; larger composites passed indirectly by pointer to a caller copy, returned via `x8` indirect result register.
  - **Verification:** differential call tests in both directions (Safe C23 native caller with host Clang/GCC callee, and the reverse) on `x86_64-linux-gnu`, `aarch64-linux-gnu` under `qemu-aarch64`, and `x86_64-windows-msvc` under `wine`, covering sizes 1 to 64 bytes, odd sizes, all-float, all-double, mixed and nested structs, plus `--verify-filc`.
  - **Status: DONE (v5.0.0).** Classifier in `src/backend/abi.c`; LIR carries per-argument/return `ScLirAbiLoc` placements; both encoders emit the real C calling conventions (SysV `al` vector count, Win64 32-byte shadow space, AAPCS64 NSRN/NGRN exhaustion rules). `float` is now a true 32-bit value in memory and registers. `--link-obj=<file>` merges freestanding ELF64 (x86-64, AArch64) and COFF AMD64 objects into the native image; unresolved calls are now a hard error (`SC0805`). Gate: `tests/run_m5a_abi_tests.c` (34 shapes x 5 call directions, against Clang and GCC on x86-64 Linux, Clang under `qemu-aarch64` and under `wine`, plus `--verify-filc`), with a mutation check proving the harness detects a wrong field.
  - **Known limitations (tracked):** Apple AAPCS64 stack packing is implemented but cannot be executed here, and `--link-obj` does not read Mach-O objects; Win64 variadic FP-to-GPR duplication is not implemented; foreign objects may contain only read-only sections (no `.data`/`.bss`/TLS); `(float)` casts keep excess precision until the value is stored.
- **M5b: C23 Bitfields.**
  - **Layout (`src/sema/layout.c`):** target-accurate bitfield allocation per `TargetInfo`: SysV and AAPCS64 storage-unit packing (bitfields may share units across declared types; zero-width bitfields force alignment), and Win64/MSVC rules (a new storage unit when the declared type changes; zero-width bitfields only matter after a non-zero bitfield). `has_padding` accounts for unused bits.
  - **Lowering (MIR, LIR, native encoders, `--emit-c23`):** read via load + shift + mask, with sign-extension for signed bitfields; write via read-modify-write with masking. `_BitInt` and `bool` bitfields supported per C23.
  - **Safe-mode rules:** taking the address of a bitfield is rejected; `sc_bit_cast` is forbidden on any struct that (transitively) contains a bitfield; borrows of a bitfield member borrow the whole containing storage unit.
  - **Verification:** layout (`offsetof` of neighbours, `sizeof`, bit patterns via `--emit-c23` round trips) compared against host Clang/GCC for each target triple, plus native read/write tests on x86-64, `qemu-aarch64`, `wine`, and `--verify-filc`.
  - **Status: DONE (v5.1.0).**
    - **Layout:** Itanium/SysV x86-64 and AAPCS64 allocation (a bitfield moves to the next `T`-aligned unit only when it would straddle one; on AArch64 Linux unnamed and zero-width bitfields raise record alignment, while x86-64 and Apple arm64 ignore them) and Microsoft x64 allocation (a unit is reused only when the previous field was a non-zero bitfield whose declared type has the *same size* and enough bits remain, so `int : 5` and `long : 5` share a unit on Win64; a zero-width bitfield matters only after a non-zero bitfield and then raises record alignment). `safec23 check --dump-layouts` prints every record's size, alignment and bit offsets.
    - **Codegen:** native LIR reads and writes exactly the bytes a bitfield's bits occupy, using 4/2/1-byte pieces plus shift, mask and sign-extension. Bitfield storage never shares bytes with non-bitfield members, so a read-modify-write cannot touch them. Assignment, compound assignment, `++`/`--`, runtime and static initializers (positional initializers skip unnamed bitfields), and the by-value ABI classifier (non-zero bitfields are INTEGER data and disqualify an HFA; unnamed ones are skipped as Clang does) are all bitfield-aware. `--emit-c23` emits `T name : N;`.
    - **Safety:** because `&s.bf` is rejected (`SC0224`, in safe and `__unsafe` code alike, as in ISO C), no borrow of a bitfield can exist, so the "borrow the containing unit" rule reduces to that rejection plus the non-overlap guarantee above. Bitfield records are never `sc_bit_cast`-valid. Invalid declarations (`SC0223`): width negative, non-constant or wider than the type, a named zero-width bitfield, a non-integer, pointer or owned type, or a bitfield in a union, a tagged union or an `[[sc::packed]]` record (packed bitfields are not supported).
    - **Gate:** `tests/run_m5b_bitfield_tests.c` covers 30 records. Layouts match `clang -fdump-record-layouts-simple` on all five triples. 27 of the records also run a 7-step native/C exchange: fill, read, byte-exact comparison, by-value argument, by-value return, `sizeof`, and callback. That exchange passes against Clang and GCC on x86-64 Linux, under `qemu-aarch64`, under `wine`, and under `--verify-filc`. The gate also has 10 negative tests. A mutation that breaks the MSVC same-size rule is caught by both the layout diff and the `wine` run.
    - **Known limitations:** char bitfields are layout-tested only (their signedness differs per target). *(The earlier limitation on integer promotion of narrow bitfields was fixed by M5c in v5.2.0.)*
- **M5c: v0.5.0 to v4.7.0 Drift & Soundness Audit.**
  - Review every addition listed in 4.2. For each one, record a verdict in this spec: **Keep** (documented, with its safety argument), **Gate** (moved behind `__unsafe`), or **Remove**.
  - Every Keep item must pass Polonius `borrowck`, VRP bounds reasoning and `--verify-filc` with no soundness holes, and must have at least one negative test that proves misuse is rejected.
  - Priority review targets: raw-pointer and fd built-ins (`sc_memcpy`/`sc_memset`/`sc_memcmp`, `sc_read_fd`/`sc_write_fd`, `sc_strlen`, `sc_str_eq`), page allocation (`sc_alloc_pages`/`sc_free_pages` use-after-free and double-free), `sc_exit` and `defer`/drop interaction, mutable globals and `static` locals versus `threadck`, safe function pointers versus lifetimes, and `--trap-overflow` semantics in every backend.
  - **Status: DONE (v5.2.0).** Nothing is Removed. Two families moved behind proofs or `__unsafe`, and every item has a negative test in `tests/run_m5c_audit_tests.c`.

    | 4.2 item | Verdict | Safety argument | Rejected misuse (diagnostic) |
    |---|---|---|---|
    | `sc_memcpy`, `sc_memset`, `sc_memcmp`, `sc_fnv1a64`, `sc_getrandom`, `sc_read_stdin`, `sc_write_stdout`, `sc_write_stderr`, `sc_read_fd`, `sc_write_fd` | **Keep, with an extent proof** | The compiler must prove that the requested count fits the remaining extent of each pointer argument. It can prove some runtime counts and indices using range analysis and slice lengths. The checks for guarded byte-slice calls are described above. | Unproven extent or byte count (`SC0225`), overlapping copy (`SC0401`) |
    | `sc_strlen`, `sc_print`, `sc_str_eq`, `sc_parse_i64`, `sc_open_read`, `sc_open_write`, `sc_unlink`, `sc_rename` | **Keep, with string provenance** | M5c required a string literal or a non-`static` `const char *` local initialized from one, with no reassignment or address-taking. M7b also accepts checked CRT argument strings and preserves their provenance in qualifying locals. | `char` arrays without a terminator; a pointer reassigned or address-taken (`SC0225`) |
    | `sc_alloc_pages`, `sc_free_pages` | **Gate** (`__unsafe` only) | Page lifetimes, lengths and ownership cannot be tracked by the borrow checker; `arena A` is the safe allocator. | use-after-free, double free, wrong length, foreign pointer (`SC0225`) |
    | Calls to and addresses of foreign functions (no body in the program) | **Gate** | M5c required explicit `__unsafe` for the legacy FFI path. The current [library and FFI policy](#q8--checked-source-and-foreign-boundaries) rejects it. `[[sc::ffi_contract("...")]]` documents an interface. Automatic destructors require a checked Safe C23 function. | unannotated call, pointer argument, draft or asserted contract, `&foreign_fn`, foreign destructor (`SC0226`) |
    | `sc_exit` | Keep | Ends the process (`exit_group` natively, `exit()` in Backend A). `defer` blocks and drops do not run, so resources can leak, but no memory is touched afterwards. | gate run checks that a pending `defer` prints nothing and the exit code is kept |
    | `sc_open_*`, `sc_close_fd`, fd arguments | Keep | An fd is a plain integer that the kernel validates (`-EBADF`); fd confusion is not a memory-safety violation. | buffer rules above |
    | `sc_clock_ns`, `sc_getpid`, `sc_sleep_ms` | Keep | No memory operands. | n/a (pure syscalls) |
    | `sc_print_i64`, `sc_print_u64`, `sc_print_hex64` | Keep | Backend A uses bounded buffers (32/32/20 bytes for at most 20/20/18 characters). | n/a |
    | `sc_print_f64` | Keep, **rewritten** | Backend A wrote `snprintf`'s *untruncated* length from a 64-byte stack buffer, so printing 1e300 (308 characters) read 244 bytes past it. Fil-C caught it; a plain `cc` build leaked stack contents. Both backends now share one algorithm: `nan`; `[-]inf`; `[-]ovf` when the value times 10^6 reaches 2^63; otherwise fixed-point with 6 decimals. | edge golden on 4 backends |
    | `sc_sqrt`, `sc_fabs` | Keep, `sc_sqrt` **rewritten** | Backend A used a Newton loop: 0 for x < 0, NaN for +inf, up to 1 ulp off. It is now a libm-free, correctly rounded integer square root that matches `sqrtsd`/`fsqrt` bit for bit (12,000,014 inputs under cc and Fil-C, zero mismatches). | bit-exact golden on 4 backends |
    | `sc_clz64`, `sc_ctz64`, `sc_popcount64`, `sc_bswap64`, `sc_rotl64`, `sc_rotr64`, `sc_min_i64`, `sc_max_i64`, `sc_clamp_i64`, `sc_abs_i64` | Keep | Pure register operations. Documented edge semantics, identical on all backends: `clz`/`ctz(0) = 64`, rotation counts mod 64, `sc_abs_i64(MIN) = MIN`, and `sc_clamp_i64` with lo > hi returns hi. | edge golden |
    | `sc_parse_i64` | Keep | Overflow wraps modulo 2^64 identically in both backends (documented; not UB). Parsing stops at the first non-digit; leading spaces are not skipped. | edge golden |
    | Mutable globals, `static` locals | Keep | Ordinary mutable data requires `_Atomic`, `[[sc::guarded_by]]` or `thread_local`. A global mutex stays in place (Q14). | read, write, static local, fn pointer in a mutable global (`SC0207`) |
    | Safe function pointers | Keep | They point at code, which has static lifetime. Forged pointers come only from casts (`SC0203`); null calls are rejected (`SC0214`); foreign addresses need review (`SC0226`). | `SC0203`, `SC0214`, `SC0226` |
    | `--trap-overflow` | Keep, **fixed** | Native ignored `++`, `op=`, unary `-` and 32-bit overflow. GCC's `-ftrapv` missed `int32 * int32`. Both backends now apply Q13's rule; see the trap matrix. | 58 probes on 4 backends, with and without the flag |
    | Native codegen, optimizer and language coverage (v0.5.0 to v4.7.0) | Keep, **fixed** | The integer differential found native semantic drift, fixed by giving native a structural C type model (`LirCTy`) with canonical registers. Drifts fixed: integer casts kept high bits (`(uint8_t)300` was 300); 32-bit results were never re-wrapped (`UINT32_MAX + 1u` was 2^32); signedness came from "either operand unsigned" (`u8 < -1` was true; `u8 / -1` was 0); typeck's left-operand types were trusted for `+ - * / ~`; compound ops narrowed `y` first (`u8 x /= 256` divided by 0) and loaded `u32` sign-extended; `unsigned long long` counted as signed; plain `char` was signed on AArch64; narrow integer returns from C kept unspecified upper bits; narrow bitfields were not promoted. | integer differential, trap matrix, ABI boundary, `char` checks |
    | Integer literal typing (front end) | **Fixed** | Every unsuffixed literal was typed `int`, so `9223372036854775807` was an `int` and `0xFFFFFFFF` signed. Literals now follow C23 6.4.4.1. | trap matrix (`MIN / -1` probes) |
    | Backend A floating literals | **Fixed** | `%.17g` printed `1.0` as `1`, so `1.0 / 2` was integer division (0) and `-0.0` became `+0`. Literals now always carry `.0` or an exponent. | edge golden (`sqrt(-0.0)`) |
    | Backend A `sc_write_stdout` | **Fixed** | Buffered `fwrite` lost output on a trap and reordered it against `sc_write_fd(1, ...)`. The wrapper flushes on every call and returns a negative result if the flush fails, matching the native write error convention. | trap-mode differential and failed stdout checks |
    | Driver: backend C compile | **Fixed** | v5.1.0 built a shell string for `system()`, so `-o 'x;touch PWNED;x'` ran `touch`. It now uses `fork`/`execvp` with an argv array. The runtime root comes from `$SAFEC23_HOME`, the executable's directory (up to 3 parents, or `share/safec23`), or `.`, so `build` and `verify-filc` work outside the repo root. | hostile `-o`; build from another directory |
  - **Gate:** `tests/run_m5c_audit_tests.c`, part of `make test`, has six sections:
    1. 40 static verdict cases.
    2. 58 runtime trap probes on Backend A (`cc`), native x86-64, native AArch64 (`qemu-aarch64`) and `--verify-filc`, each with and without `--trap-overflow` (464 runs; every probe runs in both modes, because the flag can change how an expression is built even where the expected exit is the same).
    3. An integer-semantics differential: 8 generated programs x 120 statements mixing every integer width and signedness, `_BitInt(17)` and `_BitInt(40)` of both signednesses, casts, `bool`, compound assignment and `++`/`--` on all four backends. Plain-mode output must be identical, and under `--trap-overflow` every backend must trap at the same statement. `SC_M5C_SEED=<n>` selects another program set; seeds 0 to 30 pass.
    4. A built-in edge golden on four backends.
    5. Driver hardening.
    6. The ABI boundary and per-target `char` checks against Clang objects linked with `--link-obj`.

    Mutation checks were run by reverting the 32-bit re-wrap and the AArch64 `char` rule. The gate caught both: 28 failures for the first, and the `char` check for the second.
  - **Known limitations (tracked):**
    - Native `u64 -> double` conversion used signed `cvtsi2sd`/`scvtf` in v5.2.0, giving incorrect results at 2^63 and above. v5.3.0 fixes this and adds M5d regression coverage.
    - `_BitInt(N)` arithmetic is outside the `--trap-overflow` rules when the operation's common type is bit-precise: it wraps at N bits. The common type decides, not the operand types: `_BitInt(40) * int64_t` is `int64_t` arithmetic and traps on overflow, and `unsigned _BitInt(17) * uint16_t` is `int` arithmetic. Shift-count checks use N, not the storage size. Until the fix after v18.0.0 it was also outside the canonical-register rules: native lowering treated every `_BitInt` as a signed 64-bit value. It is now an N-bit value of its own signedness that is not promoted. The native backend holds an integer in one 64-bit register, so it refuses `_BitInt` wider than 64 bits with `SC0806`; Backend A builds such programs.
    - `(float)` casts keep excess precision until stored (from M5a).
    - Safe pointer/length built-ins required a compile-time constant length and a proven byte extent in v5.2.0. M6a adds support for proven dynamic lengths.
- **M5d Real-World Stress Gate (DONE in v5.3.0).**
  - `make test` passes all suites from M0 through M5d. `make fuzz` passed 2,020 inputs under Fil-C with zero crashes or panics.
  - The multi-file suite matches its expected output on native Linux x86-64, Linux AArch64 under QEMU, Windows x86-64 under Wine (PE32+), Backend A, and `--verify-filc`, all with real C FFI. The Mach-O builds for `aarch64-macos` and `x86_64-macos` use a Safe C23 FFI stub and pass SHA-256 verification of every `LC_CODE_SIGNATURE` page hash.
  - The v5.3.0 slice-index value range propagation (VRP) guard tracked declaration identity. It invalidated bounds-check elision for a write to the index beyond the canonical loop increment, a write to the slice binding, or a mutable borrow of either. Taking either address also disabled elision. M6a replaces this guard with control-flow graph (CFG) analysis.
  - `--recursion-limit=N` sets the compiler recursion depth budget from 1 to 256 (default 128). `SC0011` reports exhaustion of the depth or stack budget.
  - C23 semantic fixes reject excess array and scalar initializers (`SC0234`), convert `bool` returns to `int` where declared, allow writes to modifiable compound literals, and check typed compound literals against the function's declared return type (`SC0232` on mismatch).

`make bench` measured 51.2M slice operations with the conservative guard active.

| Configuration | Time | ns/op | Relative to Plain C |
|---|---:|---:|---:|
| Plain C (`-O3`) | 5.06 ms | 0.0988 | 1.00x |
| MemSafeC Backend A (`-O3`, VRP) | 4.79 ms | 0.0935 | 0.95x |
| MemSafeC `verify-filc` | 46.49 ms | 0.9080 | 9.19x |
| MemSafeC native x86-64 | 217.05 ms | 4.2393 | 42.89x |

### 4.4 M6 — Range Analysis, Native Optimization & Coverage (COMPLETE in v6.0.0)

The freeze on new `sc_*` built-ins and intrinsics remains active throughout M6.

#### M6a — Full CFG Interval VRP

- The analysis propagates `[lo, hi]` intervals by declaration identity over the CFG. It refines intervals on branch edges, conservatively joins incoming intervals, and applies widening at loop headers followed by narrowing. It accounts for target integer widths, conversions, and wraparound.
- Symbolic relations such as `idx < slice.len` and `len <= base_extent` follow the same join and invalidation rules as intervals. Reassignment and writes through aliases, including calls and mutable borrows that may write, invalidate the affected facts. An index check is elided only when every incoming path proves the index is nonnegative and below the current array or slice length.
- Safe code accepts a dynamic `(ptr, len)` when the converted length is proven nonnegative and the access fits within the live object's remaining byte extent for every pointer operand. Unproven safe calls still produce `SC0225`. The regressions cover joins, aliasing, conversions, and loops.

#### M6b — Native Backend Optimization

- The native LIR pipeline detects loops, rotates eligible loops, promotes eligible stack slots, and uses loop-invariant code motion (LICM) to hoist computations to preheaders while preserving memory effects, trap order, and zero-iteration behavior. Native code generation uses M6a proofs to elide bounds checks and retains checks where the proof is inconclusive.
- Register allocation uses CFG liveness to keep hot induction variables, accumulators, and slice bases and lengths in registers. Inspection of the benchmark's generated inner loop verified bounds-check elision and spill/reload behavior.
- The native Linux x86-64 runtime fell from **42.89x (217.05 ms)** in v5.3.0 to **4.60x (22.94 ms median)** in v6.0.0 on the 51.2M-operation workload in `tests/bench/bench_suite.c`. The median paired ratio met the **5.00x** gate and every run matched the expected checksum.

#### M6c — Native Coverage Closure

- Named CRT relocations defer `main` resolution until foreign objects have been merged. The linker uses `is_foreign_data` to reject symbols in non-executable foreign sections as entry points and as targets of Safe C23 calls.
- The captured corpus recorded 107 call-resolution cases per target. With the linked objects and allocator bridge supplied, `make fuzz-replay` resolved **107/107** on each of `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc` (99 external `main`, 8 allocator, zero unresolved). `make test` runs minimized entry, call-target rejection, and allocator regressions on all three targets.

#### M6d — M6 Gate

- `make test` passed all M0–M6c checks, including the 15 M6c regressions and the 32-probe safety trap matrix. Ten defined programs matched output and exit status across GCC `-O3`, native builds, and `--verify-filc`. Separate bounds and division-by-zero probes trapped as expected.
- The extended randomized suite under `filcc` used seed `0` and evaluated 10,020 mutations plus 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. All 304 checked cases per target finished machine encoding. Calls resolved for 197 initially and for all 107 external-dependency cases on replay.

| Target | Checked | Machine-encoded | Calls resolved initially | Replay resolved | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304 | 304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304 | 304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304 | 304 | 197 | 107/107 | 304/304 |

Seven `make bench` runs measured 51.2M slice operations each. Ratios are medians of the per-run comparisons against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median relative to Plain C |
|---|---:|---:|---:|
| Plain C `-O3` | 4.98 ms | 0.0973 | 1.00x |
| Backend A `-O3` with VRP | 4.82 ms | 0.0941 | 0.98x |
| `--verify-filc` | 41.02 ms | 0.8011 | 8.55x |
| Native x86-64 | 22.94 ms | 0.4480 | 4.60x |

### 4.5 M7 — Real-World Dogfooding (COMPLETE in v7.0.0)

The standalone `sc_inspect` tool exercised Safe C23 across backends and targets. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M7.

#### M7a — Backend A `-Werror` Hygiene

- Backend A emits warning-free C23 across the test suite under `-Wall -Wextra -Werror`, without `-Wno-*` flags or diagnostic pragmas. The emitter preserves C23's arithmetic conversions and the conversion back to the destination type on compound assignment.
- Regression probes cover mixed-width division and single evaluation of a compound-assignment target.

#### M7b — Multi-TU Safe C23 Dogfooding CLI (`tools/sc_inspect/`)

- `tools/sc_inspect/` is a standalone binary inspector and FNV-1a file verifier written entirely in Safe C23. `main.sc` handles CLI arguments, streamed file reads, and arena-backed state. `elf64.sc`, `pe32plus.sc`, and `macho64.sc` validate headers using slices and bitfields. `report.sc` formats the tagged-union report and computes the checksum.
- In Linux and Win64 CRT entry points, safe `argv[i]` has bound `argc` and produces a read-only, NUL-terminated string. VRP can prove the bound or the generated code checks it at runtime. This proof requires the original `argc` and `argv` bindings, and Safe C23 code cannot call a `main` that relies on this CRT guarantee directly.
- Native Win64 file I/O uses `kernel32.dll` imports for `CreateFileA`, `ReadFile`, `WriteFile`, and `CloseHandle`. The native runtime stores full-width handles behind the existing integer descriptor interface.
- All 135 runs matched stdout, stderr, and exit status across Backend A (`-O3 -Wall -Wextra -Werror`), native Linux x86-64, native Linux AArch64 under QEMU, native Win64 under Wine, and `--verify-filc`. The 27 cases include checksum mismatches and truncated headers.

#### M7c — Ergonomics & Defect Closure

- Array-form `char *argv[]` uses the same CRT bounds as `char **argv`. Stable local copies retain NUL provenance for path built-ins and support checked byte indexing. The checker rejects provenance through a reassigned or address-taken source binding.
- Backend A distinguishes read errors from EOF. Native Win64 reserves a descriptor slot before opening or truncating a file, then releases the slot if the open fails.
- `make test` includes positive and negative regressions for all four defects. The [friction log](../tools/sc_inspect/FRICTION.md) records the reproducers and fixes.

#### M7d — M7 Gate

- `make test` passed all M0–M7d checks. It now runs `sc_inspect` on freshly built Linux x86-64 and AArch64 ELF64, Win64 PE32+, and x86-64 and arm64 Mach-O binaries as part of the 135/135 cross-backend parity runs.
- The extended Fil-C randomized suite used seed `0` and ran 10,020 mutations plus 20 corpus seeds per target. The compiler and harness completed with zero traps, crashes, or Fil-C panics. Replay resolved 99 external `main` cases and eight allocator cases per target.

| Target | Checked | Machine-encoded | Calls resolved initially | Dependency replay resolved | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304 | 304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304 | 304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304 | 304 | 197 | 107/107 | 304/304 |

Seven sequential `make bench` runs on the same host measured 51.2M slice operations per run. Median paired ratios met the **1.00x** Backend A and **5.00x** native x86-64 gates against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median paired ratio |
|---|---:|---:|---:|
| Plain C `-O3` | 5.00 ms | 0.0977 | 1.00x |
| Backend A `-O3` with VRP | 4.78 ms | 0.0933 | 0.95x |
| `--verify-filc` | 44.21 ms | 0.8635 | 8.69x |
| Native x86-64 | 22.97 ms | 0.4487 | 4.60x |

### 4.6 M8 — AArch64 Native Optimization Parity & Release Hygiene (COMPLETE in v8.0.0)

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M8a–M8d.

#### M8a — AArch64 Codegen Audit

- The audit started at v7.0.0 (`3d23eed`). Disassembly of the slice kernel in `tests/bench/bench_suite.c` and the hot loops in `tools/sc_inspect/` recorded instruction counts, spills, reloads, redundant copies, and missed shifted-register addressing modes on `aarch64-linux-gnu` and `aarch64-macos`. The Mach-O inspector audit used a fixed-path probe for static disassembly.
- The Linux AArch64 baseline used QEMU 11.1.4 with two warmups and 11 timed runs per workload pinned to logical CPU 1. The benchmark ran 51.2M slice operations. The inspector read separate 1 MiB ELF64, PE32+, and Mach-O fixtures. M8d repeated the baseline commands and inputs with the same checksum, output, and exit-status checks.

#### M8b — AArch64 Backend Optimization

- AArch64 emits three-operand arithmetic and uses allocated registers directly for comparisons. It eliminates redundant copies and folds immediates, shifted-register arithmetic, and register-offset loads and stores. Loop-weighted allocation keeps hot values in registers, respects call clobbers, and rematerializes small constants. Loop-invariant code motion preserves memory effects, trap order, and zero-iteration behavior.
- The benchmark slice loop fell from 48 to 7 instructions per continuing iteration on both AArch64 targets. The FNV-1a byte loop fell from 39 to 6 in the Linux inspector and the Mach-O probe. Both loops had zero spills, reloads, and branches to bounds traps. AArch64 regressions confirmed that unproven accesses still trap.

#### M8c — Packaging & Showcase Polish

- `make install` stages the compiler and runtime headers through `DESTDIR` and defaults to `PREFIX=/usr/local`. Native, Backend A, and `verify-filc` smoke tests passed outside the checkout for both the default prefix and a custom prefix containing spaces.
- `make dist` packages a pinned source revision with sorted paths, numeric ownership `0:0`, timestamps from the selected commit or `SOURCE_DATE_EPOCH`, and `gzip -n`. Independent builds from the same revision and inputs produced byte-identical archives with matching SHA-256 checksums.
- The README documents how to build and run `tools/sc_inspect/` and describes the execution or structural checks for the five native targets, Backend A `-Werror`, and `verify-filc`. [Inspector and verification matrix](../README.md#sc_inspect-binary-inspector)

#### M8d — M8 Gate

- Full `make test` passed with warning-free Backend A under `-Wall -Wextra -Werror`, Linux AArch64 execution under QEMU, Win64 execution under Wine, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs. The M8c staged install and reproducible archive checks also passed at the gate checkpoint.
- The recheck on both AArch64 targets confirmed zero spills, reloads, and bounds-trap branches in the seven-instruction benchmark inner loop.

Seven sequential x86-64 `make bench` runs pinned to logical CPU 1 each measured 51.2M slice operations. The median paired ratios passed the **1.00x** Backend A and **5.00x** native x86-64 gates against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median paired ratio |
|---|---:|---:|---:|
| Plain C `-O3` | 3.67 ms | 0.0717 | 1.00x |
| Backend A `-O3` with VRP | 3.50 ms | 0.0684 | 0.97x |
| `verify-filc` | 28.64 ms | 0.5594 | 7.90x |
| Native x86-64 | 12.11 ms | 0.2364 | 3.29x |

The AArch64 QEMU runs used 11 timed runs per workload pinned to logical CPU 1. The back-to-back control reran the frozen M8a and M8d binaries in one session to measure the speedup under the same host conditions. Every run matched its expected exit status, stdout, and stderr.

| Workload | Recorded M8a median | M8d median | Recorded speedup | Back-to-back speedup | Verified checksum |
|---|---:|---:|---:|---:|---|
| Slice kernel | 290.556 ms | 74.348 ms | 3.91x | 2.08x | Exit status `76` |
| `sc_inspect`, ELF64 input | 64.338 ms | 28.723 ms | 2.24x | 1.18x | `0x7412730fcb2d7749` |
| `sc_inspect`, PE32+ input | 75.672 ms | 30.366 ms | 2.49x | 1.27x | `0xd671c1a43ca040ce` |
| `sc_inspect`, Mach-O input | 63.349 ms | 29.009 ms | 2.18x | 1.18x | `0x764b79fe80963a2c` |

The extended Fil-C randomized suite used seed `0` and ran 10,020 mutations plus 20 corpus seeds per target, with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved 321/321 external-dependency cases. Each target had 99 external `main` cases and eight allocator cases.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304 | 304/304 | 197 | 107/107 | 304/304 |

### 4.7 M9 — Native SIMD Auto-Vectorization (COMPLETE in v9.0.0)

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M9a–M9d. AVX2 remains deferred pending a target feature gate.

#### M9a — Vectorizable-Loop Legality & LIR Lowering

- The native backend checks innermost counted loops with zero-based, unit-stride slice accesses. It uses M6a VRP to prove bounds for every access and supports 32- and 64-bit integer reductions, signed and unsigned widening, and same-slice updates.
- Eligible loops use vector LIR for complete groups and the original scalar loop for the tail. The entry guard preserves zero-trip behavior. Loops with possible read/write overlap, unproven bounds, address-taken accumulators, volatile accesses, calls, unsupported operations, or arithmetic that can trap under `--trap-overflow` use the scalar path and keep their required checks.

#### M9b — x86-64 & AArch64 SIMD Codegen

- The x86-64 backend uses pure SSE2 with 128-bit vectors. The 11-instruction slice kernel loop in `tests/bench/bench_suite.c` uses unaligned `movdqu`, `psrad` and unpack instructions for signed widening, and dual `paddq` accumulators. The horizontal reduction uses `pshufd` and `paddq`.
- The `aarch64-linux-gnu` and `aarch64-macos` backends use 128-bit NEON. The 6-instruction slice loop uses `ldr q` and `sadalp`, with `addp` for the horizontal reduction. The two AArch64 loop bodies have identical instruction bytes. Disassembly on all three targets confirmed zero inner-loop spills, reloads, and bounds-trap branches. Register-pressure fallback enters the scalar loop.

#### M9c — Edge-Case & Cross-Backend Differential Verification

- The 360 kernel cases cover 10 kernels at lengths 0, 1, 3, 4, 7, 8, 15, 16, and 17 and element offsets 0 through 3. They check actual address alignment, including bases aligned for elements and unaligned for SIMD. The scalar reference verifies signed and unsigned widening and wraparound, updates, and surrounding guard elements. A separate overlap case verifies sequential results, and LIR checks confirm scalar fallback for overlap, unproven bounds, and trapping arithmetic under `--trap-overflow`.
- Backend A (`-O3 -Wall -Wextra -Werror`), native Linux x86-64, Linux AArch64 under QEMU, Win64 under Wine, and `verify-filc` all matched the scalar reference. Each configuration passed 10/10 wrap and control runs and produced 6/6 expected traps, including out-of-bounds accesses whose bounds could not be proven. The C emitter explicitly discards the results of `for` initializer and step expressions to eliminate unused-value warnings.

#### M9d — M9 Gate

- Full `make test` passed M0–M9c, including warning-free Backend A under `-Wall -Wextra -Werror`, Linux AArch64 under QEMU, Win64 under Wine, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs.
- The release gate rechecked the slice kernel disassembly on x86-64 and both AArch64 targets and confirmed the spill-free vector loops recorded in M9b.

Seven sequential `make bench` runs on logical CPU 1 measured 51.2M slice operations each. Every run verified checksum exit status `76`. Median paired ratios against Plain C `-O3` passed the **1.00×** Backend A and **1.50×** native x86-64 gates.

| Configuration | Median wall time | Median ns/op | Median paired ratio |
|---|---:|---:|---:|
| Plain C `-O3` | 6.19 ms | 0.1210 | 1.0000× |
| Backend A `-O3` | 6.10 ms | 0.1191 | 0.9895× |
| `verify-filc` | 44.55 ms | 0.8701 | 7.2798× |
| Native x86-64 | 7.95 ms | 0.1552 | 1.2884× |

The QEMU AArch64 comparison used 11 back-to-back timed pairs on the same host under QEMU 11.1.4, pinned to logical CPU 1. The M8d binary rebuilt from v8.0.0 (`840bd90`) matched the archived binary byte-for-byte. The M8d median was **112.375 ms** and the M9d median was **49.555 ms**, a **2.268× median paired speedup**. Each timed run returned checksum exit status `76`, and both builds verified the exact sum of `588800000`.

The extended Fil-C randomized suite used seed `0` with 10,020 mutations plus 20 corpus seeds per target. It finished with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved all 321 external-dependency cases, including 99 external `main` and eight allocator cases per target.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304 | 304/304 | 197 | 107/107 | 304/304 |

### 4.8 M10 — General-Purpose Native Optimization (Inlining, Multi-Slice SIMD & Feature-Gated AVX2)

M10a–M10d are complete in v10.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M10.

#### M10a — Cost-Bounded Small-Function Inlining

- The LIR inliner handles eligible direct calls to small, non-recursive leaf and near-leaf functions. Growth is capped at 64 weighted LIR units and 128 added stack bytes per site, and 240 units and 256 bytes per caller. Recursive, external, unresolved, and over-budget calls stay out of line.
- Inlining preserves calling-convention and return semantics, side effects, and the order of bounds, overflow, and division-by-zero traps. M6a VRP bounds proofs continue to apply where their premises hold.
- All 114 LIR checks and 15/15 runtime trap-order probes passed. The `sc_inspect` hot paths use fewer instructions and calls. M10d records their QEMU AArch64 performance against v9.0.0.

#### M10b — Multi-Slice SIMD Auto-Vectorization

- M9's auto-vectorizer supports unit-stride, VRP-proven slice accesses in 32- and 64-bit elementwise integer operations such as `dst[i] = a[i] op b[i]`, and in 32-bit and signed or unsigned 32-to-64-bit widening dot products such as `acc += a[i] * b[i]`. Vector lowering preserves the scalar arithmetic and widening semantics.
- A static non-overlap proof or a runtime guard on the full accessed byte ranges establishes that multi-slice stores can use the vector path. The runtime guard also supports function-parameter slices. Overlap or wrapping range arithmetic dispatches to the original scalar loop. Operations that can trap under `--trap-overflow` and accesses with unproven bounds retain their scalar checks and traps.
- The x86-64 baseline uses pure SSE2 multiplication with `pmuludq` and shuffles. The 128-bit AArch64 NEON widening dot loops use `smlal`/`smlal2` and `umlal`/`umlal2` with horizontal `addp` reductions. The loop bytes match on `aarch64-linux-gnu` and `aarch64-macos`.

#### M10c — Target CPU Feature Gates & x86-64 AVX2 Codegen

- Native x86-64 builds accept `--cpu-features=sse2` and `--cpu-features=avx2`. The portable default is byte-identical to explicit SSE2. An AVX2 build requires AVX2 and OS AVX register-state support at runtime. Invalid and incompatible feature selections produce a CLI diagnostic.
- The 256-bit AVX2 lowering handles eight 32-bit or four 64-bit lanes per vector with `vpmovsxdq`, `vpmovzxdq`, `vpmulld`, and `vpmuldq`/`vpmuludq`. It reduces the vector accumulators horizontally, hands remaining elements to the scalar tail, and emits `vzeroupper` at vector exits, calls, and returns.
- Each of six configurations passed 5,168 differential kernel cases spanning lengths 0–33 and eight element offsets, four overlap or alias checks, 15 wrap or control probes, and 11 expected traps. Coverage includes signed and unsigned wraparound, overlapping slices, `--trap-overflow` fallback, and unproven-bounds traps. The configurations were Backend A (`-O3 -Wall -Wextra -Werror`), native Linux x86-64 SSE2 and AVX2, Linux AArch64 under QEMU, Win64 under Wine, and `--verify-filc`.

#### M10d — M10 Gate

The gate passed on `435c253`. Full `make test` covered M0–M10c, including warning-free Backend A (`-Wall -Wextra -Werror`), QEMU AArch64, Wine Win64, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs.

Disassembly verified 40 vector loop bodies across SSE2, AVX2, Linux NEON, and Mach-O NEON. The slice kernel used 11 SSE2, 7 AVX2, and 6 NEON instructions. All 40 bodies had zero spills, reloads, or bounds-trap branches. All 10 Linux and Mach-O NEON pairs matched byte-for-byte. The AVX2 checks verified `vzeroupper` at vector exits, direct and indirect calls, and returns.

Seven sequential `SC_BENCH_AVX2=1 make bench` runs pinned to logical CPU 1 measured 51.2 million slice operations per build and verified checksum exit `76` on every run. Median paired ratios met the gates of **1.00×** for Backend A, **1.50×** for native SSE2, and **1.00×** for native AVX2.

| Configuration | Median wall time | Median ns/op | Median paired ratio vs Plain C `-O3` |
|---|---:|---:|---:|
| Plain C `-O3` | 5.87 ms | 0.1146 | 1.0000× |
| Backend A `-O3` | 5.85 ms | 0.1142 | 0.9991× |
| `verify-filc` | 43.69 ms | 0.8533 | 7.4380× |
| Native x86-64 SSE2 | 7.97 ms | 0.1556 | 1.3451× |
| Native x86-64 AVX2 | 3.64 ms | 0.0711 | 0.6231× |

Eleven alternating pairs under QEMU AArch64 11.1.4 pinned to logical CPU 1 compared M10d against v9.0.0 (`bd4c85c`) on the same host. Both builds matched expected output, exit status, and checksums. The `sc_inspect` inputs were 1 MiB each. The dot workloads ran 4,096 passes over 4,097 elements each.

| Workload | v9.0.0 median | M10d median | Median paired speedup | Verified checksum |
|---|---:|---:|---:|---|
| `sc_inspect` ELF64 | 43.885 ms | 23.162 ms | 1.9024× | `0x7412730fcb2d7749` |
| `sc_inspect` PE32+ | 47.837 ms | 25.858 ms | 1.8491× | `0xd671c1a43ca040ce` |
| `sc_inspect` Mach-O | 43.827 ms | 23.006 ms | 1.9050× | `0x764b79fe80963a2c` |
| Signed widening dot | 131.768 ms | 29.652 ms | 4.4673× | `0x00000153d5602000` |
| Unsigned widening dot | 131.550 ms | 29.000 ms | 4.5324× | `0x7fa03153d5602000` |

The extended Fil-C randomized suite used seed `0` with 10,020 mutations and 20 corpus seeds per target, with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved 321/321 external-dependency cases.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304 | 304/304 | 197 | 107/107 | 304/304 |

### 4.9 M11 — Native DWARF `-g` Debuginfo & `.eh_frame` Unwind

M11a–M11d are complete in v11.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M11.

#### M11a — Source-Location Plumbing & `.eh_frame` CFI Unwind

- File, line, and column spans survive from the AST through LIR to native instruction ranges. Nested M10a inlining retains callee spans and each caller's call-site location. M9/M10 vector bodies, scalar tails, and trap instructions retain the originating source locations.
- Native `x86_64-linux-gnu` and `aarch64-linux-gnu` ELF64 images contain read-only `.eh_frame` call frame information (CFI) for the entry trampoline and generated functions. The tables track CFA and saved-register changes across prologues, function bodies, trap sites, and epilogues.

#### M11b — `-g` DWARF Line Tables, Subprograms & Variable Locations

- `build -g` emits DWARF 5 on native Linux x86-64 and AArch64 in non-allocated `.debug_info`, `.debug_abbrev`, `.debug_line`, `.debug_str`, `.debug_rnglists`, and `.debug_loclists` sections. Native macOS writes the corresponding `__DWARF` sections and `__debug_frame` in a matching dSYM. The metadata describes compilation units and subprograms, typed parameters and locals, `ptr`/`len` slice structures, CFA-relative stack and register locations, and nested inline call sites.
- Backend A passes `-g` to its C compiler. Unsupported commands and native targets report `SC0013`. Native `.text` and `.eh_frame` are byte-identical for the same input, target, and build options with and without `-g`.

#### M11c — Automated DWARF & GDB Verification Suite

- `readelf` and `llvm-dwarfdump --verify` validated six native `-g` images and 54 `.eh_frame` records, with frame ranges matched to concrete subprograms and entry trampolines.
- Scripted `gdb --batch` tests set `file:line` breakpoints in multi-file fixtures and `tools/sc_inspect/`, verified ordinary and inline backtraces, and checked the source lines and frames at bounds, overflow, and division-by-zero traps. The tests inspected scalar locals, parameters, and slice lengths, pointers, and elements. AArch64 ran through `qemu-aarch64 -g`. On x86-64 the suite attempts native GDB and uses `qemu-x86_64 -g` when ptrace is blocked.
- The baseline and debug `tools/sc_inspect/` matrices each passed 135/135 runs with identical exit status, stdout, and stderr. The debug matrix enables `-g` for native ELF64 and Backend A. Mach-O SHA-256 signature and Wine Win64 checks also passed.

#### M11d — M11 Gate

The gate ran at `4d67014`. Full `make test` passed M0–M11c, including Backend A under `-Wall -Wextra -Werror`, automated DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs in each of the baseline and `-g` matrices.

All 18 native ELF64 pairs had byte-identical `.text` and `.eh_frame` with and without `-g` across SSE2, AVX2, and NEON. Backend A emitted the same C and compiled to byte-identical `.text` for the benchmark as v10.0.0.

Two blocks of seven sequential `SC_BENCH_AVX2=1 make bench` runs were pinned to logical CPU 1 and verified checksum exit `76` every time. The table reports medians and paired ratios against Plain C `-O3`.

| Configuration | First block wall time | First block ns/op | First block paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 3.83 ms | 0.0748 | 1.0000× | 3.91 ms | 0.0765 | 1.0000× |
| Backend A `-O3` | 3.83 ms | 0.0748 | 1.0039× | 3.82 ms | 0.0747 | 0.9961× |
| `verify-filc` | 29.52 ms | 0.5766 | 7.6772× | 29.21 ms | 0.5705 | 7.5442× |
| Native x86-64 SSE2 | 5.32 ms | 0.1039 | 1.3890× | 5.26 ms | 0.1027 | 1.3701× |
| Native x86-64 AVX2 | 2.42 ms | 0.0473 | 0.6476× | 2.40 ms | 0.0468 | 0.6182× |

Both blocks met the **1.50×** SSE2 and **1.00×** AVX2 limits. Backend A's first block measured **1.0039×** and its repeat met the **1.00×** limit at **0.9961×**. The pooled median rounded to **1.0000×** at the benchmark's reported precision. Release review accepted the Backend A result with the byte-identity check against v10.0.0.

The extended Fil-C randomized suite used seed `0` with 10,020 mutations and 20 corpus seeds per target. It completed with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved 321/321 external-dependency cases.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304 | 304/304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304 | 304/304 | 197 | 107/107 | 304/304 |

### 4.10 M12 — Compile-Time Lifetime & Escape Hardening

M12a–M12d are complete in v12.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M12.

#### M12a — Region & Slice Escape Analysis

- The checker tracks slices and pointers backed by `static` storage, individual arenas and parameters, and lexical `local` storage by scope and depth. It preserves provenance through slice creation, sub-slicing, conditionals, and assignments. Definite overwrites replace the previous provenance. Branch and loop back-edge joins combine the possible backing regions.
- Indirect stores receive the same outlives checks as direct stores. `SC0405` diagnoses stores into longer-lived storage alongside `SC0402` for returns of storage that does not outlive the call and `SC0403` for lexical arena escapes. All 23 exact-span compile-fail and 16 compile-pass regressions passed.

#### M12b — Struct-Field Provenance & Arena Lifetime Safety

- Struct initialization, field writes, and copies preserve the provenance of each reference-bearing field, including fields in nested aggregates. Escape checks apply to every field in a struct that is returned or stored. Extracting a longer-lived field uses that field’s provenance independently.
- `SC0406` diagnoses references invalidated by an arena reset or free, including aliases and nested fields. `SC0407` diagnoses operations on an already freed arena. Assignments of fresh references after reset restore valid use.
- `arena reset A;` invalidates references to existing allocations and leaves the lexical arena `A` open for new allocations. `arena free A;` also closes it until the next entry into its arena block. Both statements operate on the nearest enclosing arena with the given name.
- All 25 exact-span compile-fail and 17 compile-pass regressions passed. Arena reuse matched expected results on Backend A, native SSE2, QEMU AArch64, Wine Win64, and `verify-filc`.

#### M12c — Interprocedural Lifetime Rules & Compile-Fail / Fil-C Verification Suite

- Summaries reach a fixed point across supplied function bodies, including recursion and separate input files. At each call, the checker substitutes the evaluated arguments’ stack scopes and arena generations into returned references, struct fields, and out-parameter writes. A conditional write preserves the previous value on paths that skip it.
- These checks follow references through further pointer fields, including loads, stores, takes and destructor effects. When several paths can reach the same storage the checker keeps all possible origins. Storing a reference behind a movable `_Owned` pointer requires a static referent.
- Calls with only declarations use conservative aliasing and mutable-parameter write rules, subject to declared `_Static` and `_Noescape` qualifiers. The checker applies inferred outlives requirements at visible direct calls. Address-taken functions and non-static functions without a visible caller must establish these relationships without caller inference. For `emit-c --lib`, every non-static function must do so, even when called from another checked input. Checking a fragment without `main` does not by itself request library emission.
- All 28 compile-fail cases matched the expected diagnostic code, file, line, column, and span width. Four compile-pass cases passed. The single-file and multi-file runtime programs matched output and exit status on Backend A (`-O3 -Wall -Wextra -Werror`), native x86-64 SSE2 and AVX2, QEMU AArch64, Wine Win64, and `verify-filc`, for 12/12 executions.

#### M12d — M12 Gate

The gate ran at `c6b64fb`. Full `make test` passed M0–M12c with Backend A under `-Wall -Wextra -Werror`, automated DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs in each of the baseline and `-g` matrices. The x86-64 GDB checks passed with QEMU because the host blocked native ptrace.

All 18 native comparisons against v11.0.0 (`d4d54af`) matched `.text` and `.eh_frame` byte-for-byte across SSE2, AVX2, and AArch64 NEON, with and without `-g`. Backend A’s emitted benchmark C and compiled `.text` also matched v11.0.0 byte-for-byte.

Two blocks of seven sequential `SC_BENCH_AVX2=1 make bench` runs on logical CPU 1 verified checksum exit `76` on every execution. The table gives median wall time, median ns/op, and median paired ratios against Plain C `-O3`.

| Configuration | First wall time | First ns/op | First paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 5.93 ms | 0.1157 | 1.0000× | 5.94 ms | 0.1161 | 1.0000× |
| Backend A `-O3` | 5.99 ms | 0.1170 | 1.0026× | 5.85 ms | 0.1142 | 0.9974× |
| `verify-filc` | 44.04 ms | 0.8601 | 7.4415× | 43.06 ms | 0.8411 | 7.3587× |
| Native x86-64 SSE2 | 8.14 ms | 0.1590 | 1.3373× | 7.68 ms | 0.1500 | 1.3213× |
| Native x86-64 AVX2 | 3.71 ms | 0.0726 | 0.6229× | 3.60 ms | 0.0704 | 0.6160× |

SSE2 and AVX2 met the **1.50×** and **1.00×** limits in both blocks. Backend A exceeded **1.00×** in the first block and met it on repeat at **0.9974×**. Release review accepted the repeat result and the byte-identity check against v11.0.0.

The seed-0 extended Fil-C suite completed 10,020 mutations plus 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved all 321 external-dependency cases.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304/304 | 304/304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304/304 | 304/304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304/304 | 304/304 | 197 | 107/107 | 304/304 |

### 4.11 M13 — Floating-Point (`float`/`double`) SIMD Auto-Vectorization

M13a–M13d are complete in v13.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M13.

#### M13a — FP Vector Legality & Elementwise SSE2/NEON Codegen

- M9/M10 legality and vector LIR cover single- and multi-slice `float` and `double` elementwise `+`, `-`, `*`, and `/` in unit-stride loops with M6a-proven bounds. The compiler uses M10b's static non-overlap proof or a runtime guard over the full accessed byte ranges. Overlap or wrapping range arithmetic enters the original scalar loop at index zero. Unproven bounds retain scalar checks and traps.
- The compiler emits portable 128-bit SSE2 on x86-64 and 128-bit NEON on AArch64. Scalar and packed `float` operations both round to binary32. Zero-trip behavior, scalar tails, and target-local IEEE-754 bit patterns match scalar execution. At the M13a checkpoint, all 33 inspected loop bodies had zero inner-loop spills, reloads, or bounds-trap branches, and all 11 Linux/macOS NEON loop pairs matched byte-for-byte.

#### M13b — Feature-Gated AVX2 FP Codegen & Opt-In FP Reductions/Dot Products

- `--cpu-features=avx2` enables 256-bit elementwise FP loops with eight `float` or four `double` lanes. The M10c `vzeroupper` discipline was verified at vector exits and before direct calls, indirect calls, and returns in functions that use YMM registers.
- `float` and `double` reductions and dot products use scalar source order and preserve exact results by default. `build --backend=native --fp-reassociate` permits SIMD accumulation for proven-bounds, unit-stride sums and dot products on SSE2, AVX2, and NEON. The switch takes no value and may appear once. Invalid uses report `SC0014`. Each dot-product multiply rounds separately from the add, with FMA contraction disabled.
- Lane zero starts with the original accumulator and extra lanes start with `-0.0`, preserving the signed-zero identity. Accumulation proceeds by lane. AVX2 first adds corresponding lanes across its two 128-bit halves. The 128-bit horizontal sum adds adjacent pairs, followed by a final pair sum for `float`. The scalar tail continues in source order. Trips shorter than one vector use the original scalar loop and seed.

#### M13c — IEEE-754 Edge-Case & Cross-Backend Differential Suite

- A single Fil-C-compiled C23 runner in `make test` exercises both FP types at every length from 0 through 33 across eight element offsets, including SIMD-unaligned addresses. It covers `-0.0`, `±Inf`, quiet and signaling NaNs, subnormals, and cancellation.
- Each configuration passed 3,264 bit-exact elementwise and 8,840 strict sum/dot comparisons against scalar execution. Each also passed 32 overlap cases, two adjacent-range controls, and unproven-bounds trap tests. The six configurations are Backend A (`-O3 -Wall -Wextra -Werror`), native Linux x86-64 SSE2 and AVX2, QEMU Linux AArch64, Wine Win64, and `--verify-filc`. SSE2, AVX2, and NEON each passed another 8,840 opt-in lane-order comparisons against deterministic references. The three ISAs passed 66 range-guard probes in total, including byte-count and address-endpoint wrap.
- `readelf` and `llvm-dwarfdump --verify` passed on SSE2, AVX2, and NEON. The DWARF line tables map vector instructions, scalar tails, horizontal reductions, and retained bounds traps to their exact source lines and columns. FP elementwise, sum, and dot kernels have byte-identical `.text` and `.eh_frame` with and without `-g` on all three ISAs.

#### M13d — M13 Gate

The gate ran at `2bcd440`. Full `make -j4 test` passed M0–M13c with warning-free Backend A under `-Wall -Wextra -Werror`, automated DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, and Mach-O SHA-256 signature verification. Both baseline and `-g` `sc_inspect` matrices passed 135/135. The x86-64 GDB checks ran successfully under QEMU because the host blocked native ptrace.

All 18 native integer image pairs matched v12.0.0 (`01bb948`) byte-for-byte in `.text` and `.eh_frame` across SSE2, AVX2, and NEON, with and without `-g`. FP elementwise, sum, and dot kernels passed `-g` byte-identity on all three ISAs. Backend A's emitted benchmark C and compiled `.text` matched v12.0.0 byte-for-byte.

Two blocks of seven sequential `SC_BENCH_AVX2=1 make bench` runs on logical CPU 1 verified checksum exit `76` on every execution. SSE2 met its 1.50× limit and AVX2 met its 1.00× limit in both blocks. Backend A measured 1.0056× and 1.0334× against its 1.00× limit. Release review granted a host clock/load jitter waiver based on the byte-identical Backend A output. [Integer benchmark results](../CHANGELOG.md#m13d-integer-benchmarks)

FP benchmarks used 11 alternating pairs per target and kernel on CPU 1, with verified outputs and checksums over 4,099 elements and 4,096 iterations. Relative to scalar execution of the same kernels, native x86-64 speedups ranged from 2.636× to 173.845×, and QEMU AArch64 reached 3.5004×. The two-lane QEMU NEON `double` dot product measured 0.9974× pooled over 22 pairs, effectively neutral in this TCG workload. [Paired FP benchmark results](../CHANGELOG.md#m13d-paired-fp-benchmarks)

The extended Fil-C suite used seed 0 and completed 10,020 mutations plus 20 corpus seeds per target, with zero compiler or harness traps, crashes, or Fil-C panics. On each of `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc`, all 304 checked cases reached machine encoding. Calls resolved in 197 cases initially and in the remaining 107/107 on replay, for 304/304 per target. `make fuzz-replay` resolved all 321 external-dependency cases.

### 4.12 M14 — Flagship Multi-TU Dogfooding & End-to-End Hardening

M14a–M14d are complete in v14.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M14.

#### M14a — Flagship Multi-TU Safe C23 Tool (`tools/sc_wav/`)

- `tools/sc_wav/` streams little-endian RIFF/WAVE mono or stereo PCM16 in 1,024-frame blocks on Linux x86-64, Linux AArch64, and Win64. The portable Safe C23 implementation uses the existing runtime interfaces. It applies half, unity, or double gain in binary32, then clamps and truncates toward zero when writing PCM16. It reports the output frame count, per-channel peak magnitude after widening to `int32_t`, and per-channel 64-bit sum of squares.
- `main.sc` handles CLI and I/O, `riff.sc` handles RIFF parsing and writing, and `dsp.sc` handles signal processing. M12 arenas hold reusable scratch storage, nested structs carry the sample slices, and cross-TU lifetime summaries track returned sub-slices and slice-bearing out-parameters. DSP exercises M10a helper inlining, M13 gain SIMD, and M9/M10 widening integer SIMD for sum of squares. [Tool guide](../tools/sc_wav/README.md)

#### M14b — Cross-Backend Parity, `-g` Debugging & Compiler Friction Fixes

- The `make test` matrix passed 174/174 executions across Backend A (`-O3 -Wall -Wextra -Werror`), native Linux x86-64 SSE2 and AVX2, QEMU AArch64, Wine Win64, and `--verify-filc`. It compares exit status, stdout, stderr, and output WAV SHA-256, and covers empty data, SIMD and block tails, mono and stereo, and clipping. Each configuration rejected 21 malformed inputs without traps or crashes.
- `readelf` and `llvm-dwarfdump --verify` passed for native Linux DWARF 4 on SSE2, AVX2, and NEON. Scripted GDB checks cover breakpoints, backtraces, local scalars, and slices across `riff.sc` and DSP, including `pcm16_sample` inlined into its caller. `.text` and `.eh_frame` match byte-for-byte with and without `-g` on all three ISAs.
- Targeted regressions cover three compiler fixes. Cross-TU record and enum declarations merge with deduplicated DWARF file indices, with `SC0227` for conflicting duplicates. Audited I/O built-ins accept proven byte extents and retain `SC0225` for unproven extents. MIR recognizes disjoint array-field projections through arena pointers. [Compiler fixes](../tools/sc_wav/FRICTION.md)

#### M14c — End-to-End Performance & Hot-Loop Disassembly Audit

- Widening sum of squares reuses one sample-vector load. All 12 production SIMD bodies on SSE2, AVX2, and Linux and macOS NEON passed with zero inner-loop spills, reloads, or bounds-trap branches. The gain and sum-of-squares loops use 6 and 10 instructions on AVX2 and 7 each on NEON. All three Linux/macOS NEON loop pairs are byte-identical. The AVX2 audit checked `vzeroupper` at vector exits and upper-lane cleanup on paths to calls and returns.
- `make bench-sc-wav` ran 11 alternating pairs per target and workload pinned to CPU 1, comparing approximately 16 MiB PCM16 workloads against a Plain C `-O3` reference built for the same target. WAV SHA-256 and stderr metrics matched in all 66 pairs. Median paired mono/stereo elapsed-time ratios (native divided by Plain C) were 6.2135×/4.8961× for native SSE2, 6.1837×/4.9201× for native AVX2, and 2.6233×/1.9323× for QEMU AArch64 NEON. [Benchmark protocol](../tools/sc_wav/README.md)

#### M14d — M14 Gate

The gate ran at `d357b7e`. Full `make -j4 test` passed M0–M14c with warning-free Backend A (`-Wall -Wextra -Werror`), 135/135 `sc_inspect` runs in each of the baseline and `-g` matrices, 174/174 `sc_wav` parity executions, DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, and Mach-O SHA-256 signature verification.

All 18 integer and six FP benchmark image pairs matched v13.0.0 (`4d68d11`) byte-for-byte in `.text` and `.eh_frame` across SSE2, AVX2, and NEON, with and without `-g`. `sc_wav` passed `-g` byte identity on all three ISAs. Backend A's emitted benchmark C and compiled `.text` matched v13.0.0 in both blocks.

Two blocks of seven sequential `SC_BENCH_AVX2=1 make bench` runs pinned to logical CPU 1 verified checksum exit `76` on every run. Median paired ratios against Plain C `-O3` were 1.3601× and 1.3439× for SSE2 (limit 1.50×) and 0.6142× and 0.6244× for AVX2 (limit 1.00×). Backend A measured 1.0226× and 1.0040× against its 1.00× limit. Release review granted a host timer jitter waiver based on the byte-identical Backend A output. [All five configurations and timing results](../CHANGELOG.md#m14d-integer-benchmarks)

Seed 0 ran 10,020 Fil-C mutations plus 20 corpus seeds per target on `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc`, with zero compiler or harness traps, crashes, or Fil-C panics. All 303 checked inputs reached machine encoding per target. Each target resolved 196 initially and 107/107 on replay, for 303/303 per target and 321/321 external-dependency cases overall. Each target accepted one fewer input than v13.0.0 because M14b rejects a duplicate `IntView` tag with `SC0227`. [Fil-C results](../CHANGELOG.md#m14d-fil-c-randomized-suite)

### 4.13 M15 — Profile-Driven Scalar Loop Hardening & Narrow-Width (`uint8_t`/`int16_t`) SIMD

M15 targets the end-to-end `tools/sc_wav/` gap measured in M14c at v14.0.0 (`b063511`). Median elapsed time was 4.90×–6.21× the Plain C `-O3` reference on native x86-64 and 1.93×–2.62× under QEMU AArch64.

Keep the freeze on new `sc_*` built-ins and intrinsics active throughout M15. Use strict C23 for all compiler and test-harness implementation code, including existing implementation that needs conversion, and build it with Fil-C (`/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror`). Exercise the optimizations through ordinary Safe C23 source patterns in `tools/sc_wav/` and the regression kernels.

#### M15a — `sc_wav` Profiling & Scalar Loop Hardening

- Profile v14.0.0 on native x86-64 before optimizing. Use the M14c mono and stereo workloads to identify the dominant scalar loops and quantify process startup, syscall, and streaming I/O overhead. Record the profile and use it to prioritize optimizer work.
- Extend value range propagation (VRP) to elide affine and strided bounds checks such as `2*i` and `2*i+1` when the proof covers the entire loop and the index arithmetic cannot wrap. Hoist loop-invariant slice bases and lengths when their values are stable. Preserve exact trap behavior for unproven accesses, including zero-trip behavior and side-effect ordering before a trap.
- Lower scalar `min`, `max`, clamp, and absolute-value idioms to branchless instructions where source semantics permit. Use `cmov` on x86-64 and `csel` on AArch64 for integer idioms, and `minss`/`maxss` or `fminnm`/`fmaxnm` for eligible binary32 idioms. Preserve integer overflow behavior, NaN selection, and signed zero as required by the source expression.

#### M15b — Narrow-Width (`uint8_t`/`int16_t`) Conversion, Clamp/Pack & Peak-Abs SIMD

- Auto-vectorize contiguous little-endian PCM16 decode and signed widening to binary32, binary32 clamp and truncation toward zero followed by PCM16 packing, and widening `max(abs(x))` reductions. Widen before taking the absolute value so `INT16_MIN` contributes 32,768 to the peak.
- Emit SSE2, AVX2 behind `--cpu-features=avx2`, and NEON with byte-identical Linux/macOS loop bodies. Verify `vzeroupper` at AVX2 vector exits and upper-lane cleanup on paths to calls and returns. Disassemble the production vector bodies and require zero inner-loop spills, reloads, or bounds-trap branches.
- Require proven bounds and disjoint accessed byte ranges for vector execution, using a runtime overlap guard where needed. Preserve the original scalar path on overlap, range arithmetic overflow, or unproven bounds. Handle zero-length inputs and partial vectors with the original scalar semantics.

#### M15c — Differential Edge-Case Suite, DWARF `-g` & `sc_wav` End-to-End Audit

- Lower proven Mono PCM16 little-endian byte-pair serialization to unaligned vector loads and stores on SSE2, AVX2, and NEON. Guard the full source and destination ranges for overlap and wrap. Keep swapped byte order on the scalar path.
- Verify bit-exact parity against scalar execution for every length from 0 through 33, SIMD-unaligned offsets, clamp and truncation at and around `INT16_MIN` and `INT16_MAX`, widening peak magnitude, and overlap fallback. Verify exact traps for unproven bounds. Run the suite on Backend A (`-O3 -Wall -Wextra -Werror`), native SSE2, native AVX2, QEMU AArch64, Wine Win64, and `--verify-filc`.
- Verify DWARF 4 line-table spans for the new kernels and `sc_wav` on native Linux targets with `-g`, including vector instructions, scalar tails, reductions, and retained traps. Compare `.text` and `.eh_frame` byte-for-byte with and without `-g` on SSE2, AVX2, and NEON.
- Re-run `make bench-sc-wav` on v14.0.0 and M15 under the same conditions. Each run uses 66 alternating pairs pinned to CPU 1, with 11 pairs per target and workload and verification of the WAV SHA-256 and stderr metrics. Report per-target and per-workload median paired ratios against Plain C `-O3` before and after M15, and the corresponding speedup against v14.0.0. [Benchmark protocol](../tools/sc_wav/README.md)

#### M15d — M15 Gate

- Pass `make -j4 test` through M15c, including 135/135 `sc_inspect` executions in each of the baseline and `-g` matrices, 174/174 `sc_wav` parity executions, DWARF and GDB checks, and Mach-O SHA-256 signature verification.
- Compare `.text` and `.eh_frame` against v14.0.0 (`b063511`) on the existing integer and FP benchmarks across SSE2, AVX2, and NEON, with and without `-g`. Document any intentional code or unwind changes from M15a or M15b. Require `SC_BENCH_AVX2=1 make bench` median paired elapsed-time ratios against Plain C `-O3` of at most 1.00× for Backend A, 1.50× for SSE2, and 1.00× for AVX2. Confirm measurable `make bench-sc-wav` speedups against v14.0.0.
- Pass the seed-0 Fil-C suite on `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc` with zero compiler or harness traps, crashes, or Fil-C panics. Match M14d's 10,020 randomized inputs plus 20 fixed corpus seeds per target.

The release timings label QEMU AArch64 measurements as TCG-emulated and directional. GDB verification used QEMU because the host's ptrace policy blocked native launch. [M15 release verification](../CHANGELOG.md#m15d-verification)

### 4.14 M16 — Stereo PCM16 and Streaming Image SIMD

M16 retains the freeze on new `sc_*` built-ins and intrinsics. The compiler, test and benchmark runners, and archive packager build with Fil-C C23.

#### M16a — Stereo PCM16 byte interleaving

Match ordered little-endian stores that interleave two adjacent PCM16 channel slices. The SSE2 and AVX2 paths use word unpacks, with AVX2 lane permutations restoring frame order. NEON uses interleaving stores. Whole-range guards check lengths, address wrap and output overlap. Two identical read-only inputs may feed both channels. Swapped byte order, mismatched strides and possible output overlap preserve scalar execution.

#### M16b — Streaming image tool and baseline

The three translation units in `tools/sc_img` stream binary P6 PPM and uncompressed 24/32-bit TGA through bounded scanline tiles. A Plain C `-O3` reference provides a binary and stderr metrics oracle. The differential suite covers odd widths, short tiles, alpha boundaries, malformed or truncated headers, and checked slice traps. [Image tool](../tools/sc_img/README.md)

#### M16c — Packed-byte widening and planar binary32 transforms

Recognize RGB and BGRA byte layouts, unsigned widening to binary32, and packed byte stores from ordinary Safe C23. Specialize stable color transform predicates outside the vector loops and preserve pointwise binary32 operation order. Full-range and overlap guards keep unchecked accesses on the proven path. Out-of-range slices, unsafe arithmetic and partial packets retain scalar checks and tails.

#### M16c2 — Truncate-before-clamp packing and integer metrics

Match binary32 conversion to signed `int32_t` followed by clamping to `[0,255]`. Classify every lane before converting or storing. NaN, infinity and magnitudes at or beyond the signed 32-bit endpoints use the backend's scalar conversion. On mid-loop bailout, merge the completed vector sums and extrema into their original unsigned accumulators and resume at the first pixel of the rejected packet. Vectorize unsigned byte min, max and sum, as well as the bounded integer luma expression used by the unmodified image tool.

#### M16d — Release gate

The full Fil-C-hosted test suite passed. The seed-0 mutation and corpus runs passed on three targets, and replay resolved all 321 cases with external definitions. Integer and FP benchmark sections matched v15.0.0. The release audit verified AVX2 upper-lane cleanup, ELF/Mach-O NEON loop identity, DWARF 4, and native code and unwind parity with and without `-g`. The WAV and image benchmarks used checksum-verified alternating pairs on CPU 1. Independent checkouts reproduced the canonical release archive. [Release notes and results](RELEASE-v16.0.0.md)

### 4.15 M17 — Native Debug Types and Variable Locations

The freeze on new `sc_*` built-ins and intrinsics continued through M17. M17d is released as `v17.0.0`.

#### M17a — DWARF 4 type graph and stack homes

Native debug info uses the target's resolved types, final instruction ranges, and existing frame offsets. Each linked image has one compile unit for the merged Safe C23 program. Variables keep their source declarations and lexical scope, including across source files. Linux uses the existing `.eh_frame` rules for `DW_OP_call_frame_cfa`. macOS writes a UUID-matched dSYM with `__DWARF` sections and debugger-only frame rules. A slice is a 16-byte record with `T *ptr` at offset 0 and `size_t len` at offset 8. Stack homes use `DW_OP_fbreg`, including scalar spills where liveness establishes a valid location.

[M17a implementation and verification](M17a-REVIEW.md)

#### M17b — Live register, spill and composite locations

After register allocation, the compiler records named values live at entry, through and after each final LIR operation. The machine encoders supply PC ranges and register transfer points. Debug location lists use the assigned register or stack home, track emitted transfers, and stop when a value no longer has a known location. A split slice uses an eight-byte piece per member. Constants use `DW_OP_stack_value`, and a bare piece describes a field that is unavailable at that PC. Linux ELF and Mach-O dSYM use the same location emitter. [M17b implementation and verification](M17b-REVIEW.md)

#### M17c — Optimized multi-TU debugger coverage

The debugger workflow builds the complete `sc_inspect`, `sc_wav` and `sc_img` CLIs with native optimizations, checks DWARF structure and inspects real caller and vector-loop frames on Linux SSE2, AVX2 and AArch64. For a declaration in a compound statement, the local's lexical range begins after its declaration. The final control flow also has to reach that declaration before DWARF emits a stack location. This keeps scalar fallback stack slots unavailable at vector-loop PCs that share the scalar source line. [M17c implementation and verification](M17c-REVIEW.md)

#### M17d — Release verification

The release gate checks DWARF and live values on Linux SSE2, AVX2 and AArch64, including split slices and caller frames. It checks Mach-O dSYM reproducibility and signatures on Linux, native code and unwind against v16.0.0, CPU-1 benchmarks, and independent `make dist` builds. [v17.0.0 release notes](RELEASE-v17.0.0.md)

### 4.16 M18 — Irregular integer workloads

The freeze on new `sc_*` built-ins and intrinsics continues through M18.

#### M18a — `sc_pack` baseline

The four-file streaming CLI uses independent 16 KiB blocks with a byte-oriented LZ77-style codec, stored fallback, and IEEE CRC32 for each block and the full stream. Hash-table match finding, literal and match tokens, overlapping forward copies, and variable-size slice checks use the existing Safe C23 compiler. An independent Plain C `-O3` implementation supplies an output and timing reference. The test matrix compares valid and malformed inputs across six backends. The benchmark verifies output bytes and stderr on every pair. [Tool and format specification](../tools/sc_pack/README.md)

#### M18b — Narrow scalars and correlated ranges

In functions without selected SIMD, native promotion covers nonvolatile, definitely initialized one-, two-, and four-byte integer locals and parameters whose addresses stay local. Functions with selected SIMD keep their existing narrow-slot allocation. Promoted stores preserve the original sign or zero extension. Mask and shift ranges use the promoted operand type. An affine or correlated sum can remove a slice check only when the analysis proves the sum fits and covers every path to the access. Reassignment and possible alias writes invalidate affected range facts.

#### M18c — Checked byte prefixes

The optimizer carries cursor bounds through checked post-increment reads and updates proven to fit the remaining slice. On native lookahead paths, the first successful checked read establishes the ordering needed to interpret an unsigned remaining-length guard. Later constant offsets within the proven extent can use the same guard.

Eligible byte comparisons and forward copies use a precomputed prefix limited by both slice extents. A comparison may finish on a mismatch. Exhaustion traps only when reaching the first invalid element. Earlier copy writes remain visible, including writes that feed later reads in an overlapping match. The decoder retains a cold exhaustion trap. Match search also retains its first probe, hash-table extent, and match-list capacity checks.

#### M18d — Release verification

The release gate covers all four CLIs, optimized and standalone GDB frames, DWARF and unwind parity, Mach-O signatures and dSYM UUIDs, fixed-seed Fil-C mutation and replay, CPU-1 benchmarks, and reproducible source archives. [v18.0.0 release notes](RELEASE-v18.0.0.md)

### 4.17 M19 — Mach-O checked argv

On arm64, dyld enters the generated `main` through `LC_MAIN` with `argc` in `w0`, `argv` in `x1`, and a 16-byte-aligned stack. On x86-64 the corresponding registers are `edi` and `rsi`, and `rsp + 8` is 16-byte aligned at entry. The checked subscript compares the index against `argc` before dereferencing `argv`, including when `argc` is zero and `argv` is null. The program returns its integer exit status through the Darwin startup path.

File I/O and arena mapping call Darwin's `open`, `read`, `write`, `close`, `mmap`, and `munmap` through chained binds. The linker finalizes fixups before computing the executable UUID and signed page hashes. With `-g`, both Mach-O targets emit a companion DWARF 5 dSYM whose UUID matches the executable. [ADR 0005](adr/0005-macho-runtime-and-argv.md) · [v19.0.0 release notes](RELEASE-v19.0.0.md)

---

## 5. Verified Host Environment Facts
- **Fil-C:** `/opt/fil/bin/filcc` (`clang 20.1.8`, Fil-C `0.687`, glibc `2.43` exporting `pizlonated_free_sized` and `pizlonated_memset_explicit`).
- **Host Compilers & Inspectors:** `clang`/`opt`/`llc`/`llvm-readobj`/`llvm-objdump` `23.1.5`, `gcc` `16.2.1`, `readelf`/`objdump` `2.47`, `make` `4.4.1`, `/lib64/ld-linux-x86-64.so.2`.
- **Cross-Emulators:** `qemu-aarch64` `11.1.4`, `wine` `11.23 (Staging)`.
- **Filesystem:** `/tmp` is mounted `noexec`; all compiled binaries live under `build/`.

---

## 6. Approved Coverage Limits

A milestone description states the full guarantee. When a review approves a narrower implementation, record the limit here in the same change. Mark the code that enforces the limit with its ID in a comment. `make spec-limits` fails if an ID appears in `src/` or `tools/` without a row below, or if a row has no matching code marker. Remove the row and the marker together when the limit is lifted.

| ID | Limit | Approved in | Enforced in |
| --- | --- | --- | --- |
| `SPEC-LIMIT-M18B-SIMD-NARROW` | M18b narrow scalar promotion does not apply to functions with selected SIMD. Those functions keep the narrow-slot allocation from earlier releases so the vector loop and its scalar continuation share one interference graph. Promoting them caused the WAV peak vector loop to fall back to scalar code. | M18b review | `src/backend/loop.c` |
