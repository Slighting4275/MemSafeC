# Preprocessor Structural Refactor and Unified Inductive Proof (`WF(PPState)`)

**Scope:** `src/front/pp.c` macro expansion after the monotonic-arena, pure-spelling, transactional-cache, and zero-interior-pointer refactor on branch `refactor/pp-wf-induction` (decision recorded in [ADR 0007](../adr/0007-pp-monotonic-state-and-bindgen-tcb.md)). Historical frozen GD35–GD44 records ([gd44/ledger.md](gd44/ledger.md), [gd35/obligations.tsv](gd35/obligations.tsv), [gd35/facts.tsv](gd35/facts.tsv), [gd35/cycle.tsv](gd35/cycle.tsv)) remain untouched.

## 1. Root Causes That Created the GD35–GD44 Mutual-Recursion Cycle

In the pre-refactor `src/front/pp.c`, five parent rows (`P03`, `P05`, `P06`, `P09`, `P12`) formed a 10-edge cycle because four concrete representation hazards coupled reading, writing, and recursive suspension:

1. **Impure `sc_pp_text` + unchecked `snprintf` (formerly `pp.c:290-303`)**: On fileless predefined integer macros (`SC_FILE_NONE`), `sc_pp_text` called `snprintf` without checking `< 0` before casting to `size_t` and called `sc_intern_n(pp->intern, ...)` inside a read path, mutating `pp->intern` between consecutive reads in `sc_pp_paste` and across passes in `sc_pp_stringize` (`P06 ↔ P12`, `03a`, `06a`, `12b.2`).
2. **Pre-refactor `generated_spelling` coupled to shared `ScInterner` & `malloc`/`free` scratch buffers**: Storing preprocessor-only spellings in `pp->intern` coupled `pp.c` to interner table growth and forced temporary heap buffers in `sc_pp_paste` and `sc_pp_stringize` (`05c`, `06b`, `12c`).
3. **Non-transactional `sc_pp_expand_arg` (formerly `pp.c:411-418`)**: Passed `&arg->expansion` directly as the recursive child output descriptor and set `arg->expanded = true` unconditionally even when `ok == false`, making poisoned partial caches representable and aliasing parent `args[]` across arbitrary recursion (`03a`, `03c`, `09a`, `09b`, `P03 ↔ P05`).
4. **Live interior pointers across calls**: `&tokens->data[used - 1]` passed into `sc_pp_paste`, raw `const ScPpToken *data` pointers into `raw->data`/`arg->expansion.data` held across `sc_pp_add_replacement`/`sc_pp_stringize`, and raw `const ScMacro *` pointers into reallocatable `pp->macros` (`03a`, `05b`, `05c`, `12b.1`, `12d`).

## 2. Structural Refactor Making Each Hazard Unrepresentable

- **Private monotonic chunked arena (`ScPpArena` inside `ScPpState`)**: Linked list of fixed-capacity chunks (minimum 4096 bytes), append-only, never `realloc`'d, never reset mid-run, freed only at `sc_preprocess_file` teardown. Holds all generated spellings (`ScPpSlice`), all `ScPpHide` nodes, and all copied macro bodies and parameter lists.
- **Strictly pure `sc_pp_text(const ScPpState *pp, ScPpToken token)`**: Zero allocations, zero mutations, zero `snprintf`, zero `sc_intern_n`. Predefined integer macros (`__SAFEC23__`, `__STDC_VERSION__`) eagerly format their base-10 spelling into `pp->pp_arena` inside `sc_pp_define_int` using a total pure `uint64_t` loop (`sc_pp_format_u64`).
- **Transactional cache publication (`sc_pp_expand_arg`)**: Expands into a fresh stack-local `ScPpTokens local = {}`. On failure, frees `local.data` and leaves `args[arg_idx]` untouched (`expanded == false`, `expansion == {nullptr, 0, 0}`). Commits `args[arg_idx].expansion = local; args[arg_idx].expanded = true;` only on `ok == true`.
- **Zero interior element pointers / macro pointers across calls**:
  - `sc_pp_finish_pastes` passes a local `ScPpToken pasted = {}` to `sc_pp_paste` and writes `tokens->data[used - 1] = pasted` only on success.
  - `sc_pp_expand`, `sc_pp_stringize`, and `sc_pp_substitute` pass `(const ScPpTokens *src, size_t start, size_t count)` or index `src->data[start + i]` by value.
  - Macro lookup returns `size_t` index (`SC_PP_NO_MACRO` when absent); `sc_pp_expand_macro`, `sc_pp_read_args`, `sc_pp_substitute`, and `sc_pp_macro_param` take `size_t macro_idx` instead of `const ScMacro *`.

