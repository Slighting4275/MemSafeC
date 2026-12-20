# GD27 qualification decision

1. **NO.** B lacks a connected heap preservation proof across every processing action and downstream consumer.
2. **YES.** A and the GD26 scanner replay under their documented assumptions, including all six orders, failures and both dynamic branch kinds.
3. **YES locally.** The five cases at pp.c 414 establish the calling continuation from each child outcome. A returned false can mark the cache but cannot reach either cache read. Universal construction of the child postcondition remains open.
4. **NO.** The checker derives where the parent reloads its result. It cannot yet prove validity of every incoming operand, sibling and service alias.
5. **NO.** The [76 pairs](call-pairs.tsv) cover 101 named calls. The three identifier-test pairs have only a by-value operand. No pair has unconditional whole-route proof of all actual inputs. See [pointer operands](actuals.tsv) and [region producers](regions.tsv).
6. **NO.** The ranks and dispatch guards are checked. Missing service postconditions prevent full recursive induction and loop closure.
7. **NO.** Nested spelling, admission of the temporary lexer and its shared writers remain unproved for arbitrary input.
8. **NO.** Tag-list length, arbitrary declaration formation, type lifetimes and sufficient stack for recursive output remain open.
9. **NO.** The [exit matrix](failures.tsv) separates closed exits, conditionally safe partial disposal and terminal stops. General nested failure states remain unresolved.
10. **NO** for universal insertions and **NO** for shared writers. Other callers at the same production sites remain.
11. **NO** for Class 6 because all applicable caller contracts are required. **NO** for Class 7 because the full production composition is absent.
12. **YES** for reducing manual interpretation of named effects and child control. **NO** for eliminating a historical assumption. The three original interner leaves remain.
13. **NO.** Bindgen bypasses MIR scope entry. All five primitive h obligations and seven acceptance requirements remain.

## Source, qualification and replay

The verified branch is verification/msc024-bindgen-recursive-lifetime under ~/src/memsafec-msc024-bindgen-recursive-lifetime. Implementation 499a073b6fdb3d4c68479a9d67d2fd2d53ac7017 descends directly from 3c5ec8b185ce67f906bea8023e5142d82e451e6a on verification/msc024-bindgen-lexer-lifetime. The [direct chain](ancestry.txt) includes GD23 through GD26 without a skipped commit. Documentation separation was checked. All five original GD26 worktrees remain. The detached implementation checkouts under ~/src have prefix memsafec-msc024-gd27- and suffixes validation, test, legacy and aliases. No remote operations were performed.

The four [GD26 archive identities](previous.sha256) were freshly checked. A separate unpacked baseline replay verified the historical outcomes and GD25 and GD26, including the earlier supplemental results. GD26 review-only origin and directive checks are now in the implementation. The new frame analysis recomputes the old projection. The GD26 main driver guard permits a shared verified predecessor. It changes the source and preprocessed checker bindings. Those two differences are recorded, with a new binding for the current review. The original GD26 package remains unchanged.

There is no production correction in GD27. The existing fixes for token and preprocessing vector growth, file capacity, repeated long specifiers and line-count exhaustion stand. The boundary at 2^58 raw elements is guarded. Its prior reachability remains unknown. No new input restriction, language feature or optimization was used.

Read the [frozen claim](boundary.md), [mathematical rules](rules.md), [route ledger](route-ledger.tsv), [trust inventory](trust.tsv) and [replay instructions](review.md). The [machine results](results.json) and [dashboard](dashboard.tsv) retain the original denominators.

## Six production orders

A, B and C in this table denote defined, __VA_ARGS__ and __VA_OPT__ in fixed field order. Each row starts with counts 0, 1 and 2, capacities 256 and 512. The tests compare 10, 20 and 30 with 3584. All 18 positions keep the table through 78→83. All 18 initial rehash alternatives are excluded. The slots are in execution order. Three entries are published and the arena cursor reaches 31. Builtin IDs 4 and 5 bring it to 168. Failure to allocate the first chunk header or data stops at the first attempted literal in each order. The [failure ledger](failures.tsv) includes preceding partial initialization, SC0005, line-count exhaustion and later stops.

