# Monotonic preprocessor state and bindgen TCB separation

**Status: accepted (2026-12-22).**

## Decision

The preprocessor (`src/front/pp.c`) owns a private, append-only chunked arena (`ScPpArena`) for all preprocessor-internal immutable data — **generated spellings** (from `##`, `#`, and eagerly formatted predefined integer macros), **hide set** nodes, and copied macro bodies/parameters — freed only at `sc_preprocess_file` teardown. Preprocessor spelling lookup (`sc_pp_text`) is strictly pure (`const ScPpState *`), performing zero allocations, zero `snprintf` calls, and zero **interner** mutations. Macro argument expansion (`sc_pp_expand_arg`) publishes into an **argument expansion cache** transactionally via a local token vector, committing only on success and discarding locally on failure. Call sites pass container slices (`const ScPpTokens *`, `start`, `count`), macro indices, or stack locals rather than interior element pointers across mutating calls.

Separately, the **draft binding generator** (`src/tools/bindgen.c`, invoked only by `safec23 bindgen`) is explicitly excluded from the release-blocking MSC-024 generated-binary trusted computing base. `bindgen` prints human-reviewed `__unsafe extern` draft text and never invokes semantic checking, MIR, or code generation, while checked compilation rejects `__unsafe` (`MSC-022`). The shared preprocessor (`src/front/pp.c`) remains inside the compiler frontend TCB via `src/driver/frontend.c`.

## Considered Options

- **Continue per-family proofs over the frozen mutable `pp.c` representation (GD35–GD44).** Rejected because impure decimal formatting in `sc_pp_text`, unconditional `arg->expanded = true` on failed children, and interior element/descriptor pointers coupled `P03`, `P05`, `P06`, `P09`, and `P12` into a 10-edge mutual-recursion cycle requiring unbounded case-splitting across macro families.
- **Keep `bindgen.c` inside MSC-024's release-blocking TCB.** Rejected because `bindgen` cannot emit or influence a checked binary without human editing and full compilation through the checked frontend; treating `P08`/`P11` as binary-soundness blockers conflates an offline draft tool with runtime/codegen soundness.

## Consequences

- External compiler behavior, diagnostics, and generated code remain byte-identical (`make codegen-identity`); language-level `ScToken.sym` values are still interned in the caller's `ScInterner`.
- Historical line-pinned verification harnesses (`verification/gd24..gd44`) remain archived unmodified for provenance; current preprocessor verification is anchored by the unified inductive proof ([pp-wf-induction.md](../verification/pp-wf-induction.md)) and its fast invariant harness.
- Since Stage 9b, macro expansion is `src/front/pp_expand.sc` with `src/front/pp_expand_host.c`, and the C code described here is stage 0's `src/front/pp_expand.c`. The decision holds for both: spellings and hide-set nodes never change once made, lookup of a spelling is pure, and an argument has its expansion only when it is complete.
