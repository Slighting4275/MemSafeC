# Changelog

All notable milestones of **MemSafeC (`safec23`)** are documented in this file.

## [Unreleased]

### Programs to update

The v21.0.0 checker accepted some programs that could use an arena reference after reset, access data while a scoped worker could write it, or release a lock that the caller still relied on. The new checks reject these patterns.

- **Mutexes and guards.** Initialize a mutex in place with `{}` instead of `{0}`. Remove copies, assignments, by-value arguments and `thread_local` storage, including for records containing a mutex. Manual lock and unlock calls require a named address such as `&object.mu`. A helper taking `ScMutex *p` can acquire its own guard with `sc_lock_acquire(p)`. Calling `sc_mutex_unlock(p)` is `SC0703`. Moving a guard carries its borrow with it. Returning a guard for a local mutex is `SC0402`.
- **Overlapping arguments.** Give a function one mutable path to each object. Passing both a whole record and a slice of its buffer can conflict (`SC0401`). The image tool now stores the buffers separately. [Replacing a reference through a single argument](verification/summary_replace_one.sc) remains valid.
- **Scoped threads.** Wait for the scope to end before reusing data lent exclusively to a worker. Copying a pointer or record does not end that loan.
- **Indirect references.** Finish using references before resetting their arena. The checker follows reads, writes, takes and destructor accesses through nested fields and considers each possible borrow at control-flow joins. It may conservatively reject updates through a list built in a loop. A library storing a reference behind a movable `_Owned` pointer must use storage with static lifetime.

See [ADR 0010](docs/adr/0010-mutexes-and-borrows.md) for the rules and the tests that exercise them.

### Host builds and verification