|Calls|Field IDs|Slots|Root and child replay|All final uses|
|---|---|---|---|---|
|ABC|1,2,3|258,336,34|pass under frame|open|
|ACB|1,3,2|258,34,336|pass under frame|open|
|BAC|2,1,3|336,258,34|pass under frame|open|
|BCA|3,1,2|336,34,258|pass under frame|open|
|CAB|2,3,1|34,258,336|pass under frame|open|
|CBA|3,2,1|34,336,258|pass under frame|open|

## What reaches the next operation

The [GD26 certificates](certificates.sha256) are 330 and 96 bytes, with 20 lexical paths, 13 helper ranks, seven growth stops, 28 targeted rejections and 30 incompatible joins. SC0101–SC0104 take lexical false cleanup. SC0105 can continue. GD27 replays both T2 arms for represented root queries. The 143-byte historical probe theorem keeps 18 internal obligations, eight roots, six alternatives, seven observations and 347 refusals. The initial call count is independent of this denominator. Both 241-byte arms, 294-byte composition, initialized spelling buffers and 36 paired outcomes remain. The second Class 5 theorem requires the original storage, noninterference and successful formatting contract.

The longest general segment runs from owner creation through the GD26 root lexical return, then the first raw window and control selection under the documented interpreters. Some branches extend further. It is possible to reach pp.c 612 through active ordinary runs at 1152 and through if-expression preparation at 1099, 904 and 868. A function-like macro can reach the argument call at 498 or 528 and the child at 414. A rank on charged work and input length rules out circular use of the hypothesis in the modeled graph. The local result at 414 says how to resume, given a child summary.

The first missing general implication is at the service calls inside pp.c 1056–1156. For example, given an active ordinary suffix and a valid root raw vector at 1152, sc_pp_expand_source must produce a valid token prefix or owned partial result and preserve the enclosing frame, current dictionary, arena, interner and earlier IDs. The same assertion is needed on every recursive return before the next dispatch. An earlier directive may also require this proof. It is not justified to assume a single first action for all headers.

The smallest remaining step is to construct a live spelling witness at each replacement constructor in pp.c 469–548 and transport it through the actual calls to text, paste and stringize. It must include the lifetime of both observations, the decimal formatting outcome at 301 and the copied diagnostic and shared interner state at 328–332. The reviewed paste transfer presupposes those input facts. A complete induction must preserve them in both ordinary and failed child results. The parser at parse.c 2121 and recursive type output at bindgen.c 48 are additional independent gaps. The caller ignores output error returns, so success does not promise byte delivery.

## Evidence and remaining obligations

The implementation uses the [177-byte proposed certificate](certificates.sha256) and [independent replay](child.tsv). The analysis reaches a fixed point in three sweeps. Its five return classes include a completed empty result and disposal after partial failure. The [ten regressions](observed.tsv) are finite executions. Rejections include four write or call mutations, five wrong returns, 26 named rule substitutions, an extra query element and 30 crossed valid order states. The imported directive and spelling rules reject five and eight corruptions respectively. The implementation and review evidence are separated in [subjects](subjects.sha256). The six extra review checkers address one balanced variadic family, operand closure, dispatch, payload arithmetic, scan windows and temporary paste transfers. None expands B.

The original three dependencies caller-inputs, external-writers and last-uses and their composite survive. The 12 new P rows are local proof tasks. P01, P02 and P04 close at their stated entry, named-effect and continuation boundaries. Nine retain a restricted scope, operand, service or downstream premise. This is not an exhaustive count of remaining semantic facts. No historical obligation transferred. Gross and net historical elimination are zero. T6 gains checked argument intervals and spelling transfers, T9 gains the recursive write projection and guarded cache resume, and T10 gains conditional tag and consumer bounds. No earlier production context is silently imported.

