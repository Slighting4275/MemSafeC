# Check compiler modules together before emitting C

**Status** Accepted (25 checked compiler modules: 23 standalone + frozen 2-module `--lib-split` storage bundle, `split == 1`, 11 proof routes; production cutover through Milestone 11.4b verified at `79e4f2f057ca4baf4f68b727a81120fcd7cb5db1` by musl CI Run #175; Stage 12 extended qualification, Stage 13 standalone span/diag modules, Stage 14 standalone preprocessor at `49eb1791599379b09c1c96b29e5eb10fc69a5544` via Run #185 `53068380744`, Stage 15a standalone parser scaffold at `c0afc8ca283b35eb1fdb5667c04f668e0d239f10` via Run #187 `53080386744`, Stage 15b flat-pool types/expressions at `d87dc9133b450afd027b9a42902f0de95934b226` via Run #189 `53090078928`, Stage 15c full recursive-descent parser at `bc11aa18316ae15bedd64bb30818333f7df534fc` / `278c767c2f68a9bf5600753aa077df8805b359b6` via Run #191 `53097300289`, Stage 16a standalone target layout at `df0d434bb16a8aae4cf85123b3703bc1ae3f817a` via Run #193 `53107246727`, Stage 16b standalone C type rules at `99796ca78d5743caafa5841d9bfc4e69acc5000d` / `ec3bb4f0d684ade87baf31127ceb3dc2b61324ba` via Run #195 `53112496804`, Stage 17a standalone AST query at `25d452b4ddc81bf3afffebd0c8d0925af8a680a3` via Run #197 `53121628233`, Stage 17b standalone safety checks at `22010cd5c21cae33c15262a1f1986ae396e8fea6` via Run #199 `53129323497`, Stage 17c standalone scope exits + parallel header matrix at `37ea556a6169ec752ec35aadbbcacbe6b9e5d103` / `de9692409a174175b31a1fa8db44e0cfa708aa3f` via Run #202 `53184138909`, Stage 17d standalone typeck core at `cb1be552ab27c194a839e744eb6213dc2790f200` / `ad3665f4f6b657b0ac86f00e9124dadcfc7e91e2` via Run #204 `53225249544`, Stage 17e `typeck.sc` Tier 1 + Tier 2 core expansion at `156b65d47b0a11a4c2ed733a376911d0a767de93` / `33b114f0ba316c27314301db0ed7e5964a100c7f` via Run #206 `53240945918` [completing Stage 17 and closing `src/sema/`], Stage 18a standalone MIR lowerer Tier 1 pure core at `8e1114c65170a32fabe5ee98ed716148af739436` / `d060d9298b011fa4efe10c1317f6933a9aba404d` via Run #208 `53254967474`, Stage 18b `lower.sc` Tier 2 core expansion at `0fe80903be19f0a9b7e6349c9cad8de9a463a3a5` / `76ae67c3baddc801b7eee37ea50b067d79badc54` [closing `src/mir/`], and Stage 19a standalone `src/check/flowck.sc` + `flowck_host.c` at `37a541f6706edb426980482a522b082ea90a2e73` / `bf5f47e4a6c2c0a8c677c9f9611591afea7a149f` via Run #212 `53277950718` [opening `src/check/`] are all on `main`; Stage 19b standalone `src/check/lockck.sc` + `lockck_host.c` at code commit `b97a109cbc1062ce6d12f44fb0c3717571dd1ef8` passed 8/8 local dual-toolchain glibc + musl qualification on `selfhost/stage19b-lockck` with GitHub Actions musl `safety.yml` pending dispatch for this docs HEAD (Option B [`split == 1`]); remaining `src/check/` modules (`vrp` next) and Stages 20–26 remain open, with `split == 2` evaluated across `src/check/` or Stages 24–25 [`src/backend/`]).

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

Stages 11.0–19a are complete on `main` through `bf5f47e4a6c2c0a8c677c9f9611591afea7a149f` (musl CI verified through Stage 19a Run #212 `53277950718`, `40m 9s`, 7/7 gates, Artifact ID `18459136959`, SHA-256 `640df25e615ba6c6bbf8c13ae222aecfbccd59b2e5c98681216299b3a0b84cb2`, opening `src/check/` on `main`); Stage 19b is on `selfhost/stage19b-lockck` (code commit `b97a109cbc1062ce6d12f44fb0c3717571dd1ef8`, 8/8 local glibc + musl qualification passed, GitHub Actions musl `safety.yml` pending dispatch for this docs HEAD), advancing `src/check/` under Option B (`split == 1`, 23 standalone + frozen 2-module storage bundle = 25 checked `.sc` modules, 11 proof routes unchanged); **remaining `src/check/` modules (Stage 19c `vrp` next) and Stages 20–26 remain open** (with `split == 2` evaluated across `src/check/`).

Stages 13 (`span.sc`, `diag.sc`), 14 (`pp.sc`), 15 (`parse.sc`), 16 (`layout.sc`, `ctype.sc`), 17 (`ast_query.sc`, `checks.sc`, `exits.sc`, `typeck.sc`), 18 (`lower.sc`), 19a (`flowck.sc`), and 19b (`lockck.sc`) were intentionally kept as standalone `SELFHOST_HOSTS` modules (bringing the compiler to 23 standalone units + 1 frozen 2-module `--lib-split` storage bundle = 25 checked `.sc` modules, `split == 1`) rather than expanding `build/selfhost/storage/` or creating a second `--lib-split` bundle. Stages 13 and 14 wrap pure, zero-allocation checked logic behind thin C host adapters without cross-partition calls, Stage 15 remained standalone because `src/front/ast.h` is header-only with a single C entry point (`sc_parse`) and 100% of internal parser helpers are already `static` inside `src/front/parse.sc`, Stages 16–17 closed `src/sema/` under Option B standalone (`split == 1`) because there are zero private cross-partition helpers hideable via `.exports` inside `src/sema/` (every semantic unit already exposes its public header contract, `src/sema/type.h` remains a header-only ABI, and `src/sema/builtins.c` stays a static read-only C table like `diag_codes.c`), Stage 18 closed `src/mir/` under Option B standalone (`split == 1`) because `src/mir/` contains a single `.c` file (`lower.c` / `lower_host.c`) alongside header-only `src/mir/mir.h` and `src/mir/lower.h`, with zero cross-module private helpers hideable via `.exports`, and Stages 19a–19b kept `src/check/flowck.sc` and `src/check/lockck.sc` standalone (`split == 1`) because each exposes a single public pass entry (`sc_check_flow` and `sc_check_locks`, respectively) with zero shared private cross-checker helpers and zero `sync.h` leakage. Keeping `build/selfhost/storage/` frozen at 2 modules avoids unnecessary churn to the pinned storage/bitset proof units while `split == 2` is evaluated across the remaining `src/check/` passes (e.g., `borrowck` + `regionck`) or Stages 24–25 (`src/backend/`) where genuine shared private helpers across multiple checked `.sc` units may appear.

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
| 15 | Complete (15a `c0afc8c` Run #187 `53080386744`; 15b `d87dc91` Run #189 `53090078928`; 15c `bc11aa1`/`278c767` Run #191 `53097300289`) | Self-hosted full recursive-descent parser (`src/front/parse.sc` 4,577 lines + `src/front/parse_host.c` 1,926 lines) as the 14th standalone module (`split == 1`): 15a cut live `GD17` proof (`front/parse_host.i -> front/parse_host.o`), 75/75 `report.c` hashes, and `parse_wf_test.c` over; 15b migrated flat AST pools, attributes/types/expressions, and O(1)-stack materialization; 15c completed statements/declarations/TU over 19 flat POD pools (Run #191 `53097300289`, 29m 43s, 7/7 gates, artifact `64a84c09...5ca3512`) and fast-forwarded `main` to `278c767`. |
| 16 | Complete (16a `df0d434` Run #193 `53107246727`; 16b `99796ca` / `ec3bb4f` Run #195 `53112496804`) | Self-hosted target layout (`src/sema/layout.sc` 381 lines + `layout_host.c` 258 lines, 15th standalone module, Run #193 `53107246727`, 21m 48s, 7/7 gates, artifact `080d040d...1bfddae`) and shared C type rules (`src/sema/ctype.sc` 953 lines + `ctype_host.c` 764 lines, 16th standalone module, `split == 1`, 5th proved `.i -> .o` route `sema/ctype_host.i -> sema/ctype_host.o` with verbatim `sc_address_calls` for `verify-gd3` and 176/176 `borrow-refinement.sha256`, Run #195 `53112496804`, 25m 51s, 7/7 gates, artifact `13160697...c1be221b`, `main` synced to `ec3bb4f`); `type.h` header-only and `builtins.c` static C table unchanged. |
| 17 | Complete (17a–17e: Runs #197, #199, #202, #204, #206; closes `src/sema/`) | Self-hosted `ast_query.sc` + `ast_query_host.c` (17a `25d452b`, 17th standalone, 6th proof route `--storage`/`gd17.mk`, Run #197 `53121628233`, 25m 59s, 7/7 gates, artifact `6ed86a90...ce77e9b`), `checks.sc` + `checks_host.c` (17b `22010cd`, 18th standalone, 7th proof route `--expressions`, 55,226 comparisons, Run #199 `53129323497`, 25m 18s, 7/7 gates, artifact `8d97bca9...60041670`), `exits.sc` + `exits_host.c` + `verification/exits_units.h` 99-control wrapper decoder & 4-worker header checks / 2400s–60m timeout headroom (17c `37ea556a` -> `de969240`, 19th standalone, 9 proof routes, `validator-refinement.sha256` 79/79, Run #202 `53184138909`, 23m 0s, 7/7 gates, artifact `78d98419...ca6429738`, `main` synced to `de969240`), `typeck.sc` (809L, complete `<stdckdint.h>` removal) + `typeck_host.c` (5,540L, all 41 pinned functions + 10 inline sites intact) (17d `cb1be552` -> `ad3665f4`, 20th standalone, 22 checked `.sc` modules total, `split == 1`, 10 proof routes, `ownership_test.c:6` & 9-mode cutover, 382 header orders, Run #204 `53225249544`, 32m 59s, 7/7 gates, Artifact ID `18437560611`, SHA-256 `2d12db3f...81a920b`, `main` synced to `ad3665f4`), and Stage 17e Tier 1 + Tier 2 semantic decision core expansion (`156b65d4` -> `33b114f0`: `typeck.sc` 809L -> 2,082L / 23 -> 56 `tc_*` exports + 11 static helpers, `typeck_host.c` 5,540L -> 5,890L, zero proof/build churn, `-O0` `RLIMIT_STACK=3072 KiB` verified, 1,596 differential comparisons / 28 planted faults / 1,173 dual-backend queries / 9 OOB traps, Run #206 `53240945918`, 32m 2s, 7/7 gates, Artifact ID `18443937539`, SHA-256 `0a70a021...fce14ae0`, `main` synced to `33b114f0`; closes `src/sema/` under Option B `split == 1`). |
| 18 | Complete (18a Run #208 `53254967474`, `d060d92`; 18b `0fe80903` -> `76ae67c3` synced on `main`; closes `src/mir/`) | Self-hosted `src/mir/lower.sc` as the 21st standalone module (23 checked `.sc` modules total, Option B `split == 1`, 11 proof routes, untouched Stage 0 `src/mir/lower.c` and header-only `mir.h`/`lower.h`): 18a (`8e1114c6` -> `d060d92`) delivered the 660L / 22-export Tier 1 pure core + `lower_host.c` (2,604L), cutting all 12 `check_validator_input` modes + `gd19_check` (489 refusals) + `GD4`/`GD5`/`GD6` over with zero validator-rule edits and passing musl CI Run #208 (`53254967474`, 40m 42s, 7/7 gates, Artifact ID `18450081152`, SHA-256 `f8da4454...dff3ec70`, `main` synced to `d060d92`); 18b (`0fe80903` -> `76ae67c3`) expanded `lower.sc` to 1,333L / 36 iterative `mir_*` exports (`lower_host.c` 3,153L, Tier 2 Ranks `#1–#6`, eliminating 3 recursive host walks with zero proof/build churn, all 43 pinned bodies & exact `gd19_scope.h` counters intact, `-O0` `RLIMIT_STACK=3072 KiB`, `2,012` differential comparisons / `30` planted faults / `297` dual-backend queries / `16` OOB traps), closing `src/mir/` under Option B (`split == 1`). |
| 19 | 19a musl CI verified on `main` (Run #212 `53277950718`, `bf5f47e4`); 19b local dual-toolchain 8/8 PASS (`b97a109c`, musl CI pending); 19c (`vrp`) & remaining `src/check/` open | Stage 19a (`37a541f6` -> `bf5f47e4`) opened `src/check/` by self-hosting `src/check/flowck.sc` (448L, 7 exports) + `src/check/flowck_host.c` (255L) + shared `src/check/` Makefile plumbing and 4-worker parallel `test_fixed_point` as the 22nd standalone module, passing musl CI Run #212 (`53277950718`, `40m 9s`, 7/7 gates, Artifact ID `18459136959`, SHA-256 `640df25e...0b84cb2`, `main` synced to `bf5f47e4`). Stage 19b (`b97a109c`) self-hosted `src/check/lockck.sc` (975L, 12 exports; pure Safe C23 `<stddef.h>`/`<stdint.h>` only, zero `__unsafe`/heap/`<stdckdint.h>`/`<math.h>`/recursion/`sync.h` leakage) + `src/check/lockck_host.c` (769L, exact `sc_check_locks` ABI, `static_assert` parity suite, lean stack fast-path with overflow-checked `calloc` fallback, O(1) span-hash interning, exact 8-variant `SC0703` emission) as the 23rd standalone module (25 checked `.sc` modules total, `split == 1`, 11 proof routes unchanged, `validator-refinement.sha256` 79/79, `borrow-refinement.sha256` 176/176, untouched Stage 0 `src/check/lockck.c`); local dual-toolchain 8/8 PASS on glibc `36f07a2` (`798.20s` / `13m18s`) & musl `e7947f0` (`669.99s` / `11m10s`), `0` omitted cases, `-O0` `RLIMIT_STACK=3072 KiB`, `508` header orders (`208` shared slices; `HEADER_ORDER_BUF` `16 -> 32 KiB`), `25/25` `.sc` corpus AST parity, 5-target fixed point (`0` diffs), `44/44` prior standalone + `6/6` storage (`50/50`) outputs byte-identical, `lockck_sc.c` `b11d8b3c...6f03c5` / `lockck_sc.h` `c47da883...8caaf7`, white-box Stage 0 oracle & harness (`8` families, `40` comparisons including 260-mutex heap-fallback, 72-span rehash/dedup, 12 end-to-end Safe C23 programs; `14` planted faults, `32` queries, `8` OOB traps), with musl GitHub Actions `safety.yml` pending dispatch for this docs HEAD. Stage 19c (`vrp`) and remaining move/init checks follow. |
| 20 | Open | Migrate region and borrow checks. Compare summaries and loan conflicts. |
| 21 | Open | Migrate remaining checker passes (`threadck`, `vrp` / follow-on guard & concurrency replay; `flowck` & `lockck` pulled forward into Stage 19a/19b). |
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
`e9a71163d2bebb57b0ece28c3c22d4a0d4856c5af1575f2b010473c7a17c517f`), Stage
15b (`d87dc9133b450afd027b9a42902f0de95934b226`, Run #189 `53090078928`,
33m 44s, 7/7 gates, artifact
`294ca7ff514a5f35ffe426210582f5e5d7b9bcfb6e36d802bdc4c16d27995c4d`), Stage
15c (`bc11aa18316ae15bedd64bb30818333f7df534fc` /
`278c767c2f68a9bf5600753aa077df8805b359b6`, Run #191 `53097300289`, 29m 43s,
7/7 gates, artifact
`64a84c0922fcda4692c6dcf0f6b3782dbd447c65d60059c034936246e5ca3512`), Stage 16a
(`df0d434bb16a8aae4cf85123b3703bc1ae3f817a`, Run #193 `53107246727`, 21m 48s,
7/7 gates, artifact
`080d040d61cc735ed202cddaef7057166f833220f04e540d0c5de79f01bfddae`), Stage 16b
(`99796ca78d5743caafa5841d9bfc4e69acc5000d` /
`ec3bb4f0d684ade87baf31127ceb3dc2b61324ba`, Run #195 `53112496804`, 25m 51s,
7/7 gates, artifact
`13160697b25bab220f7ad75ca6173546d3e4e86315d85a97a9af363ac1be221b`), Stage 17a
(`25d452b4ddc81bf3afffebd0c8d0925af8a680a3`, Run #197 `53121628233`, 25m 59s,
7/7 gates, artifact
`6ed86a90bb9f759cbc70e6cf77a506b3a30e1380b38882eeb1c07e411ce77e9b`), Stage 17b
(`22010cd5c21cae33c15262a1f1986ae396e8fea6`, Run #199 `53129323497`, 25m 18s,
7/7 gates, artifact
`8d97bca9a138bd8ec6b7ba0e416d0eec872de733b55d9c49868a303b60041670`), Stage
17c (`37ea556a6169ec752ec35aadbbcacbe6b9e5d103` /
`de9692409a174175b31a1fa8db44e0cfa708aa3f`, Run #202 `53184138909`, 23m 0s,
7/7 gates, artifact
`78d984198522e297716594447d19760eaf012ca730005a64e3690f0ca6429738`), Stage 17d
(`cb1be552ab27c194a839e744eb6213dc2790f200` /
`ad3665f4f6b657b0ac86f00e9124dadcfc7e91e2`, Run #204 `53225249544`, 32m 59s,
7/7 gates, Artifact ID `18437560611`, SHA-256
`2d12db3f0d3b82d9d4849110cfcb1a769cfd7abec39dad14bda2d4f7d81a920b`), and Stage
17e (`156b65d47b0a11a4c2ed733a376911d0a767de93` /
`33b114f0ba316c27314301db0ed7e5964a100c7f`, Run #206 `53240945918`, 32m 2s,
7/7 gates, Artifact ID `18443937539`, SHA-256
`0a70a021d620fa0cfdd2d319385c49f442a4ec746fb37df29bbc1614fce14ae0`), and Stage
18a (`8e1114c65170a32fabe5ee98ed716148af739436` /
`d060d9298b011fa4efe10c1317f6933a9aba404d`, Run #208 `53254967474`, 40m 42s,
7/7 gates, Artifact ID `18450081152`, SHA-256
`f8da4454d671182c75b7c38b7f76bbe76ba575508db38a782ef62ab5dff3ec70`), and Stage
18b (`0fe80903be19f0a9b7e6349c9cad8de9a463a3a5` /
`76ae67c3baddc801b7eee37ea50b067d79badc54`), and Stage 19a
(`37a541f6706edb426980482a522b082ea90a2e73` /
`bf5f47e4a6c2c0a8c677c9f9611591afea7a149f`, Run #212 `53277950718`, 40m 9s,
7/7 gates, Artifact ID `18459136959`, SHA-256
`640df25e615ba6c6bbf8c13ae222aecfbccd59b2e5c98681216299b3a0b84cb2`) are all
merged onto `main` with `build/selfhost/storage/` unchanged (6/6 byte-identical
bundle outputs). Stage 19b (`b97a109cbc1062ce6d12f44fb0c3717571dd1ef8`) passed
8/8 local dual-toolchain (glibc `36f07a2`, `798.20s` / `13m18s` + musl
`e7947f0`, `669.99s` / `11m10s`, `0` omitted cases) qualification and remains
on `selfhost/stage19b-lockck` with GitHub Actions musl `safety.yml` pending
dispatch for this docs HEAD.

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