- **Build inputs.** The Makefile maps the checkout root to `.` with `-ffile-prefix-map`, `-fdebug-prefix-map` and `-fmacro-prefix-map`. It preserves a supplied `SOURCE_DATE_EPOCH`, defaults to the last Git commit time and uses `0` in source archives. With `-Wdate-time` and `-Werror`, builds reject date and time macros.
- **Fil-C 0.687.** The upstream toolchain showed ASLR-sensitive code generation. Repeated `-O2` builds of the same preprocessed ABI input first differed in `FilPizlonatorPass` on the module (dump 272). Access-check origin records changed order and the object code differed. None of the tested flags made the object reproducible under normal ASLR. The host build keeps its existing code generation and safety checks.
- **Local validation.** All seven local safety gates and `verify-filc-policy` passed at `f72cf1b`. At `354868d`, two independent `build/safec23` binaries still differed in `.text`. Their compiler outputs matched in 3,360/3,360 comparisons across 210 units and 16 configurations, including exit status, diagnostics and output files.
- **Native macOS coverage.** [Run #52419336936](https://github.com/Slighting4275/MemSafeC/actions/runs/52419336936) of `macos-smoke.yml` passed at `f72cf1b`. The `ubuntu-24.04` cross-build took 1m 45s. Native checks passed on Apple Silicon (`macos-26`, 25s) and Intel (`macos-15-intel`, 39s).
  Both architectures passed `macho-runtime` (`runtime_probe`), `macho-argv` (`argv_probe`) and `macho-owned-arrays` (`owned_0`, `owned_1`) in default and debug builds. The runners checked signatures with `codesign --verify --strict` and debug symbols with `xcrun dwarfdump --verify`. Batch LLDB sessions injected runtime failures and checked the expected traps.
- **Linux and legacy limits.** Linux `make pre-tag` still exits with status 2 because the foreign Mach-O trampoline is unfinished. At `c68746c` it reported zero failures and three unsupported checks, now covered on native macOS. The separate `make test` suite still lacks [eight pre-existing ABI rejection fixtures](verification/gd5_rejection.sha256) in `m5a_abi/` and `m5b_bf/` locally. The native coverage objects were also unavailable.

### Self-hosting progress (Stages 16b–19b)

- **Stage 16b (`src/sema/ctype.sc` + `src/sema/ctype_host.c`, `ec3bb4f`, musl CI Run #195):** Completed Stage 16 as the 16th standalone `SELFHOST_HOSTS` module (`split == 1`), verified by GitHub Actions musl CI (`53112496804`, 7/7 gates passed) and synced to `main`.
- **Stage 17a (`src/sema/ast_query.sc` + `src/sema/ast_query_host.c`, `25d452b`, musl CI Run #197):** Self-hosted AST operand/statement-part queries as the 17th standalone module (`split == 1`), cutting `sema/ast_query_host.i -> sema/ast_query_host.o` over as the 6th proved route (`--storage` / `verification/gd17.mk`), verified by GitHub Actions musl CI (`53121628233`, 7/7 gates passed).
- **Stage 17b (`src/sema/checks.sc` + `src/sema/checks_host.c`, `22010cd`, musl CI Run #199):** Self-hosted safety check plans, evaluation order, and arithmetic/subscript plans as the 18th standalone module (`split == 1`), cutting `sema/checks_host.i -> sema/checks_host.o` over as the 7th proved route (`--expressions` / `borrow-refinement.sha256` 176/176), verified by GitHub Actions musl CI (`53129323497`, 7/7 gates passed).
- **Stage 17c (`src/sema/exits.sc` + `src/sema/exits_host.c`, `37ea556a` -> `de969240`, musl CI Run #202):** Self-hosted scope-exit planning, drop-plan classification, and drop-flag helpers as the 19th standalone module (`split == 1`, 9 proof routes), adding the `verification/exits_units.h` 99-control wrapper-proof decoder (`validator-refinement.sha256` 79/79) along with bounded 4-worker `test_shared_headers` parallelism and 2400s/60m CI timeout headroom (`de969240`), verified by GitHub Actions musl CI (`53184138909`, 7/7 gates passed).
- **Stage 17d (`src/sema/typeck.sc` + `src/sema/typeck_host.c`, `cb1be552` -> `ad3665f4`, musl CI Run #204):** Self-hosted typeck core, multi-TU symbol mangling, and constant folding as the 20th standalone module (22 checked `.sc` modules total, `split == 1`, 10 proof routes, 382 shared-header orders), completely removing `<stdckdint.h>` across all 7 `ckd_*` sites and cutting `verification/ownership_test.c:6` and 9 live validator modes over with zero validator-rule edits; verified by GitHub Actions musl CI (`53225249544`, 7/7 gates passed) and synced to `main` (`ad3665f4`), with untouched Stage 0 twins and static C `src/sema/builtins.c` preserved.
- **Stage 17e (`src/sema/typeck.sc` Tier 1 + Tier 2 core expansion, `156b65d4` -> `33b114f0`, musl CI Run #206):** Expanded `src/sema/typeck.sc` from 809 lines / 23 exports to 2,082 lines / 56 exported `tc_*` functions covering Tier 1 + Tier 2 non-recursive semantic decision cores—assignability, pointer/arm joins, write-target/lvalue/lock checks, tagged-union & omission validation, scoped symbol/multi-TU tag merge, `spawn`/`cell`/`ckd_*`/`sc_bytes` call contracts, and `_Generic` selection—with zero proof-surface or build-system churn, verified `-O0` `RLIMIT_STACK=3072 KiB` headroom, 1,596 Stage 0 differential comparisons, 28 planted-fault detectors, and 9 OOB slice traps; verified by GitHub Actions musl CI (`53240945918`, 7/7 gates passed) and synced to `main` (`33b114f0`), completing Stage 17.
- **Stage 18a (`src/mir/lower.sc` + `src/mir/lower_host.c`, `8e1114c6` -> `d060d92`, musl CI Run #208):** Self-hosted the MIR lowerer Tier 1 pure core as the 21st standalone `SELFHOST_HOSTS` module (`src/mir/lower.sc` [660 lines, 22 exports, zero `__unsafe`, zero heap, zero recursion] + `src/mir/lower_host.c` [2,604 lines], 23 checked `.sc` modules total, `split == 1`, 11 proof routes), cutting all 12 `check_validator_input` modes + `gd19_check` (489 refusals, exact counters) + `GD4`/`GD5`/`GD6` `-DSC_VERIFY_CONDITION` over to `mir/lower_host.{c,i,o}` with zero validator-rule edits and preserving untouched Stage 0 `src/mir/lower.c` and header-only `src/mir/mir.h` / `src/mir/lower.h`; qualified across 422 shared-header orders, 23/23 `.sc` corpus AST parity, 829 Stage 0 differential comparisons, 16 planted-fault detectors, 235 dual-backend harness queries, and 7 OOB slice traps; verified by GitHub Actions musl CI (`53254967474`, 7/7 gates passed, 40m 42s) and synced to `main` (`d060d92`).
- **Stage 18b (`src/mir/lower.sc` Tier 2 core expansion, `0fe80903` -> `76ae67c`, synced on `main`):** Expanded `src/mir/lower.sc` from 660 lines / 22 exports to 1,333 lines / 36 exported `mir_*` functions (`src/mir/lower_host.c` 2,604 -> 3,153 lines) covering Tier 2 Ranks `#1–#6`—iterative `mir_may_rewrite_worklist`/`mir_root_variable_idx`, `mir_drop_beside_plan`/`mir_selected_owner_idx`/`mir_keep_owner_ok`, `mir_place_select_idx`/`mir_collect_selects_plan`/`mir_borrow_selected_plan`, `mir_hold_owners_plan`/`mir_finish_value_plan`/`mir_check_evaluated_plan`, `mir_lower_expr_entry_plan`/`mir_lower_expr_exit_plan`, and `mir_plan_tu_funcs`—eliminating 3 recursive host walks with zero proof-surface or build-system churn, verified `-O0` `RLIMIT_STACK=3072 KiB` headroom, 2,012 Stage 0 differential comparisons, 30 planted-fault detectors, 297 dual-backend queries, and 16 OOB slice traps.
- **Stage 19a (`src/check/flowck.sc` + `src/check/flowck_host.c`, `37a541f6` -> `bf5f47e4`, musl CI Run #212):** Self-hosted flow-sensitive nullability and tagged-union checking as the 22nd standalone `SELFHOST_HOSTS` module (24 checked `.sc` modules total: 22 standalone + frozen 2-module `--lib-split` storage bundle; `split == 1`, 11 proof routes unchanged, `validator-refinement.sha256` 79/79, `borrow-refinement.sha256` 176/176): `src/check/flowck.sc` (448 lines, 7 exports; pure Safe C23 `<stddef.h>`/`<stdint.h>` only, zero `__unsafe`, zero heap, zero `<stdckdint.h>`, zero `<math.h>`, zero recursion) + `src/check/flowck_host.c` (255 lines, `sc_check_flow` ABI preserved with compile-time `static_assert` parity and bounded stack-with-heap-fallback marshaling) + shared `src/check/` Makefile self-host emission plumbing, keeping Stage 0 `src/check/flowck.c` untouched; added 4-worker POSIX `fork()`/`waitpid()` parallelization to `test_fixed_point` (`run_fixed_point_modules`, `SELFHOST_JOBS` clamped `[1, 8]`) cutting standalone `selfhost-wf-test` to `4m54.2s` / `4m49.7s`; verified by GitHub Actions musl CI (`53277950718`, 7/7 gates passed, `40m 9s`, Artifact ID `18459136959`, SHA-256 `640df25e...0b84cb2`) and synced to `main` (`bf5f47e4`).
- **Stage 19b (`src/check/lockck.sc` + `src/check/lockck_host.c`, code commit `b97a109c`, local dual-toolchain 8/8 PASS, GitHub Actions musl `safety.yml` pending dispatch for this docs HEAD):** Self-hosted MIR lock-discipline checking (`[[sc::guarded_by]]` / `[[sc::requires_lock]]` / `ScMutex` / `ScLockGuard`) as the 23rd standalone `SELFHOST_HOSTS` module (**25 checked `.sc` modules** total: 23 standalone + frozen 2-module `--lib-split` storage bundle; `split == 1`, 11 proof routes unchanged, `validator-refinement.sha256` 79/79, `borrow-refinement.sha256` 176/176): `src/check/lockck.sc` (975 lines, 12 exports; pure Safe C23 `<stddef.h>`/`<stdint.h>` only, zero `__unsafe`, zero heap, zero `<stdckdint.h>`, zero `<math.h>`, zero recursion, zero `sync.h` leakage) + `src/check/lockck_host.c` (769 lines, exact `sc_check_locks` ABI, compile-time `static_assert` parity suite, lean stack fast-path with overflow-checked `calloc` fallback, O(1) span-hash interning, exact 8-variant `SC0703` emission), keeping Stage 0 `src/check/lockck.c` untouched; bumped `HEADER_ORDER_BUF` (`16 -> 32 KiB`); passed local dual-toolchain 8/8 qualification on glibc Fil-C 0.687 (`36f07a2`, `798.20s` / `13m18s`) and musl Fil-C 0.687 (`e7947f0`, `669.99s` / `11m10s`) with `0` omitted cases, `-O0` `RLIMIT_STACK=3072 KiB` PASS, `508` shared-header orders (`208` shared slice definitions), `25/25` `.sc` corpus AST parity, 5-target fixed point (`0` diffs), `44/44` prior standalone + `6/6` storage (`50/50`) outputs byte-identical, cross-toolchain byte-identical `lockck_sc.c` (`b11d8b3cb620897d75a6c936aed18c3c84aaef5414ece4cb873f22599c6f03c5`) and `lockck_sc.h` (`c47da8837a64a85bcd9ad5275091d3fed97d1ddd5e91698e9c74af96b58caaf7`), and white-box Stage 0 differential oracle (`tests/selfhost_lockck.{h,c}`) + dual-backend harness (`tests/selfhost/lockck_harness.sc`) covering `8` edge-case families (`40` differential comparisons including 260-mutex heap-fallback, 72-span rehash/dedup, and 12 end-to-end Safe C23 programs), `14` planted faults detected, `32` dual-backend harness queries, and `8` OOB slice-trap probes.

## [21.0.0] - 2026-12-28

v21.0.0 refuses programs with data races and stale borrows that v20.7.0 accepted. It also joins lines that end in `\` before anything else, as C does, which can change what a program does. Some programs that built before need a change, so this is a major release.

### Programs to update

- **Read this first: a `//` comment that ends in `\`.** The next line is now part of the comment, as in C. It was code in v20.7.0. The program still compiles, and the new warning `SC0106` points to each one. Remove the `\`, or use `--Werror` to make it an error.
- **`SC0703`, locks:** Guarded data can no longer be used after its guard has been given away, in the order the program runs. `g += rel(k)` is refused when `rel` takes the guard `k`. Finish the work on `g` first, then give `k` away. The same holds for a guard that a callee may release through a pointer, and for a reference that is used after the release.
- **`SC0703`, destructors:** A destructor can no longer have `[[sc::requires_lock(m)]]`. Take the lock inside the destructor.
- **`SC0401`, borrows of globals:** A borrow can no longer be used after a call through a function pointer, or a destructor, that may write to the global. Take the borrow again after the call.
- **`SC0110`, attributes:** Remove the parentheses from `[[noreturn()]]`, `[[maybe_unused(1)]]` and the like.
- **`SC0225`, built-ins as values:** `ckd_add`, `ckd_sub` and `ckd_mul` can only be called. Call them in a function of your own and use a pointer to that.
- **`safec23 pkg build --backend=clang`** is `SC0801`. It built with `filcc` before. Leave the option out, or name `filcc`.
- **Scripts that run `emit-c` or `bindgen`:** A failed write, for example on a full disk, is now `SC0006` with exit status 1, not 0.

### Architecture: one answer to each question (`refactor/architecture-deepening`)

- **`sc_cell_set` in native code (`src/backend/lir.c`):** The new value was written into the cell field by field, so a value that reads the same cell saw a mix of old and new. `sc_cell_set(p, (struct C){ .a = sc_cell_get(p).b, .b = sc_cell_get(p).a })` lost a field. The value is now complete before the cell changes, as with `filcc` and as `sc_cell_replace` did.
- **Calls through a pointer (`src/check/threadck.c`):** A borrow of a global may not be used if a call in between can access that global. The check did not see calls through a function pointer that a global holds, and it ignored borrows kept in a local across any call through a pointer. Both are `SC0401` now, as for a direct call. A call through a pointer counts as a call of every function whose address the program takes.
- **Functions named like a lock built-in (`src/check/threadck.c`):** `check` took a function of the program named `sc_mutex_lock` for the real one, so an empty function counted as taking the lock. It is now an ordinary function. `build` refused such a program already.
- **Failed writes of `emit-c` and `bindgen` (`src/driver/output.c`):** `emit-c` and `bindgen` ignored a failed write, for example on a full disk, and exited with 0. They now report `SC0006`, as `emit-c --lib` did.
- **One module builds programs (`src/driver/build.c`):** `safec23 build` and `safec23 pkg build` each had their own copy of the code that calls a backend and reports its failures. `pkg build --backend=clang` built with `filcc` without a word. It is now `SC0801`, as for `build`.
- **One test harness (`tests/test_check.c`, `tests/test_process.c`):** Eight tests had their own code to check a program, build it, run it or search the emitted C23. They share one now, and the M5a and M5b tests share the code that builds their matrix. A program with a result to compare is built with `filcc`, natively, and natively with `--retain-bounds-checks`. The front end of the shared harness runs every step that `check` runs, which seven of the old ones did not. `test_check_test` runs ten wrong expectations and requires that each one fails.
- **Every built-in is a row of one table (`src/sema/builtins.c`):** The 14 built-ins for cells, locks and threads were declared by hand and recognized by name in five files. They are rows of the table now, and a call knows its row. Generated code is the same.
- **Built-ins as values:** `check` accepted `ckd_add` as a function pointer, and then neither backend could build it. It is `SC0225` now, as for `sc_memcpy`. For a built-in that `filcc` can point to, such as `sc_getpid`, native code reported an undefined function and advised to link an object. It is `SC0802` now, and says what to write instead.
- **`sizeof` of a spawn:** `sizeof(sc_thread_spawn(f, x))` was accepted, and then the emitted C23 did not compile. It does now.
- **One way to visit the parts of an expression or statement (`src/sema/ast_query.c`):** Ten functions in five files each listed the operands of every kind of expression, so a new kind had to be added to all of them. They ask `sc_operand` and `sc_next_part` now. The five copies of the test for an assignment operator are one, in `src/front/token.h`. Generated code is the same.
- **Locals of a `switch` (`src/check/threadck.c`):** In the summary of what a function does to globals, a local declared inside a `switch` hid the global of the same name until the end of the function. A write to that global after the `switch` was missed, and a borrow of it could be used after the call. That is `SC0401` now.
- **Destructors and borrows of globals (`src/check/threadck.c`):** The compiler calls a destructor at the end of a scope, for a value that an assignment replaces, and for a result that nobody takes. The check for borrows of globals did not see these calls. A borrow could be used after a destructor had written to the global. That is `SC0401` now, as after a call in the source. A value that may have moved away counts as dropped.
- **Destructors that require a lock (`src/sema/typeck.c`):** A destructor with `[[sc::requires_lock(m)]]` was accepted, and then ran where nobody held the lock. It is `SC0703` now. The destructor can take the lock itself.
- **One plan for the order of a call (`src/sema/checks.h`):** `sc_call_plan` says what a call goes through and `sc_call_holds_arg` which arguments must be copied before a later one runs. `sc_index_plan` now also says whether the base of a subscript comes first. Seven places worked out the type of the called function themselves. Generated code is the same.
- **One table of diagnostic codes (`src/common/diag_codes.c`):** The 136 codes were only text at each use. 72 of them were not in `docs/DIAGNOSTICS.md`, and no test named 30. Each code has a row now, with its meaning, its help, and whether `build` offers an edit after it. Before, a help text was what turned the offer on. The documentation has the same table. `diag_codes_test` requires that every code is in the table, the documentation and a test. It has 22 programs and 6 commands for codes without a test. For two codes, `SC0126` and `SC0303`, no program is known, because another check comes first.
- **Help for package errors (`src/common/diag.c`):** `safec23 pkg` printed its errors itself, so the help texts of `SC0901` to `SC0908` never appeared. They do now.
- **Tests:** `builtins_wf_test` runs each of the 58 built-ins with `filcc` and natively, and requires the same result. For locks and threads, native code must refuse the call.
- **One row for each module written in Safe C23 (`Makefile`, `tests/selfhost_wf_test.c`):** A new module had to be added in about ten places. The Makefile has one list now, `SELFHOST_HOSTS`, and the rules for the generated files, their headers and stage 0 come from it. The test has one row, with the types its header must show and hide, its use from C, and its own checks. A `.sc` file without a row fails the test. `filc_policy.c` still has a list of its own, because it checks the one in the Makefile.
- **Locks are checked in the order the program runs (`src/check/lockck.c`):** The check for locks had a control flow graph of its own, which did not follow the order of operands and lost some references. It works on the MIR now, as the checks for moves and borrows do, and is a third as long. ADR 0009 describes it. These programs had a data race that `check` accepted. They are `SC0703` now:
  - An operand gives the guard away before the guarded data is used: `need(rel(k))`, `g += rel(k)`, `ga[rel(k)]`, `f(&g, rel(k))`.
  - The guard is released through a pointer to it, in the same function or in a callee.
  - A reference to guarded data is stored through a pointer or by a callee, or a callee gives back a guarded array, and it is used after the release.
  - A destructor reads guarded data after the release.
- **Locks in code that cannot run:** The body of `if (false)` may now use guarded data without its lock.
- **Wine runs in the tests (`tests/test_process.c`):** Test programs that ran together on one Wine prefix could hang, time out, or see exit status 0 from a program that trapped. They shared one `wineserver`, which signals threads by process ID, but `firejail` gives each run process IDs of its own. The signals reached the wrong processes. A run now locks its prefix, so the others wait, and a run without a time limit gets one of 300 seconds.

### Lines that end in `\`, and attributes without arguments (`fix/splices-and-attribute-arguments`)

- **Lines that end in `\` (`src/front/splice.h`):** As in C, such a line is joined with the next one before anything else is read. A name, number, string, character, comment or directive can now go on in the next line. Before, only operators could, and the rest was an error or two tokens. Both lexers read the joined text, so none of their functions handles this any more. Messages still point to the place in the source.
- **A comment can now be longer:** The line after a `//` comment that ends in `\` belongs to the comment, as in C. It was code before, so this can change what a program does. The new warning `SC0106` points to such a `\`, and `--Werror` makes it an error. There is none if the next line is blank or a `//` comment too. Only a test in this repository has such a comment.
- **CR LF:** A `\` before CR LF also joins two lines. This was `SC0104`, so a macro over several lines did not work in a file with such line ends.
- **Pasting (`src/front/pp_expand_host.c`, `src/front/pp_expand.c`):** `##` leaves line splices out of what it joins, as `#` already did.
- **Attributes without arguments (`src/front/parse.c`):** `[[noreturn()]]` and `[[maybe_unused(1)]]` are now `SC0110`, and so are parentheses after `_Noreturn`, `fallthrough`, `unsequenced` and `reproducible`, also spelled as `__noreturn__`. The parentheses were ignored before. C23 allows none on any of these. `filcc` accepts them on `_Noreturn`, `__maybe_unused__`, `unsequenced` and `reproducible`. Vendor attributes such as `[[vendor::noreturn(1)]]` are still ignored with their arguments.
- **Tests:** `make selfhost-wf-test` puts a line splice into every place of each edge case of the lexer. Only the places of the tokens and errors may change. It also has 23 comments that end in `\`, with and without the warning. `tests/pass/23_line_splices.sc` is a program that divides each kind of token, and passes with both backends.

## [20.7.0] - 2026-12-27

### Digraphs and operators over line splices (`fix/pp-parse-strictness`)

- **New spellings (`src/front/lex.sc`, `src/front/lex.c`):** `<:`, `:>`, `<%`, `%>`, `%:` and `%:%:` now mean `[`, `]`, `{`, `}`, `#` and `##`, as in C23. They were errors before, or two operators in the body of a macro, so `#define F(x) %:y` got past the check of macro bodies. `#` keeps the spelling, as C23 requires. `<:<:` and `:>:>` begin and end attributes, also when only one of the two is a digraph.
- **Line splices (`src/front/lex.sc`, `src/front/lex.c`):** A `\` at the end of a line no longer divides an operator, so `a#\` and `#b` on the next line is `a##b`. `#` leaves the splice out of the string. A splice inside a name, a number or a string is still not read as in C.
- **Header names (`src/front/pp.c`):** `#include <name>` works when the first or last character of the name makes another operator with the `<` or the `>`, as in `<a:>` and `<a->`.
- **Joined brackets (`src/front/pp_expand_host.c`, `src/front/pp_expand.c`):** `##` can no longer make `[[` or `]]` out of two brackets, which are not one token in C. That is `SC0029`.
- **Tests:** `make selfhost-wf-test` compares both lexers on every string of up to five characters over `<:%>[]#`, a backslash and a new line. `tests/pass/22_digraphs.sc` is a program that uses each digraph, and passes with both backends.

### Stricter macros and commas, and a limit on generated text (`fix/pp-parse-strictness`)

Some code that compiled before is now an error. `filcc` refuses all of it as well, except what the memory limit stops. It needs `-pedantic-errors` for the names `__VA_ARGS__` and `__VA_OPT__`.

- **A comma before `)` (`src/front/parse.c`):** `f(0,)` is `SC0114`. `int f(int a,)` and `int (*g)(int,)` are `SC0112`. `static_assert(1,)` is `SC0110`. Lists in `{ }` may still end in a comma.
- **Messages (`src/front/parse.c`):** The parentheses of `[[deprecated(...)]]` and `[[nodiscard(...)]]` must have a string and nothing else, or it is `SC0110`. Before, anything was accepted there, also `[[deprecated("x",)]]`. As in C, the message can be several strings and have an encoding prefix, as in `u8"a" "b"`. This now works in `static_assert` too, which refused both. The arguments of other attributes are read as before: those of `sc::` attributes have their own rules, and those of the rest are ignored, also where C allows none, as in `[[maybe_unused(1)]]`.
- **Macros that are never used (`src/front/pp.c`):** `#define` now checks the whole body. In a function-like macro, `#` must be followed by a parameter, and `__VA_OPT__` needs its parentheses, cannot be nested, and cannot start or end with `##`. Before, a call was needed to see the error. No macro can be called `__VA_ARGS__` or `__VA_OPT__`, and `#undef` refuses those two and `defined`. All of these are `SC0029`.
- **Memory of `#` and `##` (`src/front/pp_expand_host.c`, `src/front/pp_expand.c`):** One result was limited to 1 MiB, but not all of them together. 800 strings of 500 kB took 830 MiB. The text that all `#` and `##` of a file and its includes take is now limited to 64 MiB, and more is `SC0029`. That source now stops at 125 MiB. A string takes about three bytes for each character, so the limit is about 22 million characters of strings.
- **Not changed:** The module `src/front/pp_expand.sc` is the same. `#undef __FILE__` and the like are still accepted. C23 leaves them undefined, and `filcc` only warns.
- **Tests:** `make selfhost-wf-test` has 167 written cases in place of 126 and tries the new limit on both sides. Half of the random sources give both expanders bodies that `pp.c` refuses. In the other half, four errors that `pp.c` now finds may not come from an expansion: a `#` without a parameter, and a `__VA_OPT__` without its `(`, without its `)` or inside another one.

### Self-hosted macro expansion (`feat/selfhost-stage9b-pp-expand`)

- **Tenth self-hosted module (`src/front/pp_expand.sc`):** It keeps the table of macros and expands them: calls and their arguments, `__VA_ARGS__` and `__VA_OPT__`, the macros hidden from each token, rescanning, and the limit on the work. This completes the core of the preprocessor. `src/front/pp.c` is still one file for both stages and has the directives and files. `src/front/pp_expand_host.c` owns the memory, spells what `#` and `##` make, and reports errors. Stage 0 has the C code that was in `pp.c`, now `src/front/pp_expand.c`.
- **Same results:** Tokens, spaces, spellings, errors and limits are the same as before. Arguments inside arguments no longer use the C stack, so they cannot run out of it. They are refused at the same depth.
- **Faster:** A chain of 300 macros that pass 1000 tokens along takes 22 ms in place of 257. A source full of macro calls takes about a third of the time.
- **Tests:** `make selfhost-wf-test` compares both expanders on 126 sources with written answers, each limit, 30 thousand random sources and every `.sc` and `.c` file of the repository. `tests/selfhost/pp_expand_harness.sc` must print the same 8701 expansions through `filcc` and the native backend. `tests/pp_wf_test.c` now checks the shipped expander in the middle of its work, not stage 0's copy. All ten modules reach the fixed point for each `--target`, and their headers compile in 92 orders.
- **Build policy:** `make verify-filc-policy` requires `build/safec23` and `build/tests/pp_wf_test` to link `pp_expand_host.o` and `pp_expand_sc.o` and not `pp_expand.o`. [Stage 9b](docs/SELF_HOSTING_ASSESSMENT.md#stage-9b-macro-expansion)

### Macro expansion: deep chains and lost spaces (`fix/pp-hideset-perf-and-stringify-space`)

- **Strings can change (`src/front/pp.c`):** When a macro ended in an argument that was empty, the space before that argument was lost. With `#define A(x) a x`, turning `A()c` into a string after its expansion gave `"ac"`. It is now `"a c"`, as with `filcc`. The same holds for an empty `__VA_ARGS__` or `__VA_OPT__(...)` at the end. Only strings made by `#` from macros that are already expanded can change, and only by one space at such a place. Check programs that compare or print them.
- **Not changed:** A macro that ends in `#__VA_OPT__(...)` adds no space after the string, where `filcc` adds one.
- **Deep chains of macros are fast:** Each token of an argument had its set of hidden macros computed again at every level, and the expansion limit does not count that work. 300 macros that pass 1000 tokens along took 8.7 seconds and now take 0.25. Tokens that share a set now share the result. The expansion is the same.
- **Tests:** `tests/pp_wf_test.c` checks 30 strings, neighbors with different hidden macros, and a chain of 300 macros, which must take less than a second.

### Self-hosted `#if` evaluator (`feat/selfhost-stage9a-pp-eval`)

- **Ninth self-hosted module (`src/front/pp_eval.sc`):** It evaluates the integer expressions of `#if`, `#elif` and `#embed limit(...)`: precedence, 64-bit arithmetic, signs, operands that are not evaluated, and every error with its token. `src/front/pp.c` is still one file for both stages. It expands macros, handles `defined`, gives characters their value on the target and writes the messages. `src/front/pp_eval_host.c` converts between the two. Stage 0 has the C code that was in `pp.c`, now `src/front/pp_eval.c`.
- **Same results:** Values, errors and messages are the same as before, with one exception below.
- **Stack checked once:** The preprocessor checks the stack before it evaluates an expression, not at each level. An expression nested deeper than the stack allows is still `SC0011`. The check is stricter: at `--recursion-limit=256`, the deepest expression now needs a stack of 576 KiB in place of 384 KiB. The usual 8 MiB is not affected.
- **Tests:** `make selfhost-wf-test` compares 906 thousand evaluations between `pp_eval.c` and the shipped evaluator, 235 of them with written answers, and the boundary arithmetic with exact 130-bit integers. `tests/selfhost/pp_eval_harness.sc` must print the same 5051 results through `filcc` and the native backend. The deepest `#if` is tried with 31 stack sizes. All nine modules reach the fixed point for each `--target`, and their headers compile in 74 orders.
- **Build policy:** `make verify-filc-policy` requires `build/safec23` and `build/tests/pp_wf_test` to link `pp_eval_host.o` and `pp_eval_sc.o` and not `pp_eval.o`. [Stage 9a](docs/SELF_HOSTING_ASSESSMENT.md#stage-9a-the-if-evaluator)

### Characters in `#if` have their value on the target (`fix/pp-char-sign`)

- **`'\x80'` to `'\xff'` in `#if` (`src/front/pp.c`):** These were always 128 to 255 there. In code they are -128 to -1 on every target but `aarch64-linux-gnu`, where `char` is unsigned. So `#if '\xff' < 0` chose the wrong group without a word. `#if`, `#elif` and the `limit` of `#embed` now use the value that code has. One function in `src/common/target.h` gives it to both.
- **Programs to check:** One that compares such a character in `#if`, or has one in `#embed limit(...)`, which is now refused where it is negative. ASCII characters are not affected.
- **Tests:** `tests/pp_wf_test.c` checks all 256 values in `#if`, in `#elif` and through a macro, on each target and without `--target`.

### `#elifdef` and includes no longer go wrong in silence (`fix/pp-silent-includes-elifdef`)

- **`#elifdef` and `#elifndef` (`src/front/pp.c`):** After a false `#if`, these two C23 directives were skipped like an unknown one, so the `#else` group was compiled instead. They now choose a group as `#elif` does. Mistakes in them are `SC0022` and `SC0029`.
- **A directory is not a header (`src/common/span.c`):** On many file systems a directory was read as an empty file. `#include "."` did nothing, `#embed` of a directory gave no bytes, and a directory in one `-I` path hid the header of that name in the next. A file that fails while it is read is refused too, instead of being cut short.
- **Your own `"assert.h"`:** A quoted name of a built-in header, such as `"assert.h"` or `"string.h"`, now finds a file of that name beside the source that includes it. Before, that file was ignored. `<assert.h>` is always the built-in header, and so is `safec23.h` in either form.
- **`check a.sc` looks beside `a.sc` first:** With a source path without a slash, the `-I` directories came before the source's own directory, so `a.sc` and `./a.sc` could include different files. Both now look beside the source first.
- **Programs to check:** One that has `#elifdef` or `#elifndef`, a file named like a built-in header beside its sources, or two headers of one name, one of them in the directory it is compiled in.
- **Tests:** `tests/pp_wf_test.c` has 15 cases of the two directives and 17 of the search, each with `-I` and with the directories of a package.

### Self-hosted lexer (`feat/selfhost-stage8-lex`)

- **Eighth self-hosted module (`src/front/lex.sc`):** It holds the lexer: blanks, comments and line splices, keywords, numbers, character and string literals, operators and the names of the token kinds. It is the first module of the front end. `src/front/lex_host.c` keeps the token vector, interns names, converts floating literals and reports errors. `lex.h`, `token.h` and their callers are unchanged. Stage 0 keeps `src/front/lex.c`, also unchanged, which `build/safec23` no longer links.
- **Same tokens, faster:** Every token, error and message is the same as before. Lexing the compiler's own sources takes about half the time, because a name is compared only with keywords of its length and most float and string literals no longer allocate.
- **Tests:** `make selfhost-wf-test` compares every field of 6.2 million tokens, and 115 thousand errors, between `lex.c` and the shipped lexer: 351 edge cases in ten surroundings each, every short string over five alphabets, the project's own sources and 50 thousand mutations of them. `tests/selfhost/lex_harness.sc` must print the same tokens through `filcc` and the native backend. All eight modules reach the fixed point for each `--target`, and their headers compile in 58 orders.
- **Build policy:** `make verify-filc-policy` requires `build/safec23` to link `lex_host.o` and `lex_sc.o` and not `lex.o`. [Stage 8](docs/SELF_HOSTING_ASSESSMENT.md#stage-8-the-lexer)

### Malformed float literals are errors (`fix/reject-malformed-floats`)

- **No more silent numbers (`src/front/lex.c`):** `1e`, `1e+` and `1.0e-` have no digits in the exponent, and `1.5'`, `1.'5`, `1'.5`, `1e'5` and `1''0.5` have a digit separator without a digit on each side. All of them compiled as if the mistake were not there. They now report `SC0029`, "invalid numeric literal after preprocessing", as malformed integers do.
- **Preprocessing is unchanged:** `##` can still complete `1e` to `1e5`, `#` can still spell it, and a skipped `#if` group may hold it.
- **Not changed:** `1e400` is still infinity. Hexadecimal floats such as `0x1p3`, and floats without a digit before the point such as `.5`, are still not supported and are refused.
- **Programs to check:** A program with such a literal no longer compiles. Correct the literal.
- **Tests:** `tests/pp_wf_test.c` refuses 49 malformed literals and checks the value of 20 valid ones. `tests/no_unsafe.c` checks and builds five malformed ones with both backends.

### Long float literals keep every digit (`fix/long-float-literals`)

- **Wrong constants fixed (`src/front/lex.c`):** The lexer copied a `float` or `double` literal into 128 bytes before converting it, and dropped what did not fit without a message. A literal of more than 127 characters, not counting digit separators, could lose its exponent, its last integer digits or the digit that decides the rounding. `1` with 130 zeros and `.0e-130` became about 1e126 instead of 1. Literals of any length are now converted in full.
- **Programs to check:** Only programs with such a literal change. Compile them again.
- **Tests (`tests/pp_wf_test.c`):** Ten literals of 127 to 5005 characters.

### The bit sets are written in Safe C23 (`feat/selfhost-stage7-bitset`)

- **Seventh self-hosted module (`src/common/bitset.sc`):** It holds the word loops of the bit sets that the borrow checker, the region checker and the back ends use: set, clear, test, clear all, copy, union, intersection, difference, equality, common bits and count. `src/common/bitset_host.c` allocates the words and passes each set on as a slice. `bitset.h` and its callers are unchanged. Stage 0 keeps `src/common/bitset.c`, also unchanged, which `build/safec23` no longer links.
- **The proofs read what is linked (`verification/bitset_units.h`):** `bitset` is the first self-hosted module that live proofs read. `build/safec23` compiles its two objects from `selfhost/bitset_sc.i` and `common/bitset_host.i`, and `--bitset`, `--loan-state`, `--borrow-transfer`, `gd15_helpers` and `gd17_source` read the same two files. They match both units as a whole, derive that no bounds check can fail for a set that `sc_bitset_new` made, and refuse 68 changes to checks, guards, loop bounds and slice lengths. Stage 0's `bitset.i` is refused in place of either file.
- **Header orders (`tests/selfhost_wf_test.c`):** `make selfhost-wf-test` compiled the module headers in every order, which would have been 5040 for seven. It now compiles all of them forward and in reverse and every ordered pair, 44 in all, and uses each header in each. A slice type that two headers define must have the same bytes in both.
- **Tests (`tests/selfhost/bitset_harness.sc`, `tests/selfhost_bitset.c`):** The gate compares both implementations at ten widths from 0 to 1000 bits, with bits out of range, sets of different widths, bits past the width and a set with itself. It plants a fault in each of 12 operations and must find it, and it runs the module on both backends.

### The target table is written in Safe C23 (`feat/selfhost-stage6-target`)

- **Sixth self-hosted module (`src/common/target.sc`):** It holds the facts about the five targets, the exact lookup of a `--target` name and the list of targets in `--help`. It is the first module from the core of the compiler. Behavior and messages are the same as before.
- **Two implementations of one header (`Makefile`):** Stage 0 needs a target table to emit any module, so it cannot link this one. It keeps the C table, `src/common/target.c`, which is unchanged and which `build/safec23` no longer links. `build/safec23` links `src/common/target_host.c`, which finds the host and converts the result, over the emitted module. `target.h` is unchanged.
- **Strings for C callers:** Triples and the help text are `const uint8_t[_Slice]` literals that end in an explicit `\0`, which their length counts.
- **Tests (`tests/selfhost/target_harness.sc`, `tests/selfhost_target.c`):** `make selfhost-wf-test` compares both tables field by field on every target, on the default for each host and on 3055 names that must be refused, and runs the module on both backends. The fixed point now holds for the host and for each `--target`, for all six modules. The six headers compile together in all 720 orders.
- **Proof policy (`docs/SELF_HOSTING_ASSESSMENT.md`):** Before a source that a proof reads is ported, the proof must read the code that `build/safec23` links, not the C copy that only stage 0 uses.

### Every dependency comes from the registry its manifest asks for (`fix/pkg-dep-confusion-and-path-traversal`)

- **Dependency confusion closed outside the solver (`src/pkg/graph.c`):** The solver does not see the manifests of `url` packages, and knows registry packages only by their index entries. Their registry dependencies were then found by name alone, so a library could get `core` from another registry, or 1.0.0 when it asked for `^5.0`. Each one is now checked for its registry and its version, wherever the manifest that declares it is: in the app, a `path` or `url` library, a `path` package inside an archive, or a registry package. `--locked` runs the same check.
- **Which registry that is:** `core = "^1.0"` in a `url` library means the app's default registry, as it does in a `path` library. A library's own `[registries]` are looked up before the app's. In a package from a registry it means that registry, and the app's names do not count. A name that nobody defines is an error.
- **Clear errors:** `registry package 'core' was not resolved by solver` is gone. The message now names the package, the requirement and the registry, and what was selected instead. If a `url` library needs a registry package that nothing else does, it says to add it to the app's `[dependencies]`.
- **`path` dependencies stay in their archive (`src/pkg/graph.c`):** `path = "../../../../outside"` in a downloaded package was followed out of the package cache. A `path` that leaves the archive, by `..` or by a symbolic link, is now an error. Absolute paths already were. `path = "sub"` within a `url` archive still works. `pack` and `registry-add` still refuse `path` dependencies.
- **Published packages use one registry (`src/pkg/pack.c`, `src/pkg/registry.c`):** `pack` and `registry-add` refuse `registry = "..."` on a dependency, also for an undefined name, and `[registries].default`. The index would not have recorded either.
- **Index entries (`src/pkg/index.sc`):** A dependency with a `registry` that is not `null` is refused.
- **`registry-verify --tarballs`** compares the dependencies of each index entry with the archive's `safec23.toml`. It reports missing, additional and repeated ones, a different requirement, and a manifest that `registry-add` would refuse.
- **Programs to update:** An app whose `url` library needs a registry package that was only there by chance, or in a version the library does not accept, no longer builds. Remove `registry = "default"` from packages to be published.
- **Diagnostics:** `docs/DIAGNOSTICS.md` listed `fetch`, `pack`, `tree` and `audit` under `SC0905`. They report resolution errors as `SC0903`, and only `update` and `add` use `SC0905`.
- **Tests:** `tests/pkg_wf_test.c` refuses 23 dependency graphs, two links out of an archive and two changed lockfiles, and builds six matching apps on both backends. `tests/selfhost_index.c` has 12 more index files, and a cut-off `registry` must trap on both backends.

### One registry for each package name, and `const T[_Slice]` arrays (`fix/resolve-registry-and-slice-const-assign`)

- **Dependency confusion closed in the solver (`src/pkg/resolve.sc`, `src/pkg/resolve.c`):** Once a package was chosen from one registry, a later requirement for the same name in another got that copy without a word. A package is now its name and its registry. A version that needs the name from a second registry is passed over like any other that does not fit, so the search can still find an older one that does. If none is left, the error is `package 'core' requested from conflicting registries ('sparse+https://a' vs 'sparse+https://b')`, even if another version failed first for a different reason. The registries are compared after normalization, so `sparse+`, a final `/` and the names in `[registries]` make no difference.
- **Fewer false registry conflicts:** The solver used to stop at the first conflict it saw, and at a package loaded for a choice it had since undone. Both now count as steps back.
- **`SC0229` for records with `const T[_Slice] a[N]` (`src/sema/typeck.c`):** Such a record could not be assigned as a whole. The parser copies the `const` of the slices' elements to the array, and the type kept it as if the slots were `const`. An array is now as `const` as its elements. `const T *a[N]` never had the fault. `const` slots, also in a nested record, are still refused.
- **Writes to `const` objects that the same fault let through:** `const struct S *s; s->a[0] = v` compiled on the native backend, and `t[0] = v` for a static or global `const T[_Slice] t[N]` compiled on both. Both are `SC0229` now.
- **Programs that need a change:** A parameter `const T[_Slice] a[N]` can write the caller's slots, so a static or `const` table no longer converts to it (`SC0214`), and two live views of one local array of slices conflict (`SC0401`), as they do for `const T *a[N]`. Pass `t[..]` to a parameter `const T[_Slice] a[_Slice]`, or declare the parameter `const` through a typedef of the array.
- **Tests:** `tests/selfhost_resolve.c` solves 51 registries through `filcc`, the native backend and `resolve.h`. `tests/pkg_wf_test.c` fetches, locks and builds apps from two registries. `tests/filcc_expressions.c` refuses 21 more programs, and `tests/types/expressions.sc` runs the accepted ones on both backends.

### The dependency solver is written in Safe C23 (`feat/selfhost-stage5`)

- **Fifth self-hosted module (`src/pkg/resolve.sc`):** It chooses the package versions: the backtracking search, the rules for yanked, `filc-c` and too new versions, lockfile pins, the limits and the choice of what to blame. Stage 0 emits it like the other four, and `build/safec23` links the result. No generated C is checked in.
- **`src/pkg/resolve.c` is the I/O side:** It reads manifests and the index, answers the solver's questions about versions with `semver.h`, and writes the messages. `resolve.h` is unchanged. Results and messages are the same as before.
- **One difference without an error buffer:** With a null or one-byte buffer, the old solver took a registry conflict, a package it could not load or a limit for an ordinary dead end and went on searching. It now stops, as it always did with a buffer. The compiler always passes one.
- **Tests (`tests/selfhost/resolve_harness.sc`, `tests/selfhost_resolve.c`):** `make selfhost-wf-test` solves 42 registries through `filcc`, the native backend and `resolve.h`, on both sides of the limits of 256 packages, 4096 steps back and 64 compared requirements, and requires a trap for two arrays that are one item short. The fixed point, the private names and the headers in one C file, now in all 120 orders, cover five modules.

## [20.6.0] - 2026-12-26

### Casts, redeclarations, `?:` and `==` check their types (`fix/sema-casts-and-redecls`)

- **Casts of records, slices and arrays (`src/sema/typeck.c`):** Only casts with a pointer on one side were checked, so `(struct Holder)n` could make a pointer out of an integer, and the native backend compiled it. Casts now convert between arithmetic types or discard a value with `(void)`. Anything else reports `SC0214`, or `SC0203` for `nullptr`, an array or a function, whose address could be cast to an integer.
- **Functions declared twice with different types:** A prototype with a missing parameter, another pointee, a `_Nullable` the definition lacks or a `_Static` it does not promise was accepted, and calls used it. All declarations of a function must now match, in one file or across files, or they report `SC0227`. `const` on a parameter that is a copy still does not matter. Differing locks and `static` were already rejected.
- **`?:` is as restricted as both of its arms:**
  - The result is `_Static` only if both arms are. A function could return `k ? s : p` as `_Static` when only `s` was. `k ? s : &x` is now an ordinary pointer.
  - Arrays of different lengths took the length of the first arm, so native code could read past the second. They now take the shorter one.
  - `nullptr` with a number or an array, and `void` with a value, report `SC0214`. A floating arm makes the result floating, so it can no longer be an index.
  - Newly accepted: `const int *` with `volatile int *`, `const int *` with `void *`, and an enum with a floating value.
- **`==` and `!=`:** Comparing a pointer with a number, pointers to different types, or records or slices reports `SC0214`. The native backend compiled all of these.
- **Programs to update:** `p == 0` must be `p == nullptr`. Null checks already recognized only `nullptr`.
- **Slices passed through a function pointer (`src/codegen/emit_c23.c`):** Passing `T[_Slice]` where the pointed-to function takes `const T[_Slice]` made `emit-c` and `--backend=filcc` write C that `filcc` rejects. The slice is now converted as in a direct call.
- **Tests (`tests/filcc_types.c`, `tests/types/conversions.sc`, `tests/multi_tu_wf_test.c`):** `type-equality` now also declares a function twice with each of its 97 pairs of types, and uses the pointer and slice pairs as arms of `?:` and operands of `==`. It checks 86 single lines and rejects six more unsound programs. The multi-TU suite declares 12 mismatched functions in either order, and runs matching ones on `filcc` and native.

### Both backends agree on operators, qualifiers and evaluation order (`fix/sema-casts-and-redecls`)

- **Operators and conditions check their operands (`src/sema/typeck.c`):** Only some operators did, so the native backend compiled `struct P b = a + 1;`, which makes a pointer out of an integer, and `a < b`, `!a` or `if (a)` on records. An operand of the wrong kind now reports `SC0214`. So does an array or function used as a condition, which is always true.
- **`const` on an array typedef applies to the elements:** `typedef int Row[3]; const Row r;` could be written through. So could a `const` slice field and a record with a `const` member, by assigning the whole record.
- **Array parameters are borrows:** `int x[2]` is a pointer to the caller's array, but the borrow checker did not see it. `two(a, a)` with two mutable parameters, or a write through a call while `&a[0]` is held, now reports `SC0401`.
- **Values without an address:** `&f().a[0]`, `f().a[0..]` and `f().a[0] = 3` report an error, since the value is gone after the expression. An array inside such a value can be an argument only if the callee cannot keep a pointer to it.
- **Calls through function pointers:** `(*f)(x)`, `(**f)(x)` and `(*add)(x)` work on native, which reported `SC0805` or a wrong name. Calling a null `_Nullable` function pointer reports an error.
- **`?:` on arrays:** `(k ? a : b)[i]` works on native, and the borrow checker follows it to both arrays. `sizeof` and `typeof` see a pointer, as in C.
- **`k ? s : &global` can be returned as `_Static`:** So can the address of a global's element or member. The address of a `thread_local` cannot.
- **Evaluation order (`src/sema/checks.c`, `src/backend/lir.c`, `src/codegen/emit_c23.c`):** Safe C23 evaluates left to right, but the C that `filcc` got left the order open. `f(s, bump(&s))` passed the changed `s`, and `filcc` rejected valid code such as `i + (i = 5)`. Native called through a function pointer that a later argument had changed. Both now evaluate operands, arguments, initializers and `base[index]` in order. An assignment evaluates its value and then its target, or the target first if that has side effects, as in `a[i++] = f()`. The move, borrow and variant checks follow the same order, so `v.i = retag(&v)` is rejected if `retag` changes the variant.
- **`volatile` reaches the emitted C:** `emit-c` and `--backend=filcc` dropped it from variables, fields, arrays and what pointers refer to, so the C compiler could remove or merge the accesses. On a slice it applied to the pointer and length rather than the elements. Slices of volatile elements now have types of their own, such as `sc_slice_v_int32_t` and `sc_slice_cv_int32_t`.
- **Emitted C that `filcc` rejected:** Functions that return a function pointer, or a `const` or `volatile` value, and slices of arrays and of function pointers now compile. So do `const` and `volatile` variables, parameters and fields that need cleanup, and owners of `const` data.
- **Compound literals:** `(int[2]){7, 8}[i]`, `(struct S){4}.v` and `sizeof (int[2]){1, 2}` parse as in C.
- **`auto`:** `auto x = c;` drops the `const` of `c`, and `auto y = 1 + 2.5;` is a `double`. It took the type of the first operand.
- **Programs to update:** `if (array)` is an error. A record with a `const` member cannot be assigned as a whole. An array cannot be passed twice to mutable parameters. C code that names the type of a slice of arrays, function pointers or volatile elements must use the new name instead of `sc_slice_any` or the plain one.
- **Tests (`tests/filcc_expressions.c`, `tests/types/expressions.sc`):** The new `expressions` step of `make safety-test` rejects 126 programs, compares 236 cases on `filcc` and native, and checks that 7 out-of-bounds accesses trap on both.

### Temporaries are dropped, and borrows end with what they point to (`fix/sema-casts-and-redecls`)

- **Temporary owners are dropped ([ADR 0008](docs/adr/0008-temporaries-end-with-their-full-expression.md)):** `make();`, `(void)make().size;` and `f(make().size)` never ran the destructor or freed the memory, on either backend. The value is now dropped at the end of the full expression, in reverse order of creation. A discarded `sc_lock_acquire(&m);` left the mutex locked, so the next lock trapped. It is now released.
- **Borrows through another reference (`src/mir/lower.c`, `src/check/borrowck.c`):** These programs read or wrote freed or changed storage and were accepted. They now report `SC0401`:
  - `&f(&x)->a`, `&*f(&x)` and `f(&x)->v[a..b]` recorded no borrow, so `x` could be moved while the result was in use.
  - `&h.k->a`, `&a[1]->x` and `&(*g)->a` borrowed `h`, `a` or `g`, but not what the loaded pointer refers to. So did an array argument such as `f(h.k->items)`.
  - `s[0].a`, `(*h.k).a`, `k->items[1].z`, `s[1]++`, `h.s[1] = 4` and `*h.k += 1` did not check that the pointer or slice was still valid.
- **What an owner points to belongs to its place:** `return &n->v->a;` with an owned `v` was rejected, as if it pointed to a local. The same expression in a caller stayed valid after `n->v` was replaced.
- **`_Static` follows where a reference came from (`src/check/regionck.c`):** `const int *_Static q = k ? s : &x;` was accepted, as were a local stored in a `_Static` field, element or pointer target, or passed to a `_Static` parameter. These report `SC0405`. `const int *q = &global; return q;` was rejected and now works. A `_Noescape` parameter that is stored or returned is now reported.
- **Locks (`src/check/threadck.c`):** After `(void)(k ? sc_lock_acquire(&m) : sc_lock_acquire(&m));` the checker took `m` as still held and allowed unguarded access. `g = sc_lock_acquire(&m)` while `g` already holds `m` deadlocks, because the new lock is taken first, and now reports `SC0703`.
- **Programs to update:** Destructors run for temporaries that used to leak. Keep an owner in a variable if a borrow of it must outlast the expression.
- **Tests (`tests/filcc_temporaries.c`, `tests/types/temporaries.sc`, `tests/types/owners.sc`):** The new `temporaries` step of `make safety-test` rejects 181 programs and checks when each destructor and free runs in 179 others.

### Type equality checks every kind and qualifier (`fix/sema-type-equality-soundness`)

- **Conversions no longer drop part of a type (`src/sema/ctype.c`, `src/sema/typeck.c`, `src/sema/type.h`):** Pointers, slices, arrays and function pointers were compared without some of their parts. Checked programs could read and write past an array through a `_BitInt` of another width, change a constant, or use a null, freed or dead pointer. These now report `SC0214`:
  - `_BitInt` of another width or signedness, behind a pointer or slice, in an array, or in a function type.
  - Any difference below the first level, as from `int **` to `const int **` or `int *_Nullable *`, or from `int *v[_Slice]` to `int *_Nullable v[_Slice]`. This covers `const`, `volatile`, `restrict`, `_Nullable`, `_Owned`, `_Static` and `_Noescape`.
  - Function pointers whose parameters or result differ in any of these, or that differ in being variadic, `__unsafe` or locked. `const` on a parameter that is a copy still does not matter, so `int f(const int x)` fits `int (*)(int)`.
  - A `const` array passed as a mutable array parameter, `const T[N]` to `T[N]`, at any number of dimensions.
  - A `volatile` object used through a pointer or slice without `volatile`.
- **Still accepted:** Adding `const` or `volatile` at the first level: `T *` to `const T *`, `T[_Slice]` to `const T[_Slice]`, and `T[N]` or `T[M][N]` to a `const` array parameter.
- **Programs to update:** `auto s = "text";` has the type `const char *_Static`, so `&s` no longer passes as `const char **`. Declare `const char *s` instead.
- **One comparison for all three checks:** Typedef redefinitions (`SC0227`) and `_Generic` use the same comparison, so they now tell `_Static`, `_Noescape`, `__unsafe` and locks apart too. A string literal still selects `const char *`. `const` on an array typedef equals `const` on its elements.
- **Tests (`tests/filcc_types.c`, `tests/types/conversions.sc`, `tests/ctype_test.c`):** The new `type-equality` step of `make safety-test` checks 97 pairs of types in both directions, as arguments, initializers, assignments, typedefs and `_Generic` selections. It rejects 28 unsound programs, nearly all of which compiled before, and runs the conversions that stay legal on `filcc` and native. `ctype_test` compares the type kinds and function flags directly, including those no source can spell.

### Slice type names in emitted C (`fix/emit-c-slice-type-names`)

- **Integers spelled with several words (`src/codegen/emit_c23.c`):** Any use of a slice of `unsigned long`, `long long` or `unsigned long long` made `emit-c` and `--backend=filcc` write `struct sc_slice_unsigned long`, which `filcc` rejects. Spaces are now underscores: `sc_slice_unsigned_long`, `sc_slice_c_long_long`. Other integers already had one-word names, such as `sc_slice_uint16_t` for `unsigned short`, and keep them.
- **A slice type for each enum and `_BitInt`:** They all shared `sc_slice_any`, so a file with slices of two enums, or of two widths, did not compile on `filcc`. The names are now `sc_slice_enum_Shade`, `sc_slice_bitint_17` and `sc_slice_ubitint_17`, or `sc_slice_c_enum_Shade` and so on for const elements. Library headers with slices of different enums can share a C file in either order. C code that named `sc_slice_any` must use the new name.
- **Pointers and slices as elements:** These shared the name too. They now spell out what they hold, as in `sc_slice_ptr_c_int32_t` for `const int32_t *v[_Slice]`, and a slice of slices, which never compiled on `filcc`, defines the inner type first.
- **Long tags:** A type name over 127 characters was cut off, so slices of two records with a long common prefix became one type. The name now ends in a hash of the whole.
- **What still shares `sc_slice_any`:** `nullptr_t`, and pointers to or slices of it. The `static_assert` against different elements stays for them.
- **Tests (`tests/slices/element_types.sc`, `tests/static_init_wf_test.c`, `tests/selfhost_wf_test.c`):** `make static-init-wf-test` reads, writes and sub-slices 12 element types, two enums and three `_BitInt` types among them, with the same values and traps on `filcc`, native x86-64, AArch64 and Win64. `make selfhost-wf-test` includes headers with slices of different enums, `_BitInt` types and integers in both orders in one C file, and checks that private enums stay out of them.

### Library headers that share a C file, and index errors with text (`fix/lib-header-guards-and-index-errors`)

- **Several `--lib-header` files in one C file (`src/codegen/emit_c23.c`):** Two such headers could not be included together if both used the same slice type, because each defined it. `emit-c --lib` now puts every slice definition, in the header and in the `.c` file, between `#ifndef SC_SLICE_<name>_DEFINED` and `#endif`, where `<name>` is the type's name after `sc_slice_`, as in `SC_SLICE_c_uint8_t_DEFINED`. Its case is kept, so slices of `struct Item` and `struct item` stay apart. Where different elements share the name `sc_slice_any` or `sc_slice_c_any`, a `static_assert` in the guard stops headers that disagree about them from compiling together, and says why. Output without `--lib` is unchanged.
- **Rejected dependencies say why (`src/pkg/index.sc`, `src/pkg/index.c`):** A registry entry with a dependency that is not a JSON object, or whose `kind` is neither null nor a string, was rejected with an empty message. The messages are now `dep must be a JSON object in sparse index for 'demo 1.0.0'` and `dep 'kind' must be null or string in sparse index for 'demo 1.0.0'`.
- **Index fetches say why (`src/pkg/index.c`):** Fetching an index file also failed without a message when a path or URL was too long, a temporary file could not be created, or `curl` could not be started. Each case now has one.
- **Tests (`tests/selfhost_wf_test.c`, `tests/selfhost_index.c`, `tests/selfhost/index_harness.sc`, `tests/pkg_wf_test.c`):** `make selfhost-wf-test` compiles the four module headers together in all 24 orders, checks slices whose names differ in case only, refuses conflicting slices, and compares the dependency messages on `filcc`, native and through the C API. `make pkg-wf-test` checks them on a fetched index, and the messages for long paths and URLs and for a process without free file descriptors.

### Self-hosting stage 4: the registry index in Safe C23 (`feat/selfhost-stage4-pkg`)

- **Index core ported (`src/pkg/index.sc`, `src/pkg/index.c`):** The code that reads what a package registry sends is now Safe C23 over bounds-checked slices: the JSON parser, `config.json`, the lines and entries of package files, registry and download URLs, index paths, and ETag headers. It allocates nothing. `index.c` keeps files, the cache and `curl`, owns the memory and words the errors, and still takes the rules for package names from `manifest.c` and for versions from `semver.sc`. The `index.h` API, results and error text are unchanged.
- **Four-module bootstrap (`Makefile`, `verification/filc_policy.c`, `verification/report.c`, `verification/gd20.mk`):** Stage 0 also emits `index_sc`, with the same recipe as the other three. The Fil-C policy admits exactly these four bootstrap commands. The validation report counts `verify-proofs` as complete only if the index checks ran.
- **Tests (`tests/selfhost_wf_test.c`, `tests/selfhost_index.c`, `tests/selfhost/index_harness.sc`):** `make selfhost-wf-test` checks the stage 0/1 fixed point for all four modules. It compares 12 JSON trees, 37 JSON errors, both sides of 14 limits, 62 index files and 56 URLs, paths and ETags on `filcc`, native and through the C API, and requires every buffer smaller than a text needs to be refused without a trap. See [Stage 4](docs/SELF_HOSTING_ASSESSMENT.md#stage-4-the-registry-index).

### NUL escapes in TOML, integer limits and library headers (`fix/toml-nul-and-lib-ergonomics`)

- **`\u0000` no longer cuts TOML keys short (`src/pkg/toml.sc`, `src/pkg/toml.c`):** A manifest or lockfile with the quoted key `"a\u0000b"` was read as if the key were `a`, and string values ended at the escape too. `\u0000` and `\U00000000` are now errors in strings and quoted keys: `NUL escape is not permitted in strings or keys`. `\u0001` and the other escapes are unchanged, and a raw zero byte is still rejected anywhere in the file. TOML 1.0 allows the escape, so a file that used it must drop it.
- **Integer limits (`src/front/pp.c`, `src/common/target.h`):** `#include <stdint.h>` now defines `INT8_MIN` to `UINT64_MAX`, `SIZE_MAX`, `PTRDIFF_MIN` and `PTRDIFF_MAX`, with the C23 type of the target on both backends. They reported `SC0212` before. A program's own definitions keep their meaning.
- **Enumerators at the limits (`src/front/parse.c`, `src/codegen/emit_c23.c`):** An enumerator accepts `(-N - 1)`, the form of the minimums, so `A = INT64_MIN` works. `emit-c` wrote an enumerator with that value as `-9223372036854775808`, which `filcc` rejects. It now writes `(-9223372036854775807LL - 1)`.
- **Library headers hold only public types (`src/codegen/emit_c23.c`):** `--lib-header` copied every type in the unit. It now defines the types that the signatures of exported functions reach, in source order. `sha256_sc.h` loses a slice type, and `toml_sc.h` loses the parser's state and limits. C code that used a private type from such a header must define its own.
- **Tests (`tests/static_init_wf_test.c`, `tests/static_init/limits.sc`, `tests/selfhost_wf_test.c`, `tests/pkg_wf_test.c`):** `make static-init-wf-test` checks the value and type of all 15 limits on `filcc`, native x86-64, AArch64 and Win64, and compiles them for macOS. `make selfhost-wf-test` compares 19 trees and 65 errors, tries a raw zero byte in every position of a document, and checks the contents of the module headers. `make pkg-wf-test` rejects the escapes in manifests and lockfiles.

### Self-hosting stage 3: the TOML parser in Safe C23 (`feat/selfhost-stage3-pkg-parser`)

- **TOML core ported (`src/pkg/toml.sc`, `src/pkg/toml.c`):** The parser behind `safec23.toml` and `safec23.lock` is now Safe C23 over bounds-checked slices: scanning, escapes, integers, table paths, duplicate keys and every limit. It allocates nothing and writes a tree of indices into arrays its caller supplies. `toml.c` is a shim that sizes those arrays, copies the tree into `ScTomlValue` and words the errors. The `toml.h` API, trees and error text are unchanged.
- **Bootstrap (`Makefile`, `verification/filc_policy.c`, `verification/report.c`, `verification/gd20.mk`):** Stage 0 also emits `toml_sc`, with the same recipe as `semver_sc` and `sha256_sc`. The validation report counts `verify-proofs` as complete only if the TOML checks ran.
- **Tests (`tests/selfhost_wf_test.c`, `tests/selfhost/toml_harness.sc`):** `make selfhost-wf-test` checks the stage 0/1 fixed point for this module too. It compares 19 trees, 65 errors and both sides of 12 limits on `filcc`, native and through the C API, and requires every buffer smaller than a document needs to be refused without a trap. See [Stage 3](docs/SELF_HOSTING_ASSESSMENT.md#stage-3-the-toml-parser).

### Documentation

- **README:** The release text, archive name, checksum and packaging examples now describe v20.5.0 instead of v20.0.2, and the build section explains the two-stage bootstrap.

## [20.5.0] - 2026-12-25

### Array arguments that escape, and same-named statics in loops (`fix/array-arg-escape-and-multi-tu-inline`)

- **An array passed to a function keeps its lifetime (`src/mir/lower.c`):** Since 20.2.0, `return peek(data);` was accepted when `peek` returns a slice or pointer into its array parameter and `data` is a local array, so the caller read a dead stack frame. The borrow recorded for the overlap check reset the origin recorded just before it. The origin is now recorded last, and the call reports `SC0402`, or `SC0405` for a store into a longer-lived variable. This covers pointer and array parameters, struct fields, rows, structs that hold a slice, calls through several functions and calls through a function pointer.
- **Array literals are local storage (`src/mir/lower.c`):** `return ((int[4]){1, 2, 3, 4})[0..4];` was also accepted, as was the same literal passed to such a function. Both now report `SC0402`.
- **A loop calls the function it names (`src/backend/lir_loops.c`):** Since 20.3.0, when two files are compiled together and one has a `static` function with the name of the other's external function, a vectorized native loop could inline the static one's body and compute wrong values. The lookup compared source names where the call already held the per-file name. For the same reason, loops in multi-file programs no longer inlined their own static helpers, and ran without SIMD. Both lookups now compare the per-file name.
- **Source names in native debug information (`src/backend/dwarf.c`, `src/backend/lir.h`):** With `-g` and more than one file, static functions were listed as `__sc_tu0_name`. They now have the name written in the source.
- **Proof inputs (`verification/call_rules.h`, `verification/ownership_source_rules.h`):** `make verify-proofs` compares these functions with a stored copy of their source, and the copy held the wrong order of the two borrow records. It now requires the address after the borrow, as it already did for `&x` arguments, and rejects the old order.
- **Tests (`tests/lifetime_cases.inc`, `tests/filcc_lifetime.c`, `tests/multi_tu_wf_test.c`, `tests/test_plan.c`):** `m12c` rejects 12 more escapes and accepts one more valid program. The new `lifetimes` step checks the verdicts of `m12a`, `m12b` and `m12c` without an emulator, so `make safety-test` and CI now run them. `make multi-tu-wf-test` runs a same-named static in vectorized loops on both backends, in both file orders, and checks the names in the debug information.

### Slice and command-line ergonomics (`feat/slice-cli-ergonomics`)

- **Open-ended sub-slices (`src/front/parse.c`, `src/sema/typeck.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`):** `s[n..]`, `s[..m]` and `s[..]` mean `s[n..s.len]`, `s[0..m]` and `s[0..s.len]`. The base is evaluated once, and `const`, borrows and lifetimes carry over as in the closed form. `n > s.len` is rejected with `SC0601` where the length is known, as for a fixed array, and traps otherwise. Both backends and `emit-c --lib` accept all three.
- **Equal lengths (`src/check/vrp.c`):** After `if (a.len != b.len) return ...;`, or inside `if (a.len == b.len)`, a bound proven for one slice now holds for the other. `sc_memcmp(&a[0], &b[0], a.len)` is accepted once `a.len` is not zero, and `b[i]` in `for (size_t i = 0; i < a.len; i++)` needs no run-time check, so the `b[0..a.len]` workaround is no longer needed. Assigning or re-slicing either slice discards the fact: the call reports `SC0225` and the index is checked again.
- **Arguments as bytes (`src/sema/typeck.c`, `src/mir/lower.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`):** `argv[i]` is a `const uint8_t[_Slice]` where one is expected, and `sc_bytes(argv[i])` gives it where nothing else sets the type. Nothing is copied, the length excludes the NUL, and `i` is checked against `argc`. The bytes live as long as the program, so they can be passed to any function and stored wherever a literal can. A mutable slice of an argument reports `SC0214`.
- **`sc_print(c ? "a" : "b")` (`src/sema/typeck.c`):** Reported `SC0225`, because the check did not look into `?:`. It now accepts one whose two arms are both text it would accept.
- **No C file beside the program (`src/driver/cbackend.c`):** `build --backend=filcc`, `pkg build --backend=filcc` and `verify-filc` left `<output>.c`, and overwrote a file of that name. The C now goes to a private directory under `$TMPDIR`, removed whether the build succeeds or fails. Use `emit-c` to keep it. With `-g`, the debug information names that file `program.c`.
- **Tests (`tests/static_init_wf_test.c`, `tests/slices/`, `tests/builtins_wf_test.c`, `tests/pkg_wf_test.c`):** `make static-init-wf-test` runs open-ended slices and argument slices with their traps on `filcc`, native x86-64, AArch64 and Win64, rejects 19 misuses, pins where `SC0405` applies to a stored parameter, and checks that a build leaves only the program. `make builtins-wf-test` runs 8 equal-length forms and rejects 12 stale or insufficient ones on both backends.

## [20.4.0] - 2026-12-25

### Empty-slice guards and string literals in aggregates (`fix/slice-guard-and-struct-str-init`)

- **An early exit proves a non-empty slice (`src/check/vrp.c`):** `if (s.len == 0) return ...;` did not prove `&s[0]`, so code had to be written as `if (s.len > 0) { ... }`. Range analysis now also learns from the `!=` side of a comparison with either end of a range, and from a bare `s.len` or `!s.len`. This covers `== 0`, `0 ==`, `!= 0` and `!s.len` followed by `return`, `break`, `continue` or `sc_exit`. Assigning or slicing `s` again still discards the proof, and a branch that can fall through proves nothing: both report `SC0225`.
- **No silent zeros in automatic aggregates (`src/backend/lir.c`):** `struct S x = { .name = "abc" };` left `name` all zeros on the native backend, also in compound literals, nested structs and arrays of structs. It now stores the bytes and zeros after them, as Backend A does. A literal that is too long, an array whose elements are not characters, and any other initializer without a value report `SC0802`. This includes `sc_bytes("...")` for an array, which copied the slice's pointer into it. Static `bool`, enum and `_BitInt` arrays no longer take a literal's raw bytes.
- **Embedded NULs in string literals (`src/backend/lir.c`, `src/codegen/emit_c23.c`):** `sc_write_stdout("ab\0cd", 5)` wrote `ab`, two NULs and a byte of the next constant on the native backend, which stored a literal only up to its first NUL. It now stores the whole literal, whose length the bounds check already used. Backend A wrote the NUL itself into its C, which `filcc` rejects with `SC0801`; it now writes `\000`.
- **Stale expectations (`tests/run_m5c_audit_tests.c`, `tests/run_m9a_tests.c`):** m5c now expects `SC0225` for an unguarded `&view[0]` and checks the guarded form. m9a expects the bounds check that volatile accesses keep.
- **Tests (`tests/builtins_wf_test.c`, `tests/static_init_wf_test.c`, `tests/static_init/automatic_strings.sc`, `tests/static_init/embedded_nul.sc`):** `make builtins-wf-test` runs 16 accepted guards and rejects 14 others on both backends. `make static-init-wf-test` compares string initializers and the exact bytes of literals with NULs on `filcc`, native x86-64, AArch64 and Win64, rejects 26 initializers, and uses a private Wine prefix under `build/` when `WINEPREFIX` is not set.

### Static initializers on the native backend, and nested subscripts (`fix/static-init-soundness`)

- **No silent zeros (`src/backend/lir.c`):** The native backend stored zero or a null pointer for any static initializer it could not evaluate, such as `static const int b = a + 1;` or `static const char *const s = "abc";`, and it ignored the declared type of a file-scope integer, so `static const uint8_t k = 300;` read as 300. It now writes the exact value or reports `SC0802`. A name it cannot resolve also reports `SC0802` instead of reading as 0.
- **One evaluator for both backends (`src/sema/typeck.c`, `src/front/ast.h`):** Type checking folds each static scalar to the type of its slot: integer wraparound, integer and floating conversions, enums, casts, `?:` and references to earlier `const` scalars. A value with no defined result, such as `300.0` in a `uint8_t`, signed overflow or division by zero, is not a constant.
- **Backend A accepts the same constants (`src/codegen/emit_c23.c`):** `static const uint8_t k = 300;`, a file-scope `1ULL << 40` or `&row[2]`, and negative constants with `--trap-overflow` failed with `SC0801`. Folded values are now emitted where C rejects the original form. Other `emit-c` output is unchanged.
- **Pointers in static storage (`src/backend/link_elf.c`, `src/backend/link_pe.c`):** String literals and addresses of static objects become real pointers on Linux x86-64, Linux AArch64 and Windows x86-64, where the image gets a `.reloc` section when it needs one. macOS targets report `SC0802`. `&k` of a file-scope integer constant now works natively. File-scope `auto` accepts a string literal and arithmetic constants such as `a + 1`.
- **Static slices (`src/sema/typeck.c`, `src/driver/frontend.c`):** `static const uint8_t[_Slice] s = a[0..3];` had length 0 on the native backend. It reports `SC0214` on both, as string literals already did.
- **`a[b[c[0]]]` (`src/front/parse.c`):** The lexer reads adjacent closing brackets as the `]]` that ends an attribute list, so nested subscripts needed a space. The parser now lets one `]]` close two subscripts. Attribute syntax is unchanged.
- **Tests (`tests/static_init_wf_test.c`, `tests/static_init/`, `tests/parse_wf_test.c`, `tests/no_unsafe.c`):** `make static-init-wf-test`, also part of `verify-proofs` and `safety-test`, compares values, pointers and subscript traps on `filcc`, native x86-64, AArch64 and Win64, decodes the ELF and PE images, runs a PE image that the loader must move, and rejects 18 initializers without writing a program.

### Self-hosting stage 2: SHA-256 in Safe C23, and file-scope `auto` (`feat/selfhost-stage2-sha256`)

- **SHA-256 core ported (`src/backend/sha256.sc`, `src/backend/sha256.c`):** Compression, streaming init/update/final and the one-shot digest are now Safe C23 over bounds-checked slices. `sha256.c` is a shim that keeps the `sha256.h` API, so callers are unchanged. Digests match the previous C implementation.
- **Bootstrap for several modules (`Makefile`, `verification/filc_policy.c`):** Stage 0 emits `semver_sc` and `sha256_sc` with one shared recipe, and both link into `build/safec23`. The Fil-C policy admits exactly these two bootstrap commands. The verification and packaging tools that hash files link the generated module, so they now need stage 0 built first.
- **File-scope `auto` no longer crashes (`src/sema/typeck.c`, `src/front/parse.c`):** `static const auto g = 5;` dereferenced a null type. File-scope `auto` now takes its type from an arithmetic constant expression or a string literal, the same on both backends. Any other initializer or a missing one reports `SC0214`. `auto` as a parameter, return, member or cast type also crashed and now reports `SC0228`. `constexpr auto` works in array bounds.
- **Enum constants in native static data (`src/sema/typeck.c`):** `static const enum E e = A;` read as 0 on the native backend. It now holds its value.
- **Tests (`tests/selfhost_wf_test.c`, `tests/selfhost/sha256_harness.sc`, `tests/no_unsafe.c`):** `make selfhost-wf-test` checks the stage 0/1 fixed point for both modules, and SHA-256 on `filcc`, native and through the C API: NIST vectors, lengths around the block and padding boundaries, 4068 streamed splits and a trap on a short output buffer. `no_unsafe` rejects 17 `auto` misuses in every command mode and runs the accepted forms on both backends. See [Stage 2](docs/SELF_HOSTING_ASSESSMENT.md#stage-2-sha-256).

### String literals as `const uint8_t[_Slice]` (`feat/string-literal-slices`)

- **Literals where a byte slice is expected (`src/sema/typeck.c`, `src/front/lex.c`):** `"abc"` now initializes, assigns, passes and returns as a `const uint8_t[_Slice]`, including as an arm of `?:`. `sc_bytes("...")` gives the same value where nothing else sets the type. The slice holds the exact decoded bytes without the terminating NUL, so `"a\0b"` has length 3 and `""` has length 0 with a valid pointer. Its storage is static and read-only. `const char *` uses such as `sc_print("...")` are unchanged. See [Q10](docs/SPEC.md#q10--slices-t_slice--counted_by--sized_by-invariants).
- **Both backends (`src/codegen/emit_c23.c`, `src/backend/lir.c`):** Backend A emits one `static const uint8_t` array per distinct literal and unit, also with `--lib`. Backend B places the bytes in `.rodata`. Programs without byte literals compile to the same bytes as before.
- **Slice conditionals:** `c ? mutable : read_only` took the type of its first arm, so the checks missed the lost `const`. The result is now read-only if either arm is, and arms with different element types report `SC0214`. The native backend now compiles slice conditionals and an index into a sub-slice, such as `s[1..4][0]`, which failed with `SC0802`.
- **Tests (`tests/selfhost_wf_test.c`, `tests/selfhost/byte_literals.sc`, `tests/selfhost/semver_harness.sc`):** `make selfhost-wf-test` compares exact bytes and traps on both backends, rejects 21 misuses in every mode, links two library units with the same literals into a C program, and passes literals straight to the SemVer core.

### Incremental self-hosting stage 1: SemVer in Safe C23 (`feat/selfhost-stage1-semver`)

- **`safec23 emit-c --lib` (`src/driver/library.c`, `src/driver/options.c`, `src/codegen/emit_c23.c`):** Emits a Safe C23 file without `main` as a C23 unit to link into a C program. All safety checks run and bounds checks stay. `--lib-header=<path>` also writes a header with the unit's types and prototypes. `SC0016` reports a unit that declares `main` or a misused `--lib-header`. Output of plain `emit-c` is unchanged.
- **Two-stage bootstrap (`Makefile`, `src/stage0.c`):** `filcc` builds `build/safec23-stage0`, which emits `build/selfhost/semver_sc.c` and its header for `build/safec23`. No generated C is checked in, and `make release` still needs only `filcc`.
- **SemVer core ported (`src/pkg/semver.sc`, `src/pkg/semver.c`):** Parsing, precedence and requirement matching are now Safe C23 over bounds-checked slices. `semver.c` is a shim that keeps the `semver.h` API, its error text and allocation, so callers are unchanged.
- **Gate (`tests/selfhost_wf_test.c`):** `make selfhost-wf-test`, also part of `verify-proofs` and `safety-validation`, checks the stage 0/1 byte fixed point, SemVer parity across `filcc`, native and the C API, linking of library units, and rejection of unsafe ones. See [Stage 1](docs/SELF_HOSTING_ASSESSMENT.md#stage-1-the-semver-core).

### Generated `sc_filc_bridge.h` ABI headers for `[filc_c]` bridges (`feat/filc-bridge-abi-header`)

- **Bridge signatures are checked at compile time (`src/codegen/emit_c23.h`, `src/codegen/emit_c23.c`, `src/driver/cbackend.h`, `src/driver/cbackend.c`, `src/pkg/pkg.c`):** `pkg check` and `pkg build` generate one `sc_filc_bridge.h` per `filc-c` package. It holds the prototypes of that package's `[[sc::filc_extern]]` functions and the enums, structs and slice typedefs (`sc_slice_*`) their signatures reach, emitted by the same code as the Safe C23 translation unit. `/opt/fil/bin/filcc` force-includes it for every `c_sources` file, so a C definition whose parameters, return type or struct layout disagree with the Safe C23 declaration now fails with `SC0801` instead of building. `-Werror=incompatible-pointer-types` is also on for bridges.
- **Bridges can include the generated types:** `#include "sc_filc_bridge.h"` replaces hand-copied struct and slice typedefs. A bridge that still defines one of those struct tags itself, even with the same layout, must drop its copy because `filcc` rejects the redefinition. Bridges that pass only scalars, such as `sc-math 0.1.0`, build unchanged, including those that define `_GNU_SOURCE` or similar before their first include.
- **Package isolation:** The header is written read-only in the private temporary directory and exists only while its own package compiles. It holds no other package's functions, and a struct defined only in another package's private sources stays opaque unless a signature passes it by value. `.sc` sources cannot include it.
- **Tests (`tests/pkg_wf_test.c`, `tests/driver_test.c`):** Group 7 covers the exact header text, scalar, struct and slice bridges, an empty header, six ABI mismatches rejected by both `pkg check` and `pkg build`, cross-package isolation, and an empty `TMPDIR` after each result.

### Specific `safec23 pkg` rejection diagnostics (`fix/pkg-rejection-diagnostics`)

- **`SC0905` names the real blocker (`src/pkg/resolve.c`, `src/pkg/resolve.h`, `src/pkg/pkg.c`, `tests/pkg_wf_test.c`, `docs/DIAGNOSTICS.md`):** `pkg add` and the SemVer solver now share one rejection classifier. When no version is usable they report a `safety = "filc-c"` package forbidden by a named `pure` package, the lowest required `min_compiler` versus the current `safec23`, or that every matching version is yanked, instead of `no compatible non-yanked version`. `pkg add` also says when only pre-release versions exist. The solver no longer blames the safety tier for a yanked version or reports "all yanked" while a usable version remains. Rejection still happens before any tarball download and leaves `safec23.toml` unchanged.

## [20.3.0] - 2026-12-24

### Source-only `[filc_c]` C-bridge compilation & package-scoped `[[sc::filc_extern]]` — Wave 1C (`feat/pkg-wave1c-filc-bridge`)

- **Package-scoped `[[sc::filc_extern]]` language gate (`src/front/ast.h`, `src/front/parse.c`, `src/driver/frontend.h`, `src/driver/frontend.c`, `src/sema/type.h`, `src/sema/typeck.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`):** Added bodyless, non-static `[[sc::filc_extern]]` function declaration parsing and a driver-internal (non-CLI-bypassable) per-TU `filc_extern_symbols` allowlist populated exclusively by `src/pkg/pkg.c` for `safety = "filc-c"` packages declaring `[filc_c].exported_symbols`. `typeck.c` permits bypassing `SC0226` solely for direct calls to exact allowlisted symbols within the declaring `filc-c` package (keeping `SC0205` variadic rejection, raw function-pointer `SC0226` rejection, custom-destructor `SC0226` rejection, cross-package isolation, `SC0008`, and `SC0241` permanently closed). `emit_c23.c` emits matching unmangled C `extern` prototypes, and `lir.c` fails closed with `SC0802` if any `[[sc::filc_extern]]` declaration or call reaches Backend B (`--backend=native`).
- **Isolated source-only Fil-C C-bridge compilation (`src/driver/cbackend.h`, `src/driver/cbackend.c`, `src/pkg/manifest.h`, `src/pkg/manifest.c`, `src/pkg/lockfile.c`, `src/pkg/pkg.c`, `src/common/diag.c`):** Extended `ScCBackendOptions` (internal API only) with bounded `[filc_c]` bridge compilation units (`c_sources`/`sources`, package-private `c_include_dirs`/`include_dirs`) and strictly allowlisted `filc_sys_libs` (`"m"`, `"z"`, `"pthread"` — enforced in both `manifest.c` and `cbackend.c`). Each bridge `.c` file is compiled independently via `fork`/`execvp` of `/opt/fil/bin/filcc -std=c23 -O2 -Wall -Wextra -c <c_source> -I<pkg_c_include_dirs...> -o <tmp_obj.o>` inside an ephemeral `mkdtemp` directory cleaned up unconditionally on success/error, ensuring zero include leakage into `.sc` preprocessing or other packages and zero prebuilt foreign object blobs. Wired `safec23 pkg check` to validate bridge C sources via `/opt/fil/bin/filcc`, retired the `SC0907` stub for `--backend=filcc` while preserving `SC0906` for `--backend=native`, and hardened symlink-free component checks in `sc_pkg_collect_tree_files`/`sc_pkg_compute_tree_sha256` across `c_sources` and `c_include_dirs`.
- **Wave 1C verification & docs (`tests/pkg_wf_test.c`, `tests/driver_test.c`, `docs/DIAGNOSTICS.md`, `docs/SAFETY_INVARIANTS.md`, `docs/PARTIAL_INVARIANT_RESULTS.md`):** Added Group 7 to `tests/pkg_wf_test.c` exercising end-to-end `[filc-c]` library + app `pkg check`/`pkg build --backend=filcc`/execution (with private `c_include_dirs` and `filc_sys_libs = ["m"]`), `tree_sha256` coverage of `c_sources` and `c_include_dirs` headers, `pkg pack` → `registry-add` → `registry-verify --tarballs` → `registry-site` (`[filc-c]` badge) → `pkg audit`, a Fil-C runtime isolation proof verifying deterministic runtime trapping on an out-of-bounds buffer access inside bridged C code, and the full negative fail-closed matrix (`pure`, direct CLI, unlisted `extern`, raw function pointer, cross-package call, `.sc` private C header include, non-allowlisted `filc_sys_libs`, `--backend=native`/`SC0906`, transitive `pure -> filc-c` chain, variadic `SC0205`, Backend B LIR `SC0802`, `SC0008`, and `SC0241`).

### Built-in Bulkheads default package registry (`feat/pkg-default-bulkheads`)

- **Default Bulkheads registry fallback & strict precedence (`src/pkg/index.h`, `src/pkg/manifest.h`, `src/pkg/manifest.c`, `src/pkg/resolve.c`, `tests/pkg_wf_test.c`, `README.md`):** Defined `SC_PKG_DEFAULT_REGISTRY_URL` (`"https://slighting4275.github.io/bulkheads"`) as the built-in default sparse registry for `safec23 pkg` with strict resolution precedence (`[registries].<name>` in `safec23.toml` → `SAFEC23_REGISTRY_URL` for `"default"` → built-in `SC_PKG_DEFAULT_REGISTRY_URL`), added offline precedence unit checks in `tests/pkg_wf_test.c`, and documented Bulkheads zero-config usage and `[pure]` vs. `[filc-c]` safety tiers in `README.md`.

### Bulkheads static sparse registry publishing/verification tooling & self-contained web catalog — Phase 3 (`feat/pkg-phase3-registry-site`)

- **Bulkheads static sparse registry publishing, yanking & offline CI verification (`src/pkg/registry.c`, `src/pkg/registry.h`, `src/pkg/fetch.c`, `src/pkg/index.c`, `src/pkg/pkg.c`, `src/driver/options.c`, `src/common/diag.c`, `docs/DIAGNOSTICS.md`):** Added `safec23 pkg registry-init <dir> --dl <https-template>` (scaffolding `config.json` with `index_version: 1`, `api: null`, and validated `dl` template), `safec23 pkg registry-add <index-dir> <pkg-tar.gz>` (running `fetch.c`'s streaming tar validator/extractor, validating `safec23.toml` + `tree_sha256`, checking the package via `safec23 pkg check` against the target index, rejecting immutable duplicate `(name, version)` releases, and atomically appending the canonical NDJSON bucket line), `safec23 pkg registry-yank <index-dir> <name> <version> [--undo]` (atomically toggling `yanked` without mutating checksums or other versions), and `safec23 pkg registry-verify <index-dir> [--tarballs <dl-dir>]` (offline CI gate enforcing RFC 2789 bucket placement, strict JSON/SemVer/name matching, non-duplicate versions, `safety_tier`, and optional tarball `archive_sha256`/tar-safety/`tree_cksum` verification for both flat and `<name>/<version>/` tarball layouts), backed by diagnostic `SC0908`.
- **Self-contained Bulkheads static browsable web catalog (`safec23 pkg registry-site <index-dir> -o <site-dir>`):** Emits a zero-database, zero-CDN, subpath-safe static website (`Bulkheads - MemSafeC Package Registry`: `index.html`, `style.css` with dark/light `prefers-color-scheme`, `search-index.json`, `registry-summary.json`, and `pkg/<name>/index.html`) using strictly relative asset/navigation URLs, strict HTML escaping (`&`, `<`, `>`, `"`, `'`), and DOM-only (`textContent`) client-side filtering by name, `safety_tier` (`pure` / `filc-c`), and yanked status, plus per-package install snippets, version tables (`cksum`, `tree_cksum`, `min_compiler`, `yanked`), dependency links, and computed reverse-dependency lists.
- **Offline Phase 3 verification (`tests/pkg_wf_test.c`):** Added Group 6 exercising the full offline Bulkheads registry lifecycle (`registry-init` → `pkg pack` on 2 interconnected pure packages → `registry-add` + duplicate-version rejection → `registry-verify --tarballs` → `registry-yank` + `--undo` → `registry-site` verifying `Bulkheads` branding, subpath-safe relative asset paths, `index.html`, `search-index.json`, `registry-summary.json`, per-package pages, HTML escaping of `<`/`>`/`&`/`"`/`'`, and reverse-dep links → fresh consumer project `pkg add` + `pkg build` on both `--backend=filcc` and `--backend=native`).

### Static sparse registry client, SemVer 2.0.0 solver, reproducible `pkg pack`, and inspection CLI — Phase 2 (`feat/pkg-phase2-registry`)

- **Static Cargo-style sparse registry client (`src/pkg/index.c`, `src/pkg/index.h`, `src/pkg/manifest.c`):** Added an RFC 2789-style static sparse index client (`sparse+https://`, plus explicit `--allow-file-url` test mode) with a bounded zero-dependency JSON parser for `config.json` and per-package NDJSON entries (`name`, `vers`, `deps`, `cksum`, `tree_cksum`, `safety_tier`, `min_compiler`, `yanked`), cached under `$CACHE/index/<url-sha256-16>/` with `curl` `If-None-Match`/`304 Not Modified` ETag support and zero shell execution. Added `[registries]` and `SAFEC23_REGISTRY_URL` configuration alongside `[dependencies]` SemVer shorthand (`dep = "^1.0"`) and table entries (`{ version = "^1.0", registry = "default" }`), plus optional `[filc_c].exported_symbols`.
- **Strict SemVer 2.0.0 & deterministic backtracking solver (`src/pkg/semver.c`, `src/pkg/resolve.c`, `src/pkg/graph.c`):** Added strict SemVer 2.0.0 parsing, §11 precedence comparison, and constraint matching (`^`, `~`, `=`, `>=`, `<=`, `>`, `<`, comma-separated AND) with a deterministic backtracking solver preferring the highest mutually compatible non-yanked version. Pre-filters `yanked: true` (unless pinned in `safec23.lock` under `--locked`), `min_compiler > SC_VERSION`, and `safety_tier == "filc-c"` for `pure` dependents **before downloading any tarball**, records `source = "sparse+<index-url>"` in `safec23.lock`, and reports exact conflicting requesters on unsatisfiable SemVer ranges (`SC0905`).
- **Reproducible `pkg pack` & inspection/update CLI (`src/pkg/pack.c`, `src/pkg/pkg.c`, `src/driver/options.c`, `src/common/diag.c`, `docs/DIAGNOSTICS.md`):** Added `safec23 pkg pack` (running `pkg check`, emitting canonical sorted `uid=0/gid=0/mtime=@0` `gzip -n -9` `.tar.gz`, `.tar.gz.sha256`, and `.index.json`, self-verified via `sc_pkg_validate_tar_gz` + `tree_sha256`), `safec23 pkg tree` (with `[pure]`/`[filc-c]` badges), `safec23 pkg audit` (effective safety tier, `filc-c` `c_sources`/`exported_symbols`, and pinned `yanked` detection), `safec23 pkg add`, and `safec23 pkg update`.
- **Offline Phase 2 verification (`tests/pkg_wf_test.c`):** Extended `pkg-wf-test` with byte-for-byte reproducible `pkg pack`, local sparse-index diamond resolution + dual-backend execution (`filcc` + `native`), `yanked` skipping vs `--locked` pin preservation + `pkg audit` flagging + `pkg update` upgrade, `pkg add`, `pkg tree`, pre-download `filc-c`/`min_compiler` rejection, and SemVer conflict diagnostics.

### Declarative `safec23 pkg` client, lockfile, content-addressed cache, and `pkg-wf-test` — Phase 1B (`feat/pkg-phase1b-client`)

- **Strict TOML parser & declarative `safec23.toml` manifests (`src/pkg/toml.c`, `src/pkg/manifest.c`):** Added a fail-closed, allocation-bounded TOML parser (rejecting duplicate keys and unknown fields) and `schema = 1` manifest validation covering `[package]`, `[lib]`, `[[bin]]`, `[build]`, `[dependencies]` (`path` and pinned `https://` + `sha256` archives, with `file://` gated behind `--allow-file-url`), and `[filc_c]`, enforcing package-root path containment and rejecting `http://`, symlinks, `..` traversal, and `[filc_c]` in `pure` packages.
- **Dependency graph, transitive safety tiers & deterministic `safec23.lock` (`src/pkg/graph.c`, `src/pkg/lockfile.c`):** Added topological dependency resolution with cycle detection, transitive `pure` vs `filc-c` safety-tier enforcement (reporting exact violation chains), and atomic canonical `safec23.lock` generation/verification with `archive_sha256` and `tree_sha256` drift detection under `--locked`.
- **Content-addressed read-only cache & zero-differential in-process tar extractor (`src/pkg/cache.c`, `src/pkg/fetch.c`):** Added `$SAFEC23_CACHE_DIR`/`$XDG_CACHE_HOME`/`$HOME/.cache/safec23` content-addressed downloads and extracted trees sealed read-only (`0444` files, `0555` directories, with `0700` restoration on error/teardown). Archive SHA-256 is verified byte-for-byte before inspection, and a single streaming tar validator/extractor parses PAX `'x'` records strictly by byte length, rejects Global PAX `'g'`, GNU `'L'`/`'K'`, PAX `size`/`linkpath` overrides, `GNU.sparse.*`, duplicate files, symlinks, hardlinks, FIFOs/devices, setuid/setgid/sticky modes, and path escapes, and extracts validated regular files directly in-process with zero shell execution.
- **`safec23 pkg` CLI subcommands, diagnostics & `pkg-wf-test` gate (`src/pkg/pkg.c`, `src/driver/options.c`, `src/main.c`, `src/common/diag.c`, `docs/DIAGNOSTICS.md`, `tests/pkg_wf_test.c`, `Makefile`, `tests/test_plan.c`, `verification/filc_policy.c`, `verification/report.c`):** Added `safec23 pkg init|fetch|verify|check|build` with per-package private include isolation, backend policy (`SC0906`) and Wave 1C `[filc_c]` diagnostics (`SC0907`), documented `SC0901`–`SC0907`, and wired the offline `pkg-wf-test` verification gate into `verify-proofs`, `safety-test`, `filc_policy`, and `verification/report.c`.

### Multi-TU static isolation, per-TU include roots, lifted driver caps, and CI headroom — Phase 1A (`refactor/pkg-phase1a-plumbing`)

- **CI timeout headroom (`verification/report.c`, `.github/workflows/safety.yml`):** Raised the per-gate timeout in `verification/report.c` from `600` to `1200` seconds and increased the `Linux safety gate` job timeout from `25` to `40` minutes.
- **Lifted driver input & include caps (`src/driver/options.h`, `src/driver/options.c`, `src/driver/cbackend.h`, `src/driver/cbackend.c`, `src/driver/review.c`, `src/main.c`):** Replaced fixed `SC_MAX_INPUTS = 64` and `SC_MAX_INCLUDE_DIRS = 32` arrays with bounded heap-allocated arrays (hard cap `4096`, cleanly freed on exit via `sc_driver_options_destroy` / `sc_ccommand_destroy`, still failing with `SC0003` when exceeded).
- **TU-private `static` isolation & mangling (`src/front/ast.h`, `src/driver/frontend.c`, `src/sema/type.h`, `src/sema/typeck.c`, `src/mir/lower.c`, `src/check/threadck.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`, `src/backend/link_obj.c`):** Tagged every top-level `ScDecl` with its originating `tu_id`, added TU-scoped symbol lookup in `typeck.c` (preserving all pinned `verify-proofs` witnesses), mangled multi-TU `static` functions and globals as `__sc_tu<id>_<name>` across Backend A and Backend B (while keeping `main` and non-`static` symbols unmangled), and added fail-closed duplicate-symbol rejection in `link_obj.c` (`sc_codeobj_resolve_calls`).
- **Explicit duplicate/conflicting symbol diagnostics (`src/sema/typeck.c`):** Added compile-time `SC0227` diagnostics for duplicate non-`static` functions/globals across TUs, duplicate same-TU `static` functions/globals, conflicting `static` vs non-`static` declarations within one TU, colliding enum variants across distinct enum types, and conflicting `typedef` redefinitions targeting different types (preserving identical shared-header re-declarations).
- **Per-TU include search roots (`src/driver/frontend.h`, `src/driver/frontend.c`, `src/front/pp.h`, `src/front/pp.c`):** Added optional per-TU `include_dirs` on `ScFrontendSource` passed through `ScPpOptions.tu_include_dirs` ahead of global `-I` directories for private package header isolation without altering CLI `-I` behavior when unset.
- **New `multi-tu-wf-test` verification gate (`tests/multi_tu_wf_test.c`, `tests/driver_test.c`, `Makefile`, `tests/test_plan.c`, `verification/filc_policy.c`, `verification/report.c`):** Added end-to-end Fil-C and native multi-TU static isolation (including function pointers, `sc_thread_spawn`/`sc_thread_scope_spawn`, and `static ScMutex`/`[[sc::guarded_by]]`), `SC0227` duplicate/conflict checks, per-TU include isolation, and >64 input / >32 `-I` cap regressions, wired into `verify-proofs`, `safety-test`, `pre-tag`, `test`, `filc_policy`, and `verification/report.c`.

### Linux-only default CI & opt-in macOS smoke (`.github/workflows`)

- **Linux-only default CI policy (`.github/workflows/release-package.yml`, `.github/workflows/macos-smoke.yml`):** Kept `.github/workflows/macos-smoke.yml` strictly manual/callable (`workflow_dispatch` / `workflow_call` only) and gated the `macos` job in `.github/workflows/release-package.yml` behind a `workflow_dispatch` boolean input `run_macos` (default `false`) so pushes and release tags gate on Linux only while allowing macOS smoke to be opted in manually.

### Checked thread spawning, RAII `ScJoinHandle`, and lexical `ScThreadScope` — MSC-019 (`refactor/msc019-thread-spawn`)

- **Portable fail-closed thread runtime (`stdlib/sync.h`):** Added `ScJoinHandle` with atomic `EMPTY`/`LIVE`/`JOINED` lifecycle states, `sc_thread_join` (consuming `ScJoinHandle` by move and returning `int64_t`), RAII `sc_thread_drop_handle` (auto-joining unjoined handles on scope exit with jthread semantics), and lexical `ScThreadScope` (`OPEN`/`CLOSED`, `sc_thread_scope`, `sc_thread_scope_spawn_raw`, `sc_thread_scope_drop`) across POSIX (`pthread_create`/`pthread_join`) and Windows (`CreateThread`/`WaitForSingleObject`), trapping via `SC_TRAP()` on every OS or contract error with zero `<stdbool.h>` or glibc `_NP` macros.
- **Static thread-spawning & lexical-scope soundness (`src/front/parse.c`, `src/sema/type.h`, `src/sema/typeck.h`, `src/sema/typeck.c`, `src/check/threadck.c`):** Added built-in `ScJoinHandle` (move-only, `Send`, `!Sync`) and strictly lexical `ScThreadScope` (move-only, `!Send`, `!Sync`, confined to its declaring block). `sc_thread_spawn(fn, arg)` enforces empty `requires_lock` (`SC0703`), `Send` (`SC0701`), and `'static` reference lifetime (rejecting stack/subslice/non-`_Static` params `SC0402`, lexical arenas `SC0403`, `thread_local` `SC0405`, and `[[sc::guarded_by]]` `SC0703`) while transferring owned payloads with exact-once drop semantics. `sc_thread_scope_spawn(&scope, fn, arg)` permits `Send` borrows strictly outliving `scope` (enforcing declaration order `SC0405`, enclosing arenas `SC0403`, live `arena reset`/`arena free` rejection `SC0406`, and cross-thread/parent Aliasing XOR Mutability `SC0401`).
- **Backend A trampolines, Backend B fail-closed `SC0802`, and Wave C `thread-wf-test` (`src/codegen/emit_c23.c`, `src/backend/lir.c`, `tests/thread_wf_test.c`, `docs/DIAGNOSTICS.md`, `docs/SAFETY_INVARIANTS.md`, `docs/PARTIAL_INVARIANT_RESULTS.md`):** Emitted per-site type-safe C23 thread trampolines (`_sc_thr_box_N`, `_sc_thr_tramp_N`, `_sc_thr_spawn_N`/`_sc_thr_scope_spawn_N`) with guarded `_POSIX_C_SOURCE` + `sync.h`, rejected `ScJoinHandle`/`ScThreadScope`/`sc_thread_*` fail-closed in Native Backend B (`SC0802`), added Group 8 Fil-C execution, compile-fail, exact-once drop, parent-aliasing, and `sync.h` trap probes to `tests/thread_wf_test.c`, and updated safety documentation.

## [20.2.0] - 2026-12-24

### Stdlib contracts, `sync.h` destroy races, POSIX I/O parity, and LIR/VRP hardening — MSC-023/024/025 (`refactor/cluster2-wave-b`)

- **Atomic in-flight pinning & destroy/re-init race traps (`stdlib/sync.h`):** Packed an atomic active-caller pin count into `ScMutex.state` so `sc_mutex_lock`/`sc_mutex_unlock` pin active callers, `sc_mutex_destroy` rejects concurrent destroy-while-in-flight via CAS + `SC_TRAP()`, and `sc_mutex_init` traps on double-init or re-init of live/destroying mutexes.
- **Stdlib contract hardening (`stdlib/vec.h`, `stdlib/slice.h`, `stdlib/str.h`, `stdlib/arena.h`, `verification/arena_source_rules.h`, `verification/gd11_alloc.c`, `verification/gd11_check.c`):** Added fail-closed `nullptr`, overflow, aliasing, and invariant checks across `vec.h`, `slice.h`, `str.h`, and `arena.h`, and renamed `sc_str_eq` in `stdlib/str.h` to `sc_strv_eq` to fix the symbol collision with `include/safec23.h`.
- **Optimizer, LIR effect metadata, and VRP bounds hardening (`src/backend/opt.c`, `src/backend/lir_op.c`, `src/check/vrp.c`):** Guarded constant-folding of out-of-range shifts (`LIR_SHL`/`LIR_SHR`/`LIR_SAR`) in `opt.c` so runtime traps are preserved, marked memory-accessing SIMD ops in `lir_op.c` with `SC_OP_EFFECT` so they are never reordered or DCE'd across effects, and tightened `sc_extent` in `vrp.c` to require strict `idx < len` (while preserving non-empty subslice lower bounds).
- **POSIX `sc_write_stdout`/`sc_unlink` parity (`include/safec23.h`, `tests/runtime_contract_faults.c`):** Routed POSIX `sc_write_stdout` directly to `write(1, ...)` and `sc_unlink` to `unlink(2)` (with all `sc_print*` helpers going through `sc_write_stdout`) to match Native Backend B's partial-write and directory-unlink semantics without stdio buffer inflation.
- **Expanded `builtins-wf-test` & batched `opt-wf-test` sweep (`tests/builtins_wf_test.c`, `tests/opt_wf_test.c`, `Makefile`, `docs/SAFETY_INVARIANTS.md`, `docs/PARTIAL_INVARIANT_RESULTS.md`):** Extended `builtins-wf-test` with stdlib contract, `sync.h` destroy-race, and POSIX I/O parity checks, added a batched 144-function SplitMix64 differential optimization sweep to `opt-wf-test`, and updated safety-invariant documentation.
- **Fil-C `RLIMIT_AS` child-runner reliability (`tests/test_process.c`):** Delegated `address_limit` enforcement to native `/usr/bin/prlimit` when available so Fil-C's `execvp` wrapper never panics in `libpas` after lowering `RLIMIT_AS` in a forked child.

### FD concurrency, `ckd_*` precision, `volatile` VRP/LIR, and builtin contracts — MSC-023/024/025 (`refactor/cluster2-wave-a`)

- **Lock-free refcounted FD slots (`include/safec23.h`, `src/backend/enc_x86_64.c`, `verification/gd12_io.c`, `verification/gd12_service.c`, `verification/gd13_open.h`):** Upgraded Backend A FD slot states from `_Atomic(uint8_t)` to `_Atomic(uint32_t)` with packed state bits (`FREE`/`INIT`/`OPEN`/`CLOSING`) and an in-flight active I/O refcount (`+8U`), handing off `fclose`/slot-reclaim to the last active reader/writer on concurrent `sc_close_fd`. Expanded the Win64 native FD table in `enc_x86_64.c` to 16-byte aligned slots (`HANDLE` + atomic state/refcount word) with matching `lock cmpxchg`/`lock xadd` handoff, and updated `gd12`/`gd13` verification decoders and `sc_memcpy` (`memmove`) accordingly.
- **Exact C23 `<stdckdint.h>` typing & x86-64/AArch64 lowering (`src/sema/typeck.c`, `src/backend/lir_builtins.c`, `src/backend/lir.h`, `src/backend/enc_x86_64.c`, `src/backend/enc_aarch64.c`):** Enforced C23 `<stdckdint.h>` operand/result typing and borrow/nullability checks on `ckd_add`/`ckd_sub`/`ckd_mul`, lowered all widths (`int8_t`..`uint64_t`) and mixed signedness using exact 128-bit `(hi, lo)` arithmetic in `lir_builtins.c`, and added unsigned carry/borrow/`mul`/`umulh` encodings in `enc_x86_64.c` and `enc_aarch64.c`.
- **`volatile` VRP & `LIR_ALLOCA` stack-promotion soundness (`src/front/parse.c`, `src/check/vrp.c`, `src/codegen/emit_c23.c`, `src/backend/lir.h`, `src/backend/lir.c`, `src/backend/loop.c`):** Propagated `volatile` on slices and aggregates through parsing, C23 emission, and `LIR_ALLOCA`, prevented `vrp.c` from assuming value facts or bounds invariants on `volatile` bindings, and blocked `sc_lir_promote_stack` in `loop.c` from promoting volatile stack slots to virtual registers.
- **Builtin `EXTENT` guards, `sc_memcpy` aliasing, call arity & shadowing (`src/front/ast.h`, `src/sema/typeck.c`, `src/sema/checks.c`, `src/mir/lower.c`, `src/check/borrowck.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`, `verification/call_rules.h`, `verification/ownership_source_rules.h`):** Enabled runtime `EXTENT` guards for all 10 length-bounded builtins (`contract->len_arg >= 0`), enforced exact call arity (`SC0214`) and lexical builtin shadowing via `e->call.is_builtin_call`, and lowered array-decay call arguments as MIR borrows with same-call mutable aliasing checks (`sc_check_call_mut_aliasing`) rejecting overlapping `sc_memcpy` calls (`SC0401`).
- **New `builtins-wf-test` & `opt-wf-test` verification gates (`tests/builtins_wf_test.c`, `tests/opt_wf_test.c`, `Makefile`, `tests/test_plan.c`, `verification/filc_policy.c`, `verification/report.c`):** Added `builtins-wf-test` (compile-fail matrix, 3-way `ckd_*` differential oracle, AArch64/Win64 disassembly checks, all 10 `EXTENT` guards, and multi-threaded Fil-C FD slot hammer) and `opt-wf-test` (`volatile` VRP/LIR soundness and 3-way trap-preservation differential oracle), wired into `verify-proofs`, `safety-test`, `pre-tag`, `test`, `filc_policy`, and `verification/report.c`.

### Interior-mutability encapsulation, structural `Send`, and CFG lock-guard dataflow — MSC-017/019/020/021 (`refactor/msc017-021-wave-b`)

- **`[[sc::cell]]` Copy-only encapsulation & `flowck.c` tag invalidation (`src/sema/typeck.c`, `src/codegen/emit_c23.c`, `src/check/flowck.c`, `src/common/diag.c`):** Restricted `[[sc::cell]]` payloads to Copy-only types (rejecting `_Owned` fields, custom `[[sc::drop]]`/`[[sc::drop_ptr]]`, tagged unions, references, and sync primitives), blocked direct references, pointer decay, and subslices into `[[sc::cell]]` inner storage, and added value-copy `sc_cell_get`/`sc_cell_set`/`sc_cell_replace` built-ins with `SC0704` diagnostics. Updated `src/check/flowck.c` so tagged-union tag narrowing through `const` pointers whose pointees contain interior mutability (`[[sc::cell]]` or opaque forward records) is invalidated on calls and indirect whole-value stores (`SC0504`).
- **Structural `Send` & `ScMutex`/`ScLockGuard` CFG dataflow (`src/check/threadck.c`, `src/front/parse.c`, `src/sema/type.h`, `src/sema/typeck.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`, `stdlib/sync.h`):** Added structural `Send` checking (`SC0701`) on `[[sc::guarded_by]]` boundaries (requiring `T: Sync` for `const T *`/`const T[_Slice]`, rejecting `void *`, opaque incomplete records, and `ScLockGuard`, while allowing `[[sc::cell]]` of `Send` fields). Built-in `ScMutex` and RAII `ScLockGuard` (`sc_lock_acquire`/`sc_lock_release`/`sc_lock_unlock`) are lowered in Backend A with guarded `_POSIX_C_SOURCE` and `sync.h` emission (and rejected in Native Backend B with `SC0802`), backed by CFG must-hold/may-hold lock-state and guarded-loan dataflow (`SC0703`) rejecting unlocked accesses/calls, self-relocks, inconsistent branch lock states, leaked imperative locks, forged guards, and guarded references/subslices outliving their lock guard.
- **Wave B `thread-wf-test` coverage & verification docs (`tests/thread_wf_test.c`, `verification/report.c`, `docs/DIAGNOSTICS.md`, `docs/SAFETY_INVARIANTS.md`, `docs/PARTIAL_INVARIANT_RESULTS.md`):** Extended `tests/thread_wf_test.c` (`make thread-wf-test`) and `verification/report.c` with Wave B negative and Fil-C execution regressions covering `[[sc::cell]]`/`SC0704`, `flowck.c` interior-mutable tag invalidation, structural `Send`/`SC0701`, and CFG `ScMutex`/`ScLockGuard`/guarded-loan checks (`SC0703`), and updated diagnostic and invariant documentation.

### Concurrency, interior-mutability & sync hardening — MSC-017/019/020/021 (`refactor/msc017-021-wave-a`)

- **Fail-closed `Sync`/`Send`, `static const`, `_Atomic`, and TLS confinement (`src/check/threadck.c`, `src/sema/typeck.c`, `src/codegen/emit_c23.c`, `src/backend/lir.c`):** Made structural `Sync` fail closed, enforced thread-safety checks on function-local `static const` variables and rejected taking the address of `static const` slices, emitted `_Atomic` in Backend A while rejecting `_Atomic` and `thread_local` globals in Native Backend B (`SC0802`), restricted `_Atomic` globals to lock-free scalars without plain address-taking (`SC0702`), and rejected thread-local address escapes (`&g_tls`).
- **Aliasing, `restrict`, and interprocedural lock discipline (`src/codegen/emit_c23.c`, `src/check/threadck.c`, `src/front/parse.c`, `src/sema/typeck.c`):** Blocked `restrict` emission on `void *` and composites containing `void *` or `[[sc::cell]]`, rejected aliased mutable global borrows and misplaced attributes, enforced interprocedural `[[sc::requires_lock]]` checks across call sites, prototypes, `main`, and function pointers (`SC0703`), and rejected `[[sc::guarded_by]]` address escapes and unguarded global initializers.
- **Hardened fail-closed `stdlib/sync.h` & `thread-wf-test` (`stdlib/sync.h`, `tests/thread_wf_test.c`, `tests/fail/76_requires_lock_unlocked_call.sc`):** Hardened the portable POSIX/Win32 mutex shim (`PTHREAD_MUTEX_ERRORCHECK` / owner-tracked state machine) to deterministically trap via `SC_TRAP()` on `nullptr`, self-relock, non-owner/double unlock, use-after-destroy, double-destroy, and destroy-while-locked. Added `tests/thread_wf_test.c` (`make thread-wf-test`) wired into `verify-proofs`, `safety-test`, `tests/test_plan.c`, `verification/filc_policy.c`, and `verification/report.c`, plus `tests/fail/76_requires_lock_unlocked_call.sc`.

### Frontend well-founded induction closure — P07 & P10 (`refactor/p07-p10-frontend-wf`)

- **Preprocessor directive/include loop (`P07` in `src/front/pp.c`):** Extracted modular `sc_pp_process_directive` with typed `ScPpCondStack` (`active`, `taken`, `else_seen`) and explicit lexicographic measure `(SC_PP_MAX_INCLUDE_DEPTH - include_depth, raw.len - i)`. Replaced `snprintf` in `sc_pp_resolve_include` with `ckd_add`-checked `sc_pp_join_path` (zero silent path truncation), validated `#ifdef`/`#ifndef`/`#undef`/`#else`/`#endif`/`#line`/`#error`/unknown active directives and `#include`/`#embed` bounds deterministically, populated `.spelling` on the `sc_pp_expand_source` fast path, and extended `tests/pp_wf_test.c` (`make pp-wf-test`) with include-depth, conditional-stack, `#line`, CRLF, and EOF-boundary regressions ([pp-wf-induction.md](docs/verification/pp-wf-induction.md)).
- **Parser well-foundedness & termination (`P10` in `src/front/parse.c`):** Added upfront EOF-sentinel and wrap-safe cursor guards (`SC0110`), unified all 12 parser scratch-vector resizes under `ckd_mul`-checked `sc_parser_grow`, made `sc_parse_attributes` and `sc_parse_lifetime_params` `[[nodiscard]] bool` with error propagation, added missing `nullptr` checks in `typeof`/`_Take`/`sc_bit_cast`/parenthesized expressions, eliminated signed `int64_t` overflow UB in `sc_parse_enum_decl` (`INT64_MIN` / `INT64_MAX + 1` → `SC0128`), restored local tag scopes on block/`switch` errors, added defensive loop-progress checks, and made `out_tu` publication transactional on failure. Added `tests/parse_wf_test.c` (`make parse-wf-test`) wired into `verify-proofs`, `safety-test`, `pre-tag`, `test`, `verification/filc_policy.c`, and `verification/report.c` ([parse-wf-induction.md](docs/verification/parse-wf-induction.md)).

## [20.1.0] - 2026-12-23

### MSC-024 structural hardening and induction (`refactor/pp-wf-induction`)

- **Preprocessor monotonic state & `WF(PPState)` induction (`a62a2a5`):** Replaced impure spelling lookup (`snprintf` + `sc_intern_n` in `sc_pp_text`), non-transactional argument caches, and live interior pointers in `src/front/pp.c` with a private monotonic chunked `ScPpArena`, pure `sc_pp_text`, transactional `sc_pp_expand_arg`, and index/slice handles. Breaks the GD35–GD44 five-row mutual-recursion cycle (`P03 ↔ P05 ↔ P06 ↔ P09 ↔ P12`) via a single written induction in [pp-wf-induction.md](docs/verification/pp-wf-induction.md), discharging `P03`, `03a`, `05a`/`05b`, expansion-scope `05c`, `06a`, `P09`, and `P12` (conditional on `lex`/`srcmgr`/`intern`). Separated `src/tools/bindgen.c` (`P08`, `P11`, and bindgen's `P10`) out of the release-blocking MSC-024 generated-binary TCB ([ADR 0007](docs/adr/0007-pp-monotonic-state-and-bindgen-tcb.md)); `src/front/pp.c` stays in the compiler frontend TCB.
- **String interner hardening & `WF(ScInterner)` induction (`3853d56`):** Bounded `SC_INTERN_MAX_CAP` (`2^30`) and `SC_INTERN_MAX_BUCKET_CAP` (`2^31`), widened load-factor arithmetic, guarded `entry_cap`/byte-size multiplications with `ckd_mul`, enforced transactional publication order (`sc_arena_strndup` -> `entries[id]` -> `buckets[slot]` -> `count`), and documented the monotonic borrowed `ScArena` precondition in `src/common/intern.c`. Discharges `06b` and completes `P06` under the same written-induction boundary in [intern-wf-induction.md](docs/verification/intern-wf-induction.md).
- **Runtime and native failure contracts — MSC-024 Rank #1 (`8cda51d`):** Hardened Backend A (`include/safec23.h`, `stdlib/arena.h`) and Native Backend B (`lir_builtins.c`, `native.c`, `enc_driver.c`, `enc_x86_64.c`, `enc_aarch64.c`) in [runtime-contracts-wf.md](docs/verification/runtime-contracts-wf.md): rejected the 7 unsupported Win64 syscalls at compile time (`SC0802`), guarded `x64_win_write` and `mainCRTStartup`, normalized Linux user-syscall `-errno` returns to `-1`, made `sc_print_f64` single-write, hardened clock/sleep/stdio/`getrandom`/`getpid`/fd-table/C-arena extent checks, and defensively rejected retired page built-ins (`SC0806` + `LIR_TRAP`).
- **General native arena and exit-plan lowering — MSC-024 Rank #2 (`e4a3a89`):** Closed `defer` control-flow hijacking (`return`/outer-`break`/`continue`/`label`/`goto` inside `defer`) and `goto`-across-`defer` Q9 gaps in `src/sema/typeck.c`, enforced the closed-arena invariant (`base == 0 ==> off == 0 && cap == 0`) on `arena free`, fail-closed missing-region lowering (`SC0807`), and fresh dead-tail blocks after early exits in `src/backend/lir.c`/`lir_loops.c`, synchronized `verification/arena_source_rules.h` and `verification/cleanup_source_rules.h`, and checked `WF_exit` / `WF_arena` / `WF_barrier` across every optimization pass, register allocation, cross-backend execution, and forced OOM in [arena-exit-wf.md](docs/verification/arena-exit-wf.md).
- **Regression wiring & QEMU 11.2.0 trap handling:** Wired `pp-wf-test`, `intern-wf-test`, `runtime-contract-test`, and `arena-exit-wf-test` into `tests/test_plan.c` and `make safety-test` (alongside `pre-tag` and `test`), and updated `tests/test_process.c` to accept direct QEMU 11.2.0 trap-signal termination (`-SIGTRAP` / `-SIGILL`) in addition to the `"uncaught target signal"` stderr banner without weakening wrong-signal or clean-exit checks.
- **Remaining open boundaries:** All new discharges are written structural inductions backed by fast Fil-C/native invariant tests (not mechanized theorem-prover proofs). Still open under `MSC-024`: `P07` (`sc_pp_process_file` directive loop), `P10` (`src/front/parse.c`), Backend A concurrent close-during-active-I/O discipline, full whole-compiler refinement/translation validation beyond the restricted fragments, same-commit physical hardware execution on Linux AArch64, Windows x86-64, macOS x86-64, and macOS Apple Silicon, and independent external review.

### MSC-024 forward and backward ownership (GD44)

- Added a [shared statement with an independent forward and backward reader](docs/verification/gd44/calculus.md). It rechecks each predecessor and the reconstructed inductive invariant and rejects 44 semantic alterations. Reviewed written proofs establish original 03b and 03c, so gross and net elimination are two at subdivision level. Original 03a, P03 and the dependency cycle remain open.
- Completed [GD44 local qualification](docs/verification/gd44/qualification.md) on bf1d47e. All 27 mandatory runs, seven separate safety checks, nine release-local gates and six restored replays passed. The source, review and hardware archives rebuilt byte for byte. Compiler behavior is unchanged. Full platform validation remains open.
- Added the forward and backward ownership walkthrough to the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Forward-Backward-Ownership) and [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Forward-Backward-Ownership).

### MSC-024 scheduled token ownership (GD43)

- Added [checks for rescan order, argument collection and repeated reads](docs/verification/gd43/proof.md). A restricted proof follows both replacement and source occurrences into the raw argument. Preservation across arbitrary production services and original 03a remain open.
- Added [focused replay](docs/verification/gd43/preflight.md), three incremental decisions and exact checks for the ordered proof transcript. The [focused builds](docs/verification/gd43/validation.md) agreed on all 48 decisions. The [storage guard](docs/verification/gd43/storage.md) refused the full campaign before launch. Compiler behavior is unchanged.
- Added the scheduled-token walkthrough to the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Scheduled-Token-Ownership) and [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Scheduled-Token-Ownership).
- Completed [GD43 local qualification](docs/verification/gd43/qualification/report.md) on the original implementation after fresh storage admission. All 27 mandatory runs, seven separate safety checks and nine release-local gates passed. Both review archives and the hardware package rebuilt byte for byte. All six restored replays passed. Universal scheduled ownership and full platform validation remain open.

### MSC-024 generated spelling (GD42)

- Extended the [restricted macro proof](docs/verification/gd42/proof.md) through identifier paste, scanner cleanup, recursive return and cache use. The checker tests the symbol's meaning and the current right to read its bytes separately. Original 03a remains open.
- Added [GD42 replay](docs/verification/gd42/preflight.md), three incremental decisions, exact proof transcript checks and [storage guard timing regressions](docs/verification/gd42/stops.md#gd42-timing-correction). All [27 mandatory gate runs and seven separate safety checks](docs/verification/gd42/validation.md) passed. Four physical targets and external assessment remain outstanding.
- Documented how three macro calls produce `widz` through different spelling and cache histories on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Generated-Macro-Spelling) and [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Generated-Macro-Spelling).

### MSC-024 recursive ownership (GD41)

- Added a [changed-field reconstruction and stack induction](docs/verification/gd41/ownership.md), restricted production checks for distinct nested argument caches, and separate empty and partial-failure cases. All nine open original obligations remain open.
- Added `verify-gd41`, incremental replay, process-tree supervision and [per-attempt gate records](docs/verification/gd41/preflight.md). Compiler behavior and optimization checks are unchanged.
- Added the recursive ownership walkthrough to the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Recursive-Argument-Ownership) and [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Recursive-Argument-Ownership).

### MSC-024 argument ownership and continuation (GD40)

- Added an [indexed retirement check](docs/verification/gd40/ownership.md) and restricted production derivations for unused argument lists and a singleton cache survivor. Both reach the resumed first paste operands. Original premise elimination remains zero.
- Added [independent replay](docs/verification/gd40/acceptance.md), semantic rejection controls and incremental dependency checks. Compiler behavior is unchanged.
- Extended [storage supervision](docs/STORAGE.md) with separate Btrfs allocation and I/O pressure measurements. The available-space floor and 250 ms monitoring remain in force.

- Recorded the [three-build qualification](docs/verification/gd40/validation.md) for GD40. All 27 gate executions and all seven separate safety checks passed. The general nested child proof and full platform qualification remain open.

### MSC-024 lexical suffix preservation (GD39)

- Added [independent checking](docs/verification/gd39/acceptance.md) of object-like macro forwarding, reversed scheduling, cleanup and resumption. The restricted proof carries the pending lexical argument into the GD38 consumer, including a two-token first replacement with or without backing growth.
- Integrated `verify-gd39` into proof validation and added `verify-gd39-incremental`. [Three-build qualification](docs/verification/gd39/validation.md) records the first safety timeout and successful full retry. [Original premise elimination](docs/verification/gd39/report.md#s--premises) remains zero. General 03a and 12b are open.

### MSC-024 lexical provenance (GD38)

- Added an independent checker for source registration, initialized lexical intervals, initial hide and shared read access. [GD38](docs/verification/gd38/report.md) applies the GD37 argument theorem to one parameterized production family. General 03a and 12b remain open.
- Added `verify-gd38` to proof validation and checked incremental regeneration. [Qualification](docs/verification/gd38/validation.md) records three isolated builds, package replay and the storage budget.

### MSC-024 bindgen argument preservation (GD37)

- Added [independent replay](docs/verification/gd37/retro.md) of a lexical argument through four direct and nested bindgen runs. Checked source lifetime, paste bytes and the cache left by a failed child. Universal preservation remains open.
- Added [qualification preflight and portable evidence tools](docs/verification/gd37/qualification.md), [development-base and publication checks](docs/verification/gd37/publication.md), and guest trap logging for QEMU cross-target checks.
- Added source-bound checks for collection, backing replacement, private address transfers and suspended read restoration. [03a and 12b remain open](docs/verification/gd37/report.md).
- Separated proof I/O failure from malformed proof records. Extended verification dependencies and the clean versus incremental comparison. No production compiler behavior changed.
- Documented the conditional collected-slot result and the remaining spelling and suspended caller requirements in the GitHub and GitLab wiki walkthroughs.

### MSC-024 bindgen operand verification (GD36)

- Separated the checker's operand rules from proof generation, tracked owner retirement through cleanup and added proof record diagnostics. The [standalone replay check](docs/verification/gd36/follow-up.md) verifies the runtime inputs and compares primary and restored compact copies.
- Corrected incremental rebuilds after changes to bindgen.c, token.h and related verification inputs. Added a [dependency audit and clean-build comparison](docs/verification/gd36/review.md).
- Added independent checks for private vector access, argument layout, constructor history and compatible projections across both paste folds. [The production theorem](docs/verification/gd36/handoff.md) still needs a common live caller and service state.

### MSC-024 corrective replay before GD36

- Bound raw retirements to earlier live owners, checked edge roles and current allocation events, and tied optional copies to their completed constructors. The eight existing fixture certificates retain their original bytes.
- Added `verify-gd35-replay` and 14 negative and two positive lifecycle cases. See the [local qualification report](docs/verification/gd35/replay-validation.md) and [limits of the result](docs/verification/gd35/replay-handoff.md).

### MSC-024 bindgen descriptor correspondence (GD35)

- Added separate replay of fixture evidence for descriptor roots, retained references, copy histories and paste permissions. The historical GD34 word stays byte-identical.
- Reject an unrelated earlier source at publication and use, and reject changes to the output backing generation without corresponding growth. Negative tests check the complete diagnostics.
- Fixed a verification gap when a token passes from an optional expansion to the enclosing paste. The observer now rejects a stale source spelling even when the token bytes still match.
- Added the caller's output descriptor to the verification graph. Child outputs reuse the enclosing argument allocation. The regression rejects both omission and duplicate ownership.
- Added [conditional replay of paste writes and spelling lifetimes](docs/verification/gd35/outputs.md) with controls for a retained interior, read-only access and a stale spelling view.
- Fixed a gap in the bindgen verification tool that omitted the caller's input length during macro cleanup. Compiler behavior is unchanged.
- Added `make -j6 verify-gd35` with a two-line regression and a control that keeps the token storage while omitting its descriptor. The corrected tool covered 8/8 successful and 7/7 failed-path cleanup observations.
- Added independent replay of operand positions in both token-paste loops. The [original qualification record](docs/verification/gd35/report.md) documents the initial output omission and the open lifetime and write-permission requirements.

Follow the example in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Bindgen-Input-Descriptors) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Bindgen-Input-Descriptors).

### MSC-024 bindgen token lifetime (GD34)

- Added `verify-gd34` to the proof and bindgen verification routes while preserving the GD33 checker and historical pins.
- Rejected premature scheduling, substituted hide owners and missing reachable ranges in the measured cleanup graphs.
- Added nonempty-output, existing-symbol, rehash, partial-return and variadic regression cases. The [remaining obligations](docs/verification/gd34/report.md) include production-wide root coverage and recursive preservation.

### MSC-024 bindgen expansion order and storage (GD33)

- Added `verify-gd33` and `verify-bindgen-refinement` to check stack reversal, ordered emission, cache transfer and cleanup.
- Added an independent check of 126 events in six expansion frames, including a one-token failure and repeated use of a successful result.
- Recorded the [remaining caller obligations](docs/verification/gd33/premises.tsv). All five recursive obligations remain open. This milestone leaves production behavior and optimization settings unchanged.

### MSC-024 recursive bindgen argument publication (GD32)

- Added a ranked certificate for recursive cache control and checks for raw and expanded selection, token copying, paste compaction and retained storage dependencies.
- Added focused success and failure traces through `sc_run_bindgen`. The failed child leaves one output token and a set flag, then unwinds without another cache read.
- Added `verify-gd32` to the proof workflow. [All five caller obligations](docs/verification/gd32/obligations.tsv) remain open at full scope. Production code and language behavior are unchanged.

### MSC-024 bindgen heap verification (GD31)

- Added typed interval and permission checks for reads, in-place updates, replacement and retirement. The checker infers and verifies the relation between the paste cursor, output length and number of completed pastes.
- Added an independent replay of 5,306 records from a nested variadic header in all six initializer orders and one unpermuted run. The replay checks the occupied symbol slots, both paste folds, resumed tokens and emitted declarations.
- Documented the [remaining caller obligations](docs/verification/gd31/obligations.tsv). Nine remain open. Compiler behavior and the language feature set are unchanged.
- All nine [local validation gates](docs/verification/gd31/validation.json) passed with no omissions. Four physical target checks and an independent external assessment remain outstanding.

### MSC-024 bindgen scanner and rescan frames (GD30)

- Checked temporary scanner transitions with an existing symbol history and the next pop or exit under explicit parent and child conditions.
- Observed 24 temporary scans and 76 macro returns, including failed, empty and relocated cases. The [caller ledger](docs/verification/gd30/obligations.tsv) retains nine open rows.
- Reconciled all eleven historical output observations, checked private write evidence and added writable fixture isolation checks. See the [local replay instructions](docs/verification/gd30/review.md).

### MSC-024 bindgen append traces (GD29)

- Checked the preprocessing vector append under its local storage contract, including capture by value, relocation, terminal stops and preservation of initialized elements.
- Traced 88 header cases through conditional and ordinary expansion, plus two injected allocation failures. Checked cache reuse and disposal against the GD27 child certificate.
- Added focused verification for parser and emitter transfers. The [GD29 report](docs/verification/gd29/report.md) separates local results from the remaining caller obligations. Production behavior and language features are unchanged.

### MSC-024 bindgen spelling and consumption (GD28)

- Preserved full token spelling coordinates across the 32-bit boundary. Tag comparison now reads the numeric member selected by the token kind.
- Replaced recursive pointer suffix emission with two passes over the type chain. Added an exact-output regression for 500,000 declarator stars.
- Added a Fil-C proof of the stringification byte loop, imported six previously separate checks and recorded [the twelve GD27 decisions](docs/verification/gd28/obligations.tsv). The complete private route remains unqualified.

### MSC-024 private bindgen recursive returns (GD27)

Read the GD27 macro expansion walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Macro-Expansion) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Macro-Expansion).

- Added Fil-C checks for the five argument-cache outcomes, including failed children that leave a partial result marked as expanded. Both callers test success before reuse.
- Mapped 101 call occurrences in 22 preprocessing functions to [76 caller and callee pairs](docs/verification/gd27/call-pairs.tsv). Added ten production regressions and checks for incompatible proof connections.
- Preserved the production sources and both Class 5 components. The [qualification report](docs/verification/gd27/report.md) records the open nested storage, parser and final-use obligations.

### MSC-024 private bindgen lexer and storage (GD26)

Read the GD26 walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Lexer) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Lexer).

- Guarded raw token, preprocessing token and file table growth before unrepresentable requests. Widened the parser’s `long` counter to match the token count.
- Added independent Fil-C replay for the [root scanner and dynamic interning](docs/verification/gd26/rules.md), including vector replacement, both T2 arms, lexical failures and checks for invalid proof connections.
- Preserved both Class 5 components. The [qualification report](docs/verification/gd26/report.md) records the remaining recursive, caller, last-use and physical qualification requirements.

### MSC-024 private bindgen initialization (GD25)

The walkthrough is available in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Initialization) and [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Initialization).

- Stop on an unrepresentable source line count before allocating a wrapped line index.
- Check the fresh private owner, literal bytes, T2 application, publication and failure prefixes in all six permitted orders. Recheck both builtin definitions and the empty-token path through teardown.
- Preserve both Class 5 components and record the [remaining lifetime and global caller obligations](docs/verification/gd25/report.md). No feature, optimization or backend policy changed.

### MSC-024 interner callers and component composition (GD24)

- Check the unchanged-table and rehash paths into the GD23 probe loop independently. Replay both results through existing-ID return and ordered insertion, including entry replacement and terminal paths.
- Check `sc_pp_text` under a local storage and formatting contract. Cover file slices, generated spellings, empty defaults and decimal fallback.
- Add [caller and writer inventories](docs/verification/gd24/report.md), a private bindgen route and explicit checks that reject mismatched generations, missing callers and unsupported promotion. Complete caller coverage, whole-production composition and universal scope entry remain open.

### MSC-024 production component verification (GD23)

- Preserve the full byte count of interned keys in the entry and length accessor. A successful copy longer than `UINT32_MAX` previously lost its high length bits.
- Add `verify-production-component` to `verify-proofs`. Independently replay the probe loop under an explicit storage contract, including collision handling, comparison footprints and termination.
- Check selected preprocessing spelling and token-vector transfers. Track the remaining caller, writer and lifetime requirements in the [GD23 ledger](docs/verification/gd23/ledger.md). Scope entry remains conditional.
- Pass all nine local gates. Complete caller applicability, universal scope-entry qualification and physical target evidence remain open.

### MSC-024 indexed interner storage (GD22)

- Add independent Fil-C replay for indexed bounds, vacant-slot placement, cyclic probes, table generations and the publication order of new entries.
- Track direct calls, typed interner member accesses and possible effects across the production call graph. Keep the three unresolved requirements visible through the parser and MERGE dependencies.
- Include both checks in `verify-proofs`. Production compiler behavior and primitive h qualification are unchanged.

### MSC-024 storage and provenance (GD21)

- Guard bucket doubling, tag and declaration counts, temporary vector growth and merged unit totals. Initialize local record flags with their declaration.
- Add Fil-C replay for selected storage projections, interner operations, tag publication, suffix indexing and copy bounds. Exercise the guard failures, nested tags and multi-unit ordering.
- Preserve all five open scope-entry obligations. See the [qualification report](docs/verification/gd21/report.md) and [write inventory](docs/verification/gd21/writes.tsv).

### MSC-024 frontend scope entry (GD20)

- Check MIR function-table allocation before publishing the table and count.
- Replay conditional arena and scope preservation with `make verify-universal-scope-entry`. Shared-arena alias and caller proofs remain open. See the [GD20 report](docs/verification/gd20/report.md).

### MSC-024 nested destructor transfers (GD19)

- Fixed missing cleanup transfers through nested reference fields, including writes by a helper and assignments from a returned reference. [Three regression cases](docs/verification/gd19/report.md#production-correction-and-limitations) now check the exact source and destination holders across five target configurations.
- Added `make verify-gd19` to check scope entry, projection steps and both dependency graphs. Four more functions have conditional source refinements, bringing the total to 92. Both strict helper assumptions remain open.
- Reproduced the source distribution three times and verified both review archives by extraction, replay and byte-identical reconstruction. See the [archive records](docs/verification/gd19/archives.tsv).

### MSC-024 destructor helper calls and exported storage (GD18)

- Fixed a missing cleanup transfer when a destructor calls a helper that writes a reference or returns one for assignment. The collector revisits calls as callee summaries grow.
- Added cleanup read bounds checks and regressions for [helper writes](verification/gd18.sc) and [returned references](verification/gd18_return.sc) that inspect exported records after temporary storage is freed. Both now report one copy, two reads and one returned alias across all five target configurations.
- Added `make verify-gd18` and five conditional collector checks. All nine local gates passed. The [GD18 report](docs/verification/gd18/report.md) explains why the two helper proofs still require full caller coverage and why release qualification remains open.

### MSC-024 destructor transfer checks (GD17)

- Added bounds checks before the borrow solver processes cleanup transfers. The compiler stops on overflowing holder or loan counts, invalid destructor views and transfers that point into temporary solver storage.
- Checked how `sc_drop_instantiate` selects caller storage, how `sc_drop_union` avoids duplicate transfers and how `sc_apply_drop_transfers` propagates possible reference origins and the first invalidation record.
- Derived the two helper laws for represented rows. Proving that every caller supplies the complete set of valid rows remains open. See the [assumption ledger](docs/verification/gd17/discharge.tsv) and [proof rules](docs/verification/gd17/rules.md).
- Passed all nine local gates with zero omissions on `b254bea`. All 321 saved decisions matched GD16. The [replay guide](docs/verification/gd17/replay.md) covers the 27-byte certificate and 54 rejection checks. Four physical platforms and independent assessment remain outstanding.

### MSC-024 repeated arena allocations and strong updates (GD16)

- Fixed a gap in borrow checking when a loop allocates again at the same arena site. The compiler now preserves each older field’s loan origins and invalidation status before reusing the analysis entries for the newest object.
- Added `make verify-gd16` to check when a write may replace an origin set and when a later read still needs an earlier origin. The 56-byte certificate passed replay and 112 rejection checks.
- Proved that arena alignment padding fits the reserved space. Two destructor helper proofs still depend on valid analysis rows.
- Passed all nine local gates on `773f444` with zero omissions. All 321 saved decisions matched GD15. General release authority, four physical target runs and independent assessment remain open. [GD16 qualification record](docs/verification/gd16/report.md)

### MSC-024 proof replay (GD15)

- Added `make verify-gd15` to the proof suite. Its standalone checker verifies that ordered, disjoint storage intervals cannot share a byte at any bit width. The 47-byte certificate passed replay and all 94 rejection checks.
- Extended the loan multiplicity proof to track later reads of surviving and incoming references and cleanup reads of removed references. Checked weak updates and two destructor transfer helpers against preprocessed production code, conditional on valid analysis rows.
- Verified stream ownership across repeated opens, failed setup, closes and descriptor reuse in the generated-C model. Compiler and runtime behavior are unchanged.
- Passed all nine local gates on `8c61e71` with zero omissions. All 321 saved decisions matched GD14. Both review archives reconstructed byte for byte. General release authority, complete failure coverage, four physical target runs and independent assessment remain open. [GD15 qualification record](docs/verification/gd15/report.md)

### MSC-024 cleanup after an owned field overwrite (GD14)

- Corrected the order of effects in compiler analysis. For an overwrite involving references, preserve the old ownership decision and reference fields before the store, then apply the old destructor’s effects to the updated state. [Analysis model](docs/verification/gd14/model.md)
- Added `make verify-gd14`. It checks the replacement order in five frontend target configurations, runs the native example and replays a generated-C trace. The checker rejected 209 single-bit changes and 209 truncated traces. [Example](verification/gd14.sc)
- Passed all nine local gates with zero omissions on `24d21b4`. All 269 historical compiler decisions matched GD13. Both review archives reproduced byte for byte, although 169 of 585 individual paths differed across three builds. MSC-024 remains partially qualified. [Results and limitations](docs/verification/gd14/report.md)

### MSC-024 allocation membership and host writes (GD13)

- Open generated-C output streams without buffering. Under a three-byte Linux file limit, both backends now return `3` and leave `ABC`. If stream configuration fails, close the acquired stream and leave the descriptor slot empty. File creation or truncation may already have occurred. [Stream postconditions](docs/GD13_RELEASE.md#stream-postconditions)
- Execute the `Watch` destructor body in native LIR for the retained arena cleanup paths and check its inlined loads after optimization. Check allocation subrange containment by induction and projected demand inclusion within the modeled relations. [Scope and replay](docs/GD13_RELEASE.md)
- Pass all nine local qualification gates with zero omissions on `81eda1e`. Repeat the legacy suites on the exact GD12 and GD13 implementations with zero unexpected failures. The 318-byte GD13 certificate passed replay and rejected 637 malformed inputs. MSC-024 remains partial. [Validation report](docs/verification/gd13/report.md)

### MSC-024 release authority (GD12)

- Widen bitset sizing before rounding up. The largest 63 unsigned 32-bit widths previously wrapped to a zero word count.
- Add `make verify-gd12` to replay projected reference demand across reset and free, cleanup before release, and partial stream effects. Independent replay matched 298 accepted programs and 214 expected `SC0406` rejections. [Scope and replay](docs/GD12_AUTHORITY.md)
- Exercise short writes under isolated Linux file-size limits and check that the generated-C runtime clears the stream slot even when close reports failure. A three-byte native short write and a generated-C flush failure left the same three bytes in the file. [Failure matrix](docs/verification/gd12/failures.tsv)
- Pass all nine local qualification gates with zero omissions on implementation `d0323a4`. All 2,928 historical code-generation comparisons matched. MSC-024 remains partial and four same-source physical target runs and independent review are pending. [Validation report](docs/verification/gd12/report.md)

### MSC-024 runtime release (GD11)

- Check payload and header release order in generated C and test native release failures at three positions in a nested arena chain. Replay the [failure and publication checks](docs/GD11_RUNTIME.md) independently.
- Exchange solved loan rows with scratch storage. In the 1,024-holder workload this removes 375,543,600 copied words while retaining the same transfer schedule. [Measurements](docs/verification/gd11/performance.md)

### MSC-024 destructor reference substitution (GD10)

- Track projected copies through implicit destruction. Retain the prior destination for conditional writes and propagate invalidation to surviving references.
- Skip predecessor joins when the predecessor output is unchanged. Keep ancestry refresh and diagnostic order.
- Add independent replay of the guarded sibling copy and eight allocation failure traces, plus loop and post-cleanup conflict regressions. [Evidence and limitations](docs/GD10_REFERENCE.md)
- Implementation `25a7274` recovered the required surviving origin masks 3 and 12. All nine local gates passed with zero omissions, 321 historical decisions matched, and the 330-byte GD10 certificate rejected 661 malformed inputs. Physical qualification and independent review remain pending. [Validation report](docs/verification/gd10/report.md)
- In the 1,024-holder workload, predecessor joins fell from 4,104 to 3,077 while the solver retained 1,026 rounds. Paired confirmation CPU times fell by 5.1% on CPU 3 and 4.5% on CPU 7. [Measurements](docs/verification/gd10/report.md#performance)
- Extended runtime evidence with controlled header and backing allocation failures, alignment and overflow guards, and terminal failure observations. Matched 2,928 historical code-generation comparisons and retained all 576 GD8 diagnostic classifications. Both independent source rebuilds and extracted certificate replay passed. MSC-024 remains partial. [Runtime coverage](docs/verification/gd10/runtime.tsv) · [Reproduction and qualification results](docs/verification/gd10/results.json)

### MSC-024 storage correspondence and borrowing performance (GD9)

- Skip borrow transfers when their inputs and ancestry are unchanged. Use a loan-root index to rule out impossible conflicts before scanning holders. The 128-holder benchmark took 108.2 ms of median CPU time on CPU 3 and 127.0 ms on CPU 7, down from 2,267.5 ms and 2,249.2 ms with GD8.
- Derive nested reference holder identities and check a guarded destructor read and integer write against production borrowing observations. Index the GD8 certificate checker's independently derived graph to reuse its successor lists during replay.
- Implementation `756decb` passed all nine local gates without omissions. All 576 GD8 diagnostic cases and 2,928 historical code-generation comparisons matched. A supplemental destructor that copies a sibling reference exposed missing origin propagation to later reads. MSC-024 remains partial and same-source physical qualification is pending. [Evidence and replay](docs/GD9_STORAGE.md)

### MSC-024 alias-sensitive updates (GD8)

- Added [a loop with direct, indexed and indirect writes](verification/gd8.sc). The independent checker follows references through destructor and deferred reads at 229 solver boundaries. Run `make verify-gd8-replay` to replay the certificate and 6,826 mutation checks. [Proof scope](docs/ALIAS_SENSITIVE_DEMAND.md)
- Added [destructor](verification/gd8_conflict.sc) and [deferred read](verification/gd8_defer.sc) regressions for `SC0401`. Both require the borrow to stay live until cleanup.
- Reduced repeated conflict checks by evaluating each eligible loan site once per bitset word across holders. The 128-holder loop benchmark ran 72.54× faster on CPU 3 and 69.70× faster on CPU 7. Peak process memory rose on both CPUs. [Measurements](docs/verification/d307b29.md#performance)
- Matched all 269 historical borrowing decisions and 2,928 code-generation comparisons against GD7. [All nine gates passed](docs/verification/d307b29.md#qualification) with zero omissions. Physical qualification and independent review remain open.

### MSC-024 loan multiplicity (GD7)

- Added [a passing example](verification/gd7.sc) for two references created at the same loop site. The [early write](verification/gd7_conflict.sc) triggers `SC0401` because one reference still has a future use.
- Skipped unnecessary ancestry walks for shared reads. In the 32-holder benchmark, median checking time fell from 560 to 365 ms on CPU 3 and from 690 to 495 ms on CPU 7. All 269 historical borrowing decisions and 2,928 code-generation comparisons matched GD6.
- Added `make verify-gd7-replay` for the [independent certificate](docs/LOAN_MULTIPLICITY.md). The checker compares 116 solver boundaries and rejects 830 mutations. Separate tests cover 2,592 generated-C heap executions and 896 interpreted native paths.
- Recorded [all nine passing gates and remaining qualification requirements](docs/verification/cfbea8e.md). Physical target evidence and external review remain open.

### MSC-024 projected ownership (GD6)

- Added [GD6 replay](docs/GENERALIZED_OWNERSHIP.md) for a loop that moves one member of a temporary, retains a child borrow across arena resets and restores the parent after the last child read. The checker compares 112 symbolic cases across safety MIR, original and optimized native LIR, and emitted C23. It rejected 44 mutations.
- Checked when a direct field move must produce `SC0306` in both release and debug builds. A [separate regression](verification/gd6_owned.sc) exercises `_Take`, reinstallation and return of owned members.
- Added detached snapshots so rebuilding a comparison subject preserves its original bytes. Legacy test and pre-tag runs now initialize Wine before checking diagnostic output.
- [Implementation 30021c9](docs/verification/30021c9.md) passed all nine local gates. All 2,928 code-generation comparisons matched GD5. [Legacy compatibility limits](docs/verification/gd6/legacy.tsv) and physical qualification requirements remain open.

### MSC-024 dynamic ownership (GD5)

- Added [loop replay](docs/DYNAMIC_OWNERSHIP.md) for conditional movement, reinitialization, mutable reborrowing and deterministic cleanup. The checker evaluates one symbolic step under 64 guard valuations and rejects 35 incorrect witnesses.
- Checked both initialization joins on the complete enum domain and the ordered call search over the 23 expression tags.
- Added checksum-pinned legacy rejection inputs through `GD4_INPUTS`. [Implementation a417dff](docs/verification/a417dff.md) passed all nine local gates. Same-source physical qualification remains pending.

### MSC-024 condition witnesses (GD4)

- Added [independent condition replay](docs/CONDITION_WITNESSES.md) for 14 safety-MIR branches. The checker distinguishes repeated visits to the same condition and rejects 28 altered witnesses.
- Verified 384 signed and unsigned comparisons across 8, 16, 32 and 64 bits in both native LIR phases. Checked the [counting loop](verification/gd4.sc) by induction and cleanup guard selection for any finite set of independent roots with accurate live flags.
- Changed Make to link executables under temporary names and rename them after a successful link. Four concurrent relink trials completed with 145 successful compiler launches.
- Added `make verify-saved-decisions` for the archived corpus. [All 321 outcomes](docs/verification/gd4/saved.tsv) matched, including 261 encodings, 57 expected diagnostics and three unsupported native wide-integer cases. The stricter `make fuzz-replay` still fails on the 60 unencoded cases.
- [Implementation adac849](docs/verification/adac849.md) passed all nine local gates with zero omissions. All 269 borrowing decisions and 2,928 code-generation comparisons matched GD3. Physical qualification and independent external review remain open.

### MSC-024 cross-projection checks (GD3)

- Fixed assignment order when the destination index contains a compound literal. The [regression](verification/gd3_order.sc) changed from `213` to `123` on both backends. Call detection now follows initializer values and `_Take` places.
- Added [independent replay](docs/CROSS_PROJECTION.md) for 12 signed and unsigned comparison functions. The checker verifies 120 paths across both native LIR graphs and rejects 20 altered witnesses.
- Checked cleanup selection for all 15 nonempty sets of live states for two owned roots. Added regression checks for a conditional reborrow and nullable field transfers.
- Made historical decision checks generate their fixtures first. Extended the Fil-C policy audit to 134 commands. [Legacy results](docs/verification/gd3-legacy.tsv) distinguish unsupported ABI checks from 60 saved replay failures.
- [Implementation 3a43d8e](docs/verification/3a43d8e.md) passed all nine local gates with zero omissions. Release validation returned Make status 2 pending physical evidence for the same revision. Independent external review remains open.

### MSC-024 independent source semantics (GD2)

- Fixed destination call detection through bit casts and subslice operands. The bit-cast regression changed from `213` to `123` on both backends.
- Added an independent source reader, scalar execution and MIR checker, a two-loan production check and offline replay with negative tests. See [GD2 scope](docs/INDEPENDENT_SEMANTICS.md).
- Pinned the Fil-C driver and disabled implicit compilation and linking. [Legacy external comparisons](docs/FILC_POLICY.md) fail closed.
- [All nine local gates passed](docs/verification/308bd26.md). Physical qualification remains pending.

### MSC-024 general derivation

- Sequence calls inside arithmetic and conditional indices and projected assignment addresses before the assigned value.
- Replay active declarations, temporary demand and cleanup stacks against both move fixed points. Check the restricted loan and ownership product and direct drop decisions. See the [measured report](docs/verification/0b9c208.md).

### Primitive transition refinement (MSC-024)

- Fixed direct subscript calls in scalar assignments so the index runs before the assigned value on both backends, including through casts. Added a regression that checks the printed order.
- Guarded MIR block growth, lexical binding capacity and scope depth against overflow.
- Added [primitive contracts and replay](docs/PRIMITIVE_REFINEMENT.md) for four abstract machines and selected production control graphs. See [32d71fd](docs/verification/32d71fd.md) for scope and validation.

### Unified frontend simulation (MSC-024)

- Fixed a Fil-C build failure when a later declaration hides a variable used by `defer` and a constant return leaves the new declaration unused. The [original example](verification/deferred_return.sc) now prints `3` on both backends. Initializers and cleanup still run, and unrelated unused locals still trigger `-Werror`.
- Added `make verify-frontend-certificates` to replay conditional induction proofs for finite execution prefixes. [Proof rules and limits](docs/FRONTEND_SIMULATION.md)
- Added `make verify-frontend-simulation`. Across 24 generated paths, the checker matched 2,475 ordered safety-MIR events and rejected 24 altered binding traces. [Validation report](docs/verification/1e39f51.md)

### Statement control flow and cleanup (MSC-024)

- A goto into a sibling block now reports SC0221 even when both scopes have equal depth. This prevents a jump from bypassing registered cleanup.
- Deferred reads retain their original lexical binding when a later declaration hides it.
- Added `make verify-statement-semantics` for continuation rules, source-to-MIR path comparisons and backend cleanup observations. See the [results and limits](docs/verification/995428f.md).

### Expression ordering (MSC-024)

- Evaluate effectful subslice bases before the bounds on both backends. An inner terminal bound now prevents evaluation of the outer bounds.
- Evaluate the replacement before the owned destination in safety MIR and retain indirect writes through computed pointers.
- Add `make verify-expression-semantics` for checked scalar call bodies, nested ranges and replacement probes. [Evidence and limits](docs/verification/7bef746.md).

### Safety MIR update events (MSC-024)

- Preserve writes from `&=`, `|=`, `^=`, `<<=` and `>>=` and evaluate the operand place of increments and decrements. Fourteen newly tested live-borrow conflicts now produce SC0401.
- Build unique predecessor lists in source order with a tail check.
- Add [frontend verification](docs/FRONTEND_PRESERVATION.md), including independent scalar traces, cleanup order, projection depth and a checked constructor inventory.

### Faster recursive borrow analysis (MSC-024)

- Reuse shared-storage relationships within each call and skip writer ranges that have already contributed to the current row. The [16-leaf recursive benchmark](docs/verification/scaling-performance.md) improved from 102.646 ms to 4.549 ms median CPU time. Peak memory for the expanded benchmark matrix rose by 4,532 KiB.
- Add `make verify-summary-equivalence` and `make benchmark-summary-scaling`. All 189 historical borrowing decisions and diagnostics matched the previous compiler. [Validation and remaining qualification requirements](docs/verification/8bfda55.md).

### Surviving storage (MSC-024)

- MSC-024 tracks writes through destructor members, checks overlapping output origins and admits proven same-leaf replacement for returned loans. [Validation](docs/verification/833a041.md) records the recursive analysis cost and remaining qualification gaps.

### Destructor effects (MSC-024)

- Check represented reference members read during cleanup, including nested helper calls and overwrites. Diagnose stale borrows and expired arena views.
- Add [cleanup induction and trace replay](docs/DESTRUCTOR_EFFECTS.md) with 36 regression cases and normal and terminal behavior on both backends.

### Interprocedural lifetimes (MSC-024)

- Include writes through aliased formal members when resolving call effects. Preserve argument origins during simultaneous result replacement.
- Skip empty ancestry word tails while keeping parent comparison order.
- Add [call induction and regression checks](docs/INTERPROCEDURAL.md) and [validation results](docs/verification/e374243.md).

- Track imported aggregate and pointee references, preserve overlapping indirect reads and check disjoint projections through copied parents. [MSC-024 results](docs/verification/3350c99.md) include 22 paired cases and the remaining alias assumptions.

### MSC-024 shared storage

- Carry loan sets and invalidations through projected aggregate leaves, indirect stores and supplied call summaries.
- Check slice element accesses and preserve the evaluated base of a subslice during reassignment.
- Add [origin closure and regression checks](docs/ORIGIN_COMPLETENESS.md) to the existing proof gate. See the [validation record](docs/verification/8b7656d.md).

- Corrected sibling-field and invalidated nested reads through named pointers. Added [storage correspondence checks](docs/STORAGE_CORRESPONDENCE.md) to proof validation and recorded [local results](docs/verification/e804788.md).

### Added

- Independently check the actual native arena LIR construction fragments and all seven optimizer instances in the Linux lifecycle subject. Compose conditional lifecycle, memory and trap preservation through folding, private-slot promotion, literal hoisting and loop-test rotation. Check scoped region epoch transfers and MIR cleanup routing using production preprocessed C23. [Proof scope and replay](docs/ARENA_COMPOSITION.md)

- Factor the three arena-specific native lowering paths into dedicated source-checkable functions. Check the abstract arena trace induction, raw Linux error exclusion, actual address bounds, and symbolic map and release guards in the linked Linux lifecycle fixture. Replay every mapping and release position in two concrete layouts. [MSC-024 proof and evidence](docs/NATIVE_ARENA_REFINEMENT.md)

- Check abstract arena ownership transitions and arithmetic, replay the actual preprocessed arena runtime and native lowering, and validate three production register allocations. Independently interpret one linked x86-64 function alongside the existing six translation subjects. [Arena and register allocation correspondence](docs/ARENA_REGALLOC_CORRESPONDENCE.md)

- Check production native spill displacements and selected aggregate ABI carriers, including compact Apple ARM64 HFA stack fallback. Check source refinement of the actual C23 extent and arena planners. Native arena release now traps before advancing its chunk chain on a failed OS release. [ABI and allocator evidence](docs/NATIVE_ABI_CORRESPONDENCE.md)
- Candidate `fe273c4` passed all nine gates with zero omissions. The extracted-source rebuild reproduced four preprocessed proof subjects and 40 target probe binaries. The independent checker matched all 16 sealed translation outcomes. Physical target qualification remains pending. [Candidate report](docs/verification/fe273c4.json)
- Validate native frame instructions and observe call, stack-object and arena addresses in generated executables. Add seven alignment obligations to the affine proof checker and check the padding induction. The evidence distinguishes direct Linux execution, QEMU, Wine and macOS cross-builds. [Native alignment qualification](docs/NATIVE_ALIGNMENT.md)
- Carry required slot alignment through native lowering, including sixteen-byte Win64 indirect aggregate copies. Use checked target-page rounding for native arena growth and reject failed mappings before publishing storage. Protect native stack argument displacements, including large AArch64 addresses and Win64 guard-page probes. [Native storage contract](docs/NATIVE_ALIGNMENT.md)
- Candidate `e713828` passed all nine gates with zero omissions. The Fil-C archive rebuild reproduced the proof subjects and 16 native alignment probe binaries, and the independent checker replayed all 16 sealed checks with their expected results. MSC-015 and release qualification remain open. [Validation record](docs/verification/e713828.json)
- Check the guarded LIR source acceptance chain for all 23 direct-path project functions, from record parsing and evaluator state through the final decision. The proof uses the preprocessed units Fil-C compiles and composes with the existing Word64 model theorem. Direct tokenization requires a separated header and exact decimal tokens. Nineteen executable contract cases passed. [Acceptance proof](docs/VALIDATOR_ACCEPTANCE.md)
- Check refinement of six validator functions from the preprocessed C23 unit that Fil-C compiles for the executable. The checker proves three observation projection or implication theorems and covers all nine prior-status combinations in the final LIR decision. Fourteen executable contract cases passed. Parser and full evaluator refinement remain open. [Implementation refinement](docs/VALIDATOR_REFINEMENT.md)
- An independent Fil-C kernel checks nine model theorems across 25 proof cases, including universal acceptance for guarded straight-line Word64 LIR. The checked lookup and trace inductions cover affine words, private local writes and return or trap observations. Twelve executable admission cases cover the model interface, and the x86-64 validator corroborates linked function extents against unwind records. Executable soundness and whole-pass proofs remain open. [Soundness proof](docs/VALIDATOR_SOUNDNESS.md)
- A standalone Fil-C checker validates six actual first-pass LIR transformations over symbolic Word64 inputs. It separately checks six linked x86-64 function spans and explicitly declines two unsupported production cases. A separate proof checker verifies eight affine transfer identities used in the acceptance argument. [Translation validation](docs/TRANSLATION_VALIDATION.md)
- The Core 4 oracle checks cleanup on continue and break. The Core 5 model checks a three-actor release/acquire relay. [Reference semantics](docs/SEMANTICS.md)
- The layout verification increment checks fixed-array reads and writes across the full 32-bit index domain, thirteen affine obligations, and both actual LIR projections of a closed Core 1 probe. [Layout proof scope](docs/AFFINE_SAFETY_PROOFS.md) · [Refinement boundaries](docs/COMPILER_REFINEMENT.md)
- The Core 4 oracle compares nested early-return cleanup traces. The Core 5 model checks a bounded atomic message-passing case with release and acquire ordering. [Reference semantics](docs/SEMANTICS.md)
- `make safety-validation` runs the Fil-C-only safety plan and saves Markdown and JSON reports with the source manifest and per-gate logs. Set `VERIFY_CROSS=1` to include QEMU and Wine execution. [Validation guide](docs/SAFETY_VALIDATION.md)
- The safety model, trusted computing base, and coverage review trace all 28 permanent invariants to implementation, regression evidence, and remaining acceptance criteria. Ten entries have explicitly partial coverage. [Verification dashboard](docs/VERIFICATION_STATUS.md) · [Coverage review](docs/SAFETY_COVERAGE_REVIEW.md)
- Independent reference cases cover restricted Core 2 integer arithmetic, conversions, and control flow, plus a Core 3 initialized record, slice, and cleanup trace. Bounded ownership exploration covers reborrows and independently refreshed arena references. A separate two-actor model checks abstract mutex interleavings. [Reference semantics](docs/SEMANTICS.md)
- A standalone C23 verifier accepts Core 1 equivalence certificates for selected folds, branch simplification, and fixed-array check removal. The producer observes a checked AST and counts traps in ordinary and retained-check LIR. The certificates establish equivalence in the model. Production compiler stage proofs remain open. [Refinement prototype](docs/COMPILER_REFINEMENT.md)
- Core 4 adds ownership and cleanup trace comparisons, including conditional moves, replacement before destruction, and nested arenas. Core 5 adds bounded mutex scheduling and a Fil-C POSIX mutex and thread-local isolation probe. [Reference semantics](docs/SEMANTICS.md)
- A standalone Fil-C checker verifies the fixed-array read rule across the full 32-bit index domain. A separate checker validates one artifact-bound optimized LIR projection and rejects a one-past load. [Fixed-array proof](docs/FIXED_ARRAY_PROOF.md) · [Artifact-bound refinement](docs/COMPILER_REFINEMENT.md)
- The Fil-C validation plan runs seven additional unit suites and checks short reads, EOF, invalid descriptors, and forced native arena allocation failure. The qualification tools build reproducible Core 4 probes for Linux AArch64, Windows x86-64, and both macOS architectures. [Partial-invariant results](docs/PARTIAL_INVARIANT_RESULTS.md) · [Hardware qualification](docs/HARDWARE_QUALIFICATION.md)

### Fixed

- Publish initialized C arena storage after zeroing and advance the chunk list after release. Reject native arena lowering when the bound region is absent. [Runtime contracts](docs/ARENA_REGALLOC_CORRESPONDENCE.md#production-subject-and-os-assumptions)

- The Fil-C backend preserves the supported packed record representation, including the nine-byte integer pair. The frontend rejects unsupported packed fields and borrows that require stronger alignment. Native SysV classification uses actual leaf offsets. [Packed layout and diagnostics](docs/PACKED_LAYOUT.md)
- Restored the legacy stress runner's address-space limit option. The focused allocation-failure probe continues to apply its limit in the native launcher.
- Guarded-global checks follow resolved bindings and inspect all parts of conditional expressions. A local variable that shadows a guarded global retains its own binding, and checking applies beyond the first 64 guarded declarations.
- The C arena runtime computes padding from the backing allocation, preserves alignment across chunk growth and reuse, and rejects overflowing size calculations before allocation.
- The preprocessor honors supported `#embed` limits, preserves preprocessing-number boundaries, and points diagnostics at invalid numeric pastes and failing operators. [Diagnostic guide](docs/DIAGNOSTICS.md)
- The arena overflow regression recognizes the exact abort diagnostics of both supported Fil-C libc builds and still requires the runtime trap.
- The native allocation-failure probe applies the address-space cap after the Fil-C harness starts the system launcher. It requires `SIGILL` and the exact output emitted before the allocation attempt.

### Validation

- Candidate `4a7a2dc` passed all nine Fil-C gates with zero omissions and clean, stable inputs. Conditional ownership projection and flag-effect derivations extend the original exit/move source inventories to 7/7 and 12/12, with eight additional destructor traces and scoped temporary and borrow source rules. Thirteen preprocessed subjects, both native Linux arena images, nine LIR snapshots and 44 target binaries reproduced. The supplemental C-emission lifecycle executable exhibited byte variation under identical Fil-C compilations; its runtime checks passed. MSC-024 remains partial. [Candidate report](docs/verification/4a7a2dc.json) · [Reproducibility record](docs/verification/4a7a2dc.md)

- Candidate `fcc7b59` passed all nine Fil-C gates with zero omissions and stable, clean inputs. Conditional frontend cleanup selection, ownership dataflow, drop guards, replacement and arena routing checks admit 26 function bodies and eight scoped dispatch sites; eleven source mutations rejected. The extracted build reproduced twelve preprocessed subjects, nine LIR snapshots, both native Linux arena lifecycle images and 44 target binaries. All sixteen sealed translation outcomes matched. Physical target qualification and remaining frontend-to-binary obligations keep MSC-024 partial. [Candidate report](docs/verification/fcc7b59.json) · [Theorem and source scopes](docs/FRONTEND_CLEANUP.md)

- Candidate `f9fcf8d` passed all nine Fil-C gates with zero omissions and clean, stable inputs. The arena checker accepted seven actual optimization instances over 83 blocks and 441 original instructions and composed the restricted lifecycle transition evidence. The extracted Fil-C build reproduced eight preprocessed proof subjects, nine LIR snapshots, both Linux lifecycle images and 44 cross-target binaries. All 16 sealed outcomes matched their expected statuses. Both source archives and the independently packaged review evidence reproduced byte for byte. MSC-024 remains partial, with source-to-binary refinement and same-commit physical target qualification outstanding. [Candidate report](docs/verification/f9fcf8d.json)

- Candidate `32ad56d` passed all nine Fil-C gates with zero omissions and clean, stable inputs. The arena proof checker covered nine dedicated native helper bodies and the conditional abstract lifecycle induction. Independent linked checks covered symbolic guards at 20 event positions and 44 concrete scenarios across optimized and retained-check scalar images. The extracted build reproduced six proof subjects, both Linux lifecycle images and 44 cross-target binaries, and replayed the previous sealed evidence. MSC-024 remains partial. Same-commit physical qualification is pending. [Candidate report](docs/verification/32ad56d.json)

- Candidate `641a645` passed all nine Fil-C gates with zero omissions and stable, clean inputs. An extracted-source rebuild reproduced six proof inputs and 44 target binaries, replayed 16 sealed translation outcomes, and checked the new allocation bundle. Ten invariants remain partial. Same-commit physical target qualification remains pending. [Candidate report](docs/verification/641a645.json)

- All nine gates passed on clean guarded acceptance candidate `d6d9b75` with zero omissions. Two source archives, three preprocessed proof subjects and eight cross-built hardware probes reproduced byte for byte. The extracted archive rebuilt with Fil-C and replayed the proofs and all 16 sealed artifact checks with their expected statuses. Same-commit physical target qualification remains pending. [Acceptance candidate report](docs/verification/d6d9b75.json)
- All nine gates passed on clean refinement candidate `17f9e14` with zero omissions. Two source archives, the preprocessed proof subject, and eight cross-built hardware probes reproduced byte for byte. The extracted archive rebuilt with Fil-C and passed the proof gate and sealed-artifact replay. Same-commit physical target qualification remains pending. [Refinement candidate report](docs/verification/17f9e14.json)
- All nine gates passed on clean soundness candidate `1322b86` with zero omissions. Two source archives and eight cross-built hardware probes reproduced byte for byte. The extracted archive rebuilt with Fil-C and passed the proof gate and sealed-artifact replay. Same-commit physical target qualification remains pending. [Soundness candidate report](docs/verification/1322b86.json)
- All nine gates passed on clean translation candidate `03a98de` with zero omissions. The source archive reproduced byte for byte, rebuilt with Fil-C, and passed the proof gate after extraction. Same-commit physical target qualification remains pending. [Translation candidate report](docs/verification/03a98de.json)
- All nine gates passed on clean layout candidate `3f12a73` with zero omissions. The source archive and eight native probe binaries reproduced byte for byte. The extracted archive rebuilt with Fil-C and passed the proof gate. [Layout candidate report](docs/verification/3f12a73.json)
- All nine gates passed on clean candidate `c389bdd` with zero omissions. The source archive reproduced byte for byte. Full release qualification remains pending physical target evidence. [Candidate report](docs/verification/c389bdd.json)

## [20.0.2] - 2026-12-15

### Fixed

- The compiler built from the release archive reports `20.0.2` through `--version`, `-V`, and `--help`. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.2) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.2)

## [20.0.1] - 2026-12-15

MemSafeC v20.0.1 fixes ownership cleanup for temporary structs. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.1) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.1)

Compilers built from the published v20.0.1 source display `19.0.0` in the version banner.

### Fixed

- Moving an owned field out of a temporary struct now drops the remaining fields once at the end of the full expression on both backends. Cleanup calls the declared destructor even when a local variable uses the same name.
- Calls with temporary captures evaluate arguments from left to right and clean up after the enclosing expression finishes.
- `_Take` on a temporary field requires binding the struct to a name first. Conditional struct branches must have the same record type.

### Verified

- The full `make test` suite, Windows M13c checks, hosted Linux safety gate, and live Intel and Apple Silicon macOS smoke tests passed against release commit `7178fdb`. Code generation matched the v20.0.0 baseline (`fccdccf`) byte for byte across 165 units and 16 configurations. [Linux run](https://github.com/Slighting4275/MemSafeC/actions/runs/49622544218) · [Intel job](https://github.com/Slighting4275/MemSafeC/actions/runs/49622749922/job/152834976393) · [Apple Silicon job](https://github.com/Slighting4275/MemSafeC/actions/runs/49667680755/job/152983871928)
- The published source archive and checksum matched the local originals byte for byte on GitHub and GitLab.

## [20.0.0] - 2026-12-14

MemSafeC v20.0.0 requires checked source and expands C23 syntax coverage. The freeze on new built-ins and intrinsics continues. [Migration guide](docs/MIGRATE-v20.0.0.md) · [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.0)

### Removed

- The compiler rejects `__unsafe` blocks, declarations, and macro expansions with `SC0241`. `--link-obj` rejects unchecked foreign objects with `SC0008`. Raw allocation and unverified foreign calls are disabled. Use checked source modules and lexical arenas instead.
- Project include paths apply only to checked source. Lowered C uses the compiler's runtime include paths. The checker rejects pointer arithmetic, incompatible conditional pointer branches, and zero-filled arena allocations that would contain non-nullable pointers.

### Added

- Both backends check the remaining destination byte-slice extent before `sc_memset` and the remaining extent of each byte-slice input before `sc_memcmp`. Both calls still require static extent proofs.
- Both backends check the remaining source and destination byte-slice extents before `sc_memcpy`. The compiler still requires a static extent proof and rejects overlapping copies.
- Both backends guard the starting index and remaining byte count before `sc_write_stdout` or `sc_read_fd` uses a pointer into a byte slice. The call still needs a static extent proof. The safety gate checks zero length, exact fit, argument order, and a count that exceeds the subslice while fitting in its backing array.
- The lifetime safety gate models arena generations independently of the compiler. Its two-file test pairs check returned slices, conditional out-parameter writes, and nested fields. The compiler must report `SC0406` if the program uses a pre-reset borrow after reset. The paired program refreshes the borrow and must produce the expected output. [Replay a pair](README.md#building--testing)
- The safety gate generates tagged-union dispatch, branch-local arena reset, conditional ownership, and slice-loop cases. `build --backend=native --retain-bounds-checks` provides a scalar reference build that retains per-access bounds checks for comparison with optimized native and Fil-C.
- `_Generic` resolves a type match at compile time on both backends. Only the selected expression has runtime effects, including moves and borrows. A selected integer constant can supply a `case` label. Duplicate case values are rejected after conversion to the promoted switch type. Invalid generic associations report `SC0242`, `SC0243`, or `SC0244`.
- Standalone `struct Tag;` and `union Tag;` declarations introduce incomplete tags. A later definition can complete a file-scope struct. Block-scope declarations introduce opaque tags. Operations that need the record layout require a complete definition.
- The checked preprocessor expands function-like macros, including nested and variadic calls, `__VA_OPT__`, stringification, and token pasting. The same expansion works in source, conditional directives, and computed includes.
- Fixed arrays accept positive integer constant expressions such as `2 * alignof(uint64_t)`. Both backends use the checked extent for layout and indexing. Invalid bounds, signed overflow, and oversized layouts are rejected. Runtime fuzzing covers the last valid and first invalid index for reads and writes.
- `alignof(type)` and `_Alignof(type)` return a target-specific `size_t` constant on both backends. They work in static assertions, bitfield widths, and static integer initializers. Invalid type operands report `SC0219`, and expression operands report `SC0110`. [C23 coverage](docs/SPEC.md#q2--dialect-surface--safec23h)
- `make fuzz-runtime` generates repeatable slice, arena, and ownership cases. Fil-C and native builds each have to match the expected output, bounds trap, or compiler diagnostic. A mismatch preserves the source and a replay command.
- The safety gate checks `sc_pack` round trips, bounds traps, arena invalidation, and owner cleanup on Fil-C and native builds. The release matrix uses Fil-C C23 helpers for Mach-O inspection and smoke fixtures.
- Interactive builds offer verified edits for supported memory safety diagnostics. Select an edit with the arrow keys and Enter to save it and continue the build. Reject leaves the source untouched and ends compilation. Use `--no-review` to disable the terminal menu.
- Automatic fixed arrays and array fields can hold droppable elements. Scope exit drops each dimension in reverse index order, including active tagged-union variants. Live element overwrites drop the replaced value. An enclosing struct uses its existing whole-value drop flag. Backend A releases owned heap storage, and native runs destructors. `SC0239` is retired. [ADR 0006](docs/adr/0006-owned-fixed-arrays.md)
- The GitHub Actions Linux safety gate runs `make safety-test` on pull requests and pushes to `main` and saves the test log. It shares one checksum-pinned Fil-C setup with the macOS smoke workflow.
- `make codegen-identity IDENTITY_BASELINE_REV=<revision>` builds a baseline compiler in an isolated checkout and logs the baseline commit and candidate HEAD. The target accepts compiler wrappers through `FILCC` and still supports saved compiler binaries through `IDENTITY_BASELINE`.

### Changed

- Both backends follow the same guarded byte-slice call plan. It evaluates arguments once in source order, checks each starting index before forming a pointer, and checks the remaining extent before the call.
- Checked subscript lowering retains the access kind and read-only `argv` result even when range analysis removes the bounds check. Cross-file arena checks use summaries of callee reads, writes, and returned provenance.
- MIR, C emission, and native lowering use the field and element destinations resolved during brace-initializer checking. Scope exits and overwrites share drop-action construction, and both backends read cleanup and drop-flag decisions from the exit plan.
- `make safety-test` uses the same test plan as the full and pre-tag suites. It runs the same seven commands in the same order. Cross-target workflows share launcher and trap handling. The runner reports the known Wine socket diagnostic separately and retains the original stderr.

### Fixed

- Cross-target test failures identify exit status, stdout, and stderr mismatches separately and print a shell-quoted replay command.
- Nominal C types and machine types now use the same arithmetic conversion rules. A conditional with two `float` arms retains binary32 type. Native mixed integer–`float` expressions round the integer operand to binary32 before arithmetic, comparison, or conversion of the selected conditional arm when the common type is `float`.
- Backend A keeps temporary arrays alive through guarded byte-slice calls by evaluating arguments, checking extents, and calling the built-in in one C full expression.
- Native switches match case values before selecting `default`, regardless of where it appears. Both backends follow explicit `[[fallthrough]];` markers in nonempty cases. Tagged-union narrowing applies to matching dispatch edges, so falling through to another label cannot establish its tag.
- Native scalar `sc_bit_cast` preserves binary32 representation for direct stores and conversions. The shared frontend rejects aggregate bit casts with `SC0209`.
- Indexed `_Take` evaluates the slot once across both backends and checks that the index and owner are initialized. Ownership moves through an array index or borrowed view are rejected, and an element overwrite checks that its owner is still live after evaluating the right-hand side.
- `sc_pack` writes checked `uint8_t` views through `sc_write_stdout`. The call keeps the existing extent and lifetime checks. Built-ins with call-site safety contracts now require direct calls in safe code.
- `SC0221` rejects jumps across an owned declaration in a surviving scope, protecting the variable and its drop flag. Jumps out of an owned scope still run its cleanup.
- `[[sc::ffi_contract]]` documents a foreign declaration. Safe code rejects foreign calls and function addresses, and automatic cleanup rejects foreign or unsafe destructors. The pre-tag gate now runs the safety audit.

### Verified

- The hosted Linux safety gate and live macOS smoke on Apple Silicon and Intel passed at the release commit `fccdccf`. The pre-tag and fuzz gates passed, and code generation matched the pinned compiler for 165 units across 16 configurations. [Linux run](https://github.com/Slighting4275/MemSafeC/actions/runs/49236195098) · [macOS run](https://github.com/Slighting4275/MemSafeC/actions/runs/49240544165)
- The GitHub and GitLab source archives and checksum files matched byte for byte. A compiler built from the published archive ran the two-file migration example on Fil-C and native x86-64 Linux. [Migration example](docs/MIGRATE-v20.0.0.md#run-the-example)
- The shared workflow setup passed the safety suite in an Ubuntu 24.04 rehearsal and built smoke artifacts for both macOS architectures. Win64 M16c passed, and revision-based code generation with a Fil-C wrapper matched 165 units across 16 configurations.
- `make safety-test` and `make -j4 test` passed after both architecture passes, including Win64 M16c. The code-generation corpus matched `1e45e6c` byte-for-byte across 165 units and 16 configurations. The new mixed arithmetic regression also passed under GCC and on native AArch64 and Win64.
- `make safety-test` and `make fuzz` passed with the lifetime suite. Fil-C, optimized native, and native with retained bounds checks each matched the model for 66 pairs at seed 0 and 48 at seed 42. The fixed safety gate covers 16 of the seed 0 pairs.
- The full Linux-hosted `make test` matrix, `make safety-test`, and `make fuzz` passed with the control-flow changes at `a5d8d75`. Seed 0 covered 2,027 compiler fuzz inputs, 132 baseline runtime cases, and 132 control-flow cases. Seed 42 added 96 control-flow cases. Each control-flow case matched its expected outcome under Fil-C, optimized native, and native with retained bounds checks.
- Emitted C and diagnostics matched across all 176 tracked Safe C inputs before and after the macro whitespace fix.
- Earlier array-bound verification covered 396 runtime cases across three seeds on Fil-C and native.
- Live macOS smoke tests passed at the earlier `c48620d` checkpoint on Apple Silicon and Intel. Both default and debug builds passed strict signature checks, checked argument and POSIX file I/O tests, and byte-for-byte comparisons for all four CLIs. Debug builds also passed DWARF verification. [macOS workflow run](https://github.com/Slighting4275/MemSafeC/actions/runs/48950942087)

## [19.0.0] - 2026-12-11 — M19 Mach-O Checked `argv`

The built-in and intrinsic freeze continues. The release gate covers Backend A, Fil-C, Linux ELF on SSE2, AVX2 and AArch64 under QEMU, Win64 under Wine, and Mach-O on both architectures. The live macOS smoke passed in 1m 12s on arm64 and x86-64, including strict code-signature and dSYM verification, checked `argv` traps, and all four CLI I/O checks under dyld and AMFI. [Release notes](docs/RELEASE-v19.0.0.md) · [macOS smoke run #1](https://github.com/Slighting4275/MemSafeC/actions/runs/48919087247)

### Added

- M19 adds checked `argv` on native macOS arm64 and x86-64. The four shipping CLIs build unmodified on both targets, with optional DWARF 5 dSYMs. Dyld passes arguments directly to `main` through `LC_MAIN`. The native runtime uses chained libSystem binds for file I/O and arenas. [ADR 0005](docs/adr/0005-macho-runtime-and-argv.md)

### Changed

- Mach-O byte windows share one cold exhaustion trap for both operands. `sc_pack` retains four match-search traps and one decoder trap, outside the inner byte loops. The shared trap names the byte operation in DWARF.

- Native Linux and macOS debug builds emit DWARF 5, including zero-based line-table file indices and versioned range and location lists. The ELF unwind data and machine code still match between builds with and without `-g`.
- Native debug information marks compiler-generated locals such as `_sc_old`, `_sc_new`, `_sc_was_live` and `_sc_live_<name>` with `DW_AT_artificial`. User-defined locals and parameters retain their normal debug entries.
- Guarded pack is removed from the native loop matchers (`lir_lower_guarded_pack`, its `lir_checked_*` helpers, `guarded_indices` and `lir_loop_index_proven`, about 175 lines). Truncating pack, added later, is tried first on the same loops; a temporary probe over the whole test suite counted 4,069 calls into guarded pack from about 385 loops and none lowered by it (`docs/adr/0003-loop-guards-stay-in-the-matchers.md`). All 152 codegen-identity units are byte-identical in Backend A, SSE2, AVX2, AArch64 and Win64.
- Range analysis now proves lookahead subscripts, and the native backend's own lookahead proof is deleted (`docs/adr/0003-loop-guards-stay-in-the-matchers.md`, decision 3). Behind a remaining-length guard (`s.len - c >= k`, `s.len - c > k - 1`, or a rejecting `if (s.len - c < k) return`, also as the first operand of `||`), range analysis records the guard as pending until `c <= s.len` is known; once a read `s[c]` has run, it settles the pending guard into `c + k <= s.len`, which proves `s[c + j]` for `0 <= j < k` later in the same expression. A write to `c` or `s` drops the pending guard, and a join keeps it only when every incoming path holds it, so it never leaks out of one branch. The walk follows operands left to right and stops at `&&`, `||`, `?:`, calls and assignments. Native code evaluates those operands in that order, but Backend A's C leaves them unsequenced, so the proof is a new native-only mark, `bounds_after_check`, which Backend A ignores; `bounds_elided` is unchanged. The backend's `lir_lookahead_condition`, `lir_collect_lookahead`, `lir_lower_lookahead` and the while-body wrapper are gone (about 100 lines). `guarded_indices` stays because guarded pack still uses it. All 152 codegen-identity units are byte-identical in Backend A, SSE2, AVX2, AArch64 and Win64, and `sc_pack` keeps its trap floor (4 sites in the match search, 1 in the decoder). `tests/lookahead_proof_test.c` checks which subscripts get the mark, and seven M5c trap probes, beside an in-bounds control, cover an off-by-one in each guard form, a cursor moved after the guard or after the first read, `s.len - c` wrapping when `c > s.len`, a guard on one branch only, and a conditional first read, on every backend.

### Fixed

- Overwriting a whole owned variable that holds a value on only some paths now works. The compiler evaluates the right-hand side, saves the old ownership flag, stores the replacement and marks it live, then drops the old value if it was live. This retires `SC0308`. Writing an owned field into a maybe-moved struct still reports `SC0302`. M5c exercises both paths for structs, tagged unions, owned pointers and nonempty owned slices on Backend A, Fil-C and all four native configurations. [ADR 0004, step 4](docs/adr/0004-drop-flags.md#delivery)
- Scope-exit drops now use a runtime flag for an owned variable that holds a value on only some paths. This restores destructor calls for conditionally moved structs, tagged unions, slices and native owned pointers. M5c checks destructor counts and order on Backend A, Fil-C, SSE2, AVX2, AArch64 and Win64. [ADR 0004, step 3](docs/adr/0004-drop-flags.md#delivery)
- **Behaviour change:** the flow checker no longer takes a fresh value's nullability from the function's first local. Most MIR `INIT` statements left their source unset, which reads as local 0, so a string literal, a call's or a field read's temporary and each parameter copied local 0's state. A `_Nullable` field passed to a non-nullable parameter was accepted when local 0 was not a pointer (`rd(s.q)` with `s.q == nullptr` segfaulted in native code), and `sc_print("x")` was rejected (`SC0505`) after a `_Nullable` first local set to `nullptr`. A value with no source now starts from its type. Two corpus files relied on the hole and are rewritten to narrow through a variable, with the same output: `tests/stress/regress.sc` tested `p != nullptr` only in a `for` condition, which does not narrow (`SC0501`), and `tests/stress/s3_arena.sc` passed `n->left` to a non-nullable parameter and tested `cur->left == nullptr`, a field, which does not narrow either. Three M5c verdict cases cover it; the compiler's output is byte-identical on all 152 codegen-identity units.
- `check`, `build` and `emit-c` no longer hang on a function where a block ends with a variable moved on some paths and a later loop has a `break`. The move checker's drop turned an owned variable's INIT state into DROPPED but left a MOVED state as it was; DROPPED and MOVED join to MAYBE_UNINIT, so the transfer was not monotone, and the state a later loop carried round its back edge could alternate between two values on every sweep: the fixed point never settled. A drop now leaves the variable DROPPED whatever it held, since nothing reads a variable after its own drop. The M5c static verdicts give `check` a minute, so a hang now fails the suite instead of stopping it, and a new accepted case is that function. All 152 codegen-identity units are byte-identical.
- **Behaviour change:** an identifier in the `_sc_` prefix is now `error[SC0240]`, in safe code and inside `__unsafe`, whether it names a variable, parameter, function, global, field, struct tag, typedef, enum constant or label, and also when a macro expands to it. The compiler declares hidden names in that prefix beside the user's (`_sc_new` and `_sc_old` for drop on overwrite, `_sc_tmp` for `_Take`, the runtime header's macro locals), and a user name could be shadowed by one: in `t = pass(_sc_new)`, where `_sc_new` was the user's droppable struct, Backend A and native code both declared their own `_sc_new = pass(_sc_new)`, which read itself, so `t` got an uninitialized value and the user's value leaked. The check runs on the preprocessed tokens and reports each name once. No corpus source uses the prefix. `tests/fail/55_reserved_hidden_name.sc` is that program, and twelve M5c verdict cases cover each kind of declaration and accept `sc_new`, `_scx` and `__sc_y`.
- A program with a `static` function nothing calls builds with `verify-filc` (and on Backend A under `--Werror`). The C compiler ran with `-Wall -Wextra -Werror`, so clang rejected the unused function (`-Wunused-function`), though it is valid Safe C23; the driver now adds `-Wno-unused-function`. The emitted C is unchanged. An M5c trap-matrix probe builds one on every backend, and the droppable-static probe no longer needs its destructor to have external linkage.
- **Behaviour change:** outside `__unsafe`, an `_Owned` pointer or slice no longer converts implicitly to a borrow (`error[SC0214]`, "an _Owned value does not convert to a borrow"), in any of the five places a value fills a slot: `int64_t *b = m;`, `b = m;`, `f(m)` for a borrowed parameter, `{ .b = m }` and `return m;` from a function returning a borrow. Each moved `m` into the borrow, which nothing drops, so the value leaked. Lend an owner with an explicit borrow, `&*m` (`s[0..s.len]` for a slice): the owner keeps the value and drops it, and the borrow checker already tracks the explicit borrow, rejecting a use after `consume(m)` or `m = n` (`SC0401`) and `return &*m;` (`SC0402`). With the existing rule for the opposite direction, owners and borrows now never convert implicitly (`docs/SPEC.md` Q5 item 6). `SC0402` now reads "cannot return a reference to storage that does not outlive the call", since the storage can be the heap value an owned parameter drops, not only the stack. No codegen-identity unit or test in the suite used the implicit form. `tests/fail/46` to `54` are the regression probes and `tests/pass/18_explicit_borrow_of_owned.sc` runs the explicit forms.
- **Behaviour change:** outside `__unsafe`, call arguments are type-checked against their parameters (`error[SC0214]`, incompatible argument type), through function pointers too. Typeck checked each argument only on its own, so safe code could pass an integer as a pointer (`rd((int64_t)argc + 4095)` segfaulted in native code) or a borrow into an `_Owned` parameter, which the callee then freed (`consume(&x)` aborted under `cc` with "double free or corruption"). An argument is checked like an initializer, except that an array decays to a borrowed pointer to its first element: its element type must match, a `const` array cannot reach a pointer to non-const, and it never fills an `_Owned` parameter. Arguments past a variadic function's parameters are not checked here. A built-in called with a slice for its fill byte was rejected by range analysis as an unproven extent (`SC0225`); it is now `SC0214`, and `tests/vrp/invalid_extent.sc` expects 12 extent errors instead of 13. The same check now applies everywhere a `_Nullable` value goes into a non-nullable pointer: the flow checker still decides nullability (`SC0505`), but pointee, `const` and ownership must match, so a narrowed `_Nullable` borrow can no longer initialize an `_Owned` pointer (freeing a stack slot) or drop `const`. No codegen-identity unit changes verdict or output; twelve M5c verdict cases cover the ten new rejections and the decays and narrowed arguments that stay accepted.
- A `static` local with no initializer can be read. C23 gives it static storage duration, so it starts zero-filled and keeps its value across calls, but the move checker treated it as uninitialized and rejected every read with `error[SC0301]`: `static const int64_t z;` in safe code and `static int64_t n;` or `static int64_t *_Nullable p;` inside `__unsafe`. A static that would be left holding a zeroed non-nullable pointer, directly or in a field or element, is still `error[SC0214]`, and a droppable static is still never dropped at scope exit. Backend A also declared an owned slice or droppable struct with no initializer, static or not, as `= nullptr`, which is not valid C; it now writes `= {}` (an owned pointer keeps `= nullptr`). The M5c static verdicts and three trap-matrix probes cover both on every backend; no codegen-identity unit changes.
- A variable assigned to itself (`s = s`) now builds under Fil-C when it is a struct, a pointer, a slice or a float. Backend A wrote `s = s`, which Fil-C's clang rejects as `-Wself-assign` under `-Werror`; it now writes `s = *&s`, as it already wrote `x = +x` for an integer. The `cc` backend and native code were not affected. The M5c trap matrix runs the case on every backend.
- **Behaviour change:** assigning to a place that owns a value now drops the old value, on Backend A and in native code (`docs/adr/0002-drop-on-overwrite.md`). Every overwrite of an owned variable, parameter, field, whole struct, tagged union or owned pointer leaked the value it replaced; with drop glue the leak covered everything the value owned. Each such assignment now evaluates the right-hand side, reads the old value out of the place, stores the new one and only then drops the old one, so `p = _Take(p->next)` frees the old head after its successor is taken out. A place behind a pointer or an index (`*p`, `p->a`, `s.q->a`, an owned slice's element) is reached through one slot pointer, evaluated once, after the bounds check. Nothing is dropped:
  - where the place owns nothing at that point: a variable moved from on every path, including by the right-hand side itself (`p = p`, `p = transform(p)`), or never set;
  - for a store through a pointer or an index inside `__unsafe`, which is a **raw store**: `_Take` live memory there first;
  - when a program is lowered before the move checker runs, which only in-process callers of the front end can do.

  An assignment that would drop must be a statement of its own: using its result as a value is the new `error[SC0309]` (`tests/fail/44_overwrite_in_value.sc`). `s.q->a = ...` still requires `s` to be initialized (`tests/fail/45`). The four M5c glue probes count every destructor run on Backend A, Fil-C and native x86-64, AArch64, Win64 and AVX2; `tests/drop_overwrite_test.c` checks the order of the store and the drop, and `tests/pass/17_drop_on_overwrite_heap.sc` runs heap overwrites under Fil-C, which traps a double free. Generated code changes only where a program overwrites an owned place. Backend A's temporary is `_sc_new`, since `_Take` already declares `_sc_tmp`.
- **Behaviour change:** the first step of drop on overwrite (`docs/adr/0002-drop-on-overwrite.md`, now accepted) rejects the assignments over an owned place that no drop could handle correctly. Each would leak today and could not be dropped once overwrites drop the old value:
  - assigning over an owned variable or parameter that holds a value on some paths only originally reported `SC0308`. ADR 0004 now handles it with a drop flag. A variable moved on every path, or by the right-hand side itself (`p = p`, `p = transform(p)`), is simply filled.
  - writing an owned field of a struct that may be uninitialized is `error[SC0301]`, and of one that was moved on some or every path `error[SC0302]`, inside `__unsafe` too: the struct is not dropped, so the value written leaked. Scalar fields may still be written piecewise, and writes through a pointer are unaffected.

  No generated code changes and no corpus unit changes verdict. `tests/fail/41` to `43` are the regression probes. `GLOSSARY.md` gains **drop on overwrite** and **raw store**.
- **Behaviour change:** outside `__unsafe`, a value that may be `nullptr` can no longer go into a non-nullable pointer slot (`error[SC0505]`). Typeck left a `_Nullable` value of the same pointer type to the flow checker, so that a narrowed one is accepted, but the flow checker checked only a dereference of the variable itself. Every other path let `nullptr` into a non-nullable slot that safe code then dereferenced, a segfault in native code and under `cc`:
  - a field or array element initializer, compound literals and positional items included, and a field assignment, through a pointer included;
  - a non-nullable variable initialized or assigned from it, which the next store or call then passed on unchecked;
  - a call argument, passed directly or through a variable;
  - a return value;
  - `_Owned _Nullable` into a non-nullable `_Owned` slot as well as borrowed pointers.

  A value proven non-null by `if (p != nullptr)` or an early return stays accepted at every one of these. The proof now lapses when the variable is reassigned or `&p` is taken mutably; before, `n = maybe(); rd(n);` inside `if (n != nullptr)` kept it. The `nullptr` literal is tracked as null rather than as a non-null value. Nothing in the corpus changed verdict, and no generated code changes: the check is a new MIR statement only the checkers see. `tests/fail/36` to `40` are the regression probes and `tests/pass/16_nullable_narrowed_transfers.sc` runs the accepted patterns.
- **Behaviour change:** outside `__unsafe`, a struct or array initializer is type-checked like a variable initializer. The item check ran only for scalars and typed compound literals, so a struct field or array element took any value: `struct R r = { .b = argc + 4095 };` and `(struct R){ .b = 4096 }` stored an integer in a pointer field that safe code then dereferenced (a segfault in native code; only the host C compiler stopped Backend A). Now, as `error[SC0214]`:
  - every item, in designated, positional, nested and compound-literal initializers and arrays of structs, must be assignable to its field or element: no integer into a pointer, no `nullptr` into a non-nullable pointer, no `const` dropped;
  - an initializer may not leave a non-nullable pointer zeroed: an omitted field, at any depth of nested structs and arrays, an array element past the last one given, or an empty `{}` for a pointer. `{}`, `{ 0 }` and partial designated initializers are accepted whenever everything they leave zeroed can hold zero;
  - a global or a `static` local with no initializer starts zero-filled, so the same rule applies to its type;
  - a global's initializer is now checked at all, as a variable's was;
  - a borrowed pointer or slice is no longer assignable to an `_Owned` one, in initializers, assignments and returns alike: `int64_t *_Owned p = &x;` freed a stack address at scope exit. `_Owned` was not part of assignability before.

  `{ 0 }` for a struct whose first field is a pointer is rejected like `int64_t *_Nullable p = 0;`: write `{}` or `nullptr`. A tagged union's zeroed variant follows the same zero rule (`error[SC0504]`), which now covers a non-nullable borrowed pointer variant as well as an owned one. In the corpus only `tests/m17a/types.h` changed: `struct Node`'s `next`, initialized to `nullptr` by both m17a sources, is now `_Nullable`, and the m17a `-g` image is byte-identical. `tests/fail/32` to `35` are the regression probes.
- **Behaviour change:** safe code can no longer forge a tagged union's tag. Only reading a variant through `u.f` was checked against a tag test; every other path let a tag select a variant that was never written, and drop glue then dropped that variant: `struct Val v = { .tag = K_PTR, .n = 4096 };` freed `0x1000` (a Fil-C safety trap, a segfault under `cc`), and the same forgery read an integer back as a pointer with no drop involved. Outside `__unsafe`, now:
  - an initializer, including a compound literal or a nested or positional one, must give the tag as a constant and set only the variant it selects, and may not leave a non-nullable owned pointer variant zeroed (`error[SC0504]`);
  - writing a variant, taking its address and reading it through `p->f` need a tag test, as reading `u.f` did; `if (p->tag == K)` and `switch (p->tag)` now narrow a pointer variable (`error[SC0504]`);
  - a test of `u` lapses when `&u` is taken mutably, and a test through a pointer to non-const lapses at a call or a whole value stored through a pointer (`error[SC0504]`);
  - taking the address of the tag is `error[SC0502]`, as assigning it was.

  In the corpus only `tests/m14b/tagged-fields.sc`, a rejection fixture that reaches both variants through one pointer, gains an `SC0504` beside its `SC0401`; no generated code changes. `tests/fail/28` to `31` are the regression probes, the static verdict table in `tests/run_m5c_audit_tests.c` covers each form and its accepted counterpart, and `tests/pass/15_tagged_union_narrowing.sc` runs the accepted patterns.
- **Behaviour change:** moving an owned value out from behind a pointer (`sink(p->a)`, `sink((*p).a)`, `sink(*pp)`) is now `error[SC0307]` outside `__unsafe`. MIR lowering recorded no move for a place behind a pointer, so the move checker never saw it: the value was released by the callee and again by the drop of the variable that owns the place. With drop glue, `void f(struct S *p) { sink(p->a); }` closed `a` twice. `tests/fail/26_move_out_through_arrow.sc` and `tests/fail/27_move_out_through_deref.sc` are the regression probes; `_Take(p->a)`, `p->a == nullptr`, `&p->a` and reading a scalar field through `p` stay accepted.
- An array of structs whose only cleanup is a handle destructor (`[[sc::drop_ptr]]`) held by value is accepted. `error[SC0239]`, added with drop glue below, tested whether the element type was owned, not whether it is dropped, and a handle-destructor struct is dropped only through an owned pointer. `tests/pass/14_handle_struct_array.sc` is the regression probe.
- Each drop glue function is named after the whole struct tag. The name went through a 256-byte buffer, so two tags that differ only after their first 240 characters shared one glue function and Backend A's output failed to compile. `tests/drop_glue_test.c` checks two such tags.
- **Behaviour change:** `_Take` on a place that is not `_Nullable` is now `error[SC0237]` outside `__unsafe`. `_Take` leaves `nullptr` in the slot, so `_Take(s.a)` on a non-nullable `int64_t *_Owned a` followed by `*s.a` type-checked and then read null on every backend: a Fil-C safety trap under `filcc`, a segfault under `cc` and native code. Nothing in the test corpus took from a non-nullable place. `tests/fail/20_take_non_nullable.sc` is the regression probe. See `docs/adr/0001-recursive-drop-glue.md`, decision 3.
- **Behaviour change:** structs now get the drop glue SPEC Q5 item 2 promised. No backend generated it before: a struct's owned fields leaked on every backend, and dropping a `T *_Owned` freed its pointee without dropping that pointee's fields. Each struct type that a program drops gets one `static void _sc_drop_struct_<Tag>(struct Tag *)`, which drops its owned fields last declared first:
  - a pointee is dropped before the pointer that owns it is freed;
  - an owned slice drops its elements from `len - 1` down to `0` before freeing its buffer;
  - a tagged union drops only its active variant;
  - every release sits behind a null check, so a slot emptied by `_Take` is skipped.

  The type checker builds the glue once as AST. Backend A emits all glue prototypes before any body, so mutually recursive types compile in any order. Native code has no `free`, so it runs a second build that holds only the destructor calls. It also now calls a value destructor through a `T *_Owned`, where it called nothing before.

  Four rules make the glue sound:
  - a custom destructor takes over all cleanup;
  - its struct's owned fields must be `_Nullable` pointers or slices (`error[SC0238]`);
  - moving one owned field out of a struct that drops its fields is `error[SC0306]`, because MIR now records an owned field read in a move position as a move;
  - arrays of values that need dropping are `error[SC0239]` until they are supported.

  Nothing in the test corpus is affected by the new errors. Coverage:
  - three trap-matrix probes;
  - `tests/pass/13_drop_glue_heap.sc` under Fil-C;
  - `tests/drop_glue_test.c`, which checks the order of the emitted glue and is the only check that sees a missing free;
  - five `tests/fail` programs.

  See `docs/adr/0001-recursive-drop-glue.md`.
- `static_assert` and bitfield widths folded integer constants in signed 64-bit arithmetic with no C types, so they disagreed with the C they compile to. `static_assert(!(-1 < 0u))`, `4294967295u + 1u == 0`, `(uint8_t)300 == 44` and `2147483647 + 1 < 0` were all rejected, and `%`, shifts, `&`, `|`, `^`, casts and `?:` were not constant at all. The compiler also computed `INT64_MIN / -1` itself, which is undefined behaviour in the compiler. The folder now gives every value its C type (usual arithmetic conversions, unsigned wraparound, signed wrap as without `--trap-overflow`). It treats division by zero, `INT_MIN / -1` and out-of-range shift counts as non-constant. `tests/pass/12_const_fold_c_semantics.sc` and `tests/fail/19_const_div_overflow.sc` cover it; GCC agrees with every assertion.
- `sc_pack` exits `3` with its I/O error and prints no success metrics when stdout cannot be flushed. Backend A's `sc_write_stdout` now returns a negative result when `fflush` fails. The `/dev/full` regression covers Backend A, native SSE2, Fil-C, and the Plain C reference.
- Byte-window bounds traps report the failing operand's source line in GDB on SSE2, AVX2, and AArch64. Writes completed before the trap remain visible.
- Local and parameter lowering share typed stack-slot metadata. The specification now states that M18b narrow promotion excludes functions with selected SIMD.
- **Behaviour change:** Backend A (`--backend=filcc`, `cc`, and `verify-filc`) no longer drops array and slice bounds checks, division checks, and shift-count checks inside `__unsafe`. Native code always kept them, so the backends disagreed: an out-of-range index or a division by zero inside `__unsafe` trapped natively but ran undefined behaviour through Backend A. `__unsafe` unlocks the operations on the Q8 list; it does not turn runtime checks off. An unchecked slice index inside `__unsafe` also emitted `base[i]` on the slice struct, which did not compile. Four `__unsafe` probes in the `run_m5c` trap table now run on every backend. Before the fix, Backend A failed all four. Generated C changes only in the four test programs that index, divide, or shift inside `__unsafe`.
- Native code gave unsigned `_BitInt(N)` the wrong results. Lowering treated every `_BitInt` as a signed 64-bit value, so loads sign-extended, `a + b` did not wrap at N bits, and `/`, `%`, `>>`, and comparisons were signed. `_BitInt(N)` is now an N-bit value of its own signedness that is not promoted, as in C23 and Backend A. A `run_m4` regression runs the cases on x86-64, AArch64, and Fil-C; the old compiler fails it with exit mask 247.
- The native backend no longer miscompiles `_BitInt` wider than 64 bits, which it held in one 64-bit register (a false trap or a wrong value). It now refuses them with `error[SC0806]`; Backend A still builds them. `tests/pass/11_ckdint_and_bitint.sc` declares `_BitInt(128)`, so its 14 native `codegen-identity` configurations change from a built program to this error.
- Native code gave a compound assignment the wrong value. `lir_convert` skips a conversion to the same type, so the result of `+=`, `-=`, `*=`, or `<<=` was never wrapped to its width: `(x += 1)` on an `int32_t` holding `INT32_MAX` evaluated to 2147483648, and an `unsigned _BitInt(40)`, which is stored in 8 bytes, kept the carry in memory. The result now wraps as the binary form does. The bug predates v18.0.0. Four `run_m5c` probes cover it. Native `codegen-identity` output changes in 18 units (in the diff inspected, one added sign extension and one stack slot).
- A constant expression that wraps, such as `INT32_MAX + 1`, is valid because Backend A builds with `-fwrapv`. Clang's `-Winteger-overflow` and GCC's default `-Woverflow` still rejected it in Fil-C and `--Werror` builds. `safec23.h` now turns both warnings off.
- Backend A did not build valid `_BitInt` arithmetic, or checked it wrongly:
  - `/` and `%` on a `_BitInt` failed to compile, because the divisor check called `ckd_sub`, which C23 rejects for bit-precise types.
  - The shift-count check for `_BitInt(N)` used the storage size, not N, so `_BitInt(17) << 20` ran undefined behaviour instead of trapping.
  - Under `--trap-overflow`, a `_BitInt` operand reached `ckd_*` and failed to compile, even when the common type was standard (`uint64_t * (uint32_t / _BitInt(40))`). The emitter decided eligibility from the operand types, so `unsigned _BitInt(17) * uint16_t` (an `int` operation) and `_BitInt(40) * int64_t` went unchecked, and `(int32_t * _BitInt(40)) + int32_t` trapped where native code wraps.

  `SC_OVF_*` now uses `__builtin_*_overflow` and lets `_Generic` decide from the common type. The divisor check uses the builtin too. The emitter passes N to a new `SC_SHIFT_CHECK_WIDTH`.
- The `run_m5c` trap matrix skipped the `--trap-overflow` build of every probe whose two expected exits match. That rested on a false premise: the flag changes the code built for any arithmetic, and the `(int32_t * _BitInt(40)) + int32_t` failure was in exactly such a probe. Every probe now runs in both modes. The integer differential now also generates `_BitInt(17)` and `_BitInt(40)` of both signednesses; that is how the bugs above were found. Seeds 0 to 30 pass.
- Under `--trap-overflow`, native `++` and `--` on a bitfield as wide as `int` (`int32_t x : 32`) did not trap on overflow; Backend A did. Native lowering took a bitfield fast path that added 1 with no overflow check. It now checks in the promoted type, as `+=` already did. Three `run_m5c` probes cover it; the two overflow probes failed on native x86-64 and AArch64 before the fix. Plain-mode output is unchanged.
- Native `++` and `--` on a `float` or `double` added integer 1 to the value's bit pattern, so `x++` on 2.5 gave 2.5000000000000004 instead of 3.5. Backend A was correct. Native lowering now treats `x++` as `x += 1` for every type, through the path compound assignment uses, so the two cannot drift again. That change also drops a sign extension the compound path emitted before narrowing an `int` result, so native output changes in `tests/m18b/scalar.sc` (one instruction and a smaller frame). Two `run_m5c` probes cover it; both failed on native x86-64 and AArch64 before the fix.
- Pointer arithmetic inside `__unsafe` counted bytes, not elements, in native code: `p + 1` on an `int32_t *` moved one byte, and `p - q` returned a byte count. `p += n`, `p++` and `p--` had the same fault. Native code read and wrote the wrong memory where Backend A was correct. The type checker also gave `n + p` the integer's type, rejecting `*(1 + p)`, and gave `p - q` a pointer type instead of `ptrdiff_t`. Both are fixed. Two `run_m5c` probes cover them. Before the fix, the `p - q` probe failed on native x86-64 and AArch64 and the other probe did not type-check. No existing test program changes.
- A 33rd `-I` option reports `error[SC0003]: too many -I include directories (max 32)`. It used to report `-I` as an unknown option.
- Cleanup when a jump leaves a scope was wrong in several ways, because MIR, Backend A, and native lowering each kept their own scope stack and none of them knew how deep a jump's target was:
  - `break`, `continue`, and `goto` skipped the `defer` blocks of plain blocks they left, on every backend.
  - Backend A never ran drop glue on `break`, `continue`, or `goto`. It dropped a by-value `[[sc::drop]]` struct twice when the struct had been moved, and it never dropped parameters at the end of a function.
  - Native code never ran `[[sc::drop]]` or `[[sc::drop_ptr]]` glue at all.
  - Backend A did not free an `arena` on a `return`, `goto`, or `break` out of it.
  - In Backend A, a `void` function's `if (c) return;` with pending cleanup returned unconditionally, because the cleanup and the `return` were emitted without braces under the `if`.

  The type checker now attaches one exit plan to each block end, loop end, and jump. The plan lists the `defer` blocks, drops, and arena frees to run, innermost scope first. The move checker marks each drop with whether the variable is still owned there, and all three lowerings follow the plan. Two new diagnostics come with it: `SC0235` for a jump that would drop a variable an inner variable of the same name shadows, and `SC0236` for a `defer` or owned variable placed directly in a `switch` case. Four `run_m5c` probes cover the fixes. Before the fix, three of them failed on all eight backend and mode runs, and the `void` return probe failed on Backend A and the Fil-C oracle. Native output is unchanged in every test program. Backend A output changes in six: `tests/m14b/disjoint-fields`, `tests/stress/arena_exits`, `sc_img`, and `sc_wav` now free arenas on early exits, and `tests/native_coverage/alloc_user` and `tests/pass/01_ownership_move` no longer drop moved values and now drop parameters at the end of the body.
  - The specification says a struct with owned fields gets recursive drop glue. No backend generates it yet, and this change does not add it.

### Release process

- `make pre-tag` runs, in about a minute, the failed-stdout and trap-location regressions that found defects after v18.0.0 passed the full suite. It also runs the M18b bounds matrix, the M18c byte-window matrix, and the coverage-limit check. Run it before the full `make test` matrix and before tagging.
- `docs/SPEC.md` §6 records each approved coverage limit with a stable `SPEC-LIMIT-*` ID. `make spec-limits`, also part of `make test`, fails if a code marker has no spec row or a spec row has no code marker.
- `make dist` also writes the archive's `.sha256` file and a `safec23-<commit>.release` record with the commit, archive, byte count, and digest. `make release-facts` prints Markdown from the record for the release notes and wikis. `make verify-release` downloads both assets from each host, then checks the digest and compares both files byte-for-byte with the local originals. Both tools are written in Fil-C C23.
- `make bench-sc-wav`, `bench-sc-img`, and `bench-sc-pack` interleave a same-binary reference control with every pair and report its median next to each ratio.

### Internal structure

These changes do not change generated code. `make codegen-identity` compiled every test program and multi-file tool in 16 target, mode, and debug configurations after each change, and the status, output, and every emitted byte matched the compiler built from commit 6c67ff9. The `_BitInt` and `__unsafe` fixes under **Fixed** change output on purpose, so the baseline then moved to the compiler built from commit 07e746f, which differs from 6c67ff9 only in the units those entries name. The 6c67ff9 compiler is kept as `build/arch/safec23-baseline-6c67ff9`. The compound-assignment and Backend A `_BitInt` fixes change output on purpose too (native code in 18 units), so the baseline then moved to the compiler built from commit 63a30d7. The 07e746f compiler is kept as `build/arch/safec23-baseline-07e746f`. The exit-plan fix changes Backend A output on purpose, so the baseline then moved to the compiler built from commit 6b90904; the 69fa8d4 compiler is kept as `build/arch/safec23-baseline-69fa8d4`. The x86-64 register-clobber change alters output on purpose in four units, so the baseline finally moved to the compiler built from commit 38e3e5b; the 6b90904 compiler is kept as `build/arch/safec23-baseline-6b90904`.

- `make codegen-identity` is the refactor guard used for this work. A planted encoder change (`ud2` to `nop`) made it report 291 differences.
- Each LIR op has one row in `src/backend/lir_op.c` that records its name, operand use, side effects, and SIMD shape. Lowering, the optimizer, the register allocator, and the loop passes read that table instead of keeping their own op lists. `lir_op_test` fails if an op has no row.
- The x86-64 and AArch64 encoders each supply their register convention to the allocator, which no longer branches on the target.
- Loop-pattern recognition moved from `lir.c` to `lir_loops.c` behind five calls, with the state it carries across statements in one struct.
- `sc_native_compile` in `src/backend/native.c` runs lowering through call resolution, and `sc_native_write_executable` selects the linker. The driver, the fuzzer, and the M11a location runner share it.
- `src/backend/enc_driver.c` walks functions, blocks, and source locations for both encoders. Each encoder supplies its prologue, instruction encoding, terminators, and branch patching. The code object moved to `src/backend/codeobj.c`.
- `tests/test_plan.c` lists every `filcc_workflows` mode and every step of `make test`, `make pre-tag`, and `make fuzz`. A suite does not start if a mode is in no suite and is not a manual benchmark.
- `run_m1`, `run_m4`, and `run_m5a` to `run_m5d` use the shared process runner in `tests/test_process.c`. Their pipe-based copies read all of stdout before stderr and could hang if a child filled the stderr pipe first. `test_process_test` writes 65,537 bytes and 1 MiB to a child's stderr and fails if the runner hangs; the old logic hangs at 65,537 bytes.
- The five flags on `ScLirFunc` that record what lowering put in a body (SIMD patterns and volatile access) are one `contents` bit set, queried with `sc_lir_has`. The AArch64 address and flag fields on `ScLirInst` sit in one `a64` member.
- The front end is one module, `src/driver/frontend.c`: `sc_frontend_run` loads the sources and runs the passes from one table (parse, type check, value ranges, threads, MIR lowering, moves, borrows and regions, flow) up to a requested stage, and can resume from there. The driver, the fuzzer, and the M9a, M10a, and M11a runners use it instead of their own copies of the pass sequence.
- `src/driver/options.c` parses and validates every command-line option, and `src/driver/cbackend.c` builds and runs the Backend A compiler command. `main.c` is now 138 lines. `driver_test` checks the option rules and the exact compiler command in process, including a full argument array and the refusal of an over-long include path.
- `sc_check_regions` is declared in the private `src/check/regionck.h` rather than the public checker header.
- The C integer rules (signedness per target, integer promotion, and the usual arithmetic conversions) live once in `src/sema/ctype.c`. Value-range analysis and native lowering both use them; `ctype_test` checks them by table.
- The `sc_*` built-ins are one table in `src/sema/builtins.c`: each row gives the name and its safe-mode contract. The type checker and native lowering both read it. `builtins_test` fails if a row has no definition in `include/safec23.h` or the header defines an `sc_*` function that is neither a built-in nor a listed helper.
- `src/sema/checks.c` decides which runtime check an index, division, or shift needs. Backend A and native lowering both ask it, so they no longer keep separate copies of the rule.
- `sc_ctype_of_expr` in `src/sema/ctype.c` gives the C type of an expression (promoted bitfields, the result of `?:`, float and integer mixes). Native lowering, Backend A, and the constant folder all ask it; it replaced the native backend's private copy and three separate bitfield lookups.
- `sc_arith_plan` in `src/sema/checks.c` decides once how an integer `+`, `-`, `*`, `/`, `%`, or shift is done: the type it runs in, the check it needs, whether it traps on overflow, and whether the result wraps. Binary operators, compound assignment, `++`/`--`, and unary minus use it on both backends; `ctype_test` checks it over a table of operators, types, and flags.
- Native lowering treats `x op= y` and `++x` as one place update (address, load, arithmetic, store or bitfield write), so compound assignment, increment, and bitfield updates share one path. This is the one change here that alters output: in `tests/m18b/scalar.sc` (10 native configurations) it drops a redundant sign extension and a stack slot.
- Each built-in row has an id and an arity. Native lowering switches on the id instead of comparing the name 44 times, and `src/backend/lir_builtins.c` now holds the inline LIR for the built-ins (string, memory, printing, and parsing loops), moved out of `lir.c`. `builtins_test` checks that ids follow the table and that contracts name only real arguments.
- `tests/native_harness.c` holds what the native runners shared: process results, tool detection, text buffers, the x86-64, AArch64, and Fil-C build-and-run triple, and the Mach-O code-signature check. `run_m4` and `run_m5a` to `run_m5d` drop their own copies; `run_m4` is 895 lines shorter. `run_m4` now uses the stricter signature check from `run_m5d`, which also rejects a CodeDirectory whose hash slots do not cover the signed range. The weaker copy accepted zero slots.
- `src/sema/exits.c` builds exit plans from the type checker's cleanup stack. `exits_test` checks plan order, arena handling on jumps, and snapshots for forward `goto`. MIR lowering, Backend A, and native lowering lost their own `defer` and drop stacks.
- `sc_lir_values` in `src/backend/cfg.c` counts each vreg's writes and reads once for the scalar optimizer, loop hoisting and stack promotion, the AArch64 selector, and the x86-64 selector. Each used to count on its own, and the x86-64 copy weighted a `mutable_def` write as one where the others weighted it as two. No test program reached the difference. `lir_values_test` checks the counts on a hand-built function.
- Each built-in row now carries its C signature. The type checker declares every `sc_*` prototype from the table instead of 290 lines of hand-built types, native lowering checks the argument count against the signature, and `builtins_test` compares each signature with the `static inline` definition in `include/safec23.h`. A planted mismatch in `sc_memset` makes it fail.
- DWARF register numbers for allocated values come from the target's register convention (`dwarf_gpr` and `dwarf_simd_base` in `ScLirRegConvention`). `dwarf.c` had its own copies of the x86-64 allocatable-register table and the AArch64 `x19`/`x12` bank map; the AArch64 encoder and DWARF now share one map, and the x86-64 map goes through the encoder's ISA-to-DWARF table. `sc_lir_reg_convention` picks the convention for a target, for register allocation and DWARF alike.
- Instruction selection is one pass per target, run from `sc_lir_select` after optimization and before register allocation. The AArch64 pass moved out of the target-neutral optimizer into `src/backend/select_aarch64.c`. The x86-64 encoder used to decide its two fusions (scaled load or store, and multiply-add as `lea`) and its compare-into-branch while emitting bytes; `sc_x64_select` now makes those decisions first and the encoder emits from them. `ScLirInst` lost its `a64` record. A target-neutral `sel` record replaces it, and register allocation reads only `sel.reads_index`. The form enums live in `src/backend/select.h`. `select_test` checks both passes on hand-built LIR without encoding, and fails if AArch64 stops reporting an indexed load's index register as a use.
- x86-64 register allocation decides whether r8-r11 are usable from what each instruction's machine sequence clobbers. Only calls and syscalls write those registers. The old list also counted address loads, `ckd_*`, bit operations and min/max/abs, which only use `rax`, `rcx` and `rdx`, and two content flags (`SC_LIR_BYTE_WINDOWS` and `SC_LIR_PLANAR_VECTORS`) patched over it for the loops that needed the registers. Both flags are gone. This changes output on purpose: x86-64 code in `tests/m15b/narrow.sc`, `tests/m16a/stereo.sc`, `tests/m17c/simd_stack.sc` and `sc_wav` keeps some values in r8-r11 instead of stack slots (in `sc_wav`, one frame shrinks from 208 to 192 bytes). The `run_m5c` trap matrix, the M15b and M16a PCM differentials, `sc_wav` parity, debug and disassembly audits, and the M16a and M17c GDB suites pass on the new code.
- Range analysis publishes `ScLoopFacts` on each counted loop `for (size_t i = 0; i < s.len; ++i)`: the induction binding, the index expression, the bound `s.len` and the slice `s`. The vector, planar, narrow, byte-metrics, truncation and guarded-pack idioms in `src/backend/lir_loops.c` all start from that loop. They read the facts instead of re-parsing the header and reaching into `cond->binary.rhs` for the bound and the slice. The idioms still prove their own vector bounds with runtime overlap and extent guards; merging that with range analysis's scalar proofs is a larger design change this does not attempt. `loop_facts_test` checks which loops get facts and fails if a loop starting at 1 is accepted.

### Verification

At commit 63a30d7, `make -j4 test` and `make fuzz` passed; `fuzz_m3` ran 2020 inputs under Fil-C with no crashes or panics. The `run_m5c` trap matrix passed 51 probes in 408 runs on Backend A (`cc`), native x86-64, native AArch64 under QEMU, and `--verify-filc`, each with and without `--trap-overflow`. The integer differential, which now includes `_BitInt(17)` and `_BitInt(40)`, gave identical output on every backend for seeds 0 to 30. `make codegen-identity` then matched the new baseline in all 117 units and 16 configurations. Before the fixes, every new probe failed on the backends its entry under **Fixed** names.

At commit 69fa8d4, after the constant folder, built-in table, and native place-update changes, `make -j4 test` and `make fuzz` passed again; `fuzz_m3` ran 2021 inputs under Fil-C with no crashes or panics. The `run_m5c` trap matrix passed 58 probes in 464 runs on the same four backends and two modes, and the integer differential gave identical output on every backend for seeds 0 to 30. The `codegen-identity` baseline then moved to the compiler built from 69fa8d4 (the 63a30d7 compiler is kept as `build/arch/safec23-baseline-63a30d7`); against 63a30d7, only the two new constant-folding tests and `tests/m18b/scalar.sc` differed.

At commit d098c82, after the exit-plan fix and the six structural changes listed under **Internal structure**, `make -j4 test` and `make fuzz` passed; `fuzz_m3` ran 2021 inputs under Fil-C with no crashes or panics. The `run_m5c` trap matrix passed 62 probes in 496 runs on the same four backends and two modes, and the integer differential gave identical output on every backend for seeds 0 to 30. `make codegen-identity` matched the 38e3e5b baseline in all 119 units and 16 configurations.

## [18.0.0] - 2026-12-08 — M18 Irregular Integer Optimization

- Add [`sc_pack`](tools/sc_pack/), a streaming Safe C23 LZ77-style compressor and decompressor with independent 16 KiB blocks, IEEE CRC32, deterministic CLI metrics, and a Plain C reference. Its six-backend matrix covers round trips, overlap distances, malformed streams, and bounds traps.
- Promote nonvolatile narrow integer locals and parameters into registers when initialization and escape analysis permit it. Preserve signed and unsigned widths and use path-proven offsets and remaining lengths to reduce checks in variable-stride loops.
- Run the checked prefix of eligible byte comparison and forward copy loops without per-byte bounds traps. On exhaustion, trap at the first invalid element after preserving completed writes. An early mismatch can finish before that boundary. The `sc_pack` CRC and match-extension hot loops have no frame-slot reloads.
- Extend the optimized DWARF and GDB matrix to real `sc_pack` frames, including instruction-level stops in match search and overlapping copies. Debug modes preserve Linux `.text` and `.eh_frame` byte-for-byte. The built-in and intrinsic freeze continues. [Release notes, benchmark tables and verification limits](docs/RELEASE-v18.0.0.md)

## [17.0.0] - 2026-12-08 — M17 Native DWARF 4 Types and Variable Locations

- Native `-g` emits a DWARF 4 type graph, lexical blocks, formal parameters and local variables. Safe C23 slices expose `ptr` and `len` as ordinary fields in GDB. Frame-relative locations follow the existing unwind rules in caller frames.
- Post-allocation location lists describe live registers, spills and constants. Split slices can retain one field when the other is optimized out. A local enters scope after its declaration, and stack locations require a path that executes that declaration.
- The debugger suite covers the optimized multi-file `sc_inspect`, `sc_wav` and `sc_img` binaries plus standalone lexical and SIMD stack regressions. Native Linux code and unwind bytes match `v16.0.0` across debug modes. Mach-O emits a reproducible UUID-linked dSYM with relative source paths.
- The release gate passed both 135/135 `sc_inspect` matrices, 174/174 `sc_wav` runs, the complete `sc_img` matrix, and the DWARF and GDB suites. The freeze on new `sc_*` built-ins and intrinsics continues. [Release notes, benchmarks and verification limits](docs/RELEASE-v17.0.0.md)

## [16.0.0] - 2026-12-08 — M16 Stereo PCM16 and Streaming Image SIMD

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M16.

- **M16a** adds guarded stereo PCM16 interleaving on SSE2, AVX2 and NEON. The regression matrix covers channel order, shared read-only sources, unaligned offsets, overlap and scalar tails.
- **M16b** adds [`sc_img`](tools/sc_img/), a multi-TU Safe C23 CLI and Plain C reference for binary P6 PPM and uncompressed 24/32-bit TGA.
- **M16c** adds packed RGB/BGRA widening, planar binary32 transforms and clamp-before-conversion byte packing. Range, wrap and overlap checks preserve scalar execution for ineligible ranges.
- **M16c2** vectorizes the image tool's original truncate-before-clamp packing and unsigned byte metrics. Exceptional packets restart in the scalar path with the completed vector prefix accounted for. The matrix checks exceptional values in the first, middle and final full packets across all six backends.
- The compiler, test and benchmark runners, fuzz harness and archive packager build with Fil-C C23. Plain C and foreign ABI fixtures provide independent references.

The M16d release gate passed `make -j4 test`, both 135/135 `sc_inspect` matrices, 174/174 `sc_wav` runs, and the full `sc_img` matrix, including 720 exceptional cases across six backends. All 18 integer benchmark pairs and 32 FP kernel bodies per ISA matched v15.0.0. The seed-0 Fil-C run completed 10,020 mutations and 20 fixed seeds across three targets. [Benchmarks, verification and archive policy](docs/RELEASE-v16.0.0.md)

## [15.0.0] - 2026-12-08 — M15 Profile-Driven Scalar Loops and Narrow-Width SIMD

M15 improves native PCM16 processing in [`sc_wav`](tools/sc_wav/) with ordinary Safe C23 code. It adds no `sc_*` built-ins or intrinsics.

- **M15a** extends native loop proofs to affine and strided slice accesses, hoists stable slice bases and lengths, and lowers eligible integer and binary32 selections to branchless instructions. These optimizations preserve zero-trip behavior, the order of side effects and unproven-bounds traps, NaN selection, and signed zero.
- **M15b** vectorizes little-endian PCM16 decode, signed widening to binary32, clamp and truncation to PCM16, and widened peak magnitude on SSE2, opt-in AVX2, and NEON. The peak for `INT16_MIN` is 32,768. AVX2 clears upper lanes at vector exits and before calls and returns.
- **M15c** uses unaligned vector loads and stores for proven little-endian Mono serialization. Full-range guards keep overlap and wrap on the scalar path. Differential tests cover lengths 0–33, unaligned output, byte order, and overlapping destinations at every displacement from −31 through +31 bytes. Linux and macOS NEON bodies match byte-for-byte.

### M15d verification

`make -j4 test` passed through M15c. The baseline and `-g` `sc_inspect` matrices each passed 135/135, and `sc_wav` passed 174/174 across Backend A, native SSE2 and AVX2, QEMU AArch64, Wine Win64, and `--verify-filc`. Mach-O SHA-256 signatures passed verification on x86-64 and AArch64.

The release keeps the v14.0.0 built-in interface. All 18 native integer benchmark image pairs match v14.0.0 in `.text` and `.eh_frame`. All 32 FP kernel bodies match on each ISA. The six FP images retain M15a's driver and unwind changes. Their driver `.text` grew by 16 bytes on SSE2 and AVX2 and 216 bytes on AArch64.

Native Linux `-g` uses DWARF 4, with byte-identical `.text` and `.eh_frame` for `sc_wav` and the narrow-kernel fixtures. GDB verification ran under QEMU because host `ptrace` policy blocked native launch.

Seed 0 completed 10,020 randomized inputs and 20 corpus seeds per target under Fil-C across Linux x86-64, Linux AArch64, and Windows x86-64 with zero compiler or harness traps, crashes, or Fil-C panics. Replay resolved all 321 external-dependency cases.

#### M15d integer benchmarks

Two blocks of seven `SC_BENCH_AVX2=1 make bench` runs pinned to logical CPU 1 verified checksum exit 76. Ratios are medians of paired times against Plain C `-O3`.

| Configuration | First block | Repeat block | Pooled median | Limit |
|---|---:|---:|---:|---:|
| Backend A `-O3` | 1.0085× | 0.9870× | 0.9915× | 1.00× |
| `--verify-filc` | 7.5529× | 7.5052× | 7.5087× | |
| Native SSE2 | 1.4425× | 1.3682× | 1.3699× | 1.50× |
| Native AVX2 | 0.6528× | 0.6433× | 0.6495× | 1.00× |

Backend A exceeded the limit in the first block. A separate 101-pair run with alternating order measured 0.9961×. Its emitted C and compiled `.text` are byte-identical to v14.0.0.

#### M15d `sc_wav` benchmarks

Each comparison used 66 alternating pairs pinned to logical CPU 1, with 11 pairs per target and workload. Each pair verified WAV SHA-256 and stderr metrics. The workloads streamed about 16 MiB of PCM16, using half gain for mono and double gain for stereo. The columns report median paired elapsed-time ratios.

| Target | Workload | v14.0.0 / Plain C `-O3` | v15.0.0 / Plain C `-O3` | v15.0.0 / v14.0.0 |
|---|---|---:|---:|---:|
| Native SSE2 | Mono | 6.1583× | 0.8783× | 0.1490× |
| Native SSE2 | Stereo | 5.0343× | 0.9614× | 0.1937× |
| Native AVX2 | Mono | 6.1744× | 0.8389× | 0.1342× |
| Native AVX2 | Stereo | 5.0733× | 0.9376× | 0.1888× |
| QEMU AArch64 NEON, TCG-emulated | Mono | 2.5819× | 1.5447× | 0.5908× |
| QEMU AArch64 NEON, TCG-emulated | Stereo | 1.9179× | 1.4494× | 0.7398× |

All four native x86-64 measurements beat Plain C `-O3`. QEMU AArch64 NEON benchmark numbers are TCG-emulated and directional. The direct v14.0.0 comparison ran in its own block. [Benchmark protocol](tools/sc_wav/README.md)

### Canonical release archive

The canonical `make dist` tarball and its matching `.sha256` file are published byte-for-byte on GitHub and GitLab. They are the authoritative archive and checksum for v15.0.0 and supersede the hosts' auto-generated source tarballs.

## [14.0.0] - 2026-12-08 — M14 Flagship Multi-TU Dogfooding and End-to-End Hardening Complete

M14a–M14d are complete in v14.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M14.

- **M14a — Streaming Safe C23 WAV tool.** [`tools/sc_wav/`](tools/sc_wav/) streams mono or stereo PCM16 in 1,024-frame blocks on Linux x86-64, Linux AArch64, and Win64. `main.sc` handles the CLI and I/O, `riff.sc` validates and writes RIFF/WAVE headers, and `dsp.sc` applies half, unity, or double binary32 gain, clamps and truncates to PCM16, and computes per-channel peak magnitude and 64-bit sum of squares. The tool exercises M12 arenas and cross-TU slice returns, M10a helper inlining, M13 FP gain SIMD, and M9/M10 widening integer SIMD using existing built-ins.
- **M14b — Parity, debugging, and compiler fixes.** `make test` runs 174 parity executions across Backend A (`-O3 -Wall -Wextra -Werror`), native SSE2, native AVX2, QEMU AArch64, Wine Win64, and `--verify-filc`. The suite checks output WAV SHA-256, stdout, stderr, and exit status, including 21 malformed-input cases per configuration. DWARF 4, `.eh_frame`, and scripted GDB checks cover `riff.sc` and the inlined `pcm16_sample` helper. Targeted regressions cover cross-TU record and enum merging with deduplicated DWARF file indices (`SC0227` for conflicting duplicates), proven byte extents on audited I/O built-ins (`SC0225` still enforced), and disjoint array-field MIR projections through arena pointers.
- **M14c — Production SIMD audit and paired benchmarks.** Widening sum of squares reuses one sample-vector load. The audit verified all 12 vector bodies were free of inner-loop spills, reloads, and bounds-trap branches. The two gain loops and sum-of-squares loop use 6 and 10 instructions respectively on AVX2 and 7 each on NEON. All three Linux/macOS NEON pairs matched byte-for-byte. The AVX2 audit checked `vzeroupper` at vector exits and upper-lane cleanup on paths to calls and returns. `make bench-sc-wav` verified output WAV SHA-256 and stderr metrics in all 66 pairs on approximately 16 MiB PCM16 workloads against Plain C `-O3`.

| `sc_wav` configuration | Mono speedup | Stereo speedup |
|---|---:|---:|
| Native x86-64 SSE2 | 6.2135× | 4.8961× |
| Native x86-64 AVX2 | 6.1837× | 4.9201× |
| QEMU AArch64 NEON | 2.6233× | 1.9323× |

### M14d verification

The gate ran at `d357b7e`. Full `make -j4 test` passed M0–M14c with warning-free Backend A (`-Wall -Wextra -Werror`), 135/135 `sc_inspect` runs in each of the baseline and `-g` matrices, 174/174 `sc_wav` parity executions, automated DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, and Mach-O SHA-256 signature verification. The x86-64 GDB checks used QEMU when host ptrace blocked native launch.

All 18 integer and six FP benchmark image pairs matched v13.0.0 (`4d68d11`) byte-for-byte in `.text` and `.eh_frame` across SSE2, AVX2, and NEON, with and without `-g`. `sc_wav` had byte-identical `.text` and `.eh_frame` with and without `-g` on all three ISAs. Backend A's emitted benchmark C and compiled `.text` matched v13.0.0 in both benchmark blocks. [M14 specification](docs/SPEC.md#412-m14--flagship-multi-tu-dogfooding--end-to-end-hardening)

#### M14d integer benchmarks

Two blocks of seven sequential `SC_BENCH_AVX2=1 make bench` runs pinned to logical CPU 1 verified checksum exit `76` on every run. Wall times and ns/op are medians. Ratios are medians of the paired comparisons against Plain C `-O3`.

| Configuration | First wall time | First ns/op | First paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 6.39 ms | 0.1248 | 1.0000× | 6.30 ms | 0.1230 | 1.0000× |
| Backend A `-O3` | 6.49 ms | 0.1267 | 1.0226× | 6.37 ms | 0.1245 | 1.0040× |
| `--verify-filc` | 47.22 ms | 0.9222 | 7.3866× | 47.40 ms | 0.9258 | 7.4694× |
| Native x86-64 SSE2 | 8.47 ms | 0.1654 | 1.3601× | 8.36 ms | 0.1633 | 1.3439× |
| Native x86-64 AVX2 | 3.91 ms | 0.0763 | 0.6142× | 3.90 ms | 0.0763 | 0.6244× |

SSE2 and AVX2 met their 1.50× and 1.00× limits in both blocks. Backend A exceeded its 1.00× limit in both blocks. Release review granted a host timer jitter waiver based on the byte-identical emitted C and compiled `.text` against v13.0.0.

#### M14d Fil-C randomized suite

Seed 0 ran 10,020 mutations plus 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved all 321 external-dependency cases. Each target accepted one fewer input than v13.0.0 because the M14b fix rejects a duplicate `IntView` tag with `SC0227`.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 303/303 | 303/303 | 196 | 107/107 | 303/303 |
| `aarch64-linux-gnu` | 303/303 | 303/303 | 196 | 107/107 | 303/303 |
| `x86_64-windows-msvc` | 303/303 | 303/303 | 196 | 107/107 | 303/303 |

## [13.0.0] - 2026-12-08 — M13 Floating-Point SIMD Auto-Vectorization Complete

M13a–M13d are complete in v13.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M13.

- **M13a — Elementwise SSE2 and NEON.** Native code auto-vectorizes single- and multi-slice `float` and `double` addition, subtraction, multiplication, and division in unit-stride loops with proven bounds. M10b's static non-overlap proof or full byte-range runtime guard protects vectorization. Overlap or address wrap enters the original scalar loop at index zero, and unproven bounds retain scalar checks and traps. Scalar and packed `float` both round to binary32. The checkpoint verified portable 128-bit SSE2 and NEON, 33 loop bodies with zero inner-loop spills, reloads, or bounds-trap branches, and 11/11 byte-identical Linux/macOS NEON pairs.
- **M13b — AVX2 and opt-in sums and dots.** `--cpu-features=avx2` enables 256-bit elementwise FP loops with verified `vzeroupper` at vector exits and before direct calls, indirect calls, and returns in YMM-using functions. Default sums and dot products remain scalar and bit-exact. Native `build --fp-reassociate` enables deterministic lane-order SIMD sums and dot products on SSE2, AVX2, and NEON, with `-0.0` in extra lanes and separate rounded multiply and add operations, without FMA contraction. Invalid or duplicate flag uses report `SC0014`.
- **M13c — IEEE-754 differential and debug verification.** One Fil-C-compiled C23 runner in `make test` covers both FP types at lengths 0–33 and eight element offsets, including SIMD-unaligned addresses, with `-0.0`, `±Inf`, quiet and signaling NaNs, subnormals, and cancellation. Backend A (`-O3 -Wall -Wextra -Werror`), native Linux SSE2 and AVX2, QEMU AArch64, Wine Win64, and `--verify-filc` each passed 3,264 bit-exact elementwise comparisons and 8,840 strict sum/dot comparisons. SSE2, AVX2, and NEON each passed another 8,840 opt-in lane-order comparisons. Each configuration passed 32 overlap cases, two adjacent-range controls, and bounds-trap checks. The runner passed 66 range-guard probes across the three ISAs and verified exact DWARF source spans for vector instructions, scalar tails, horizontal reductions, and retained bounds traps, along with `.text` and `.eh_frame` byte-identity with and without `-g`.

### M13d verification

The gate ran at `2bcd440`. Full `make -j4 test` passed M0–M13c with warning-free Backend A under `-Wall -Wextra -Werror`, automated DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, and Mach-O SHA-256 signature verification. Both baseline and `-g` `sc_inspect` matrices passed 135/135. The x86-64 GDB checks ran under QEMU because the host blocked native ptrace.

All 18 native integer image pairs matched v12.0.0 (`01bb948`) byte-for-byte in `.text` and `.eh_frame` across SSE2, AVX2, and NEON, with and without `-g`. FP elementwise, sum, and dot kernels had byte-identical sections with and without `-g` on all three ISAs. Backend A's emitted benchmark C and compiled `.text` also matched v12.0.0 byte-for-byte. [M13 specification](docs/SPEC.md#411-m13--floating-point-floatdouble-simd-auto-vectorization)

#### M13d integer benchmarks

Two blocks of seven sequential `SC_BENCH_AVX2=1 make bench` runs on logical CPU 1 verified checksum exit `76` on every execution. Times are medians and ratios are medians of paired comparisons against Plain C `-O3`.

| Configuration | First wall time | First ns/op | First paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 7.27 ms | 0.1420 | 1.0000× | 7.80 ms | 0.1523 | 1.0000× |
| Backend A `-O3` | 7.34 ms | 0.1434 | 1.0056× | 7.99 ms | 0.1561 | 1.0334× |
| `--verify-filc` | 53.98 ms | 1.0542 | 7.2977× | 56.22 ms | 1.0981 | 7.2101× |
| Native x86-64 SSE2 | 9.85 ms | 0.1925 | 1.3418× | 10.15 ms | 0.1982 | 1.2845× |
| Native x86-64 AVX2 | 4.52 ms | 0.0883 | 0.6031× | 4.79 ms | 0.0935 | 0.6228× |

SSE2 and AVX2 met their 1.50× and 1.00× limits in both blocks. Backend A exceeded its 1.00× limit in both blocks. Release review granted a host clock/load jitter waiver based on the byte-identical emitted C and compiled `.text` against v12.0.0.

#### M13d paired FP benchmarks

The same kernels ran in scalar and SIMD builds on each target. Each kernel used 11 alternating pairs pinned to CPU 1, with 4,099 elements and 4,096 iterations per sample. All 198 initial pairs passed output and checksum verification. The table gives median paired wall-time speedups.

| Kernel | Native x86-64 SSE2 | Native x86-64 AVX2 | QEMU AArch64 NEON |
|---|---:|---:|---:|
| `float` add | 10.724× | 10.419× | 1.0752× |
| `float` sum | 86.429× | 165.433× | 3.5004× |
| `float` dot | 84.076× | 173.845× | 2.1450× |
| `double` add | 2.636× | 3.228× | 1.0996× |
| `double` sum | 13.676× | 28.444× | 1.0121× |
| `double` dot | 14.177× | 20.209× | 0.8985× |

QEMU's two-lane NEON `double` dot repeat measured 1.0162× by wall time and 1.0253× by process CPU time. The pooled wall-time speedup across 22 pairs was 0.9974×, effectively neutral in this TCG workload.

#### M13d Fil-C randomized suite

Seed 0 ran 10,020 mutations plus 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. `make fuzz-replay` resolved all 321 external-dependency cases.

| Target | Checked | Machine-encoded | Calls resolved initially | External cases resolved on replay | Calls resolved after replay |
|---|---:|---:|---:|---:|---:|
| `x86_64-linux-gnu` | 304/304 | 304/304 | 197 | 107/107 | 304/304 |
| `aarch64-linux-gnu` | 304/304 | 304/304 | 197 | 107/107 | 304/304 |
| `x86_64-windows-msvc` | 304/304 | 304/304 | 197 | 107/107 | 304/304 |

## [12.0.0] - 2026-12-07 — M12 Compile-Time Lifetime and Escape Hardening Complete

M12a–M12d are complete in v12.0.0. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M12.

- **M12a — Region and slice escapes.** Tracks static storage, individual arenas and parameters, and lexical locals by scope and depth. Definite overwrites replace provenance. Branch and loop back-edge joins keep all possible origins. Indirect stores receive the same outlives checks as direct stores. `SC0405` diagnoses stores into longer-lived storage alongside `SC0402` for stack-backed returns and `SC0403` for arena escapes. All 23 exact-span compile-fail and 16 compile-pass cases passed.
- **M12b — Struct fields and arena lifetimes.** Tracks each reference-bearing field through nested initializers, field assignments, and whole-struct copies. A longer-lived field can be extracted independently. `arena reset A;` invalidates existing references and permits fresh allocation. `arena free A;` also closes the binding until the next entry into its block. `SC0406` diagnoses stale references and `SC0407` diagnoses operations on closed arenas. All 25 exact-span compile-fail and 17 compile-pass cases passed, along with arena reuse on five backend configurations.
- **M12c — Lifetime summaries across calls.** Computes a fixed point across recursive calls and bodies supplied in separate input files. Returns and out-parameter writes use the caller’s stack scope and arena generation. Conditional writes preserve the prior value on paths that skip the write, and declaration-only calls use conservative signature rules. All 28 exact-span compile-fail and four compile-pass cases passed. Both runtime programs matched expected output and exit status on all six configurations, for 12/12 executions.

### M12d verification

The gate ran at `c6b64fb`. Full `make test` passed M0–M12c with Backend A under `-Wall -Wextra -Werror`, automated DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, and Mach-O SHA-256 signature verification. Both baseline and `-g` `sc_inspect` matrices passed 135/135. The x86-64 GDB tests passed using QEMU because the host blocked native ptrace.

All 18 native comparisons against v11.0.0 (`d4d54af`) matched `.text` and `.eh_frame` byte-for-byte across SSE2, AVX2, and AArch64 NEON, with and without `-g`. Backend A’s emitted benchmark C and compiled `.text` also matched v11.0.0 byte-for-byte. [M12 gate specification](docs/SPEC.md#m12d--m12-gate)

Two seven-run blocks of `SC_BENCH_AVX2=1 make bench` ran sequentially on logical CPU 1. Every execution returned checksum status `76`. Ratios are medians of the paired comparisons against Plain C `-O3`, calculated from the benchmark’s reported ns/op.

| Configuration | First wall time | First ns/op | First paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 5.93 ms | 0.1157 | 1.0000× | 5.94 ms | 0.1161 | 1.0000× |
| Backend A `-O3` | 5.99 ms | 0.1170 | 1.0026× | 5.85 ms | 0.1142 | 0.9974× |
| `verify-filc` | 44.04 ms | 0.8601 | 7.4415× | 43.06 ms | 0.8411 | 7.3587× |
| Native x86-64 SSE2 | 8.14 ms | 0.1590 | 1.3373× | 7.68 ms | 0.1500 | 1.3213× |
| Native x86-64 AVX2 | 3.71 ms | 0.0726 | 0.6229× | 3.60 ms | 0.0704 | 0.6160× |

SSE2 and AVX2 met their 1.50× and 1.00× limits in both blocks. Backend A exceeded its 1.00× limit in the first block and met it on repeat at 0.9974×. Release review accepted the repeat result and the byte-identity check against v11.0.0.

The seed-0 Fil-C suite completed 10,020 mutations and 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. All 304 checked inputs reached machine encoding on each of Linux x86-64, Linux AArch64, and Win64. Each target resolved 197 calls initially and 107 on replay, for 304/304 resolved per target and 321/321 external-dependency cases resolved overall.

## [11.0.0] - 2026-12-07 — M11 Native DWARF Debuginfo and Unwind Complete

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M11.

- **M11a — Source locations and unwind.** The native pipeline carries AST file, line, and column spans through LIR and lowering. Nested M10a inlining retains callee spans and caller call sites. M9/M10 SIMD bodies, scalar tails, and traps retain their source spans. Native Linux x86-64 and AArch64 emit read-only `.eh_frame` CFI for the entry trampoline and generated functions.
- **M11b — Native DWARF 4.** `build -g` emits non-allocated `.debug_info`, `.debug_abbrev`, `.debug_line`, `.debug_str`, `.debug_ranges`, and `.debug_loc` on `x86_64-linux-gnu` and `aarch64-linux-gnu`. The metadata includes compilation units, typed parameters and locals, `ptr`/`len` slice structures, CFA-relative stack and register locations, and nested inline call sites. Backend A forwards `-g` to its C compiler. Unsupported commands and native targets report `SC0013`.
- **M11c — Automated debugger verification.** `readelf` and `llvm-dwarfdump --verify` validated six native `-g` images and 54 `.eh_frame` records. Scripted `gdb --batch` checks set source breakpoints in multi-file fixtures and `tools/sc_inspect/`, verified ordinary and inline backtraces and bounds, overflow, and division-by-zero traps, and inspected scalars, parameters, and slices on x86-64 and AArch64. AArch64 used QEMU, and x86-64 used QEMU's GDB stub when the host blocked native ptrace. Both inspector matrices passed 135/135 parity runs.
- **M11d — Gate at `4d67014`.** Full `make test` passed M0–M11c, including Backend A under `-Wall -Wextra -Werror`, the DWARF, `.eh_frame`, and GDB checks, QEMU AArch64, Wine Win64, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs each for baseline and `-g`. All 18 native ELF64 pairs kept `.text` and `.eh_frame` byte-identical with and without `-g` across SSE2, AVX2, and NEON. Backend A's emitted C and compiled `.text` matched v10.0.0 byte-for-byte. [M11 gate specification](docs/SPEC.md#m11d--m11-gate)

### Benchmarks

Two sequential seven-run blocks of `SC_BENCH_AVX2=1 make bench` were pinned to logical CPU 1. Every run verified checksum exit `76`. The table reports medians and paired ratios against Plain C `-O3`.

| Configuration | First block wall time | First block ns/op | First block paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 3.83 ms | 0.0748 | 1.0000× | 3.91 ms | 0.0765 | 1.0000× |
| Backend A `-O3` | 3.83 ms | 0.0748 | 1.0039× | 3.82 ms | 0.0747 | 0.9961× |
| `verify-filc` | 29.52 ms | 0.5766 | 7.6772× | 29.21 ms | 0.5705 | 7.5442× |
| Native x86-64 SSE2 | 5.32 ms | 0.1039 | 1.3890× | 5.26 ms | 0.1027 | 1.3701× |
| Native x86-64 AVX2 | 2.42 ms | 0.0473 | 0.6476× | 2.40 ms | 0.0468 | 0.6182× |

Both blocks met the **1.50×** SSE2 and **1.00×** AVX2 limits. Backend A measured **1.0039×** in the first block and met its **1.00×** limit at **0.9961×** on repeat. Its pooled median rounded to **1.0000×** at the reported precision. Release review accepted that result with the byte-identity check against v10.0.0.

The extended Fil-C suite used seed `0` with 10,020 mutations and 20 corpus seeds per target. It completed with zero compiler or harness traps, crashes, or Fil-C panics. All 304 checked cases on each of `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc` reached machine encoding. For each target, calls resolved in 197 cases initially and 107/107 on replay, bringing each to 304/304. `make fuzz-replay` resolved all 321 external-dependency cases.

## [10.0.0] - 2026-12-07 — M10 General-Purpose Native Optimization Complete

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M10.

- **M10a — Small-function inlining.** The native LIR inliner caps growth at 64 weighted LIR units and 128 added stack bytes per site, and 240 units and 256 bytes per caller. It preserves ABI argument and return semantics, the order of side effects and traps, and M6a VRP bounds proofs. All 114 LIR checks and 15 runtime trap-order probes passed.
- **M10b — Multi-slice SIMD.** SSE2 and NEON handle 32- and 64-bit elementwise integer operations, 32-bit dot products, and signed and unsigned 32-to-64-bit widening dot products. The vector path requires unit stride, VRP-proven bounds, and either a static non-overlap proof or a runtime guard on the full accessed byte ranges. Overlap or range arithmetic wrap routes execution to the original scalar loop. Arithmetic that can trap under `--trap-overflow` and accesses with unproven bounds retain their scalar checks. SSE2 uses `pmuludq` and shuffles. Linux and Mach-O NEON widening dot loops use `smlal`/`smlal2` and `umlal`/`umlal2` and match byte-for-byte.
- **M10c — Target features and AVX2.** Native x86-64 accepts `--cpu-features=sse2|avx2`. The portable default matches explicit SSE2 byte-for-byte. AVX2 uses eight 32-bit or four 64-bit lanes per YMM register, with `vpmovsxdq`, `vpmovzxdq`, `vpmulld`, and `vpmuldq`/`vpmuludq`. It preserves scalar tails and emits `vzeroupper` at vector exits, calls, and returns. Each of six configurations passed 5,168 differential kernel cases at lengths 0–33 and eight offsets, four overlap or alias checks, 15 wrap or control probes, and 11 expected traps.
- **M10d — Gate at `435c253`.** Full `make test` passed through M10c, including Backend A with `-Wall -Wextra -Werror`, QEMU AArch64, Wine Win64, Mach-O SHA-256 signature verification, and 135/135 `sc_inspect` parity runs. Disassembly confirmed zero spills, reloads, or bounds-trap branches inside 40 vector bodies. The slice kernel used 11 SSE2, 7 AVX2, and 6 NEON instructions. All ten Linux and Mach-O NEON body pairs matched byte-for-byte, and the AVX2 checks verified `vzeroupper` at each transition. [M10 gate specification](docs/SPEC.md#m10d--m10-gate)

### Benchmarks

Seven sequential `SC_BENCH_AVX2=1 make bench` runs on logical CPU 1 measured 51.2 million slice operations per build. Every run verified checksum exit `76`. Median paired ratios met the gates of 1.00× for Backend A, 1.50× for native SSE2, and 1.00× for native AVX2.

| Configuration | Median wall time | Median ns/op | Median paired ratio vs Plain C `-O3` |
|---|---:|---:|---:|
| Plain C `-O3` | 5.87 ms | 0.1146 | 1.0000× |
| Backend A `-O3` | 5.85 ms | 0.1142 | 0.9991× |
| `verify-filc` | 43.69 ms | 0.8533 | 7.4380× |
| Native x86-64 SSE2 | 7.97 ms | 0.1556 | 1.3451× |
| Native x86-64 AVX2 | 3.64 ms | 0.0711 | 0.6231× |

Eleven alternating pairs per workload compared M10d to v9.0.0 (`bd4c85c`) under QEMU AArch64 11.1.4 on CPU 1. Both builds matched expected checksums, output, and exit status. The inspector read 1 MiB inputs. Each dot benchmark performed 4,096 passes over 4,097 elements.

| Workload | v9.0.0 median | M10d median | Median paired speedup | Verified checksum |
|---|---:|---:|---:|---|
| `sc_inspect` ELF64 | 43.885 ms | 23.162 ms | 1.9024× | `0x7412730fcb2d7749` |
| `sc_inspect` PE32+ | 47.837 ms | 25.858 ms | 1.8491× | `0xd671c1a43ca040ce` |
| `sc_inspect` Mach-O | 43.827 ms | 23.006 ms | 1.9050× | `0x764b79fe80963a2c` |
| Signed widening dot | 131.768 ms | 29.652 ms | 4.4673× | `0x00000153d5602000` |
| Unsigned widening dot | 131.550 ms | 29.000 ms | 4.5324× | `0x7fa03153d5602000` |

The seed-0 Fil-C suite ran 10,020 mutations plus 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. On each of `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc`, all 304 checked cases reached machine encoding and call resolution. Calls resolved for 197 cases initially and 107/107 on replay. `make fuzz-replay` resolved all 321 external-dependency cases, including 99 external `main` and eight allocator cases per target.

## [9.0.0] - 2026-12-07 — M9 Native SIMD Auto-Vectorization Complete

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M9. AVX2 remains deferred pending a target feature gate.

- **M9a — Legality and lowering.** M6a value range propagation proves bounds for unit-stride slice accesses in innermost counted loops. Eligible loops use vector LIR for complete groups and a scalar epilogue for the tail. Supported operations include 32- and 64-bit integer reductions, signed and unsigned widening, and same-slice updates. Possible overlap, unproven bounds, address-taken accumulators, volatile accesses, calls, and arithmetic that can trap under `--trap-overflow` use scalar execution.
- **M9b — Native SIMD code generation.** The 11-instruction x86-64 SSE2 benchmark loop uses unaligned `movdqu`, unpack-based signed widening, and two `paddq` accumulators. Its reduction ends with `pshufd` and `paddq`. The 6-instruction 128-bit NEON loop uses `ldr q` and `sadalp`, with `addp` for the horizontal reduction. The loop bytes match on `aarch64-linux-gnu` and `aarch64-macos`. All three vector bodies have zero spills, reloads, or bounds-trap branches.
- **M9c — Differential regressions.** All five configurations matched the scalar reference for 360 kernel cases covering lengths 0, 1, 3, 4, 7, 8, 15, 16, and 17 at four element offsets, including aligned controls and SIMD-unaligned addresses. The fixtures checked signed and unsigned widening and wraparound, guard elements, sequential results for overlapping accesses, `--trap-overflow` scalar fallback, and traps on unproven bounds. Each configuration passed 10/10 wrap and control runs and produced 6/6 expected traps. The C emitter explicitly discards the results of `for` initializer and step expressions, eliminating the unused-value warning.
- **M9d — Verification.** `make test` passed M0–M9c, including Backend A with `-Wall -Wextra -Werror`, Linux AArch64 under QEMU, Win64 under Wine, Mach-O SHA-256 signature checks, and 135/135 `sc_inspect` parity runs. [M9 gate specification](docs/SPEC.md#m9d--m9-gate)

### Benchmarks

Seven sequential `make bench` runs pinned to logical CPU 1 verified checksum exit status `76` on every run. The median paired ratios passed the **1.00×** Backend A and **1.50×** native x86-64 gates against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median paired ratio |
|---|---:|---:|---:|
| Plain C `-O3` | 6.19 ms | 0.1210 | 1.0000× |
| Backend A `-O3` | 6.10 ms | 0.1191 | 0.9895× |
| `verify-filc` | 44.55 ms | 0.8701 | 7.2798× |
| Native x86-64 | 7.95 ms | 0.1552 | 1.2884× |

Eleven back-to-back slice-kernel pairs under QEMU 11.1.4 on logical CPU 1 measured 112.375 ms for M8d (v8.0.0, `840bd90`) and 49.555 ms for M9d, a **2.268× median paired speedup**. Both builds verified the exact sum of `588800000`, and every timed run returned checksum exit status `76`.

The extended Fil-C suite used seed `0` with 10,020 mutations and 20 corpus seeds per target. It completed with zero compiler or harness traps, crashes, or Fil-C panics. On each of `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc`, all 304 checked cases reached machine encoding. Calls resolved for 197 cases initially and all 107 remaining cases on replay, bringing each target to 304/304. `make fuzz-replay` resolved 321/321 external-dependency cases in total.

## [8.0.0] - 2026-12-07 — M8 AArch64 Native Optimization Parity & Release Hygiene Complete

- **M8a — AArch64 audit.** Disassembled the benchmark slice kernel and `sc_inspect` hot loops in Linux ELF64 and arm64 Mach-O images, using a fixed-path inspector probe for Mach-O. Recorded instruction counts, spill traffic, missed operand forms, and QEMU timings from v7.0.0 (`3d23eed`).
- **M8b — Native optimization.** The AArch64 encoder uses allocated registers directly in three-operand instructions and folds immediates, shifted arithmetic, and indexed loads and stores. The allocator prioritizes hot loop values and rematerializes small constants. The benchmark slice loop fell from 48 to 7 instructions and the FNV-1a byte loop fell from 39 to 6 on both AArch64 targets, with zero spills, reloads, or bounds-trap branches. QEMU regression cases confirmed that unproven bounds still trap.
- **M8c — Packaging and showcase.** `make install` supports `PREFIX` and `DESTDIR` and installs the runtime headers alongside the compiler. Native, Backend A, and Fil-C smoke tests passed outside the checkout with both the default prefix and a prefix containing spaces. `make dist` produces a reproducible committed-source archive with normalized metadata. The README includes a `sc_inspect` build and run example and the seven-entry verification matrix.
- **M8d — Verification.** Full `make test` passed, including Backend A with `-Wall -Wextra -Werror`, AArch64 under QEMU, Win64 under Wine, Mach-O SHA-256 signature checks, and 135/135 `sc_inspect` parity runs. Staged installs passed native and Fil-C smoke tests, and two source archives matched byte-for-byte. [M8 gate specification](docs/SPEC.md#m8d--m8-gate)

The Fil-C randomized suite ran 10,020 mutations plus 20 corpus seeds per target with seed `0` and zero compiler or harness traps, crashes, or Fil-C panics. On each of Linux x86-64, Linux AArch64, and Win64, all 304 checked cases reached machine encoding, 197 resolved calls on the first pass, and the remaining 107 resolved on replay. Replay resolved 321/321 external-dependency cases across all three targets. The built-in freeze stayed active throughout M8.

### Benchmarks

Seven CPU-pinned `make bench` runs measured 51.2M slice operations each. The median paired Backend A and native x86-64 ratios passed their 1.00× and 5.00× gates against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median paired ratio |
|---|---:|---:|---:|
| Plain C `-O3` | 3.67 ms | 0.0717 | 1.00× |
| Backend A `-O3` with VRP | 3.50 ms | 0.0684 | 0.97× |
| `verify-filc` | 28.64 ms | 0.5594 | 7.90× |
| Native x86-64 | 12.11 ms | 0.2364 | 3.29× |

In a back-to-back QEMU AArch64 comparison with 11 timed runs per workload and the original M8a inputs, the slice kernel fell from 180.032 ms to 86.390 ms, a 2.08× speedup. The Linux AArch64 inspector also ran faster on ELF64, PE32+, and Mach-O inputs and matched every expected output and checksum.

## [7.0.0] - 2026-12-07 — M7 Real-World Dogfooding Complete

- **M7a — Backend A warnings.** Emitted C23 builds cleanly under `-Wall -Wextra -Werror` without `-Wno-*` flags or diagnostic pragmas. Regression probes cover mixed-width division and single evaluation of a compound-assignment target.
- **M7b — `sc_inspect`.** The standalone Safe C23 inspector and FNV-1a verifier spans `main.sc`, `elf64.sc`, `pe32plus.sc`, `macho64.sc`, and `report.sc` in `tools/sc_inspect/`. It uses checked CRT `argv` bounds and NUL provenance. Native Win64 file I/O uses `kernel32.dll` imports for `CreateFileA`, `ReadFile`, `WriteFile`, and `CloseHandle`. All 135 runs matched stdout, stderr, and exit status across Backend A (`-O3 -Wall -Wextra -Werror`), native x86-64, AArch64 under QEMU, Win64 under Wine, and `--verify-filc`.
- **M7c — Defect closure.** Positive and negative regressions cover all four fixes. Array-form `char *argv[]` uses CRT bounds. Stable local path copies retain NUL provenance. Backend A distinguishes read errors from EOF, and Win64 reserves a descriptor slot before opening or truncating files. Named CRT string copies support checked byte indexing.
- **M7d — Verification.** `make test` passed M0–M7d, including live inspection of freshly built Linux x86-64 and AArch64 ELF64, Win64 PE32+, and x86-64 and arm64 Mach-O binaries in the 135/135 cross-backend parity runs.

The extended Fil-C randomized suite used seed `0` and ran 10,020 mutations plus 20 corpus seeds per target with zero compiler or harness traps, crashes, or Fil-C panics. On each of `x86_64-linux-gnu`, `aarch64-linux-gnu`, and `x86_64-windows-msvc`, all 304 checked cases reached machine encoding and call resolution. Of those, 197 resolved initially and all 107 replayed successfully, covering 99 external `main` cases and eight allocator cases.

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M7. [M7 specification and verification record](docs/SPEC.md#45-m7--real-world-dogfooding-complete-in-v700)

### Benchmarks

Seven sequential `make bench` runs on the same host measured 51.2M slice operations each. Ratios are medians of the per-run comparisons against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median paired ratio |
|---|---:|---:|---:|
| Plain C `-O3` | 5.00 ms | 0.0977 | 1.00x |
| Backend A `-O3` with VRP | 4.78 ms | 0.0933 | 0.95x |
| `--verify-filc` | 44.21 ms | 0.8635 | 8.69x |
| Native x86-64 | 22.97 ms | 0.4487 | 4.60x |

## [6.0.0] - 2026-12-07 — M6 Range Analysis, Native Optimization & Coverage Complete

- **M6a — Range analysis.** Full control-flow graph (CFG) value range propagation tracks numeric intervals and symbolic relations. Reassignments and writes through aliases invalidate affected facts. Safe code accepts dynamic `(ptr, len)` arguments when it can prove the accesses fit the live objects' remaining byte extents.
- **M6b — Native optimization.** The native LIR pipeline detects and rotates loops, hoists loop-invariant computations (LICM), promotes eligible stack slots, and allocates registers using CFG liveness. Native code generation elides bounds checks proven redundant by VRP. Native x86-64 improved from 42.89x to 4.60x Plain C `-O3`, meeting the 5.00x gate.
- **M6c — Native coverage.** A named CRT relocation lets `--link-obj` supply external `main`. The linker uses `is_foreign_data` to reject non-executable foreign data as entry points or Safe C23 call targets. Dependency replay resolved 107/107 cases per target on Linux x86-64, Linux AArch64, and Win64 (99 external `main` and 8 allocator cases each).
- **M6d — Verification.** `make test` passed M0–M6c, including all 15 M6c regressions and the 32-probe safety trap matrix. Ten defined programs matched output and exit status across GCC `-O3`, native builds, and `--verify-filc`. Separate bounds and division-by-zero probes trapped as expected.

The extended Fil-C run used seed `0` with 10,020 mutations and 20 corpus seeds per target. It finished with zero compiler or harness traps, crashes, or Fil-C panics. On each of the three M6c targets, all 304 checked cases finished machine encoding and call resolution. Of these, 197 resolved initially and 107/107 resolved on replay.

The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M6. See the [M6 specification and verification record](docs/SPEC.md#44-m6--range-analysis-native-optimization--coverage-complete-in-v600).

### Benchmarks

Seven `make bench` runs measured 51.2M slice operations each. Ratios are medians of the per-run comparisons against Plain C `-O3`.

| Configuration | Median wall time | Median ns/op | Median relative to Plain C |
|---|---:|---:|---:|
| Plain C `-O3` | 4.98 ms | 0.0973 | 1.00x |
| Backend A `-O3` with VRP | 4.82 ms | 0.0941 | 0.98x |
| `--verify-filc` | 41.02 ms | 0.8011 | 8.55x |
| Native x86-64 | 22.94 ms | 0.4480 | 4.60x |

## [5.3.0] - 2026-12-07 — M5d Real-World Stress Gate Complete

`make test` passed all suites from M0 through M5d. `make fuzz` completed 2,020 inputs under Fil-C with zero crashes or panics.

### Added

- The multi-file stress gate matches expected output on native Linux x86-64, Linux AArch64 under QEMU, Windows x86-64 under Wine (PE32+), Backend A, and `--verify-filc`, all with real C FFI. The `aarch64-macos` and `x86_64-macos` builds use a Safe C23 FFI stub and pass SHA-256 verification of every Mach-O `LC_CODE_SIGNATURE` page hash.
- `--recursion-limit=N` sets the compiler recursion depth budget from 1 to 256 (default 128). `SC0011` reports exhaustion of the depth or stack budget.

### Fixed

- The conservative slice-index VRP guard tracks declaration identity and invalidates bounds-check elision on writes to either the index or slice binding, apart from the canonical loop increment. A mutable borrow or any address-taking of either binding also disables elision. Full CFG interval VRP is deferred to M6.
- Excess array and scalar initializers now raise `SC0234`. A `bool` expression can be returned from an `int` function with the C23 conversion. Modifiable compound literals support writes, and typed compound literals are checked against the declared return type (`SC0232` on mismatch).

### Benchmarks

`make bench` measured 51.2M slice operations with the conservative VRP guard active.

| Configuration | Time | ns/op | Relative to Plain C |
|---|---:|---:|---:|
| Plain C (`-O3`) | 5.06 ms | 0.0988 | 1.00x |
| MemSafeC Backend A (`-O3`, VRP) | 4.79 ms | 0.0935 | 0.95x |
| MemSafeC `verify-filc` | 46.49 ms | 0.9080 | 9.19x |
| MemSafeC native x86-64 | 217.05 ms | 4.2393 | 42.89x |

## [5.2.0] - 2026-12-06: M5c Drift & Soundness Audit (v0.5.0 to v4.7.0)

Every post-roadmap addition was reviewed and given a verdict (Keep, Gate or Remove; nothing was removed). The full table is in `docs/SPEC.md` 4.3. A new differential gate found native integer semantics had drifted from C, and fixed it.

### Breaking
- **Safe mode is stricter:**
  - `(ptr, len)` built-ins need a statically proven extent (`SC0225`).
  - NUL-string built-ins need string-literal provenance (`SC0225`).
  - `sc_alloc_pages`/`sc_free_pages` need `__unsafe` (`SC0225`).
  - Calling or taking the address of a foreign function needs `__unsafe` or a reviewed `[[sc::ffi_contract("...")]]` (`SC0226`).
- **Native integer results now follow C23.** Programs that relied on the old native results print different values. See Fixed.
- **Integer literals are typed by value, radix and suffix** (C23 6.4.4.1): `3000000000` is `int64_t`, `0xFFFFFFFF` is `uint32_t`.

### Fixed (soundness)
- **Backend A `sc_print_f64`:** read past a 64-byte stack buffer for large values (`1e300` read 244 bytes beyond it). It is now a fixed algorithm shared with native: `nan`, `[-]inf`, `[-]ovf`.
- **Driver shell injection:** the backend C compile used `system()`, so a hostile `-o` path ran shell commands. It now uses `fork`/`execvp`.

### Fixed (backend drift)
- **Native Backend B integer semantics:**
  - integer casts are real conversions;
  - 32-bit results wrap at 32 bits;
  - the usual arithmetic conversions decide signedness (`u8 < -1` is false);
  - compound assignment evaluates in the common type and loads `u32` zero-extended;
  - `unsigned long long` is unsigned;
  - plain `char` is unsigned on AArch64;
  - narrow bitfields promote to `int`;
  - narrow integer returns from C are re-extended;
  - `!` on a `double` compares with 0.0.
  The basis is a structural C type model (`LirCTy`), because typeck records the left operand's type for arithmetic.
- **`--trap-overflow`:** native now covers `++`/`--`, `op=`, unary `-` and 32-bit overflow. Backend A emits explicit `SC_OVF_ADD`/`SUB`/`MUL` (C23 `ckd_*`) instead of `-ftrapv`, which GCC skipped for `int32 * int32`.
- **Division and shift traps:** `MIN / -1` now traps everywhere (it was SIGFPE on x86-64 and silent on AArch64 and Fil-C). `x /= 0`, `x %= 0` and `x <<= 64` trap in Backend A. `int32 << 40` traps natively. Float division by zero no longer traps in Backend A only.
- **Backend A literals and I/O:**
  - floating literals keep a `.0` (`1.0 / 2` was integer division);
  - `sc_sqrt` is correctly rounded and libm-free (bit-identical to `sqrtsd`/`fsqrt`; `sqrt(-1)` is NaN, not 0);
  - `sc_write_stdout` flushes per call, so output is no longer lost on a trap;
  - reads of bitfields declared with a 64-bit type are cast, so GCC and Clang agree.
- **`verify-filc` and `build`** now find the runtime headers from any working directory: `$SAFEC23_HOME`, the executable's directory, or `share/safec23`.

### Added
- **`tests/run_m5c_audit_tests.c`** (in `make test`):
  - 40 static verdict cases;
  - a 32-probe trap matrix on Backend A, native x86-64, native AArch64 (`qemu-aarch64`) and `--verify-filc`, with and without `--trap-overflow`;
  - a generated integer-semantics differential (`SC_M5C_SEED=<n>` for more program sets);
  - a built-in edge golden;
  - driver hardening checks;
  - ABI-boundary and per-target `char` checks against Clang objects.

## [5.1.0] - 2026-12-06: M5b C23 Bitfields (SysV, AAPCS64 and Microsoft x64 Layout)

### Added
- **Bitfield declarations (`parse.c`, `ast.h`, `type.h`, `typeck.c`):** `T name : N;` and unnamed `T : N;` / `T : 0;` members for `bool`, every integer type and `_BitInt(N)` (N <= 64), with width checking (`SC0223`).
- **Target-exact layout (`src/sema/layout.c`):** Itanium/SysV x86-64 and AAPCS64 allocation (including AArch64 Linux's alignment rule for unnamed bitfields and Apple arm64's exception), and Microsoft x64 allocation, where a change in the declared type's size starts a new storage unit and zero-width bitfields only act after a non-zero bitfield.
- **`--dump-layouts`:** prints each record's size, alignment, byte offsets and bitfield bit offsets.
- **Native codegen (`lir.c`):** bitfield reads and writes touch exactly the bytes the bits occupy (shift, mask, sign-extend), covering assignment, compound assignment, `++`/`--`, and runtime and static initializers. Positional initializers skip unnamed bitfields.
- **ABI (`abi.c`):** structs with bitfields pass and return by value exactly as Clang/GCC do (bitfields are INTEGER data and disqualify an HFA; unnamed bitfields are ignored).
- **`--emit-c23`** emits bitfield declarations for Backend A.
- **`tests/run_m5b_bitfield_tests.c`:** 30 records:
  - layout diff against `clang -fdump-record-layouts-simple` on x86_64-linux-gnu, aarch64-linux-gnu, x86_64-windows-msvc, aarch64-macos and x86_64-macos;
  - a 7-step native/C runtime exchange against Clang and GCC on x86-64, under `qemu-aarch64`, under `wine`, and under `--verify-filc`;
  - 10 negative tests.

### Safety
- Taking the address of a bitfield is rejected (`SC0224`); records with bitfields are never valid `sc_bit_cast` operands; bitfields are rejected in unions, tagged unions and `[[sc::packed]]` records.

## [5.0.0] - 2026-12-06: M5a Full Struct-by-Value C ABI & Foreign Object Linking

Major version bump: Native Backend B's calling convention changed. Earlier native binaries used a private convention (doubles in GPRs, Win64 structs over 8 bytes split across two registers, no Win64 shadow space) and could not call or be called by C code compiled elsewhere.

### Added
- **C ABI classifier (`src/backend/abi.c`, `abi.h`):** SysV AMD64 eightbyte `INTEGER`/`SSE` classification with `MEMORY` stack copies and `sret` (`rdi` in, `rax` out); Win64 positional slots, 1/2/4/8-byte aggregates in a GPR, everything else by pointer to a caller copy, `sret` in `rcx`; AAPCS64 HFA (1 to 4 `float`/`double`) in `v0..v7`, composites of 16 bytes or less in GPRs (even-pair alignment), larger by pointer, `sret` in `x8`; Apple AAPCS64 natural-size stack packing. Structs of any size, nested structs, arrays and slices.
- **`--link-obj=<file>` (`src/backend/link_obj.c`, `main.c`):** merges freestanding PIE ELF64 (x86-64, AArch64) or COFF AMD64 objects from Clang or GCC into the native image, with x86-64 PC32/PLT32/GOTPCREL(X) and AArch64 ADRP/ADD/LDST/CALL26/branch relocations. With the `cc`/`filcc` backends the file is passed through to the C compiler.
- **`tests/run_m5a_abi_tests.c`:** generated differential matrix, 34 aggregate shapes (1 to 64 bytes) x 5 call directions (native to C argument, C to native return, 17-argument register-exhaustion spill, C to native callback, indirect call), run against Clang and GCC on `x86_64-linux-gnu`, Clang on `aarch64-linux-gnu` under `qemu-aarch64`, Clang on `x86_64-windows-msvc` under sandboxed `wine`, and `--verify-filc`.

### Fixed
- `float` locals, globals, fields and arguments were stored as 64-bit double bits; they are now true IEEE-754 single precision (`cvtss2sd`/`cvtsd2ss`, `fcvt`).
- Win64 direct calls reserved no 32-byte shadow space, so C callees could overwrite the caller's frame.
- Copying a 3-, 5-, 6- or 7-byte struct out of registers wrote past the end of the destination.
- Calls to undefined functions were silently encoded as a jump to offset 0; they are now error `SC0805`.
- PE `.pdata` unwind entries are emitted only for native functions, not merged foreign code.

## [4.7.0] - 2026-12-06: Native Branchless Integer Intrinsics (`sc_min_i64`, `sc_max_i64`, `sc_clamp_i64`, `sc_abs_i64`)

### Added
- **Branchless Signed Min/Max/Clamp/Abs (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `opt.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_MIN_I64`, `LIR_MAX_I64`, and `LIR_ABS_I64` lowered to branchless `cmp` + `cmovg`/`cmovl` and `neg` + `cmovns` on x86-64, and `cmp` + `csel lt`/`gt` and `csneg` on AArch64. `sc_clamp_i64(x, lo, hi)` lowers to `min(max(x, lo), hi)`. `sc_abs_i64(INT64_MIN)` wraps to `INT64_MIN` without undefined behavior. The LIR optimizer constant-folds all three ops. Backend A / Fil-C use inline ISO C23 definitions in `include/safec23.h`. Verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [4.6.0] - 2026-12-06: Native Filesystem Lifecycle Syscalls (`sc_rename`, `sc_unlink`)

### Added
- **Atomic File Rename & Unlink (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `opt.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `sc_rename(const char *, const char *)` and `sc_unlink(const char *)` lowered directly to Linux `SYS_renameat2` (#316 x86-64 / #276 AArch64) and `SYS_unlinkat` (#263 / #35) in Native Backend B and backed by ISO C23 `<stdio.h>` `rename`/`remove` in `include/safec23.h`, verified with a full create -> write -> rename -> read -> unlink roundtrip across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [4.5.0] - 2026-12-06: Expanded LIR Optimizer (Unary/Div/Bit Constant Folding & Identity Peepholes)

### Added
- **LIR Optimizer Expansion (`src/backend/opt.c`):** Added constant folding for unary ops (`LIR_NEG`, `LIR_NOT`, `LIR_CLZ64`, `LIR_CTZ64`, `LIR_BSWAP64`) and binary ops (`LIR_SDIV`, `LIR_SREM`, `LIR_UDIV`, `LIR_UREM`, `LIR_SAR`, `LIR_ROTL64`, `LIR_ROTR64` with `INT64_MIN / -1` and div-by-zero guards), plus algebraic & self-identity peepholes (`x|0`, `x^0`, `x<<0`, `x>>0`, `x/1`, `x%1`, `x-x`, `x^x`, `x&x`, `x|x`, `x==x`, `x!=x`).

## [4.4.0] - 2026-12-06: Native Hardware Bit Rotations (`sc_rotl64`, `sc_rotr64`) & `sc_fnv1a64` Hashing

### Added
- **Hardware 64-Bit Rotations & FNV-1a Hashing (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_ROTL64` and `LIR_ROTR64` lowered to single hardware `rol`/`ror` instructions on x86-64 and `neg`+`rorv`/`rorv` on AArch64, plus inline `sc_fnv1a64(const uint8_t *, size_t)` 64-bit FNV-1a hashing verified against RFC test vectors across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [4.3.0] - 2026-12-06: Built-in `sc_print_hex64` & `sc_print_f64` Formatting Intrinsics

### Added
- **Zero-Libc Hex & Fixed-Point Double Formatting (`include/safec23.h`, `typeck.c`, `lir.c`):** Added `sc_print_hex64(uint64_t)` (`0x` + 16 lowercase hex digits) and `sc_print_f64(double)` (rounded 6-decimal fixed-point IEEE-754 output) lowered inline in Native Backend B and backed by `snprintf` + `sc_write_stdout` in Backend A / Fil-C, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [4.2.0] - 2026-12-06: Native `static` Function-Local Variables & `const` Array Propagation

### Added
- **Persistent `static` Function-Local Variables (`src/backend/lir.c`):** Added `.data`-backed lowering for `static` local variables (scalars, arrays, and structs) initialized once in the executable's `.data` segment and persisted across function calls, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.
- **Parser `const` Array Propagation (`src/front/parse.c`):** Propagated element `is_const` onto `SC_AST_TY_ARRAY` so `static const T arr[N]` is properly recognized as immutable in safe mode without false `SC0207` errors.

## [4.1.0] - 2026-12-06: Cross-Target `.data` Globals in PE32+ (Windows x64) & Mach-O 64 (macOS)

### Added
- **PE32+ `.data` Section (`src/backend/link_pe.c`):** Added writable `.data` (`0xC0000040`, adjusting `SizeOfHeaders` to `0x400` for 4 sections) and `SC_RELOC_X64_DATA_RIP32` relocation patching for `x86_64-windows-msvc`.
- **Mach-O 64 `__DATA,__data` Segment (`src/backend/link_macho.c`):** Added RW `LC_SEGMENT_64 __DATA` + `__data` section and `SC_RELOC_X64_DATA_RIP32` / `SC_RELOC_ARM64_DATA_ADR` relocation patching prior to FIPS 180-4 SHA-256 `LC_CODE_SIGNATURE` page hashing, verified on `aarch64-macos` (16 KB pages) and `x86_64-macos` (4 KB pages).

## [4.0.0] - 2026-12-06: Native W^X RW `.data` Segment & Mutable/Initialized Global Variables

### Added
- **W^X ELF64 `.data` Segment & Global Variable Lowering (`lir.h`, `lir.c`, `enc.h`, `enc_x86_64.c`, `enc_aarch64.c`, `link_elf.c`):** Added `LIR_DATA_ADDR`, `SC_RELOC_X64_DATA_RIP32`, `SC_RELOC_ARM64_DATA_ADR`, and a page-aligned W^X writable `PT_LOAD` (`PF_R | PF_W`) `.data` segment in `link_elf.c`. Supports mutable and initialized global scalars, arrays (with slices over global arrays), and structs (synchronized with `[[sc::guarded_by]]` / `[[sc::requires_lock]]` in safe mode), verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.9.0] - 2026-12-06: Native `sc_getpid`, `sc_getrandom` & `sc_sleep_ms` OS/Crypto Syscalls

### Added
- **Direct OS & Cryptographic Randomness Syscalls (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `opt.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `sc_getpid()`, `sc_getrandom(uint8_t *, size_t)`, and `sc_sleep_ms(uint64_t)` lowered directly to Linux `SYS_getpid` (#39 x86-64 / #172 AArch64), `SYS_getrandom` (#318 / #278), and `SYS_nanosleep` (#35 / #101) in Native Backend B with portable ISO C23 implementations in `include/safec23.h`, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.8.0] - 2026-12-06: Built-in `sc_str_eq` & `sc_parse_i64` CLI String/Integer Parsing Intrinsics

### Added
- **Zero-Libc String Equality & Decimal Parsing (`include/safec23.h`, `typeck.c`, `lir.c`):** Added `sc_str_eq(const char *, const char *)` and `sc_parse_i64(const char *)` (supporting optional `+`/`-` signs and `INT64_MIN` without UB) lowered inline in Native Backend B and backed by ISO C23 implementations in `include/safec23.h`, verified with CLI flag & integer parsing across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.7.0] - 2026-12-06: Native Hardware IEEE-754 `sc_sqrt` & `sc_fabs` Intrinsics

### Added
- **Hardware FP Math Intrinsics (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_FSQRT` and `LIR_FABS` lowered directly to SSE2 `sqrtsd` / sign-bit clear on x86-64 and ARMv8-A `fsqrt` / `fabs` on AArch64 (with zero-`-lm` portable implementations in `include/safec23.h`), verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.6.0] - 2026-12-06: Native `main(int argc, char **argv)` Linux ELF64 CRT

### Added
- **Linux ELF64 `_start` CLI Argument Passing (`src/backend/enc_x86_64.c`, `enc_aarch64.c`):** Updated the `--static-syscall` ELF64 CRT entry stub to load `argc` from `[rsp]`/`[sp]` and `argv` from `rsp+8`/`sp+8` (with 16-byte stack alignment on x86-64) before invoking `main`, enabling standalone native CLI tools with real command-line arguments across `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.5.0] - 2026-12-06: Native Hardware Bit-Manipulation Intrinsics (`sc_clz64`, `sc_ctz64`, `sc_popcount64`, `sc_bswap64`)

### Added
- **Hardware Bit Intrinsics (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added zero-UB `sc_clz64` (returns `64` for `0`), `sc_ctz64` (returns `64` for `0`), `sc_popcount64` (branchless O(1) SWAR in Native Backend B), and `sc_bswap64` lowered directly to baseline `bsr`/`bsf`/`bswap` on x86-64 and `clz`/`rbit`+`clz`/`rev` on AArch64, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.4.0] - 2026-12-06: Native File I/O Syscalls (`sc_open_read`, `sc_open_write`, `sc_read_fd`, `sc_write_fd`, `sc_close_fd`)

### Added
- **Native File I/O (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `opt.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `sc_open_read`, `sc_open_write`, `sc_read_fd`, `sc_write_fd`, and `sc_close_fd` lowered directly to Linux `SYS_openat` (#257 x86-64 / #56 AArch64), `SYS_read`, `SYS_write`, and `SYS_close` (#3 x86-64 / #57 AArch64) in Native Backend B and backed by a portable ISO C23 `FILE *` descriptor table in `include/safec23.h`, verified with a full file write/read/memcmp roundtrip across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.3.0] - 2026-12-06: Native `struct` By-Value Parameters & Return Values (<= 16 Bytes)

### Added
- **Native By-Value `struct` ABI (`src/backend/lir.c`):** Added 1-register (<= 8 bytes) and 2-register (9..16 bytes) SysV AMD64 / AAPCS64 by-value `struct` parameter passing, return values (`rax:rdx` / `x0:x1`), call-result initialization, and call-result assignment (including chained struct-returning calls passed directly as struct arguments), verified with 8-byte `Vec2` and 16-byte `Pair` structs across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.2.0] - 2026-12-06: Built-in `sc_memcpy`, `sc_memset` & `sc_memcmp` Memory Intrinsics

### Added
- **Built-in `sc_memcpy`, `sc_memset`, `sc_memcmp` (`include/safec23.h`, `typeck.c`, `lir.c`):** Added zero-libc byte-memory intrinsics lowered inline as unsigned-counted LIR loops in Native Backend B and backed by ISO C23 `memcpy`/`memset`/`memcmp` (with `n == 0` guards) in Backend A / Fil-C, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.1.0] - 2026-12-06: Built-in `sc_print_i64` & `sc_print_u64` Decimal Printing Intrinsics

### Added
- **Built-in `sc_print_i64(int64_t)` & `sc_print_u64(uint64_t)` (`include/safec23.h`, `typeck.c`, `lir.c`):** Added zero-libc decimal integer formatting lowered inline on a 32-byte stack buffer using `LIR_UDIV`/`LIR_UREM` + `LIR_SYSCALL_WRITE` in Native Backend B (handling `0`, negatives, `INT64_MIN`, and `UINT64_MAX` without UB) and backed by `snprintf` + `sc_write_stdout` in Backend A / Fil-C, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [3.0.0] - 2026-12-06: End-to-End Safe Function Pointers & Native Indirect Calls

### Added
- **Safe Function Pointers (`ast.h`, `parse.c`, `typeck.c`, `emit_c23.c`):** Added full parsing, semantic type-checking (including implicit function-to-pointer decay, `&fn`, strict signature equality, and callback parameters `Ret (*name)(Params...)`), and ISO C23 code generation for function pointers without invalid `restrict` qualifiers.
- **Native Indirect Calls (`lir.h`, `lir.c`, `opt.c`, `regalloc.c`, `enc.h`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_FUNC_ADDR` (`lea rax, [rip+rel32]` on x86-64; `adr x9, #delta` via `SC_RELOC_ARM64_FUNC_ADR` on AArch64) and `LIR_CALL_INDIRECT` (`call r11` on x86-64; `blr x11` on AArch64, with full ABI stack-arg and 2-register slice-return support), verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.9.0] - 2026-12-06: Built-in `sc_strlen` & `sc_print` Intrinsics

### Added
- **Built-in `sc_strlen(const char *s)` & `sc_print(const char *s)` (`include/safec23.h`, `typeck.c`, `lir.c`):** Added NUL-terminated string length and direct stdout printing intrinsics lowered inline in Native Backend B and backed by `strlen`/`fwrite` in Backend A / Fil-C, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.8.0] - 2026-12-06: Native ISO C23 `<stdckdint.h>` (`ckd_add`, `ckd_sub`, `ckd_mul`)

### Added
- **Native Checked Arithmetic (`lir.h`, `lir.c`, `opt.c`, `regalloc.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_CKD_ADD`, `LIR_CKD_SUB`, and `LIR_CKD_MUL` (`add`/`sub`/`imul` + `seto` on x86-64; `adds`/`subs` + `cset vs` and `smulh`/`mul`/`cmp ... asr #63` + `cset ne` on AArch64), verified end-to-end across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.7.0] - 2026-12-06: Native ABI Stack-Passed Function Arguments (>6 x86-64 / >8 AArch64)

### Added
- **ABI Stack-Passed Arguments (`src/backend/enc_x86_64.c`, `enc_aarch64.c`):** Added 16-byte-aligned stack argument passing and callee `[rbp+16+shadow+8*i]` / `[x29+16+8*i]` loading for functions with more than 6 arguments on SysV AMD64, more than 4 on Win64, or more than 8 on AAPCS64, verified with a 10-argument call across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.6.0] - 2026-12-06: Native Monotonic Nanosecond Timer (`sc_clock_ns`)

### Added
- **Built-in `sc_clock_ns()` (`include/safec23.h`, `typeck.c`, `lir.h`, `lir.c`, `opt.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added a monotonic nanosecond timer intrinsic backed by `clock_gettime(CLOCK_MONOTONIC)` in Backend A / Fil-C and lowered directly to Linux `SYS_clock_gettime` (#228 on x86-64, #113 on AArch64) in Native Backend B, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.5.0] - 2026-12-06: Shift-Scaled Indexing, Unsigned Bounds Traps, Pointer Indexing & Deep Recursion

### Added
- **Strength-Reduced Power-of-Two Indexing & Unsigned Bounds Traps (`src/backend/lir.c`):** Replaced `imul` with `LIR_SHL` (and direct offset for `elem_sz == 1`) in `lir_scale_index`, upgraded native slice/array bounds checks to unsigned `LIR_UCMP_LT`, and added native `T *` pointer indexing (`ptr[i]`).
- **Expanded Constant Folding (`src/backend/opt.c`):** Added constant folding for `LIR_SHL`, `LIR_SHR`, and unsigned `LIR_UCMP_*`.
- **Cross-Architecture Recursion & Pointer-Index Verification (`tests/run_m4_tests.c`):** Verified recursive `fib(9)` (exercising callee-saved register save/restore across deep frames) plus `sc_alloc_pages` pointer indexing across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.4.0] - 2026-12-06: Native `sc_exit` Syscall & Unreachable Basic-Block Pruning

### Added
- **Built-in `sc_exit(int32_t code)` (`include/safec23.h`, `typeck.c`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Lowered directly to Linux `SYS_exit_group` (#231 on x86-64, #94 on AArch64) in Native Backend B and `exit(code)` in Backend A / Fil-C.
- **Unreachable Basic-Block Pruning (`src/backend/opt.c`):** Added CFG reachability BFS from block 0 after constant-branch folding to prune unreachable blocks and keep register live intervals tight, verified on native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.3.0] - 2026-12-06: C-ABI Tagged-Union Overlay Layout & Native `{}` Zero-Initialization

### Added
- **Exact C-ABI Tagged-Union Layout (`src/sema/layout.c`):** Overlaid `[[sc::when]]` union variants at a single union payload offset aligned to the maximum variant alignment, matching stock C `struct { enum Tag; union { ... }; }` size and offsets (`sizeof == 16` for `uint32_t` tag + `int64_t`/`double` union).
- **Native C23 `{}` Zero-Initialization (`src/backend/lir.c`):** Added `lir_emit_zero_bytes` (unrolled for <= 128B, compact loop for larger buffers) so empty `{}` and partial array/struct initializers zero all unspecified bytes across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.2.0] - 2026-12-06: Native Multi-Byte `struct` Copy/Assignment & `T[_Slice]` Re-Assignment

### Added
- **Multi-Byte Native `struct` Copy & Assignment (`src/backend/lir.c`):** Added `lir_emit_copy_bytes` for arbitrary-size `struct` value initialization (`struct Quad q2 = q1;`) and assignment (`q3 = q2;`), plus full 16-byte `{ptr, len}` slice re-assignment (`s = arr[1..4];`), verified on native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.1.0] - 2026-12-06: Native First-Class `T[_Slice]` Return Values (`rax:rdx` & `x0:x1`)

### Added
- **Native 2-Register Slice Return ABI (`lir.h`, `lir.c`, `opt.c`, `regalloc.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `dst2` on `LIR_CALL` and `ret_val2` on `LIR_TERM_RET` plus unified `lir_lower_slice_pair`, enabling functions to return `T[_Slice]` values in `rax:rdx` (SysV AMD64) and `x0:x1` (AAPCS64) and chain slice-returning calls across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [2.0.0] - 2026-12-06: Native First-Class `T[_Slice]` Parameter Passing & Complete Native Feature Parity

### Added
- **Native `T[_Slice]` Parameter Passing (`src/backend/lir.c`):** Implemented 2-register `{ptr, len}` ABI parameter passing for both slice variables and inline sub-slice expressions (`arr[lo..hi]`) across functions on SysV AMD64 and AAPCS64, verified end-to-end on native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.
- **v2.0.0 Milestone:** Native Backend B now supports first-class slices (locals, sub-slices, and function parameters), structs, `switch`, `do-while`, ternary `?:`, short-circuit `&&`/`||`, LIFO `defer`, `mmap`-backed lexical `arena A` + `arena_alloc(A, T)`, `sizeof`, `enum`/`constexpr` globals, unsigned arithmetic + zero-extending loads, `_Take`, IEEE-754 double FP (SSE2 & ARMv8-A FP), `--trap-overflow`, cross-target `.rodata` string literals, Linux `sc_write_stdout`/`sc_write_stderr`/`sc_read_stdin`/`sc_alloc_pages`/`sc_free_pages`, and loop-aware linear-scan register allocation on both x86-64 and AArch64.

## [1.9.0] - 2026-12-06: End-to-End `do { ... } while (cond);` and Ternary `cond ? a : b`

### Added
- **Full Pipeline `do-while` & Ternary `?:` (`ast.h`, `parse.c`, `typeck.c`, `lower.c`, `vrp.c`, `threadck.c`, `emit_c23.c`, `lir.c`):** Implemented ISO C23 `do { ... } while (cond);` loops and conditional ternary `cond ? a : b` expressions across the parser, type checker, MIR/Polonius borrow checker, VRP, Backend A optimizing C23 emitter, and Native Backend B, verified end-to-end on native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.8.0] - 2026-12-06: Native Signed Overflow Trapping (`--trap-overflow`)

### Added
- **Native `--trap-overflow` (`src/main.c`, `lir.h`, `lir.c`, `opt.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added signed 64-bit overflow trapping for `LIR_ADD`, `LIR_SUB`, and `LIR_MUL` in Native Backend B (`jno +2; ud2` on x86-64; `adds`/`subs` + `b.vc` + `brk #0` and `smulh`/`mul`/`cmp ... asr #63` + `b.eq` + `brk #0` on AArch64), verified end-to-end on native `x86_64-linux-gnu` and `qemu-aarch64`.

## [1.7.0] - 2026-12-06: Native Unsigned Arithmetic, Zero-Extending Loads, and `_Take`

### Added
- **Unsigned Native Operations (`src/backend/lir.h`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_UDIV`, `LIR_UREM`, `LIR_SHR` (logical right shift), `LIR_UCMP_LT/LE/GT/GE`, and zero-extending `LIR_LOAD` (`movzx`/`mov eax` on x86-64, `ldrb`/`ldrh`/`ldr w9` on AArch64) so unsigned integers (`uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`, `size_t`) never sign-extend.
- **Native `_Take(place)` Lowering (`src/backend/lir.c`):** Atomically loads an owned pointer slot and zeroes the source place in Native Backend B.
- **Cross-Architecture Verification (`tests/run_m4_tests.c`):** Verified high-bit `uint8_t`, unsigned division/modulo, 64-bit logical right-shift, and unsigned comparisons across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.6.0] - 2026-12-06: Native `sc_write_stderr` / `sc_read_stdin` & Constant-Branch Folding

### Added
- **Built-in I/O Syscall Intrinsics (`include/safec23.h`, `typeck.c`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `sc_write_stderr(const char *buf, size_t len)` (Linux `SYS_write` fd=2 / `fwrite(..., stderr)`) and `sc_read_stdin(uint8_t *buf, size_t len)` (Linux `SYS_read` #0 on x86-64, #63 on AArch64 / `fread(..., stdin)`).
- **LIR Constant-Branch Folding (`src/backend/opt.c`):** Folded `LIR_TERM_JNZ` with compile-time constant conditions directly into unconditional `LIR_TERM_JMP`, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.5.0] - 2026-12-06: Native `sizeof(T)` / `sizeof(expr)` & `mmap`-Backed Lexical `arena` Regions

### Added
- **Target-Aware Native `sizeof` (`src/front/ast.h`, `src/sema/typeck.c`, `src/backend/lir.c`):** Lowered `sizeof(T)` and `sizeof(expr)` directly to target-ABI constants in Native Backend B.
- **Native Lexical `arena A { ... }` & `arena_alloc(A, T)` (`src/backend/lir.c`):** Lowered lexical arena blocks directly to 64 KB Linux `SYS_mmap` bump regions with bounds-trapped `arena_alloc` and O(1) `SYS_munmap` teardown on scope exit, verified on native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.4.0] - 2026-12-06: Native Compound Assignments, Bitwise `~`, and Structured `goto`/`label`

### Added
- **Full Native Compound Assignments (`src/backend/lir.c`):** Added `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`, and `>>=` (with runtime div-by-zero traps on `/=`/`%=` and IEEE-754 double support on `*=`/`/=`) plus bitwise NOT (`~`).
- **Native Structured `goto` & `label` (`src/backend/lir.c`):** Lowered scope-validated labels and `goto` jumps to CFG basic blocks, verified across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.3.0] - 2026-12-06: Native Dynamic Page Allocation (`sc_alloc_pages` / `sc_free_pages`)

### Added
- **Built-in Page Allocator Intrinsics (`include/safec23.h`, `src/sema/typeck.c`, `src/backend/lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `sc_alloc_pages(size_t len)` and `sc_free_pages(uint8_t *ptr, size_t len)`, backed by `calloc`/`free` in Backend A / Fil-C and lowered directly to Linux anonymous `SYS_mmap` (#9 on x86-64, #222 on AArch64) and `SYS_munmap` (#11 on x86-64, #215 on AArch64) in Native Backend B.
- **Cross-Architecture Verification (`tests/run_m4_tests.c`):** Verified 8 KB dynamic page allocation, read/write, and unmap across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.2.0] - 2026-12-06: Native Short-Circuit `&&`/`||`, LIFO `defer`, `enum` & `constexpr` Globals

### Added
- **True Short-Circuit Logical Operators (`src/backend/lir.c`):** Lowered `&&` and `||` into branch CFG blocks so RHS expressions (such as bounds-checked slice reads `oob < s.len && s[oob] == 1`) are never evaluated when LHS determines the result.
- **Native LIFO `defer` & `unsafe` Blocks (`src/backend/lir.c`):** Lowered lexical `defer` statements in LIFO order on block exit and `return` across all native targets, plus `unsafe` block lowering.
- **Native `enum` & `constexpr`/`const` Scalar Globals (`src/backend/lir.c`):** Resolved enum enumerators and constant integer globals directly in Native Backend B, verified on native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [1.1.0] - 2026-12-06: Cross-Target `.rodata` String Literal Linking (PE32+ & Mach-O 64)

### Added
- **PE32+ `.rdata` String Literals (`src/backend/link_pe.c`):** Embedded `.rodata` string literals into the `.rdata` section at offset `+0x200` and patched `SC_RELOC_X64_RODATA_RIP32` relocations for `x86_64-windows-msvc`.
- **Mach-O 64 `__TEXT,__cstring` Section (`src/backend/link_macho.c`):** Added `__TEXT,__cstring` to `LC_SEGMENT_64 __TEXT`, patched `SC_RELOC_X64_RODATA_RIP32` and `SC_RELOC_ARM64_RODATA_ADR` before computing SHA-256 `LC_CODE_SIGNATURE` page hashes, completing `.rodata` string literal support across all 5 native cross-compilation targets.

## [1.0.0] - 2026-12-06: Production Release

### Added
- **Explicit Lifetime Return Verification (`SC0404`):** `typeck.c` now statically rejects returning a pointer whose explicit lifetime parameter (`'b`) or non-`'static` region does not satisfy the function's declared return lifetime (`'a` or `'static`), covered by `tests/fail/18_lifetime_mismatch_return.sc`.
- **Release Milestone:** Complete pure Fil-C C23 compiler covering ISO C23 + Safe C23 ownership/Polonius NLL/VRP/concurrency checks, dual backends (Backend A optimizing C23 + Backend B from-scratch x86-64/AArch64 cross-compiler with ELF64/PE32+/Mach-O 64 linkers, linear-scan register allocation, `.rodata` + Linux `sc_write_stdout`, and IEEE-754 double FP), 4-tier verification matrix, benchmarks (`1.01x` vs plain C `-O3`), and 2,000-input Fil-C fuzzing with zero panics.

## [0.9.0] - 2026-12-06: Native IEEE-754 Double-Precision Floating-Point (SSE2 & AArch64 FP)

### Added
- **Native IEEE-754 Floating-Point (`src/backend/lir.h`, `lir.c`, `enc_x86_64.c`, `enc_aarch64.c`):** Added `LIR_FADD`, `LIR_FSUB`, `LIR_FMUL`, `LIR_FDIV`, `LIR_FNEG`, `LIR_FCMP_*`, `LIR_I2F`, and `LIR_F2I`, lowered with automatic int/float coercion and encoded via SSE2 (`addsd`/`subsd`/`mulsd`/`divsd`/`ucomisd`/`cvtsi2sd`/`cvttsd2si`) on x86-64 and ARMv8-A FP/SIMD (`fadd`/`fsub`/`fmul`/`fdiv`/`fneg`/`fcmp`/`scvtf`/`fcvtzs`) on AArch64.
- **Cross-Architecture FP Verification (`tests/run_m4_tests.c`):** Verified IEEE-754 `double` arithmetic, negation, comparisons, and casts end-to-end across native `x86_64-linux-gnu` (SSE2), `qemu-aarch64` (ARMv8-A FP), and `verify-filc`.

## [0.8.0] - 2026-12-06: Native `.rodata` String Literals & Linux `sc_write_stdout` Syscall

### Added
- **Native `.rodata` String Literals (`src/backend/lir.c`, `enc_x86_64.c`, `enc_aarch64.c`, `link_elf.c`):** Added a read-only data section (`.rodata`) in `ScLirProgram`, `ScCodeObj`, and the built-in ELF64 linker, with PC-relative relocations (`lea rax, [rip + disp32]` on x86-64 and `adr x9, #offset` on AArch64).
- **Safe Built-in `sc_write_stdout(const char *buf, size_t len)`:** Pre-registered in `typeck.c`, backed by `fwrite` in `include/safec23.h` for Backend A / Fil-C, and lowered directly to Linux `SYS_write` (`syscall` #1 on x86-64, `svc #0` #64 on AArch64) in Native Backend B.
- **Cross-Architecture Stdout Verification (`tests/run_m4_tests.c`):** Verified `"Hello, MemSafeC!\n"` end-to-end across native `x86_64-linux-gnu`, `qemu-aarch64`, and `verify-filc`.

## [0.7.0] - 2026-12-06: AArch64 Linear-Scan Register Allocation & LIR Peephole Optimizer

### Added
- **AArch64 Callee-Saved Register Allocation (`src/backend/regalloc.c`, `enc_aarch64.c`):** Extended the loop-aware linear-scan allocator to assign up to 8 callee-saved AArch64 registers (`x19`–`x26`) with automatic prologue/epilogue save and restore.
- **LIR Algebraic Peephole Optimizations (`src/backend/opt.c`):** Added constant comparison folding and algebraic simplifications (`x + 0`, `x - 0`, `x * 1`, `x * 0`, `x & 0`) plus copy propagation across virtual registers.

## [0.6.0] - 2026-12-06: Linear-Scan Callee-Saved Register Allocation & Multi-TU Whole-Program Compilation

### Added
- **Linear-Scan Register Allocation (`src/backend/regalloc.c`, `enc_x86_64.c`):** Computes virtual-register live intervals `[start, end]`, extends live ranges across backward loop edges to fixed-point, and allocates up to 5 callee-saved x86-64 registers (`rbx`, `r12`–`r15`) with automatic prologue/epilogue save and restore.
- **Multi-TU Whole-Program Compilation (Q19, `src/main.c`):** `safec23 check|emit-c|build|verify-filc` now accepts up to 64 `.sc` translation units in a single invocation, merging and checking them together and emitting a single directly linked executable across all 5 targets.

## [0.5.0] - 2026-12-06: Full Native Slices/Structs/Switch, C23 Feature Completion, and Benchmarks

### Added
- **Native Backend B (`src/backend/lir.c`):** First-class `T[_Slice]` sub-slicing (`arr[lo..hi]`, `s.len`, `s[i]` with VRP elision), `struct` field access (`s.f`, `p->f`), `switch` lowering, and zero-UB div-by-zero / shift-width runtime traps across all 5 targets.
- **C23 Core Completion:** `typeof(...)`, `typeof_unqual(...)`, `_BitInt(N)`, `#embed "file"`, `<stdckdint.h>` (`ckd_add`, `ckd_sub`, `ckd_mul`), and structured `goto` scope validation (`SC0221`, `SC0222`).
- **Benchmark Suite (`make bench`):** Pure Fil-C C23 benchmark harness (`tests/bench/bench_suite.c`) verifying `1.01x` parity vs plain C `-O3` on 51.2M slice operations.

## [0.4.1] - 2026-12-06: 100% Pure Fil-C C23 Codebase

### Changed
- Replaced `tests/run_m1_tests.py` and `tests/run_m4_tests.py` with pure ISO C23 test runners (`tests/run_m1_tests.c`, `tests/run_m4_tests.c`) compiled with `/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror`, including native C23 Mach-O `LC_CODE_SIGNATURE` SHA-256 verification. Zero Python or scripting languages remain in the repository.

## [0.4.0] - 2026-12-06: M4 Native From-Scratch Cross-Compiler & Built-in Linkers

### Added
- **M4a SSA LIR, Optimizer & Frame Allocator (`src/backend/lir.c`, `opt.c`, `regalloc.c`):** Compact QBE-style CFG LIR lowering with constant folding, DCE, runtime bounds traps, and target-aware 16-byte-aligned stack frame / Win64 shadow-space allocation.
- **M4b Direct Machine-Code Encoders (`src/backend/enc_x86_64.c`, `enc_aarch64.c`):** Raw x86-64 (SysV AMD64 + Win64 with inline 4 KB `__chkstk` stack probe for frames > 4096 bytes) and AArch64 (AAPCS64 + Apple AAPCS64) machine-code encoders with zero external assembler.
- **M4c Built-in SHA-256 & Three Concrete Cross-Linkers (`sha256.c`, `link_elf.c`, `link_pe.c`, `link_macho.c`):**
  - **ELF64** (`x86_64-linux-gnu`, `aarch64-linux-gnu` with `--static-syscall` Linux CRT)
  - **PE32+** (`x86_64-windows-msvc` with `.idata` importing `kernel32.dll` & `ucrtbase.dll` + `.pdata`/`.xdata` `RUNTIME_FUNCTION` unwind tables)
  - **Mach-O 64-bit** (`aarch64-macos` 16 KB pages, `x86_64-macos` 4 KB pages, PIE, `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, and built-in FIPS 180-4 SHA-256 ad-hoc `LC_CODE_SIGNATURE`)
- **4-Tier Cross-Target Verification Matrix (`tests/run_m4_tests.c`):** Automated verification across native `x86_64-linux-gnu`, `qemu-aarch64`, `llvm-readobj` PE32+ imports/unwind, and native C23 Mach-O SHA-256 page-hash verification.

## [0.3.0] - 2026-12-06: M3 VRP, Concurrency, C23 Core, `sc-bindgen`, and Fil-C Fuzzing

### Added
- **VRP Bounds-Check Eliminator (`src/check/vrp.c`):** Constant-interval and symbolic loop/branch bounds proofs (`0 <= i < s.len`, `0 <= i < N`), static OOB rejection (`SC0601`), and zero-trap C23 emission on proven-safe loops.
- **Concurrency Safety (`src/check/threadck.c`, `stdlib/sync.h`):** Structural `Send`/`Sync` enforcement (`SC0702` rejects non-`Sync` `const` globals) and `[[sc::guarded_by]]`/`[[sc::requires_lock]]` (`SC0703`), plus `_WIN32`/POSIX OS shims.
- **C23 Features:** `auto` type inference, `constexpr`, and target-aware `static_assert` (`SC0220`).
- **Header Contract Generator (`src/tools/bindgen.c`):** `safec23 bindgen` emits draft `[[sc::ffi_contract(...)]]` stubs from C23 headers.
- **Fil-C Fuzz Harness (`tests/fuzz_m3.c`):** `make fuzz` executes 2,000 mutated Safe C23 programs through the full compiler under Fil-C with zero crashes or panics.

## [0.2.0] - 2026-12-06: M2 Full Safe Data & Regions

### Added
- Explicit lifetime parameters `<'a>` restricted strictly to declaration/type positions.
- Lexical `arena A { ... }` regions and `arena_alloc(A, T)` with Polonius escape checking (`SC0403`) and O(1) runtime bump arena (`stdlib/arena.h`).
- `[[sc::cell]]` interior mutability tainting (guarantees codegen never emits `restrict` on interior-mutable pointers).
- C-ABI transparent tagged unions (`[[sc::tagged_by]]`, `[[sc::when]]`, C23 fixed-type `enum`), flow-sensitive tag narrowing (`SC0504`), direct tag-write ban (`SC0502`), and no `_Take` out of variants (`SC0305`).
- Symmetric `[[sc::counted_by]]`/`[[sc::sized_by]]` lock (`SC0503`), LIFO `defer`, and `stdlib/` (`arena.h`, `slice.h`, `vec.h`, `str.h`).

## [0.1.5] - 2026-12-06: M1.5 `TargetInfo` & Target-Driven Struct Layout Engine

### Added
- `src/common/target.h/.c` (`ScTargetInfo` for all 5 target triples + `--target=<triple>`).
- Distinct `SC_PRIM_LONG`/`ULONG` vs `SC_PRIM_LLONG`/`ULLONG` for LP64 vs LLP64 accuracy.
- `src/sema/layout.h/.c` computing exact target field offsets, alignment, and interior/tail/recursive `has_padding` for `sc_bit_cast`.
- Automatic `-MMD -MP` header dependency tracking in `Makefile`.

## [0.1.0] - 2026-12-06: M0 & M1 Bootstrap & Core Vertical Slice

### Added
- Fil-C (`filcc -std=c23 -Wall -Wextra -Werror`) build system, `include/safec23.h`, and `src/common/` (arena, interner, spans, Rust-style diagnostics, bitsets, union-find).
- Full M1 pipeline: C23 lexer, standalone preprocessor, recursive-descent parser, type checker & safe-mode rule enforcer, CFG MIR lowering (L-to-R eval, two-phase borrows), `moveck`, rule-based forward **Polonius** `borrowck`, `flowck` (`_Nullable` narrowing), checked arrays & `T[_Slice]` bounds, and Backend A optimizing C23 emitter (`restrict`, drop glue, bounds traps, `-fwrapv`).