The [seven views](ledger.tsv) retain local 25 leaves, 151 direct and 988 reachable dependencies, strict 27, 153 and 1018. Padding remains discharged. Helper-union and helper-assign remain conditional. The [T1–T10](theorems.tsv), [C01–C30](criteria.tsv), [I01–I26](matrix.tsv) and [A–T](primitive-h.tsv) assessments keep their criteria. MERGE still lacks arbitrary tag and declaration production. PRIOR still needs earlier objects preserved through every writer. NESTED needs active ancestor restoration. CONTROL needs all scope entries and depth restoration. CONSUMER needs final use before retirement. The composite assumption, 36 direct dependencies, 114 pairs, four local criteria, ten upstream callers and 6716 candidate writes remain. The fresh first-file frontend instance has no authority over later files or lowered callers.

|Measure|GD26|GD27|
|---|---:|---:|
|Private routes complete|0|0|
|Initial orders and unchanged positions|6 and 18|6 and 18|
|Root dynamic branch kinds|2/2|2/2|
|Global incoming applicability|0/2|0/2|
|Universal insertion sites|0/40|0/40|
|Universal shared writers|0/52|0/52|
|Local scalar frames|6/52|6/52|
|Direct operations and file/caller pairs|132 and 68|132 and 68|
|Class 5, 6 and 7|2, 0, 0|2, 0, 0|
|Complete executable correspondence|0|0|
|Historical gross and net elimination|0 and 0|0 and 0|

|Requirement|Decision and evidence still needed|
|---|---|
|M1|Open. Derive every live caller operand and alias.|
|M2|Open. Establish every partial and terminal state through nested writers and parsing.|
|P1|Open. The two components leave runtime production correspondence incomplete.|
|P2|Open. Bindgen supplies no lowered scope-entry caller proof.|
|V1|Open. Local stops cannot qualify failures for all runtimes.|
|H1|Open. Physical Linux x86-64, QEMU Linux AArch64, Wine Windows x86-64 and cross-built Intel and Apple Silicon macOS retain distinct status. Four physical targets remain.|
|R1|Open. Local independent checking provides no external assessment.|

## Implementation validation

All new executable components used /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb in strict C23 with -Wall -Wextra -Werror. The [17 component hashes](runtime.sha256) matched. The GD24, GD25 and GD26 policy inventories reproduced 235, 243 and 246 dry-run commands. GD27 adds the generator, checker and regression build for 249. Ten invalid configuration overrides and two implicit rules were rejected. The separate review builds used the same driver and verification settings. No unintended compiler invocation was observed. All 2472 concurrent compiler launches, 32 forced relinks and three identical fixed-object relinks are recorded.

The [workflow table](status.tsv) distinguishes successful local checks from the [release decision](gates.json). The clean implementation passed all GD2–GD27 focused checks, verify-proofs, verify-filc-policy, verify-universal-scope-entry, verify-interner-invariant, verify-interner-history, prepare-hardware-probes, safety-validation and the saved-decision retry. The seven local safety gates and all nine release gates returned zero. The nine include invariants, semantics, proofs, backends, optimizations, coverage, safety-test, cross-targets and vector-targets. No gate omitted a case or reported an unexpected resource limit. The cross-target timeout remained 300 seconds. Full same-source physical evidence was absent, so the release reporter returned 1 and Make returned 2.

All 28 safety IDs and ten partial links remain. The prior 23 refinements, nine dedicated arena helpers, 6/9 general functions, 7/7 exit planning and 12/12 move analyses retain their denominators. The seven optimization instances, 83 blocks, 441 instructions, mapping, growth, commitment, eight drains, reset, fourteen promoted slots, fifteen symbolic guards, twenty machine guards, 44 scenarios and 16268 instruction steps retain their original scope. This includes independent register allocation, linked-machine checks, GD16 allocation origins, GD18–19 cleanup observations, 199299399 and 2, GD20–23 failure handling, arithmetic and full-width storage. The rule remains capture old, store replacement, destroy captured value.

