# General Native Arena & Exit-Plan Lowering (MSC-024 Rank #2)

**Scope:** `src/sema/typeck.c`, `src/sema/exits.c`, `src/backend/lir.c`, `src/backend/lir_op.c`, `src/backend/opt.c`, `src/backend/loop.c`, `src/backend/inline.c`, `src/backend/regalloc.c`, `verification/arena_source_rules.h`, and `verification/cleanup_source_rules.h` on branch `refactor/pp-wf-induction`, backed by `tests/arena_exit_wf_test.c` (`make arena-exit-wf-test`).

## 1. Closed Rank #2 Soundness & Lowering Gaps

1. **Control-flow closure of `defer` bodies (`src/sema/typeck.c`):**
   - `SC_STMT_DEFER` now isolates `break_depth`/`continue_depth` (`UINT32_MAX`), and `SC_STMT_RETURN`, `SC_STMT_BREAK`/`SC_STMT_CONTINUE` (when `target == UINT32_MAX`), and `SC_STMT_LABEL`/`SC_STMT_GOTO` are rejected with `SC0221` inside `tc->in_defer`.
   - This closes both exit-plan hijacking (where `defer { break; }` / `defer { return; }` / `defer { goto; }` terminated `cur_bb` inside `lir_lower_exit` and silently skipped outer arena releases, drops, or returns) and multi-edge label collision (where a label inside a `defer` emitted on multiple exit edges caused duplicate C labels in `emit_c23.c` and cross-edge block sharing in `lir.c`/`mir/lower.c`).
   - Local loops (`for`/`while`/`do-while`/`switch`) with local `break`/`continue` completely contained inside a `defer` body remain permitted.
2. **Q9 `goto` lifetime discipline across `defer` (`src/sema/typeck.c`):**
   - `SC_STMT_DEFER` now advances the surviving-scope cleanup watermark (`tc->owned_lifetime`), so forward or backward `goto` cannot skip or re-cross a `defer` registration in a surviving scope (`SC0221`), closing the bug where a `goto`-skipped `defer` still executed at scope exit. Jumping *out* of an inner block containing a `defer` still runs that exited scope's `defer` as specified.
