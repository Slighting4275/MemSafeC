# Preprocessor Structural Refactor and Unified Inductive Proof (`WF(PPState)`)

**Scope:** Macro expansion and the directive loop: `src/front/pp_expand.sc` with `src/front/pp_expand_host.c`, and `src/front/pp.c`. The representation was first changed on branch `refactor/pp-wf-induction` (decision recorded in [ADR 0007](../adr/0007-pp-monotonic-state-and-bindgen-tcb.md)). Stage 9b then moved expansion to Safe C23 ([assessment](../SELF_HOSTING_ASSESSMENT.md#stage-9b-macro-expansion)). Historical frozen GD35–GD44 records ([gd44/ledger.md](gd44/ledger.md), [gd35/obligations.tsv](gd35/obligations.tsv), [gd35/facts.tsv](gd35/facts.tsv), [gd35/cycle.tsv](gd35/cycle.tsv)) remain untouched.

## 1. Root Causes That Created the GD35–GD44 Mutual-Recursion Cycle

In the pre-refactor `src/front/pp.c`, five parent rows (`P03`, `P05`, `P06`, `P09`, `P12`) formed a 10-edge cycle because four concrete representation hazards coupled reading, writing, and recursive suspension:

1. **Impure `sc_pp_text` + unchecked `snprintf` (formerly `pp.c:290-303`)**: On fileless predefined integer macros (`SC_FILE_NONE`), `sc_pp_text` called `snprintf` without checking `< 0` before casting to `size_t` and called `sc_intern_n(pp->intern, ...)` inside a read path, mutating `pp->intern` between consecutive reads in `sc_pp_paste` and across passes in `sc_pp_stringize` (`P06 ↔ P12`, `03a`, `06a`, `12b.2`).
2. **Pre-refactor `generated_spelling` coupled to shared `ScInterner` & `malloc`/`free` scratch buffers**: Storing preprocessor-only spellings in `pp->intern` coupled `pp.c` to interner table growth and forced temporary heap buffers in `sc_pp_paste` and `sc_pp_stringize` (`05c`, `06b`, `12c`).
3. **Non-transactional `sc_pp_expand_arg` (formerly `pp.c:411-418`)**: Passed `&arg->expansion` directly as the recursive child output descriptor and set `arg->expanded = true` unconditionally even when `ok == false`, making poisoned partial caches representable and aliasing parent `args[]` across arbitrary recursion (`03a`, `03c`, `09a`, `09b`, `P03 ↔ P05`).
4. **Live interior pointers across calls**: `&tokens->data[used - 1]` passed into `sc_pp_paste`, raw `const ScPpToken *data` pointers into `raw->data`/`arg->expansion.data` held across `sc_pp_add_replacement`/`sc_pp_stringize`, and raw `const ScMacro *` pointers into reallocatable `pp->macros` (`03a`, `05b`, `05c`, `12b.1`, `12d`).

## 2. The Shipped Expander and the Hazards It Cannot Have

Since Stage 9b the table of macros and their expansion are the Safe C23 module `src/front/pp_expand.sc`, behind `src/front/pp_expand.h`. `src/front/pp_expand_host.c` is the C side: it keeps the caller's tokens and the arrays the module works in, spells what `#` and `##` make, and reports errors. `pp.c` reads directives and passes lines. Stage 0 links the C code that was in `pp.c`, now `src/front/pp_expand.c`, and `make selfhost-wf-test` compares the two. Sections 2 to 4 are about the shipped pair.

- **No recursion.** A list being expanded is a `PmFrame`. An argument that has to be expanded suspends its list in `frames` (`expand_argument`), and the end of the argument's list resumes it (`end_list`). Nothing of a suspended list is on the C stack, so there is no parent state that a child could reach through a pointer.
- **Indices for everything.** A `PmToken` has the numbers of the caller's tokens for its value (`what`) and its place (`where`), and of a hide-set node (`hide`, 0 for none). Macros, parameters, arguments and frames are found by index too. No pointer into an array is kept, so an array may move whenever it grows. Every access has a bounds check, and one that fails traps.
- **Stop and ask.** The module cannot call C. Where it needs a longer array (`PM_GROW`), a joined token (`PM_PASTE`) or a string (`PM_STRING`), `sc_pp_expand_core_run` returns that status with the request in `PmRun`, and the C side answers and calls again. All state is in `PmRun` and the arrays, and `now.phase` says where to go on. `PM_GROW` is returned before the token at hand is touched, and how far the step got is in the frame, so calling again goes on from there.
- **An argument has its expansion only when it is complete.** `end_list` is the one place that sets `expanded`. After an error the module is not called again, so the argument that it was in stays without.
- **A pure `sc_pp_text`.** It takes the source manager and a token, both `const`, and returns the generated spelling or a piece of the source. `sc_pp_define_int` writes the digits when the macro is defined.
- **Spellings do not move.** What `#`, `##` and `sc_pp_define_int` spell is in a `ScArena` of the expander, which only grows and is freed with it.

## 3. Global Invariant `WF(PPState)` and Monotonicity

Let $S$ be an expander between two steps of the module, with the arrays of `PmTables`, the state `PmRun`, and the caller's `items`.

**Monotonicity (`MONO(S, S')`)** for every step, answer and definition:

- No byte in the `text` arena changes or moves until `sc_pp_expander_free`.
- `items[..tables.tokens.len]`, the tokens of the macros' definitions, is only added to, by `sc_pp_define`. The rest of `items` belongs to the current line and is only added to until the line is done.
- During an expansion, `hides[1..hide_count]` is only added to and no node in it changes. The next line starts again from 1. Its tokens have the set 0 at first, and none of an earlier line are left in the arrays that count.
- `macros`, `tokens` and `params` are `const` to the module's expansion. Only `sc_pp_define` and `sc_pp_undef` change them, and `pp.c` calls those between lines.
- An array never becomes shorter, and one that grows keeps what it holds.

**Well-formedness (`WF(S)`)** holds each time the module stops, and before each step:

1. **Hide sets (`WF_hide`)**: a set is 0 or an index below `hide_count`. The `next` of a node is below the node itself, so every list ends. `length` is the number of nodes in it. A set names no macro twice, because a name is added only if it is not hidden, so `length` is at most the number of macros and does not wrap.
2. **Tokens (`WF_tok`)**: for every token in `input[..input_len]`, `work[..work_len]`, `body[..body_len]` and the frames, `what` and `where` are below `item_count` and `hide` satisfies `WF_hide`. An item has either a generated spelling in the arena with a NUL after it, or a span in a file of the source manager. A `PM_EOF` token stands for an empty argument and its spelling is never asked for.
3. **Macros (`WF_macros`)**: the parameters and tokens of each entry of `macros` are in `params` and `tokens`. No two entries have the same name.
4. **Frames (`WF_frames`)**: `frames[..depth]` and `now`, in that order, have `input`, `output`, `arguments` and `body` that never decrease. Each list is above those suspended under it, and `depth <= max_depth`. Each suspended frame is in the phase `PM_SUBSTITUTE` and waits for `args[arguments + argument]`, which is not `expanded`.
5. **Arguments (`WF_args`)**: the tokens of each argument of a call are `work[first..first + count]`. If `expanded`, its expansion is `work[expansion..expansion + expansion_count]`, which is above all raw arguments of that call. Neither changes while the call is under way, because the call only adds to `work` above them.
6. **What was written (`WF_init`)**: every element below `input_len`, `work_len`, `body_len`, `hide_count`, `arg_count` and `depth` was written before it is read.
7. **Limits (`WF_limits`)**: the work done is at most `SC_PP_MAX_EXPANSION_WORK` and `generated_total` at most `SC_PP_MAX_GENERATED_TOTAL`, so what is left of each does not wrap. `generated_total` starts at 0, and only `generate` changes it, after it has compared the new bytes with what is left.

## 4. Preservation (Inductive Step)

A token refers to items, nodes and spellings by number or by an address that does not move. By `MONO` a token that is well-formed stays so, whatever is added later. What is left to show for each step is that the tokens and frames it makes are well-formed.

| Transition | Code | Why `WF` and `MONO` hold |
| --- | --- | --- |
| Start of a line | `sc_pp_expand_line` | The items after the macros' tokens are dropped, and the line's tokens take their place, with their source spans. `input` gets them in reverse with `hide` 0. `PmRun` is otherwise empty. |
| Define, undefine | `define` in the host, `sc_pp_expand_core_define`, `sc_pp_expand_core_undef` | Parameters and tokens are added before the entry that refers to them. The entry replaces the one with its name or goes to the end, where the C side made room. Removing moves the last entry into the gap. An expansion never calls these: `pp.c` finishes a line first, also that of an `#include`. |
| `scan` | `PM_SCAN` | Moves the top of `input` to `work`, or starts a call. A name that its own hide set has, or a function-like name without a `(` in the same list, is an ordinary token. |
| `start_call` | | Room for the arguments first, then the charge, then the entries of `args`, all empty and not `expanded`. |
| `read_arguments` | `PM_ARGUMENTS` | Moves tokens from `input` to `work` one by one. A comma sets the `first` of the next argument to `work_len`. A list that ends first is an error, and never reads what a suspended list has below it. |
| `expand_argument` | | Compares `depth` with `max_depth`, saves `now` in `frames`, and copies the raw argument to the top of `input`. It fits, because the argument was in `input` before the call was read. The new frame starts at the top of `input` and `work`. |
| `end_list` | | The list's tokens are `work[output..work_len]`. The frame below resumes in `PM_SUBSTITUTE`, at the same token, and its argument gets the expansion and `expanded` in one step. |
| `substitute` | `PM_SUBSTITUTE` | Copies tokens of the macro and of arguments to `body` by value. Each copy is charged first. The tokens of a `__VA_OPT__` are copied and joined on their own, above `optional_part`, while the outer position is kept in the frame. |
| `ask_string`, `take_string` | `PM_STRING`, `stringize` in the host, `PM_SPELLED` | The host reads the tokens the request names, measures them, and refuses more than `SC_PP_MAX_GENERATED_SPELLING`, or more than is left of `SC_PP_MAX_GENERATED_TOTAL`. It writes to new arena bytes and adds one item. The module takes `what`, `kind` and `name` from the answer and sets the rest itself. |
| `join`, `take_paste` | `PM_JOIN`, `PM_PASTE`, `paste` in the host, `PM_JOINED` | `kept <= read`, so the tokens that stay are written over ones already read. An empty side needs no answer. Else the host checks the length against the same two limits, writes the text to new arena bytes, lexes it with a source manager of its own, destroyed on every path, and adds one item, or fails. The hide set is the intersection, made of new nodes. |
| `find_hide` | `PM_HIDE` | Asks for room for the whole intersection and one more, so no node is written before there is room for all. |
| `rescan` | `PM_RESCAN` | Compacts `body` in place, with `kept <= read`, and puts it on `input` in reverse. A token with a set of its own gets the union of it and the call's. The last union is used again for the next token with the same set, which is right because nodes never change. A token without a set gets the call's, and does not touch the last union. `work`, `args` and `body` go back to where the call started. |
| An array grows | `PM_GROW`, `grow_pool` | `realloc` keeps the elements. No pointer into the array is held on either side of the call. |
| An error | `answer` | The host reports it and does not call again. The caller's list is not touched. The generated text stays until the end, and the work done stays counted. |
| The end of a line | `PM_DONE` | `work[..work_len]` becomes `ScPpToken` values, with the item of `what`, the span of `where` and the space before it. They hold pointers only to the arena. |
| The end | `sc_pp_expander_free` | Called after `sc_pp_process_file` returned. `out_tokens` has `ScToken` values without pointers. |

**Termination.** Every call and every token copied to `body` takes one from `work_left`, which starts as what `SC_PP_MAX_EXPANSION_WORK` has left and never goes up. Between two charges each step shortens `input`, or moves `next` or `read` towards an end that is fixed, or changes the phase or the depth, and only a call can start those again. Only charged tokens go back to `input`, and an argument put there was taken out of it before. So the module stops after finitely many steps. It asks for an array finitely often, because each request is for more than there is, and what it needs is bounded by the line and the work.

**What is tested.** `tests/pp_wf_test.c` links the shipped objects and looks at the arrays each time the module stops (`sc_pp_expander_watch` in `src/front/pp_expand_host.h`): `WF_hide`, `WF_tok`, `WF_frames`, `WF_args` and both kinds of monotonicity. It also runs into errors inside arguments, nests to the depth limit and past it, and bounds the number of hide-set nodes of a chain. `tests/selfhost/pp_expand_harness.sc` gives the module arrays exactly as long as it asked for, so a request that is too small traps.

## 5. Directive Loop Well-Foundedness and Termination (`P07` / `07a`)

`sc_pp_process_file` and its modular directive dispatcher `sc_pp_process_directive` close the acyclic directive-loop obligation **`P07`** (`07a`) under the same written structural induction boundary:

- **Lexicographic Termination Measure**:
  $$\mu_{\text{P07}}(S, \text{raw}, i) = \bigl(\text{SC\_PP\_MAX\_INCLUDE\_DEPTH} - S.\text{include\_depth},\; \text{raw.len} - i\bigr) \in \mathbb{N} \times \mathbb{N}$$
  - Entry checks `pp->include_depth >= SC_PP_MAX_INCLUDE_DEPTH` (64) and fails immediately with `SC0020` before lexing or recursing.
  - Every outer loop iteration strictly advances `i` (`i > step_start`, enforced defensively at loop tail): directive lines consume the leading `#` and all tokens until the next `at_bol` or `SC_TOK_EOF`; non-directive spans consume at least one token up to the next `at_bol` `#` or `SC_TOK_EOF`.
  - Recursive `#include` increments `pp->include_depth` before calling `sc_pp_process_file` and decrements it unconditionally on return, strictly reducing the first component of $\mu_{\text{P07}}$.
- **Typed Conditional Stack (`ScPpCondStack`)**:
  - Depth is bounded by `SC_PP_MAX_IF_DEPTH` (64; overflow emits `SC0021`).
  - Each frame records `(active, taken, else_seen)`: stray `#elif`/`#elifdef`/`#elifndef`/`#else` (`depth == 0`) or any of them after `#else` (`else_seen == true`) emits `SC0022`; stray `#endif` (`depth == 0`) emits `SC0023`; trailing tokens after `#else`/`#endif` emit `SC0029`; non-zero `depth` at EOF emits `SC0026`.
  - Inactive branches skip non-conditional directives cleanly without changing the macros or `out`.
- **Zero Silent Truncation & Complete Directive Validation**:
  - `sc_pp_join_path` replaces `snprintf` in `sc_pp_resolve_include` using `ckd_add` length checks, rejecting empty paths and those of 4096 bytes or more without truncation.
  - Evaluated `#ifdef`/`#ifndef`/`#elifdef`/`#elifndef` and `#undef` require exactly one identifier/keyword argument (`SC0029` otherwise).
  - `#define` and `#undef` refuse the names `defined`, `__VA_ARGS__` and `__VA_OPT__` (`SC0029`).
  - `#define` passes a function-like macro to the expander only if `sc_pp_check_body` accepts its tokens: each `#` stands before a parameter, `__VA_ARGS__` or `__VA_OPT__`, and each `__VA_OPT__` has its parentheses, no other `__VA_OPT__` in them and no `##` at either end (`SC0029` otherwise). The loop goes once over the body. The search for a `)` starts only outside the last `__VA_OPT__`, so it reads each token at most once.
  - `#line` validates macro-expanded positive decimal line numbers and optional filename strings (`SC0029` on malformed input); `#pragma` is explicitly recognized as a no-op; `#error` and unknown active directives fail deterministically with `SC0029`.
  - `#include` joins the tokens of `<name>` and takes what is between a leading `<` and the only `>`, at the end, so it does not matter which tokens those are part of. It rejects empty `""`/`<>` (`SC0024`) and avoids duplicate diagnostics after failed macro expansion; `#embed` rejects empty paths (`SC0027`) and bounds output bytes by `SC_PP_MAX_EMBED_BYTES` (`SC0030`).
  - `sc_pp_eval_if_expr` is bounded by `SC_PP_MAX_EXPANSION_WORK`, and `sc_pp_eval_tokens` by the depth limit and one check of the stack; `sc_tokvec_destroy(&raw)` runs on every exit path.
- **Verification**: Extended [tests/pp_wf_test.c](../../tests/pp_wf_test.c) (`make pp-wf-test`) exercises exact include-depth 64 vs 65 (`SC0020`), `sc_pp_join_path` overflow/empty guards, exact `#if` depth 64 vs 65 (`SC0021`), `#else`/`#elif`/`#endif` state-machine rejections (`SC0022`/`SC0023`/`SC0026`/`SC0029`), `#line` (literal & macro-expanded), `#error`/unknown directives, inactive-branch skipping, CRLF (`\r\n`) directives, and EOF-without-newline boundaries.

## 6. Bindgen TCB Separation

`src/tools/bindgen.c` (`safec23 bindgen`, dispatched at `src/main.c:117`) emits human-reviewed draft `__unsafe extern` FFI declarations. It never executes semantic analysis, borrow/region checking, MIR lowering, C23 emission, or native codegen, and checked builds reject `__unsafe` (`MSC-022`). Therefore `bindgen.c` (`P08`, `P11`, and bindgen's `P10` parse call) is separated from the release-blocking MSC-024 generated-binary TCB. `src/front/pp.c` remains inside the compiler frontend TCB via `src/driver/frontend.c:33`.

## 7. Honest Premise Ledger (Before vs. After)

> **Trust boundary:** The discharges below are **written structural induction proofs** backed by fast Fil-C invariant/stress test harnesses ([tests/pp_wf_test.c](../../tests/pp_wf_test.c), [tests/parse_wf_test.c](../../tests/parse_wf_test.c), [tests/intern_wf_test.c](../../tests/intern_wf_test.c)). They are **not** mechanized theorem-prover proofs (Coq/Lean/Isabelle), and they continue to trust C23 semantics, the pinned Fil-C compiler/runtime/allocator, `sc_lex_file`, `ScSourceManager`, `ScInterner`, and written-to-C correspondence.

The rows below were closed for the C expander, and name its functions and `ScPpArena`. That code is `src/front/pp_expand.c`, which only stage 0 links. For the shipped expander the same rows follow from sections 2 to 4: `expand_argument` and `end_list` for `sc_pp_expand_arg`, `join` and `take_paste` for `sc_pp_finish_pastes`, the module's arrays for the token vectors, and the `text` arena and `hides` for `ScPpArena`.

### Parent Rows (`P01`–`P12`)

| Row | GD44 Status | Status After Refactor + Frontend `WF` Inductions | Honest Accounting |
| --- | --- | --- | --- |
| `P01` | Retained | **Retained** | Unchanged (root lexical first window). |
| `P02` | Retained | **Retained** | Unchanged (named direct/transitive write projection). |
| `P03` | Open (cycle) | **Discharged (written induction)** | All three subdivisions (`03a`, `03b`, `03c`) discharged; cycle edges `P03 ↔ P05`, `P03 → P09` eliminated. |
| `P04` | Retained | **Retained (strengthened)** | Transactional `sc_pp_expand_arg` eliminates failed-cache publication entirely. |
| `P05` | Open (cycle) | **Discharged (written induction)** | `05a`, `05b`, and `05c` discharged across both macro expansion and the `sc_pp_process_file` directive loop (`P07`). |
| `P06` | Open (cycle) | **Discharged (written induction)** | `P06 ↔ P12` cycle is **broken**: `sc_pp_text` is pure and `pp.c` no longer interns generated spellings. `06a` (including `301-302` decimal formatting) is discharged above; `06b` (`src/common/intern.c` table/rehash/publication soundness for language `ScToken.sym`) is discharged in [intern-wf-induction.md](intern-wf-induction.md). |
| `P07` | Open | **Discharged (written induction)** | `sc_pp_process_file` and `sc_pp_process_directive` discharged via lexicographic measure `(SC_PP_MAX_INCLUDE_DEPTH - include_depth, raw.len - i)`, typed `ScPpCondStack`, checked `sc_pp_join_path`, and complete directive validation (`make pp-wf-test`). |
| `P08` | Open | **Separated out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` type emission cannot affect compiled binaries; no longer blocks MSC-024, still unproved as a standalone tool. |
| `P09` | Open (cycle) | **Discharged (written induction)** | `09a` holds trivially by transactional cache construction; `09b` holds for all variadic, `__VA_OPT__`, repeated, skipped, and failed families by induction on `WF(PPState)`. |
| `P10` | Open | **Discharged (written induction); bindgen call separated** | `src/front/parse.c` (`10a`) discharged in [parse-wf-induction.md](parse-wf-induction.md) via `WF(Parser)`, cursor/sentinel guards, recursion depth budgets across all cycles, `ckd_mul` scratch growth, enum overflow guards, and transactional `out_tu` (`make parse-wf-test`). Bindgen's call to `sc_parse` stays out of the binary TCB. |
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
| `05c` | Open | **Discharged (written)** | All macro-expansion and directive-loop containers are frame-local and disjoint; arena allocations live until teardown. |
| `06a` | Open | **Discharged (written)** | `pp.c:301-302` `snprintf` removed; pure `sc_pp_format_u64` + pure `sc_pp_text` + monotonic `ScPpArena`. |
| `06b` | Open | **Discharged (written)** | Hardened `src/common/intern.c` + `WF(ScInterner)` induction in [intern-wf-induction.md](intern-wf-induction.md) (`make intern-wf-test`). |
| `07a` | Open | **Discharged (written)** | `sc_pp_process_file` directive/include loop (`#include`, `#embed`, `#if`/`#elif`/`#else`/`#endif`, `#define`/`#undef`, `#line`, `#pragma`, `#error`), verified by `make pp-wf-test`. |
| `08a` | Open | **Out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` type emission. |
| `09a` | Scoped | **Discharged by construction (written)** | Failed `sc_pp_expand_arg` never sets `expanded = true` or writes `arg->expansion`. |
| `09b` | Open | **Discharged (written)** | Holds for arbitrary variadic/`__VA_OPT__`/repeated/skipped/failed families by induction on `WF(PPState)`. |
| `10a` | Open | **Discharged (written)** | `src/front/parse.c` cursor, recursion budgets, scratch growth, and transactional `out_tu` in [parse-wf-induction.md](parse-wf-induction.md) (`make parse-wf-test`). |
| `11a` | Open | **Out of MSC-024 binary TCB (tool-only, open)** | `bindgen.c` teardown/I/O (`pp.c` teardown discharged). |
| `12a` | Scoped | **Discharged (written)** | Compacting fold preserves order and initialized prefix. |
| `12b` (`.1`–`.5`) | `.1/.3/.4` written; `.2/.5` open | **Discharged (written, all 5 components)** | `.1` via local `pasted`, `.2` via pure `sc_pp_text` + monotonic arena, `.3/.4/.5` via unified `WF(PPState)`. |
| `12c` | Open | **Discharged (written, conditional on `sc_lex_file`/`ScSourceManager`/`ScInterner`)** | Temporary paste scanner never escapes; `generated` slice and `hide` chain live in `pp->pp_arena`. |
| `12d` | Open | **Discharged (written)** | Scheduled survivors carry committed `pp_arena` slices/hides or immutable `srcmgr` spans. |

### Remaining Release-Blocking MSC-024 Obligations

Closing the frontend TCB obligations (`P03`, `P05`, `P06`, `P07`, `P09`, `P10`, `P12`) and separating `bindgen.c` (`P08`, `P11`) does **not** close MSC-024 as a whole. The following remain open:
- All non-frontend MSC-024 runtime/backend obligations (Backend A concurrent close-during-active-I/O discipline, full whole-compiler refinement/translation validation beyond modeled fragments, physical target execution on Linux AArch64 / Windows x86-64 / macOS x86-64 & Apple Silicon, and independent external review).
- Mechanized verification (all frontend discharges above are written inductions + fast Fil-C runtime checks).