The four solver exports and their diagnostics matched. The retained 919, 920, 921 and 512 subject sets include 3813 block entries, 77182 statement boundaries, 298 demand acceptances and 214 required rejections. The prior 4096 dense graphs, 131072 endpoint comparisons and zero missed required conflicts remain. Historical comparisons agreed for 269 borrowing decisions and 2928 code generation cases. Two production translations and one register-allocation subject remain unsupported.

The first legacy checkout lacked previously retained files. Its test suite reported zero failures and five unsupported groups including missing native coverage inputs. The first fuzz and saved-decision attempts lacked the retained corpus and each returned Make 2. These attempts are retained and excluded from qualification. With original inputs restored, saved-decision verification matched all 321 rows. Fuzz replay resolved 87/107 on each of three targets. The runner returned 1 and Make 2. The 60 historical exclusions comprise 33 SC0024, 24 SC0226 and three SC0806. Pre-tag returned 2 with zero failures and unsupported Mach-O runtime, argv and owned-array trampolines. The validation logs retain development and supplementary retries separately.

## Reproduction

Three independent distributions compared equal as complete files. Both permission-preserving extractions ran the proof and production checks with Fil-C. The table is cumulative. Only mask seven in [the final comparison](cmp-final27.log) counts as equal. Each differing path has three [raw instances](raw.sha256) without normalization. GD26 originally reported 707/896 and 766/965 with 597 differing instances. Those are historical results. The new comparisons below use GD27 builds throughout.

|Inventory|Paths|All equal|Differing|Raw instances|
|---|---:|---:|---:|---:|
|Historical|738|563|175|525|
|GD21|762|583|179|537|
|GD22|783|602|181|543|
|GD23|805|621|184|552|
|GD24|833|647|186|558|
|GD25 implementation|870|681|189|567|
|GD25 combined|920|724|196|588|
|GD26 implementation|896|704|192|576|
|GD26 combined|965|763|202|606|
|GD27 implementation|918|723|195|585|
|GD27 combined|1023|812|211|633|

The [203 checked subject hashes](repro-subjects.sha256) include the 126 historical deterministic subjects. Separately, 224 preprocessing inputs, 44 cross-target programs, nine LIR snapshots, two lifecycle images and 100 supplemental object/executable pairs matched. The [detached input manifest](detached-all.sha256) covers 4548 instances. Host build nondeterminism remains open. The GD17 review tarballs and early GD5 executable remain unavailable. Their recorded identities cannot be freshly verified here.

The final make test retry returned 2 with zero failures and four unsupported groups. These cover foreign bitfield record dumps and the three Mach-O trampolines. The 294 compression parity rows in both attempts were byte-identical to GD26. The legacy label Plain C refers to a reference compiled by the pinned Fil-C driver in tests/filcc_pack.c. All workflow logs, including the missing-input attempts, are preserved.

## Hardware and archival procedure

The physical kit carries the exact implementation identity and matching source archive. Each of seven selected probes was compared with its expected output on physical Linux x86-64, Linux AArch64 under QEMU and Windows x86-64 under Wine. The other four physical environments are outstanding. The final archive hashes, replay checks and mode inventories accompany the documentation commit outside the sealed payload.

## Sealed evidence

|Review|Bytes|File hashes|Modes|Historical replay|GD25, GD26 and GD27|
|---|---:|---:|---:|---|---|
|Original|2,009,868,706|20,276|21,263|72 accepted, 12 expected unsupported|passed separately|
|Compact|1,057,436,838|20,277|21,264|72 accepted, 12 expected unsupported|passed separately|

Both fresh extractions reconstructed identically to their own archives. The compact copy retains the original modes. Shared file digests agreed on 20,275 paths, compared with 20,263 in GD26. Both passed post-replay verification of payloads and detached inputs. The hardware package reconstructed identically and verified 260 payload hashes and 51 named checks. The [four package digests](packages.sha256), [replay digests](review-replay.sha256) and [workflow inventory](workflows.sha256) identify the sealed artifacts. The final qualification decision is unchanged after this replay.
