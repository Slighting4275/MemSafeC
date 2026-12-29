# Check compiler modules together before emitting C

**Status** Proposed on 2026-12-28.

## Why one module per library stops working

The [first ten modules](../SELF_HOSTING_ASSESSMENT.md) can each be
checked alone. The macro expander, for example, returns to C when it
needs a token pasted. If an interner needs a checked arena append, that
same arrangement would send a request out to C and resume the interner
just to make a call. A prototype alone gives the checker no body to
inspect. Allowing that call would open the foreign boundary to every
module.

## Decisions

Use **Option B**, a single checked semantic graph for the compiler bundle.
Pass the checked sources as separate inputs to one `emit-c --lib` invocation.
Each input preprocesses its own headers. Merge matching tag definitions,
check declaration and definition agreement, then check calls, ownership,
regions, loans, drops and locks across the bundle before emitting anything.
A missing checked callee remains `SC0226`. No implicit C imports or special
trust for compiler sources. Keep `is_complete = false` for libraries. A
visible callee body says nothing about unseen callers.

### Phase 1. One library

Emit one C unit and one public header with `--lib-header`. Define each
reachable shared type once. Every non-static function is a potential C
entry point, including helpers called from another checked input. Keep the
input order fixed while private names depend on the translation unit index.
Compare both generated files between Stage 0 and Stage 1 on the host and
for every target. Keep the current bootstrap and inventory until separate
production admission.

### Phase 2. Partition the output

Propose `--lib-split` for separate C units and `--lib-exports` for an
explicit list of public entry points. Both operate on the same fully
checked graph. Reject missing or ambiguous exports and private types
leaking through a public signature. Emit shared public layouts once in
`selfhost_types.h`. The public header includes it and declares the exports.
`selfhost_internal.h` includes the public interface and adds private shared
layouts and cross-unit declarations. Hide internal symbols at link time.
Keep unit-local helpers private and assign each definition to one unit.

Replace `__sc_tu<index>_` with an injective encoding of a canonical module
ID and local name. Derive IDs from normalized, repository-relative source
paths, reject duplicate IDs and collisions, and test reordered inputs and
relocated builds. Use the same identities for references, summaries and
generated glue. Require linked split and unified builds to agree before
switching the bootstrap. Neither new flag is part of the first phase.

## Cross-module safety contracts

- **Outlives.** [Region checking](../../src/check/regionck.c) can enable
  inference for a non-static, non-address-taken callee reached directly
  from another function. A checked caller can discharge a relation that
  a C caller never sees. Gate every export by rechecking without reliance
  on inferred-only obligations. Require an explicit checkable contract,
  change the interface to values or keep the function internal with
  checked callers only. Apply the gate to all non-static functions in
  phase 1. A successful library build alone cannot certify this property.
- **Identity.** After mangling, revalidate agreement of declarations,
  definitions and shared tags on the resolved identities of mutexes
  (`guarded_by` and `requires_lock`) and custom destructors. Identically
  spelled private names in two inputs can name different objects or
  functions. Reject disagreements before lock checking and drop generation.
  Test both input orders, including a positive control with a shared
  identity. Preserve [lock authority](0010-mutexes-and-borrows.md).
- These are admission requirements for production. This experiment adds
  neither a general export checker nor a new name resolution pass.

## Proposed migration milestones

| Stage | Work and exit check |
|---|---|
| 11.0 | Check a bounded byte arena and its shared interface. Test capacity and usage before writing. |
| 11.1 | Call append directly from an interner. Compare stable IDs, exact bytes and failure behavior on both backends. |
| 12 | Qualify shared storage and interning against the C implementations, including growth and stale views. |
| 13 | Move spans and diagnostics to IDs. Compare locations and messages. |
| 14 | Connect lexing and preprocessing. Replay token, expansion and budget cases. |
| 15 | Move parsing and AST storage. Check nesting limits and rollback. |
| 16 | Move type and layout queries. Compare target layouts. |
| 17 | Move name resolution and semantic checks. Compare accepted programs and diagnostics. |
| 18 | Lower to MIR. Compare control flow, cleanup edges and drop order. |
| 19 | Migrate move and initialization checks. Replay ownership cases. |
| 20 | Migrate region and borrow checks. Compare summaries and loan conflicts. |
| 21 | Migrate flow and lock checks. Replay guard and concurrency cases. |
| 22 | Move range analysis and optimization. Validate preserved traps and bounds. |
| 23 | Move C emission. Check headers and the bootstrap fixed point. |
| 24 | Move native lowering and register allocation. Replay translation checks. |
| 25 | Move encoders and image writers. Check each target ABI and image. |
| 26 | Integrate the driver through audited host services. Rebuild independently and compare successive compiler generations. |

## Evidence and limits

[The workflow test](../../tests/selfhost_wf_test.c) exercises the
[test bundle](../../tests/selfhost/intern.sc) separately from production.
In the two-input library, `arena_append` qualifies for inference via
`intern`. The reverse edge is absent. Neither function stores a reference
into caller storage or returns one. Only bytes and integer metadata are
written, and the result contains values. Neither export needs an
inferred-only outlives relation.

These are regression checks for MSC-001 through MSC-005, MSC-008,
MSC-013 and MSC-016. They establish no general safety result for C
callers, no production migration and no independence from Fil-C.