3. **Closed-arena state invariant on `arena free` (`src/backend/lir.c`):**
   - `SC_STMT_ARENA_FREE` now invokes `lir_reset_arena(lc, region)` (matching `SC_STMT_ARENA_RESET` and Backend A's `sc_rt_arena_free`), zeroing `off_slot` and `cap_slot` after draining `base_slot` to `0` so `base == 0 ==> off == 0 && cap == 0` holds unconditionally.
4. **Fail-closed missing-region diagnostic (`src/backend/lir.c`):**
   - `lir_lower_arena_exit` now emits `SC0807` and sets `lc->unsupported = true` if an exit plan ever names an unmapped region instead of silently returning and leaking the chain (matching `lir_lower_arena_alloc` and `lir_lower_arena_stmt`).
5. **Well-formed dead-tail lowering after early exits (`src/backend/lir_loops.c`, `src/backend/lir.c`):**
   - `lir_loop_lower_statements` and `SC_STMT_SWITCH` now lazily allocate a fresh unreachable block (`lc->cur_bb = lir_add_bb(lc->fn)`) only when an unreachable statement actually follows a terminated block (`term.kind != LIR_TERM_NONE`, excluding `LABEL`/`DEFER`/`STATIC_ASSERT`). This keeps block counts and codegen byte-identical for all normal blocks without dead tails while preventing unreachable statements with internal control flow (such as an unreachable `arena` or `if`) from referencing vregs whose definitions were dropped in the terminated block under `--retain-bounds-checks` or `--skip-optimizer`.
6. **Raw Linux `LIR_SYSCALL_MUNMAP` parity with `check_arena_x86` (`src/backend/enc_x86_64.c`, `src/backend/enc_aarch64.c`):**
   - `LIR_SYSCALL_MUNMAP` is an internal arena-only syscall (`SC_BI_FREE_PAGES` is rejected with `SC0806`), and `lir_free_arena_chain` traps on any `rc != 0`. Removing redundant `-errno -> -1` normalization on `LIR_SYSCALL_MUNMAP` keeps Linux `munmap` raw (like `mmap`) and preserves full `check_arena_x86` symbolic guard and 22-scenario concrete instruction replay on both optimized and `--retain-bounds-checks` images.

## 2. Unified `WF` / Barrier Invariant

For any checked program lowered through `src/sema/typeck.c`, `src/sema/exits.c`, and `src/backend/lir.c` and compiled through `opt.c`, `loop.c`, `inline.c`, `select`, and `regalloc.c`:

- **`WF_exit` (Frontend exit-plan soundness):**
  1. Every `defer` body is control-flow-closed: no `return`, enclosing `break`/`continue`, or `label`/`goto` may appear inside a `defer` body (preventing both exit-plan hijacking and multi-edge label collision).
  2. No `goto` crosses an owned-variable declaration or `defer` registration in any surviving scope.
  3. Every exit plan (`sc_exits_plan`) unwinds scopes strictly innermost-first in `(DEFER LIFO, DROP LIFO, ARENA)` order, so every `defer` and destructor runs while its enclosing arena is still live, and every `SC_EXIT_ARENA` matches an active entry on `lc->arena_region`.
- **`WF_arena` (Closed-chain region state):**
  At every reachable program point for every active region `R`, either `(base == 0 && off == 0 && cap == 0)` (drained by `arena reset`, `arena free`, or exit) or `Good(C)` holds with `16 <= off <= cap`, page-aligned non-wrapping chunk intervals disjoint from all other live regions and stack slots, and 8-byte-aligned header links `[0]=next, [8]=cap`.
- **`WF_barrier` (Optimizer & register-allocator barrier preservation):**
  1. Every reachable use in LIR has at least one definition (`defs > 0`), and dead-tail blocks after `return`/`break`/`continue`/`goto` are isolated into unreachable blocks rather than mixed with live blocks.
  2. Every `LIR_SYSCALL_MMAP`, `LIR_SYSCALL_MUNMAP`, `LIR_TRAP`, `LIR_LOAD`, `LIR_STORE`, `LIR_ALLOCA`, and `LIR_CALL*` carries `SC_OP_EFFECT` and omits `SC_OP_SPECULATE` (`src/backend/lir_op.c`), preventing `opt.c` DCE and `loop.c` LICM from dropping, reordering, or hoisting them across map/reset/free/trap or drop-flag boundaries.
  3. Promoted region slots (`base_slot`, `off_slot`, `cap_slot`) and 1-byte drop flags (`sc_lir_promote_stack`) require non-escape and must-initialization on all reaching paths, and receive `mutable_def = true` (def weight `2` in `cfg.c`) on every write outside an un-looped entry block, preventing unsound single-def folding or hoisting.
  4. `lir_trap_unless` emits a synthetic fallthrough `jmp ok_bb` after `LIR_TRAP`; this is conservative for must-init (`sc_check_stack_init`) and backward liveness (`ra_compute_liveness`), and every backend lowers `LIR_TRAP` as a non-returning trap (`ud2` / `brk #0`).
  5. `regalloc.c` treats `SC_OP_SYSCALL` as clobbering caller-saved registers (disabling caller-saved GPR allocation on x86-64 functions containing syscalls, and running `ra_across_call` on AArch64), and assigns static frame slots to every unpromoted `LIR_ALLOCA` so arenas inside loops never grow the stack frame.

## 3. Verification & Honest Boundary

> **Trust boundary:** `WF_exit`, `WF_arena`, and `WF_barrier` are checked by:
> - Source-rule & symbolic-guard validators (`check_validator_input --arena --cleanup --drop-flags --ownership`, `check_arena_x86` on both optimized and `--retain-bounds-checks` `arena_lifecycle` images).
> - Pass-by-pass in-process LIR observation (`observe_optimization_pass` + `observe_allocation`) and cross-backend execution + forced `RLIMIT_AS` OOM probes in [tests/arena_exit_wf_test.c](../../tests/arena_exit_wf_test.c) (`make arena-exit-wf-test`) across Backend A (Fil-C), native x86-64 (optimized & `--retain-bounds-checks`), and live `qemu-aarch64`.
>
> This is **not** a mechanized compiler proof (Coq/Lean/Isabelle) of all C23/Fil-C passes or target encoders. Physical hardware runs on non-Linux-x86-64 targets, `P07`, `P10`, full translation validation for arbitrary programs, and independent external review remain open under MSC-024.