## 3. Global Invariant `WF(PPState)` and Chunk Monotonicity

Let `committed(S)` denote the set of `(addr, len, bytes)` subintervals already allocated in `S.pp_arena` (where each chunk `c` satisfies `0 <= c.used <= c.cap` and its committed prefix is `[c.data, c.data + c.used)`).

**Monotonicity (`MONO(S, S')`):** Every transition `S -> S'` prior to `sc_preprocess_file` teardown satisfies `committed(S) ⊆ committed(S')` — no existing chunk in `S.pp_arena` is ever freed, moved, resized, or overwritten within its committed prefix.

**Well-Formedness (`WF(S)`):** Holds at every transition boundary during `sc_preprocess_file`:

1. **Arena & Hide-DAG integrity (`WF_arena`)**: `S.pp_arena` is a finite acyclic list of disjoint heap chunks with `0 <= c.used <= c.cap`. Every non-null `ScPpHide *h` reachable from any live `ScPpToken` resides in `committed(S)`, is immutable, and terminates in `nullptr` after finitely many steps within `committed(S)`.
2. **Token payload validity (`WF_tok(S, t)`)**: For every live `ScPpToken t` entering or produced by macro/include expansion (`sc_pp_expand_line`, `sc_pp_expand`, `sc_pp_include` — i.e., every token that can ever reach `sc_pp_text`; the non-macro fast-path passthrough wrapper at `pp.c:771` and the diagnostic-only `SC_TOK_EOF` fallback at `pp.c:809` never enter macro expansion or `sc_pp_text`):
   - If `t.token.kind != SC_TOK_EOF`, then either:
     - `t.generated.data != nullptr` and `[t.generated.data, t.generated.data + t.generated.len + 1) ⊆ committed(S)` (NUL-terminated at `+len`), **or**
     - `t.generated.data == nullptr` and `t.spelling.file_id` is registered in `S.srcmgr` with `off + len <= file->len` (where `off` and `len` combine `spelling_offset_hi`/`spelling.offset` and `spelling_len_hi`/`spelling.len`).
   - `t.hide` satisfies `WF_arena`.
   - Every `t.token.sym != SC_SYM_NONE` is a live `ScSymId` in `S.intern`.
3. **Macro table immutability (`WF_macros`)**: For every `0 <= k < S.macro_count`:
   - `m.body_len == 0` or `[m.body, m.body + m.body_len)` lies in `committed(S)`; `m.param_count == 0` or `[m.params, m.params + m.param_count)` lies in `committed(S)`.
   - Either `m.builtin_spelling.data != nullptr` (slice in `committed(S)`, NUL-terminated) or every token in `m.body` has a valid in-bounds span in `S.srcmgr`.
   - During `sc_pp_expand` and all callees, `S.macros[0..S.macro_count)` is never modified.
4. **Transactional argument cache & slice bounds (`WF_args`)**: In every active `sc_pp_expand_macro` frame after `sc_pp_read_args` returns `true`:
   - `raw` is frozen and every `raw.data[0..raw.len)` satisfies `WF_tok(S, ·)`.
   - For every `0 <= p < param_count + variadic`: `args[p].start + args[p].count <= raw.len`.
   - Either `!args[p].expanded && args[p].expansion == {nullptr, 0, 0}`, **or** `args[p].expanded` and `args[p].expansion` is a completely expanded, disjoint `ScPpTokens` whose elements all satisfy `WF_tok(S, ·)`.
5. **Disjoint vectors & zero live interior pointers (`WF_vecs`)**: Every live `ScPpTokens` (`input`, `raw`, `body`, `optional`, `local`, committed `args[p].expansion`, `source`, `expanded`) owns a distinct heap buffer (or `{nullptr, 0, 0}`) with `len <= cap`, all `[0..len)` initialized and satisfying `WF_tok(S, ·)`. No live element pointer into any reallocatable vector is retained across a mutating call.

## 4. Primitive Transition Preservation (Inductive Step)

