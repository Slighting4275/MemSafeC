# Runtime & Native Failure Contracts (MSC-024 Rank #1)

**Scope:** `include/safec23.h`, `stdlib/arena.h`, `src/backend/lir_builtins.c`, `src/backend/native.c`, `src/backend/enc.h`, `src/backend/enc_driver.c`, `src/backend/enc_x86_64.c`, and `src/backend/enc_aarch64.c` on branch `refactor/pp-wf-induction`, backed by `tests/runtime_contract_test.c` (`make runtime-contract-test`) and `verification/arena_source_rules.h`.

## 1. Closed Rank #1 Failure-Contract Gaps

1. **Win64 unsupported-syscall gate (`SC0802`) and encoder defense-in-depth:**
   - Added `sc_win_runtime_supported(ScLirOp)` in `src/backend/enc_driver.c` and enforced it in `src/backend/native.c` alongside `SC_OS_MACOS`. All 7 built-ins without Win32 kernel32 lowering (`sc_read_stdin`, `sc_clock_ns`, `sc_getpid`, `sc_getrandom`, `sc_sleep_ms`, `sc_unlink`, `sc_rename`) are now rejected at compile time with `SC0802` instead of silently emitting raw Linux `syscall` (`0x0F 0x05`) instructions into PE32+ binaries; `enc_x86_64.c` aborts defensively if `is_win` ever reaches those cases.
2. **Win64 `x64_win_write` & `mainCRTStartup` failure contracts:**
   - `x64_win_write` in `src/backend/enc_x86_64.c` now clamps 64-bit `len` to `DWORD_MAX` (`0xFFFFFFFF`) before `WriteFile` and checks `WriteFile`'s `BOOL` return value, returning `-1` on failure instead of `0`.
   - `mainCRTStartup` checks `_configure_narrow_argv(1) == 0` and non-null `__p___argc()` / `__p___argv()`, trapping via `ud2` on CRT initialization failure.
3. **Backend A vs. Native error-code parity (`-1`) & single-write `sc_print_f64`:**
   - Linux x86-64 (`x64_normalize_linux_err`) and Linux AArch64 (`a64_normalize_linux_err`) normalize negative kernel `-errno` returns to `-1` across all user-callable I/O, filesystem, random, and sleep syscalls, matching Backend A (`include/safec23.h`), Win64 native, and macOS native. Internal arena-only `LIR_SYSCALL_MMAP` and `LIR_SYSCALL_MUNMAP` retain raw kernel returns for `lir_arena_map`'s alignment/non-zero/wraparound trap checks, `lir_free_arena_chain`'s `rc != 0` trap, and `check_arena_x86` symbolic guard verification.
   - `lir_emit_print_f64` in `src/backend/lir_builtins.c` formats into a single stack `buf[40]` and executes one `LIR_SYSCALL_WRITE`, eliminating multi-write return-value sum corruption on error and matching Backend A's single-write contract.
4. **Backend A stdio, `sc_getrandom`, `sc_getpid`, clock, sleep, and fd-table contracts (`include/safec23.h`):**
   - `sc_write_stdout`, `sc_write_stderr`, and `sc_write_fd` clear sticky errors (`clearerr`), guard `n > (size_t)INT64_MAX`, preserve genuine partial writes (`0 < n < len`, e.g., GD13 `RLIMIT_FSIZE=3` returning `3` and leaving `ABC`), and return `-1` on buffered flush failures (e.g., `/dev/full`) or zero-byte write errors.
   - `sc_read_stdin` and `sc_read_fd` clear sticky errors, guard `n > (size_t)INT64_MAX`, and return `-1` when `n == 0 && ferror(...)` (distinguishing error from EOF `0`).
   - `sc_getrandom` guards `len > INT64_MAX` and returns `-1` when `fread` errors or yields `0` bytes for `len > 0`.
   - `sc_getpid` returns `-1` on `/proc/self/stat` open/parse/range failure instead of fabricating PID `1`.
   - `sc_clock_ns` uses strictly ISO C23 `TIME_MONOTONIC` (when defined, else `TIME_UTC`), checks `timespec_get` return and field bounds, and guards `sec * 1e9 + nsec` with `ckd_mul`/`ckd_add`. Linux native `LIR_SYSCALL_CLOCK_NS` (x86-64 and AArch64) zeroes the 16-byte stack `timespec`, checks syscall failure, negative/out-of-range fields, and signed 64-bit overflow, returning `-1` instead of uninitialized stack memory.
   - `sc_sleep_ms` enforces a shared upper bound `ms <= INT64_MAX / 1000000` (~292 years, returning `-1` above it) on both Backend A (`include/safec23.h`, using strictly ISO C23 `thrd_sleep` with checked `ckd_mul`/`ckd_add` fallback if `__STDC_NO_THREADS__`) and Native (`src/backend/lir_builtins.c`), eliminating `int64_t` wrap and busy-spin hangs.
   - `sc_print_i64` / `sc_print_u64` / `sc_print_hex64` return `-1` on `snprintf` failure.
   - `sc_open_mode` / `sc_read_fd` / `sc_write_fd` / `sc_close_fd` reserve/publish/release fd slots via `_Atomic(uint8_t)` state transitions (preserving `FILE **sc_fd_table_slot(int32_t)` and Fil-C capabilities).
   - Linux `LIR_SYSCALL_EXIT` (x86-64 and AArch64) emits a trailing `ud2` / `brk #0` trap.
5. **Retired page built-ins (`SC_BI_ALLOC_PAGES` / `SC_BI_FREE_PAGES`) and C arena guard:**
   - Unreachable in checked Safe C23 (`SC0225` unconditional in `src/sema/typeck.c`, `SC0241` banning `__unsafe` in `src/front/parse.c`); `src/backend/lir_builtins.c` now rejects them defensively with `SC0806` + `lc->unsupported = true` + `LIR_TRAP` instead of emitting unguarded `LIR_SYSCALL_MMAP` / `LIR_SYSCALL_MUNMAP`.
   - `stdlib/arena.h` adds a post-`malloc` extent guard (`if (off > cap || size > cap - off) { free(c->data); free(c); abort(); }`) before `memset` and publication, synchronized with `verification/arena_source_rules.h`.

## 2. Honest Accounting & Remaining Open MSC-024 Items

> **Trust boundary:** These closures are verified by Fil-C + native runtime parity and fault-injection probes ([tests/runtime_contract_test.c](../../tests/runtime_contract_test.c), `make runtime-contract-test`), `verification/arena_source_rules.h` (`check_validator_input --arena`), `make safety-test`, and `make codegen-identity`. They are **not** mechanized proofs, and they continue to trust C23/Fil-C runtime semantics, host OS kernels, and target hardware.

**Remaining open MSC-024 obligations:**
- Physical target execution and failure-mode qualification on Linux AArch64, Windows x86-64, macOS x86-64, and macOS Apple Silicon (Win64 and AArch64 encoder paths here are verified by cross-compilation and disassembly on Linux x86-64, not physical hardware runs).
- Concurrent close-during-active-I/O synchronization on Backend A `FILE *` streams (the atomic slot state prevents open/close slot races, while ISO C `FILE *` itself requires caller lifetime discipline against closing a stream mid-`fread`/`fwrite`).
- Full native backend refinement / translation validation beyond the restricted arena/Core fragments, `P07` (preprocessor directive loop), `P10` (`src/front/parse.c`), and independent external review.
