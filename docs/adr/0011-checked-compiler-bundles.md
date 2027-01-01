# Check compiler modules together before emitting C

**Status** Accepted (16 checked compiler modules: 14 standalone + frozen 2-module `--lib-split` storage bundle, `split == 1`; production cutover through Milestone 11.4b verified at `79e4f2f057ca4baf4f68b727a81120fcd7cb5db1` by musl CI Run #175; Stage 12 extended qualification, Stage 13 standalone span/diag modules, Stage 14 standalone preprocessor at `49eb1791599379b09c1c96b29e5eb10fc69a5544` via Run #185 `53068380744`, Stage 15a standalone parser scaffold at `c0afc8ca283b35eb1fdb5667c04f668e0d239f10` via Run #187 `53080386744`, and Stage 15b flat-pool types/expressions at `d87dc9133b450afd027b9a42902f0de95934b226` via Run #189 `53090078928` are all musl CI-verified on `main`; Stage 15c full recursive-descent parser at `bc11aa18316ae15bedd64bb30818333f7df534fc` passed 8/8 local dual-toolchain glibc + CI musl verification on `selfhost/stage15c-parse-full` with GitHub Actions musl CI pending dispatch; Stages 16–26 remain open).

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

### Phase 2. Partition the output (implemented)

`--lib-split` emits separate C units and `--lib-exports` restricts C-callable
entry points to an explicit export list. Both operate on the same fully
checked graph, rejecting missing or ambiguous exports and private types
leaking through a public signature. Shared public layouts are emitted once in
`selfhost_types.h`. The public header includes it and declares the exports.
`selfhost_internal.h` includes the public interface and adds private shared
layouts and cross-unit declarations. Internal symbols are hidden at link time,
unit-local helpers stay private, and each definition is assigned to one unit.

Canonical module IDs derived from normalized, repository-relative source paths
replace `__sc_tu<index>_` with an injective encoding of module ID and local
name, rejecting duplicate IDs and collisions and supporting reordered inputs
and relocated builds. References, summaries, and generated glue share these
identities. Linked split and unified builds were verified to agree (`50c35bb`)
before production bootstrap admission (`79e4f2f`).

## Cross-module safety contracts

- **Outlives.** [Region checking](../../src/check/regionck.c) permits
  caller-based inference for non-static callees during ordinary
  checking, even for a fragment without `main`. With `emit-c --lib`,
  check every export without that assumption
  during the ordinary region pass. Adding a direct checked call must
  never discharge a relation that an unseen C caller would need to know.
  Express the relation with matching lifetimes, pass values instead, or
  keep the helper private with checked callers only. Address-taken
  functions still have to establish the relation themselves.
- **Identity.** After mangling, revalidate agreement of declarations,
  definitions and shared tags on the resolved identities of mutexes
  (`guarded_by` and `requires_lock`) and custom destructors. Identically
  spelled private names in two inputs can name different objects or
  functions. Reject disagreements before lock checking and drop generation.
  Test both input orders, including a positive control with a shared
  identity. Preserve [lock authority](0010-mutexes-and-borrows.md).
- Both the outlives rule and post-mangling mutex/destructor identity
  revalidation are active in production; identity revalidation was completed in
  `1fb838a8e78f0285247363c1c0c40bd6e0666d9f` (29 library and cross-input cases
  exercised across both stages).

## Migration milestones

Stages 11.0–15b are complete and musl CI-verified on `main` through `d87dc9133b450afd027b9a42902f0de95934b226`; Stage 15c is on `selfhost/stage15c-parse-full` (8/8 local glibc + CI musl qualification passed, GitHub Actions musl CI pending dispatch); **Stages 16–26 remain open**.

Stages 13 (`span.sc`, `diag.sc`), 14 (`pp.sc`), and 15 (`parse.sc`) were intentionally kept as standalone `SELFHOST_HOSTS` modules (bringing the compiler to 14 standalone units + 1 frozen 2-module `--lib-split` storage bundle = 16 checked modules, `split == 1`) rather than expanding `build/selfhost/storage/` or creating a second `--lib-split` bundle. Stages 13 and 14 wrap pure, zero-allocation checked logic behind thin C host adapters without cross-partition calls, and Stage 15 remained standalone because `src/front/ast.h` is header-only with a single C entry point (`sc_parse`) and 100% of internal parser helpers are already `static` inside `src/front/parse.sc`. Keeping `build/selfhost/storage/` frozen at 2 modules avoids unnecessary churn to the pinned storage/bitset proof units while reserving `split == 2` for Stage 16/17+ if multiple distinct C hosts genuinely share hidden checked helpers.

| Stage | Status | Work and exit check |
|---|---|---|
| 11.0 | Complete | Check a bounded byte arena and its shared interface. Test capacity and usage before writing. |
| 11.1 | Complete | Call append directly from an interner. Compare stable IDs, exact bytes and failure behavior on both backends. |
| 11.2–11.3 | Complete (`1fb838a`, `d72640b`, `50c35bb`) | Stabilize module identities, revalidate post-mangling mutex/destructor identities, filter exports and split a checked graph into separately compiled partitions. |
| 11.4a | Complete (`13875eb`) | Compare the growing arena and interner with their C twins, including failed allocations and retries, outside the compiler link. |
| 11.4b | Complete (`79e4f2f`, Run #175) | Link the split storage bundle through C hosts. Check the 4 linked proof `.i` -> `.o` units, fixed point, symbols and incremental builds; musl CI verified (7/7 gates, 0 omitted). |
| 11.4c | Complete (`a5a413b`) | Update `README.md`, `docs/SELF_HOSTING_ASSESSMENT.md`, and ADR 0011 to record verified 11.4b cutover and Stage 12 qualification evidence. |
| 12 | Complete (`be9fcfc`, `a5a413b`, merged on `main`) | Extended storage qualification: dual-backend growth/rehash parity, forced-move stale-view survival, 12-cycle arena lifetime, 100k/1M key stress + independent reference model, `union_find.c` isolated to `m0_common_test`, and checked-vs-Stage 0 C benchmarks. |
| 13 | Complete (`6f02175` / Run #180; `8f2897e` + `3292eec` / Run #183) | Self-hosted `src/common/span.sc` + `span_host.c` (11th standalone module, Run #180 `53033916846`, artifact `45275420...13340b`) and `src/common/diag.sc` + `diag_host.c` (12th standalone module, Run #183 `53063213682`, 31m 28s, 7/7 gates, artifact `eb2d7dd7...7e13c8`), preserving `diag_codes.c`, `build/selfhost/storage/`, and all live proofs intact; 134-order header matrix. |
| 14 | Complete (`f4906ec`, `f38de24`, `49eb179`, Run #185 `53068380744`) | Self-hosted `src/front/pp.sc` + `pp_host.c` as the 13th standalone module (`split == 1`), cut `tests/pp_wf_test.c` over to `pp_host.c`, hardened `run_pp(PpOutcome *o)`, and passed musl CI Run #185 (`53068380744`, 23m 2s total / 22m 59s safety job, 7/7 gates, artifact `a0165129...f5d876`) with `main` fast-forwarded to `49eb179`. |
| 15 | 15a/15b musl CI verified (`c0afc8c` Run #187, `d87dc91` Run #189); 15c local dual-toolchain 8/8 passed (`bc11aa1`), CI pending | Self-hosted full recursive-descent parser (`src/front/parse.sc` 4,577 lines + `src/front/parse_host.c` 1,926 lines) as the 14th standalone module (`split == 1`): 15a (`c0afc8c`, Run #187 `53080386744`) cut live `GD17` proof (`front/parse_host.i -> front/parse_host.o`), 75/75 `report.c` hashes, and `parse_wf_test.c` over; 15b (`d87dc91`, Run #189 `53090078928`) migrated flat AST pools, attributes/types/expressions, and O(1)-stack materialization; 15c (`bc11aa1`) completed statements/declarations/TU over 19 flat POD pools (8/8 local glibc + CI musl, 184-order matrix, 3,072 KiB debug stack sweep, 16/16 corpus parity, cross-libc byte-identical `parse_sc.{c,h}`), pending musl CI dispatch. |
| 16 | Open | Move type and layout queries. Compare target layouts. |
| 17 | Open | Move name resolution and semantic checks. Compare accepted programs and diagnostics. |
| 18 | Open | Lower to MIR. Compare control flow, cleanup edges and drop order. |
| 19 | Open | Migrate move and initialization checks. Replay ownership cases. |
| 20 | Open | Migrate region and borrow checks. Compare summaries and loan conflicts. |
| 21 | Open | Migrate flow and lock checks. Replay guard and concurrency cases. |
| 22 | Open | Move range analysis and optimization. Validate preserved traps and bounds. |
| 23 | Open | Move C emission. Check headers and the bootstrap fixed point. |
| 24 | Open | Move native lowering and register allocation. Replay translation checks. |
| 25 | Open | Move encoders and image writers. Check each target ABI and image. |
| 26 | Open | Integrate the driver through audited host services. Rebuild independently and compare successive compiler generations. |

## Milestone 11.4 cutover

Stage 0 keeps the C23 arena and interner (`src/common/arena.c`, `src/common/intern.c`).
It checks `arena.sc` and `intern.sc` together with the five public names in
`storage.exports` (`storage_plan`, `storage_copy`, `storage_init`, `storage_rehash`,
`storage_intern`). The two partitions share type and internal headers. Only the
checked interner calls the hidden `arena_append`. The host allocates memory,
refreshes views and publishes successful operations. The ten existing standalone
emissions keep their own rules (20/20 byte-identical outputs across stages).

Release objects come from four preprocessed `.i` -> `.o` units (`arena_host`,
`intern_host`, `arena_sc`, `intern_sc`). Ownership checks both hosts and both
partitions against fixed rules (76 storage mutations + 4 Stage 0 twin
substitutions rejected, plus 68+2 preserved bitset controls). GD17 interprets
the host and checked arena together (255 incomplete-state rejections). GD19
binds them with separate digests (489 refusals, 229-byte 6-digest certificate),
and 75/75 refinement hashes match. The workflow compares all six bundle outputs
across stages for the host and five targets, compares the host files to the
production build, audits the executable and rebuilds an isolated copy with the
real Makefile.

Milestone 11.4b production cutover completed at commit
`79e4f2f057ca4baf4f68b727a81120fcd7cb5db1` and passed GitHub Actions
`safety.yml` Run #175 (`52634658254`, 30m 15s, 7/7 gates passed, 0 omitted
cases, artifact SHA-256
`5f844f522509fff4a6fb5e53c507a78f69f6d5526c4e9ee11243dcc6ab8333bc`).
Stage 12 (`be9fcfc6a66161e87d09da66f8d1ba4a446db755` / `a5a413b`), Stage 13a
(`6f021759dc47671e725794ee3f3f6c1c75f6b21f`, Run #180 `53033916846`, artifact
`45275420c667642cb0be1e154a1fd2939082d6fd1ecb6de723cbc630bd13340b`), and Stage
13b (`8f2897e3d919cd23b25ec2b7759093cdaecdda90` +
`3292eecb811567140f97c50c70c4a50a2c5f20e7`, Run #183 `53063213682`, 31m 28s,
7/7 gates, artifact
`eb2d7dd7fabe80e197d219591dd79e82486c33b557c6536d45f0bd03cb7e13c8`), Stage 14
(`49eb1791599379b09c1c96b29e5eb10fc69a5544`, Run #185 `53068380744`, 23m 2s,
7/7 gates, artifact
`a0165129ed99ab8a0216bd5d672f5bebc215d4f5ea7641f5cd8c68d28cf5d876`), Stage 15a
(`c0afc8ca283b35eb1fdb5667c04f668e0d239f10`, Run #187 `53080386744`, 35m 52s,
7/7 gates, artifact
`e9a71163d2bebb57b0ece28c3c22d4a0d4856c5af1575f2b010473c7a17c517f`), and Stage
15b (`d87dc9133b450afd027b9a42902f0de95934b226`, Run #189 `53090078928`,
33m 44s, 7/7 gates, artifact
`294ca7ff514a5f35ffe426210582f5e5d7b9bcfb6e36d802bdc4c16d27995c4d`) are all
merged onto `main` with `build/selfhost/storage/` unchanged (6/6 byte-identical
bundle outputs). Stage 15c (`bc11aa18316ae15bedd64bb30818333f7df534fc`) passed
8/8 local dual-toolchain (glibc `36f07a2` + CI musl `e7947f0`) verification and
remains on `selfhost/stage15c-parse-full` pending GitHub Actions musl CI.

## Evidence and limits

[The workflow test](../../tests/selfhost_wf_test.c) exercises the
[test bundle](../../tests/selfhost/intern.sc) separately from production.
The original Stage 11 experiment allowed inference for `arena_append`
through the call from `intern`. Neither export needed it. The caller
now supplies the backing slices and two zero-initialized counters.
The interner publishes a new end offset, usage and count only after
append succeeds. A duplicate returns its original symbol ID without
advancing either counter. No stored value or result carries a reference.

The [shared spelling sequence](../../tests/selfhost_intern.c) compares
symbol IDs, counts, lengths and stored bytes through the C interner
and both checked backends. This earlier fixture uses bounded checked storage.
The separate 11.4 test compares growing tables with independent C twins. The workflow
also links a host C consumer against the emitted bundle and compares
the default host emission with the explicit host target.

An exported store of an unrelated input reference through an output
parameter must give `SC0405` alone and with a valid direct caller in
either input order. Both stages check these cases before writing C or
a header. Matching explicit lifetimes and a private helper are positive
controls. A complete program retains direct-call inference.

These are regression checks for MSC-001 through MSC-005, MSC-008,
MSC-013 and MSC-016. They establish no general safety result for C
callers or independence from Fil-C.