Because every transition satisfies `MONO(S, S')`, any `WF_tok(S, t)` payload backed by `committed(S)` or immutable `S.srcmgr` file buffers is **automatically preserved** in `S'` without re-proving per-caller frames.

| Transition | Code location | Preserves `MONO`? | Preserves `WF`? |
| --- | --- | --- | --- |
| `lex` | `sc_lex_file` + `sc_pp_expand_line` / `sc_pp_include` | Yes (`pp_arena` untouched) | Yes: `sc_lex_file` emits spans in-bounds of registered `file_id`, `generated == {nullptr,0}`, `hide == nullptr`; wrapped by value into fresh `source`/`expanded`. |
| `decimal_fmt` | `sc_pp_format_u64` in `sc_pp_define_int` | Yes (bumps `pp_arena` by `len+1`, `1 <= len <= 20`) | Yes: pure `uint64_t` division/modulo writes exact digits + NUL into `committed(S')`; sets `builtin_spelling` before publishing macro. |
| `define / undef` | `sc_pp_define`, `sc_pp_parse_define`, `sc_pp_undef` | Yes (copies `body` and allocates `params` in `pp_arena`) | Yes: establishes `WF_macros` with checked `macro_cap` doubling (`pp.c:152`) and arena-backed `body`/`params`; statically unreachable from `sc_pp_expand` and all callees (`#include` finishes expansion before recursing into `sc_pp_process_file`), so `pp->macros` is immutable while any `macro_idx` is live. |
| `text` | `sc_pp_text(const ScPpState *, ScPpToken)` | Trivial (`S' = S`, read-only) | Trivial: under `WF_tok`, returns either committed `pp_arena` slice or in-bounds `srcmgr` slice; zero allocation, zero mutation. |
| `intern` | `sc_intern_n` (only for language `ScToken.sym`) | Yes (`pp_arena` untouched) | Yes: `pp->intern` uses the caller's `ScArena`, disjoint from `pp->pp_arena` and all `ScPpTokens`; preserves prior `ScSymId`s and never moves `pp->pp_arena` chunks or `srcmgr` file buffers. |
| `hide` | `sc_pp_hide`, `sc_pp_intersect`, `sc_pp_union` | Yes (allocates new `ScPpHide` in `pp_arena`) | Yes: prepends immutable node pointing to existing acyclic `WF_arena` tail; never mutates existing nodes. |
| `paste` | `sc_pp_paste` + `sc_pp_finish_pastes` | Yes (allocates `total+1` bytes in `pp_arena`; `hide` nodes in `pp_arena`) | Yes: reads `first`, `second` via pure `sc_pp_text`; bounds check `total <= SC_PP_MAX_GENERATED_SPELLING`; copies into fresh `pp_arena` slice (prior chunks do not move); temporary `ScSourceManager` and `ScTokenVec` are destroyed on every exit; on `ok \|\| pp_number`, `ScToken` is copied by value, `generated = {text, total}` lives in `committed(S')`, and stack-local `pasted` is assigned to `tokens->data[used - 1]`. On failure (`false`), `tokens->data[used - 1]` stays untouched while the already-committed `total + 1` bytes in `pp->pp_arena` (and any `sc_lex_file` internings in `pp->intern`) remain live until teardown, preserving `MONO` and `WF`. |
| `stringify` | `sc_pp_stringize` | Yes (allocates `value` and `spelling` in `pp_arena`) | Yes: two pure `sc_pp_text` passes over immutable slice `(src, start, count)`; checked `size <= SC_PP_MAX_GENERATED_SPELLING`; `value` and `spelling` NUL-terminated in `committed(S')`; `marker.sym` interned once; `generated = {spelling, spelled}` lives in `committed(S')`. |
| `read_args` | `sc_pp_read_args` | Yes (`pp_arena` untouched) | Yes: pops `input` by value, pushes to disjoint `raw`, updates `args[index].start = raw->len` on split and `++args[index].count` on push, preserving `start + count <= raw.len` and `WF_tok`. |
| `expand_arg` | `sc_pp_expand_arg` | Yes (by IH on child `sc_pp_expand`) | Yes: expands into fresh disjoint `local`; on `false`, `free(local.data)` leaves `args[arg_idx]` untouched (`!expanded`, empty); on `true`, transfers `local` into `args[arg_idx].expansion` and sets `expanded = true`. |
| `substitute` / `schedule` | `sc_pp_substitute`, `sc_pp_expand_macro` | Yes (by IH on `expand_arg`, `substitute`, `paste`, `stringify`, `hide`) | Yes: indexes `pp->macros[macro_idx].body` (in `committed(S)`), indexes `raw` or committed `args[p].expansion` without storing interior element pointers across pushes, writes to disjoint `body`/`optional`, compacts non-EOF tokens, updates hides in `pp_arena`, pushes survivors in reverse onto `input` by value. |
| `expand_step` | `sc_pp_expand` | Yes (induction on step count & recursion depth) | Yes: each loop iteration either emits a `WF_tok` item to disjoint `out` or invokes `sc_pp_expand_macro` (which preserves `WF` & `MONO` by strong induction on call depth / `expansion_work`), freeing local `input` on exit. Arbitrary nesting depth follows by induction — no macro-family enumeration is needed. |
| `cleanup` | Frame teardown & `sc_preprocess_file` exit | N/A at teardown | Yes: frame exits free only their own disjoint `ScPpTokens` and `args[]`; `sc_preprocess_file` destroys `pp.pp_arena` and `pp.macros` only after `sc_pp_process_file` returns, when zero `ScPpToken`s remain live and `out_tokens` holds only pointer-free `ScToken` values. |

## 5. Bindgen TCB Separation

`src/tools/bindgen.c` (`safec23 bindgen`, dispatched at `src/main.c:117`) emits human-reviewed draft `__unsafe extern` FFI declarations. It never executes semantic analysis, borrow/region checking, MIR lowering, C23 emission, or native codegen, and checked builds reject `__unsafe` (`MSC-022`). Therefore `bindgen.c` (`P08`, `P11`, and bindgen's `P10` parse call) is separated from the release-blocking MSC-024 generated-binary TCB. `src/front/pp.c` remains inside the compiler frontend TCB via `src/driver/frontend.c:33`.

## 6. Honest Premise Ledger (Before vs. After)

> **Trust boundary:** The discharges below are **written structural induction proofs** backed by a fast Fil-C invariant/stress test harness ([tests/pp_wf_test.c](../../tests/pp_wf_test.c)). They are **not** mechanized theorem-prover proofs (Coq/Lean/Isabelle), and they continue to trust C23 semantics, the pinned Fil-C compiler/runtime/allocator, `sc_lex_file`, `ScSourceManager`, `ScInterner`, and written-to-C correspondence.

### Parent Rows (`P01`–`P12`)

| Row | GD44 Status | Status After Refactor + `WF(PPState)` Induction | Honest Accounting |
| --- | --- | --- | --- |
| `P01` | Retained | **Retained** | Unchanged (root lexical first window). |
| `P02` | Retained | **Retained** | Unchanged (named direct/transitive write projection). |
| `P03` | Open (cycle) | **Discharged (written induction)** | All three subdivisions (`03a`, `03b`, `03c`) discharged; cycle edges `P03 ↔ P05`, `P03 → P09` eliminated. |
| `P04` | Retained | **Retained (strengthened)** | Transactional `sc_pp_expand_arg` eliminates failed-cache publication entirely. |
| `P05` | Open (cycle) | **Discharged for macro expansion (written induction)** | `05a`, `05b`, and expansion-scope `05c` discharged by disjoint frame containers + monotonic `ScPpArena` + zero interior pointers. Non-expansion directive-loop roots remain under `P07`. |
| `P06` | Open (cycle) | **Discharged (written induction)** | `P06 ↔ P12` cycle is **broken**: `sc_pp_text` is pure and `pp.c` no longer interns generated spellings. `06a` (including `301-302` decimal formatting) is discharged above; `06b` (`src/common/intern.c` table/rehash/publication soundness for language `ScToken.sym`) is discharged in [intern-wf-induction.md](intern-wf-induction.md). |
| `P07` | Open | **Open** | Whole `sc_pp_process_file` directive loop (`#include`, `#embed`, `#if`/`#elif` integer expression evaluator, `#define`/`#undef`) is outside macro expansion and remains open. |
| `P08` | Open | **Separated out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` type emission cannot affect compiled binaries; no longer blocks MSC-024, still unproved as a standalone tool. |
| `P09` | Open (cycle) | **Discharged (written induction)** | `09a` holds trivially by transactional cache construction; `09b` holds for all variadic, `__VA_OPT__`, repeated, skipped, and failed families by induction on `WF(PPState)`. |
| `P10` | Open | **Open (frontend TCB); bindgen call separated** | `src/front/parse.c` cursor and AST append remain open in the compiler frontend TCB; bindgen's call to `sc_parse` is out of the binary TCB. |
| `P11` | Open | **Separated out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` I/O and teardown cannot affect compiled binaries; preprocessor teardown itself is discharged by `WF(PPState)` `cleanup`. |
| `P12` | Open (cycle) | **Discharged conditional on `lex`/`srcmgr`/`intern` contracts (written induction)** | `12a`, `12b.1`–`12b.5`, `12c`, `12d` all follow from `WF(PPState)` + `MONO`; all cyclic edges with `P03`, `P05`, `P06`, `P09` are broken. |

### Subdivision Summary (`03a`–`12d`)

| Subdivision | GD44 Status | Post-Refactor Status | Notes |
| --- | --- | --- | --- |
| `03a` | Open | **Discharged (written)** | Pure `sc_pp_text`, frozen `raw`, monotonic `ScPpArena`, zero interior pointers. |
| `03b` | Written (GD44) | **Discharged (written, simplified)** | Disjoint frame vectors + monotonic `ScPpArena` + transactional `local` child expansion. |
| `03c` | Written (GD44) | **Discharged (written, simplified)** | Disjoint child `out`; failed child discarded locally in `sc_pp_expand_arg`. |
| `05a` | Scoped | **Discharged (written)** | Caller `input` descriptor is never aliased or freed by callee. |
| `05b` | Open | **Discharged (written)** | Vector edits use by-value push/pop with zero retained interior element pointers. |
| `05c` | Open | **Discharged for macro expansion; directive-loop roots open (`P07`)** | All macro-expansion containers are frame-local and disjoint; arena allocations live until teardown. |
| `06a` | Open | **Discharged (written)** | `pp.c:301-302` `snprintf` removed; pure `sc_pp_format_u64` + pure `sc_pp_text` + monotonic `ScPpArena`. |
| `06b` | Open | **Discharged (written)** | Hardened `src/common/intern.c` + `WF(ScInterner)` induction in [intern-wf-induction.md](intern-wf-induction.md) (`make intern-wf-test`). |
| `07a` | Open | **Open** | Directive loop (`#include`, `#embed`, `#if`, `#define`/`#undef`) remains open. |
| `08a` | Open | **Out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` type emission. |
| `09a` | Scoped | **Discharged by construction (written)** | Failed `sc_pp_expand_arg` never sets `expanded = true` or writes `arg->expansion`. |
| `09b` | Open | **Discharged (written)** | Holds for arbitrary variadic/`__VA_OPT__`/repeated/skipped/failed families by induction on `WF(PPState)`. |
| `10a` | Open | **Open (frontend TCB)** | `src/front/parse.c` cursor/append. |
| `11a` | Open | **Out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` teardown/I/O (`pp.c` teardown discharged). |
| `12a` | Scoped | **Discharged (written)** | Compacting fold preserves order and initialized prefix. |
| `12b` (`.1`–`.5`) | `.1/.3/.4` written; `.2/.5` open | **Discharged (written, all 5 components)** | `.1` via local `pasted`, `.2` via pure `sc_pp_text` + monotonic arena, `.3/.4/.5` via unified `WF(PPState)`. |
| `12c` | Open | **Discharged (written, conditional on `sc_lex_file`/`ScSourceManager`/`ScInterner`)** | Temporary paste scanner never escapes; `generated` slice and `hide` chain live in `pp->pp_arena`. |
| `12d` | Open | **Discharged (written)** | Scheduled survivors carry committed `pp_arena` slices/hides or immutable `srcmgr` spans. |

### Remaining Release-Blocking MSC-024 Obligations

Separating `bindgen.c` and collapsing the macro-expansion cycle does **not** close MSC-024 as a whole. The following remain open:
- `P07` (`sc_pp_process_file` directive loop) and `P10` (`src/front/parse.c`). (`06b` / `P06` is now discharged in [intern-wf-induction.md](intern-wf-induction.md).)
- All non-preprocessor MSC-024 runtime/backend obligations (runtime allocation/mapping failures, native arena/lowering refinement, physical target execution on Linux AArch64 / Windows / macOS, and independent external review).
- Mechanized verification (all preprocessor discharges above are written inductions + fast Fil-C runtime checks).
