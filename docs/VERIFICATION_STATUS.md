# MemSafeC verification dashboard

**[Preprocessor structural refactor & unified `WF(PPState)` induction](verification/pp-wf-induction.md)** · **[Interner `WF(ScInterner)` induction (`06b` / `P06`)](verification/intern-wf-induction.md)** · **[Runtime & native failure contracts (MSC-024 Rank #1)](verification/runtime-contracts-wf.md)** · **[General native arena & exit-plan lowering (MSC-024 Rank #2)](verification/arena-exit-wf.md)** · **[Historical GD1–GD44 log](VERIFICATION_LOG.md)** · [ADR 0007](adr/0007-pp-monotonic-state-and-bindgen-tcb.md) · [TCB boundary](TRUSTED_COMPUTING_BASE.md#concrete-interfaces)

On branch `refactor/pp-wf-induction`, `src/front/pp.c` replaces impure spelling lookup (`pp.c:301-302` `snprintf` + `sc_intern_n`), non-transactional argument caches, and live interior pointers with a private monotonic chunked `ScPpArena`, strictly pure `sc_pp_text`, transactional `sc_pp_expand_arg`, and index/slice handles. This breaks the 5-row mutual-recursion cycle (`P03 ↔ P05 ↔ P06 ↔ P09 ↔ P12`) via a single written structural induction `WF(PPState)` (discharging `P03`, `03a`, `05a/05b` + expansion-scope `05c`, `06a`, `P09`, and `P12` conditional on `lex`/`srcmgr`/`intern` contracts) while preserving byte-identical codegen (`make codegen-identity`). Hardening `src/common/intern.c` (`SC_INTERN_MAX_CAP`, widened load-factor arithmetic, `ckd_mul` growth/byte-size guards, transactional publication order, and explicit monotonic `ScArena` lifetime contract) together with [WF(ScInterner)](verification/intern-wf-induction.md) (`make intern-wf-test`) discharges `06b` and completes `P06` under the same written-induction honesty boundary. [Runtime & native failure contracts (Rank #1)](verification/runtime-contracts-wf.md) (`make runtime-contract-test`) closes concrete MSC-024 runtime/native failure-contract gaps across `include/safec23.h`, `stdlib/arena.h`, `src/backend/lir_builtins.c`, `src/backend/native.c`, `src/backend/enc_x86_64.c`, and `src/backend/enc_aarch64.c` (Win64 7-syscall `SC0802` gate, `x64_win_write` & `mainCRTStartup` guards, Linux `-errno -> -1` parity, single-write `sc_print_f64`, clock/sleep/stdio/`getrandom`/`getpid`/fd-table/arena hardening, and defensive rejection of retired `SC_BI_ALLOC_PAGES`/`SC_BI_FREE_PAGES`). [General native arena & exit-plan lowering (Rank #2)](verification/arena-exit-wf.md) (`make arena-exit-wf-test`) closes frontend `defer` control-flow hijacking (`return`/outer-`break`/`continue`/`goto` across `defer`) and `goto`-across-`defer` Q9 gaps in `src/sema/typeck.c`, enforces the closed-arena invariant (`base == 0 ==> off == 0 && cap == 0`), fail-closed missing-region diagnostics (`SC0807`), and fresh dead-tail blocks after `return`/`break`/`continue` in `src/backend/lir.c`, synchronizes `verification/arena_source_rules.h` & `verification/cleanup_source_rules.h`, and checks the unified `WF_exit` / `WF_arena` / `WF_barrier` invariants across every optimization pass, register allocation, cross-backend execution, and forced OOM. `src/tools/bindgen.c` (`P08`, `P11`, and bindgen's `P10`) is separated out of the release-blocking MSC-024 generated-binary TCB; `src/front/pp.c` remains in the compiler frontend TCB. `P07` (directive loop), `P10` (`src/front/parse.c`), mechanized proof, physical non-Linux-x86-64 target runs, and remaining MSC-024 refinement/external-review obligations remain open. Historical GD35–GD44 records remain archived below untouched.

## Historical GD44 baseline

**[GD44 assessment and 100 answers](verification/gd44/report.md)** · [Original scope](verification/gd44/original.md) · [Premise ledger](verification/gd44/ledger.md) · [Forward and backward proof](verification/gd44/calculus.md) · [Review](verification/gd44/review.md) · [Replay](verification/gd44/reproduction.md) · [Qualification](verification/gd44/qualification.md) · [Storage](verification/gd44/storage.md)

Read the [storage policy](STORAGE.md) before running checks. GD44 follows a quoted token from its construction at pp.c 389 through the rescan at 579 and a later collection to 590. Reviewed written proofs establish original 03b (a waiting parent keeps its payloads and earlier slots) and 03c (every ordinary child return supplies its exact ordered emissions). Gross and net elimination are two at subdivision level and zero at parent level. Fil-C checks a narrower reusable conditional result. Original 03a and P03 remain open. Nine of twelve original obligations remain open, with 0/5 dependency-cycle closures and 3/5 universal 12b components in writing. The continuous general prefix remains 1056–1076. The [next implication](verification/gd44/report.md#z--the-next-required-implication) is the decimal length at 301–302.

The exact implementation bf1d47e passed 27/27 mandatory, 7/7 separate safety, 9/9 release-local and 6/6 restored replays locally. Full platform evidence and independent external assessment remain outstanding. Start with the [reproduction procedure](verification/gd44/reproduction.md).

## Earlier assessments

**[GD43 assessment and 132 answers](verification/gd43/report.md)** · [Original scope](verification/gd43/freeze.md) · [Derivation](verification/gd43/proof.md) · [Service effects](verification/gd43/effects.md) · [Review](verification/gd43/review.md) · [Replay](verification/gd43/preflight.md) · [Validation](verification/gd43/validation.md) · [Storage](verification/gd43/storage.md)

Read the [storage policy](STORAGE.md) before running checks. GD43 follows a chosen pending token through the guarded pop at 425, collection at 445 and raw selection at 408 and 520 for a restricted family. The [remaining implication](verification/gd43/proof.md#remaining-production-cut) is to derive current ownership from each actual introduction at 590 or 579 and preserve it across every applicable service. Original 03a remains open. Gross and net premise elimination are zero. Nine of twelve original obligations remain open, with 0/5 dependency-cycle closures and 0/5 universal 12b components. The continuous general prefix remains 1056–1076.

The [original storage refusals](verification/gd43/storage.md) preceded a [separate exact-revision qualification](verification/gd43/qualification/report.md). Local results are 27/27 mandatory, 7/7 separate safety, 9/9 release-local and 6/6 restored replays. Full platform evidence and independent external assessment remain outstanding. Start with the [reproduction procedure](verification/gd43/qualification/reproduction.md) and [updated storage register](verification/gd43/qualification/storage.md).

**[GD42 assessment and 92 answers](verification/gd42/report.md)** · [Derivation](verification/gd42/proof.md) · [Original 03a](verification/gd42/decision.md) · [Ledger and continuation](verification/gd42/acceptance.md) · [Replay](verification/gd42/preflight.md) · [Qualification](verification/gd42/validation.md) · [Storage](verification/gd42/storage.md)

Read the [storage policy](STORAGE.md) first. GD42 follows a generated identifier through a returning scan, six temporary releases and the waiting argument cache. The full C transfer and whole-stack lift still depend on written arguments. The first missing general inference is the current payload of an arbitrary scheduled token at the 425 pop. The checker also needs to preserve each collected occurrence through every intervening service. Original premise elimination remains zero, 9/12 rows remain open, 0/5 cycle members are closed and the continuous prefix remains 1056–1076.

**[GD41 assessment and 78 answers](verification/gd41/report.md)** · [Proof](verification/gd41/ownership.md) · [Ledger and remaining implication](verification/gd41/acceptance.md) · [Replay](verification/gd41/preflight.md) · [Qualification](verification/gd41/validation.md) · [Storage](verification/gd41/storage.md)

Read the [storage policy](STORAGE.md) first. GD41 admits nested function expansion inside the argument at pp.c 414 under a restricted source and service contract. The proof reaches the resumed first operands. A generated spelling created inside that child still needs a shared-service frame. Original premise elimination is zero, 9/12 obligations remain open, 0/5 cycle members are closed and the general prefix remains 1056–1076.

**[GD40 assessment and 58 answers](verification/gd40/report.md)** · [Ownership and retirement](verification/gd40/ownership.md) · [Replay](verification/gd40/acceptance.md) · [First unresolved inference](verification/gd40/acceptance.md#first-remaining-production-inference) · [Preflight](verification/gd40/preflight.md) · [Qualification](verification/gd40/validation.md) · [Storage](verification/gd40/storage.md)

Start with the [storage policy](STORAGE.md). GD40 checks the pending suffix after a function-like predecessor frees its argument storage. The successful singleton cache permits an argument-derived survivor. An embedded output loan across a further nested invocation at 414 remains open. Zero original premises eliminated, 9/12 rows open, 0/5 cycle members closed. The general prefix remains pp.c 1056–1076.

**[GD39 assessment](verification/gd39/report.md)** · [Exact forwarding family](verification/gd39/suffix.md) · [Independent replay](verification/gd39/acceptance.md) · [First unresolved step](verification/gd39/acceptance.md#exact-continuation) · [Premise ledger](verification/gd39/accounting.tsv) · [Preflight](verification/gd39/preflight.md) · [Validation](verification/gd39/validation.md)

GD39 checks the pending lexical suffix through an earlier object-like expansion at 598 and the resumed first paste operands. GD40 extends that result to the two function-like cases above. Zero original premises eliminated, 9/12 rows open, 0/5 cycle members closed. Read the [storage policy](STORAGE.md) before running the checks.

The [GD38 assessment](verification/gd38/report.md) follows a registered file through a first raw argument and two first-paste lookups. See its [direct lexical family](verification/gd38/lexical.md), [replay](verification/gd38/acceptance.md), [production requirements](verification/gd38/relationships.tsv), [preflight](verification/gd38/preflight.md) and [validation](verification/gd38/validation.md).

The [GD37 follow-up](verification/gd37/retro.md) checks the watched lexical occurrence through the actual paste copy in four bindgen executions. The [first unresolved inference](verification/gd37/handoff.md) still requires general preservation of the referents and suspended heap. See [replay and preflight](verification/gd37/qualification.md), [validation](verification/gd37/retro-validation.md) and [base selection](verification/gd37/publication.md).

The [GD37 assessment](verification/gd37/report.md) checks the collected slot and conditional restoration of a read loan. [The first unresolved inference](verification/gd37/handoff.md) concerns the referenced spelling and hide resources at the argument pop. Nine of twelve original obligations remain open, including all five cycle members. The [machine-readable ledger](verification/gd37/mathematics.json) records zero original premise eliminations.

The [GD36 assessment](verification/gd36/report.md) adds private address-flow, family layout and conditional occurrence transport checks. The [first missing inference](verification/gd36/handoff.md) is still production applicability at capture. Original counts remain 9/12 open, 0/5 cycle rows closed and 3/18 scoped or conditional discharges. See [validation](verification/gd36/validation.md) and [independent replay](verification/gd36/replay.md).

The [corrective replay review](verification/gd35/replay-review.md) resolves the four original fixture discrepancies. The [current contract](verification/gd35/replay.md) checks one consistent history for each record. The [qualification evidence](verification/gd35/replay-validation.md) is separate from mathematical closure. The cycle remains 0/5 closed, with 9/12 original obligations open and 3/18 subdivisions discharged at restricted scope. [GD36 prerequisites](verification/gd35/replay-handoff.md) retain the five parts of 12b.

The [MSC-024 GD35 follow-up](verification/gd35/outputs.md) checks both descriptors at 8/8 successful and 7/7 failed-path bindgen cleanup observations. Seven observations revisit two embedded destinations, four on success and three on failure. Separate fixture replay checks the copy parent, output growth, modeled permissions and graph coverage. The conditional argument for arbitrary lengths still requires caller and service premises. Nine original caller obligations remain open. The [previous validation results](verification/gd35/validation.md) apply to the original GD35 implementation.

[MSC-024 GD27](verification/gd27/report.md) checks both ordinary returns and the terminal case of macro argument expansion. The [route ledger](verification/gd27/route-ledger.tsv) separates those local deductions from the pending child heap, processing-loop and last-use proofs. [The dashboard](verification/gd27/dashboard.tsv) retains two Class 5 components, 0/40 universal insertion sites and 0/52 universal shared writers. All [nine gates](verification/gd27/gates.json) passed locally. Release qualification and the seven original acceptance requirements remain open. See [replay](verification/gd27/review.md), [workflow exits](verification/gd27/status.tsv) and [machine results](verification/gd27/results.json).

[MSC-024 GD26](verification/gd26/report.md) preserves all six initialization orders and checks [20 root lexer paths](verification/gd26/transitions.tsv) under the [stated foundations](verification/gd26/trust.tsv). The [route ledger](verification/gd26/route-ledger.tsv) still requires recursive caller inputs, writer effects and final uses. The [coverage table](verification/gd26/dashboard.tsv) records 0/40 universal insertion sites, 0/52 shared writers and two Class 5 components. All [nine local gates](verification/gd26/gates.json) passed. Release qualification, primitive h and the seven acceptance packages remain open. See [replay instructions](verification/gd26/review.md), [workflow exits](verification/gd26/status.tsv) and [machine-readable results](verification/gd26/results.json).

[MSC-024 GD25](verification/gd25/report.md) establishes the private three-literal prefix in [six orders](verification/gd25/permutations.tsv). The [full route](verification/gd25/route-ledger.tsv) still needs arbitrary lexer and recursive preprocessing histories, intervening writes and last uses. The [nine local gates](verification/gd25/gates.json) passed. T2 and sc_pp_text remain Class 5. Class 6, Class 7, all five remaining primitive h obligations and the [seven acceptance packages](verification/gd25/report.md#historical-proofs-and-acceptance) remain open. See [replay](verification/gd25/review.md), [workflow exits](verification/gd25/status.tsv) and [machine results](verification/gd25/results.json).

[MSC-024 GD24](verification/gd24/report.md) retains the GD23 probe theorem and adds a second Class 5 component for [preprocessing spelling](verification/gd24/text.tsv). Both [incoming transfers](verification/gd24/edges.tsv) replay under a frame. Universal coverage remains 0/2 with 0/40 insertion sites fully established. The [dependency ledger](verification/gd24/ledger.tsv) keeps Class 6, Class 7 and all five scope-entry obligations open. [All nine local gates passed](verification/gd24/gates.json). Same-source physical runs and external assessment remain pending.

[MSC-024 GD23](verification/gd23/report.md) establishes one [contract-relative production component](verification/gd23/rules.md). The probe loop has 0 open internal implementation goals and 2 incoming edges still requiring universal caller proofs. The [nine local gates](verification/gd23/gates.json) passed. Complete component composition, universal historical primitives and executable correspondence remain at zero. See the [comparison](verification/gd23/dashboard.tsv), [T2 criteria](verification/gd23/criteria.tsv), [interner matrix](verification/gd23/matrix.tsv) and [scope-entry assessment](verification/gd23/primitive-h.tsv).

[MSC-024 GD22](verification/gd22/report.md) passed [all nine local gates](verification/gd22/gates.json). Two certificates check indexed storage and finite interner histories under explicit framing conditions. The [26 interner criteria](verification/gd22/matrix.tsv) and [dependency graph](verification/gd22/dependencies.tsv) identify open writer, caller and consumer proofs. Primitive h remains at 5 open obligations and 4 of 20 local criteria. Universal production families and complete executable correspondences both remain at zero. Four physical targets and external assessment remain outstanding.

[MSC-024 GD21](verification/gd21/report.md) passed all nine local gates. Universal production families and complete executable correspondences remain at zero. Of 6,716 candidate writes, 27 have conditional bindings, 129 selected rows remain unresolved and 6,560 remain unclassified. See the [comparison](verification/gd21/dashboard.tsv), [open obligations](verification/gd21/ledger.md), [A–T assessment](verification/gd21/matrix.tsv) and [command outcomes](verification/gd21/status.tsv).

[MSC-024 GD20](verification/gd20/report.md) checks frontend arena preservation for represented histories and guards failed MIR table allocation. Primitive h remains conditional. See the [open caller premises](verification/gd20/ledger.md) and [qualification matrix](verification/gd20/matrix.tsv).

[MSC-024 GD19](verification/gd19/report.md) adds nested cleanup transfer propagation. The candidate has 92 conditional source refinements among 1,338 definitions. Universal production families remain at zero. Two helper laws still need full production applicability.

[MSC-024 GD18](verification/gd18/report.md) corrects two missing destructor transfers and checks exported type closure. Of 1,332 definitions, 88 have conditional whole-function checks. Three historical imports are replaced locally. Only padding is discharged end to end.

[MSC-024 GD17](verification/gd17/report.md) checks row allocation, endpoint bounds, substitution of represented destructor copies and weak transfer closure. The [ledger](verification/gd17/discharge.tsv) records two derived local laws and the remaining production conditions. MSC-024 remains partial.

[MSC-024 GD16](verification/gd16/report.md) corrects loan flow on repeated arena allocation and proves the arithmetic padding bound. All nine [local gates](verification/gd16/gates.json) passed. Full release validation still needs same-source physical evidence. The [proof scope](verification/gd16/rules.md) and [assumption ledger](verification/gd16/assumptions.tsv) separate the allocation-site theorem from general release authority.

[MSC-024 GD15](verification/gd15/report.md) adds source checks for weak updates, projected interval separation and stream ownership induction. All four original requirements remain partial. The [rules](verification/gd15/rules.md) identify the production premises still needed for release.

[MSC-024 GD13](GD13_RELEASE.md) checks projected subranges, demand transfer, the actual native cleanup call and stream acquisition. All four original requirements remain partial. [Measured results](verification/gd13/report.md).

[GD12 completion dashboard](GD12_AUTHORITY.md) covers projected demand, lowered reset arguments and partial stream failures.

[GD11 completion dashboard](GD11_RUNTIME.md) covers live storage, release ordering, failure prefixes and lowered arguments. All nine local gates passed on `ba651d1`. MSC-024 remains partial. See the [seven packages](verification/gd11/packages.tsv) and [measured validation](verification/gd11/report.md).

[GD10](GD10_REFERENCE.md) derives both surviving reference masks in the conditional sibling copy that failed [GD9](GD9_STORAGE.md). General destructor correspondence and per-runtime failure qualification remain partial. [Seven work packages](verification/gd10/packages.tsv) · [Measurements](verification/gd10/report.md)
[GD8](verification/d307b29.md) checks conditional aliases and hidden demand on 229 solver boundaries. Two additional conditional range-construction refinements bring the total to 78. MSC-024 remains partial. [Exact domain](ALIAS_SENSITIVE_DEMAND.md)

[GD7 loan multiplicity](LOAN_MULTIPLICITY.md) checks a repeated borrowing site, two surviving holders and heap cleanup in the same loop. The [clean candidate](verification/cfbea8e.md) passed nine gates. MSC-024 and nine other invariants remain partial. [Machine-readable results](verification/gd7-results.json)

[GD6 generalized ownership](GENERALIZED_OWNERSHIP.md) connects projected transfers, surviving loans and reset to the same loop step. The [local report](verification/30021c9.md) records 75 conditional whole-function refinements, nine successful gates and pending physical qualification.

[GD5 dynamic ownership](DYNAMIC_OWNERSHIP.md) checks conditional cleanup through a repeated loop step. [a417dff](verification/a417dff.md) passed nine gates without omissions. [Full results](verification/gd5-results.json) distinguish the conditional proof from execution samples. MSC-024 remains partial.

[GD4 condition witnesses](CONDITION_WITNESSES.md) bind source operands to the observed safety branch. [adac849](verification/adac849.md) passed nine local gates with no omissions. The [report](verification/adac849.json) retains the incomplete physical qualification.

[GD3 predicate correspondence](CROSS_PROJECTION.md) extends the restricted scalar result. The [3a43d8e qualification record](verification/3a43d8e.md) reports nine local passes, ten partial invariants and outstanding physical evidence. See the [independent checker boundary](CROSS_PROJECTION.md#dependency-graph-and-replay).

[GD2](verification/308bd26.md) passed all nine local gates on clean commit 308bd26. Full qualification remains pending. The [restricted independent source judgment](INDEPENDENT_SEMANTICS.md) preserves all existing partial classifications.

[0b9c208](verification/0b9c208.md) passed all nine local gates with no omissions. [GD1](GENERAL_DERIVATION.md) strengthens direct scalar initialization and scope correspondence. Ten invariants remain partial and physical qualification is pending.

[32d71fd](verification/32d71fd.md) checks [selected primitive transitions](PRIMITIVE_REFINEMENT.md). The [inventory](verification/primitive-function-inventory.tsv) records 71 conditional whole-source refinements and zero complete executable proofs. See the [S10 ledger](verification/primitive-assumptions.tsv) and [validation JSON](verification/32d71fd.json).

[1e39f51](verification/1e39f51.md) passed all nine gates with zero omissions. [Conditional induction](FRONTEND_SIMULATION.md) covers selected finite derivations. The inventory now records 67 conditional refinements and zero executable proofs. Full target qualification remains pending.

[995428f](verification/995428f.md) passed nine local gates with zero omitted cases. [Statement correspondence](STATEMENT_SEMANTICS.md) covers selected continuation and cleanup rules. The [inventory](verification/statement-function-inventory.tsv) records 1,323 definitions, 231 patterns, 98 structural checks, 83 restricted transfers, 64 conditional refinements, 94 bounded executions and zero executable proofs. MSC-024 remains partial.

[7bef746](verification/7bef746.md) passed nine local gates with zero omissions. [Expression correspondence](EXPRESSION_SEMANTICS.md) adds conditional range, overwrite and composition results. The [1,323 definitions](verification/expression-function-inventory.tsv) include 229 patterns, 95 structural, 82 restricted, 60 conditional whole-source and 91 bounded results. Complete executable proofs remain zero. General S10 and physical qualification remain open.

[9ce402e](verification/9ce402e.md) passed nine gates with zero omissions. [Frontend evidence](FRONTEND_PRESERVATION.md) adds conditional predecessor inversion and bounded translation checks. The [1,321 definitions](verification/frontend-function-inventory.tsv) include 227 explicit patterns, 88 structural, 79 restricted, 57 conditional whole-source and 84 bounded results. Complete executable proofs remain zero. S10 and physical qualification remain open.

[8bfda55](verification/8bfda55.md) passed all nine gates with zero omissions. [Indexed propagation](VERIFIED_SCALING.md) preserves the represented closure. The [1,321 definitions](verification/scaling-function-inventory.tsv) include 226 patterns, 80 structural, 71 restricted, 55 conditional whole-source and 76 bounded executions. Complete executable proofs remain zero. Same-source physical qualification is pending.

[833a041](verification/833a041.md) passed nine gates with zero omissions. [Surviving effects](SURVIVING_EFFECTS.md) adds two conditional source results. Among [1,317 definitions](verification/surviving-function-inventory.tsv), counts are 222 patterns, 76 structural, 67 restricted transfer, 53 conditional whole-source, 72 bounded executions and zero complete executable proofs. Full qualification remains pending.

[92aab3d](verification/92aab3d.md) passed nine gates with zero omissions. Physical qualification remains pending. [Cleanup effects](DESTRUCTOR_EFFECTS.md) adds five conditional source results. The [1,313 definitions](verification/destructor-function-inventory.tsv) include 218 explicit patterns, 72 structural, 63 restricted transfer, 51 conditional whole-source and 68 bounded execution classifications. These overlap. Complete executable proofs remain at zero.

[e374243](verification/e374243.md) passed all nine local gates with zero omissions. Same-commit physical evidence is missing. [Caller substitution](INTERPROCEDURAL.md) adds six conditional source results. The [1,312 definitions](verification/call-function-inventory.tsv) have 217 explicit patterns, 67 structural classifications, 58 restricted transfers, 46 conditional whole-source refinements, 63 bounded executions and zero complete executable proofs. These classifications overlap.

[3350c99](verification/3350c99.md) passed all nine local gates with zero omissions. Physical qualification remains pending. [Canonical roots](CANONICAL_ROOTS.md) adds four conditional source refinements. The [1,310 definitions](verification/root-function-inventory.tsv) have 215 explicit patterns, 61 structural classifications, 52 restricted transfers, 40 conditional whole-source refinements, 57 bounded executions and zero complete executable proofs. These counts overlap.

[8b7656d](verification/8b7656d.md) passed nine local gates with zero omissions. Same-commit physical evidence is missing. [Origin correspondence](ORIGIN_COMPLETENESS.md) proves closure for represented issues and frozen projections. [1309 definitions](verification/origin-function-inventory.tsv) include 214 explicit patterns, 57 structural classifications, 48 restricted transfers, 36 conditional whole-source judgments, 53 bounded executions and zero complete executable proofs. These categories overlap.

The [storage assessment](verification/e804788.md) records the [conditional overlap and path argument](STORAGE_CORRESPONDENCE.md) and [open dependencies](verification/storage-dependencies.tsv).

The [production transfer assessment](verification/ace8984.md) records the [MIR matrix and conditional composition](BLOCK_TRANSFER.md). All 25 MIR kinds have explicit borrow semantics. The solver result is conditional on well-formed inputs and helper contracts. Ten invariants remain partial.

The [borrow refinement assessment](verification/ebe86f1.md) distinguishes [conditional solver and source results](BORROW_REFINEMENT.md) from the 49,152 boundary projections checked on 4,096 graphs. Host tools still vary. The ten partial invariants remain partial.

The [loan authority assessment](verification/adf8580.md) records all nine local passes for `adf8580` with zero omissions. The [source and authority theorems](LOAN_AUTHORITY.md) retain explicit representation assumptions. Host determinism, general compiler correspondence, independent review and physical qualification remain open.

The previous [semantic preservation assessment](verification/847db35.md) records nine local passes without omissions on `847db35`. Cross-target execution took 297.538 seconds. The release remains unqualified. [Semantic obligations](SEMANTIC_PRESERVATION.md) · [Frame allocation analysis](FRAME_INDEX.md)

**Full release qualification is pending.** Earlier clean implementation `8927295` passed nine local gates, with zero omissions and stable inputs. The increment adds restricted semantic correspondence for shared backing storage, recursive lifetime summaries, concrete borrow paths and the checked AST, safety MIR and native LIR projections of a control and destructor subject. General host compilation remains variable across three clean extracted builds. [Qualification record](verification/8927295.md) · [Mathematical scope](GENERAL_LIFETIMES.md)

| Measure | Current evidence |
| --- | --- |
| Documented safety invariants | 28 permanent IDs |
| Invariants with regression links | 28. Ten entries identify partial coverage explicitly. Link counts measure traceability and do not imply all linked tests ran in the Fil-C-only gate. |
| Complete safety invariants with machine-checked proofs | 0 |
| Compiler refinement proofs | 0 whole stage boundaries. One production typed-AST and LIR observation is associated with a checked model certificate. |
| Validator model soundness | One universally quantified acceptance theorem for guarded straight-line LIR. The kernel checks nine theorems across 25 proof cases, including induction on word logs and traces. [Proof scope](VALIDATOR_SOUNDNESS.md) |
| Guarded LIR source acceptance | Checked rules for all 23 project functions in the direct acceptance path. The parser, evaluator and decision compose with the model theorem for admitted artifact streams. Fil-C binary correctness, production export and native instruction correspondence retain separate trust boundaries. [Acceptance theorem and TCB](VALIDATOR_ACCEPTANCE.md) |
| Mathematically modeled fragments | Core 1 fixed reads and pure Word expressions, Core 2 restricted integers and control, one Core 3 initialized record and slice scope, bounded ownership and reborrowing, and a sequentially consistent abstract mutex. |
| Machine-checked certificate scope | Core 1 Word interval, nonzero divisor and fixed three-element array bounds rules, for the submitted symbolic expression and input-domain hypotheses. Three accepted interval certificates and eight rejected variants. The refinement consumer accepted two term equivalence certificates and rejected seven mutations. |
| Exhaustive bounded verification | 944 reachable ownership model states and 20,768 transitions over 22 actions. The abstract mutex model explores 17 states and 34 scheduler attempts. The arithmetic gate checks 65,536 pairs each for modular addition and division, plus 257 indices. |
| Backend reference coverage | Eight Core 1 source programs and four input values. The local gate runs 128 comparisons for each of the release and debug host compilers. Core 2 adds 144 comparisons with 27 expected traps. Core 3 adds 12 comparisons with 6 traps. The Core 1 cross-target probes add 64 comparisons via QEMU and Wine. |
| Optimization coverage | Requirements and regression links for 13 categories. Seven actual arena optimizer instances have independently checked semantics in the restricted fixture domain. The local gate also checks instruction selection, range and lookahead analysis, LIR classification and def-use, and control-flow parity. The vector probe asserts selected blocks in the allocated LIR and executes the image produced by that same compilation. |
| Trusted computing base | Shared checked frontend, IRs and transformations, Fil-C host, native and C23 backends, runtime, library, build inputs and platform services. The evidence additionally trusts the C23 models, certificate checker and runner. |
| Independent external review | No independent external review recorded. |
| Latest recorded nine-gate result | [e804788](verification/e804788.json) passed all nine locally with zero omissions. Cross-target execution took 130.174 seconds. Physical evidence remains incomplete. |
| Prior block-transfer result | [ace8984](verification/ace8984.json) passed all nine locally with no omissions. Cross-target execution took 130.918 seconds. Same-commit physical evidence remains incomplete. |
| Compiler definition inventory | [1,300 definitions](verification/storage-function-inventory.tsv), 205 patterns, 47 structural subjects, 43 restricted transfers, 34 conditional whole-source refinements, 43 bounded executions and zero complete executable proofs. Classifications overlap. |
| Prior block-transfer inventory | [1,299 definitions](verification/block-function-inventory.tsv), 203 patterns, 38 structural subjects, 37 restricted transfers, 25 conditional whole-source refinements, 37 bounded production executions and zero complete executable proofs. |
| Prior borrow refinement run | [ebe86f1](verification/ebe86f1.json) passed all nine locally with no omissions. Cross-target execution took 132.233 seconds. Same-commit physical evidence remains incomplete. |
| Prior borrow refinement inventory | [1,299 definitions](verification/borrow-function-inventory.tsv), 201 patterns, 33 structural subjects, 34 restricted transfers, 20 conditional whole-source refinements, 34 bounded production executions, zero complete executable proofs. |
| Prior loan authority run | [adf8580](verification/adf8580.json) passed all nine locally, including the cross gate in 154.015 seconds. Release status remains incomplete. |
| Prior loan authority inventory | [1,298 definitions](verification/authority-function-inventory.tsv), 196 patterns, 20 structural subjects, 22 restricted transfers, 7 conditional whole-source refinements, 25 bounded executions and zero complete executable proofs. |
| Prior semantic preservation run | [847db35](verification/847db35.json) passed nine gates with clean stable inputs. Missing physical evidence kept the release command incomplete. |
| Historical compiler inventory | [1,294 definitions](verification/semantic-function-inventory.tsv), 192 patterns, 20 structural subjects, 21 restricted transfers, 21 bounded production executions, two conditional whole source refinements, zero complete executable proofs. The five new partial arguments overlap these counts. All 1,294 retain assumptions. |
| Previous nine-gate results | [`8927295e9c590f62e3a2d0e15061612e65d8f14e`](verification/8927295.json). Nine passed, zero omitted, with clean and stable inputs. [Previous deterministic candidate](verification/2d7a0b3.json) · [Drop-flag candidate report](verification/4a7a2dc.json) · [Frontend cleanup candidate report](verification/fcc7b59.json) · [MSC-024 compositional candidate report](verification/f9fcf8d.json) · [Native arena candidate report](verification/32ad56d.json) · [Arena and register allocation candidate report](verification/641a645.json) · [ABI and allocator candidate report](verification/fe273c4.json) · [Native alignment candidate report](verification/e713828.json) · [Acceptance candidate report](verification/d6d9b75.json) · [Refinement candidate report](verification/17f9e14.json) · [Soundness candidate report](verification/1322b86.json) · [Translation candidate report](verification/03a98de.json) · [Layout candidate report](verification/3f12a73.json) · [Earlier candidate report](verification/c389bdd.json) |
| Last fully validated commit | None recorded. |

[Invariant matrix](SAFETY_INVARIANTS.md) · [Reference rules and proof boundary](SEMANTICS.md) · [Optimization report](OPTIMIZATION_VALIDATION.md) · [TCB details](TRUSTED_COMPUTING_BASE.md)

## Arena and register allocation evidence

The [ownership composition](OWNERSHIP_CORRESPONDENCE.md) extends the conditional frontend and LIR results and adds a mandatory byte-for-byte supplemental C rebuild.

The ownership-dataflow increment adds concrete-to-must/may projection, runtime flag-event induction, remaining exit and move source rules, conditional temporary capture/destructor routing, and scoped borrow projection. The original 7-exit and 12-move function inventories are now fully source-checked in the specified domains, with eight matching flag traces. Actual runtime effect and complete frontend-to-binary correspondence remain conditional. The extracted source reproduced thirteen preprocessing inputs, nine LIR snapshots, both native arena images and 44 cross-target binaries. Repeated identical Fil-C compilations of the supplemental C-emission lifecycle program produced differing executable bytes; each saved variant passed its runtime check. [Drop-flag proof specification and inventory](FRONTEND_DROP_FLAGS.md) · [Measured validation and reproduction](verification/4a7a2dc.md)

The frontend cleanup increment adds conditional ordered exit-plan selection, guard and finite dataflow derivations. The proof gate checks 26 corresponding production function bodies and eight selected dispatch sites, replacement and remaining aggregate field routing, and reuses the open-region drain induction. Eleven source mutations and twelve missing-premise derivations rejected. Full cleanup effect and ownership/borrow flag correspondence, lowering fidelity and MSC-024 qualification remain open. [Frontend specification, proof scope and inventory](FRONTEND_CLEANUP.md) · [Measured validation and reproducibility](verification/fcc7b59.md)

The compositional increment adds seven independently validated production optimizer instances for the arena lifecycle fixture. It checks 83 blocks, 441 original instructions, 14 promoted private slots, 24 relocated literals and eight rotated edges, plus construction fragments and symbolic service guards. The conditional lifecycle transport derivation and nine scoped frontend source functions are checked. The new domain-specific evidence leaves whole production pass, full frontend-to-binary refinement and whole invariant qualification open. [Proof graph and acceptance criteria](ARENA_COMPOSITION.md)

The MSC-024 increment checks all nine dedicated arena helper bodies and keeps the three original general dispatcher boundaries explicit. It verifies the conditional abstract chain and trace induction, the linked lifecycle guard predicates for every Word64 result at the reached service sites, and 44 concrete linked-instruction scenarios across optimized and retained-check scalar images. Complete native arena implementation refinement, broader runtime contracts and physical qualification remain open. [MSC-024 refinement](NATIVE_ARENA_REFINEMENT.md)

The arena model checks 16 ownership transitions and four affine implications in addition to the existing padding induction. The production checker covers five whole C runtime helpers, six whole native helpers including the two existing planners, and three additional native lowering sites. The lifecycle passes on Fil-C and native Linux x86-64. Three actual register allocation subjects pass the independent checker, and one is explicitly unsupported. One accepted subject also passes independent linked x86-64 evaluation. Whole invariant, whole production boundary and independent review counts remain zero. [Scope, requirements and replay](ARENA_REGALLOC_CORRESPONDENCE.md)

## Native alignment evidence

The production correspondence increment adds machine-decoded scalar spill and reload checks, mixed-aggregate carrier probes and an encoded release-failure regression. The source checker checks two production storage-planning helpers against their arithmetic contracts. The native probes execute on Linux x86-64, QEMU AArch64 and Wine Win64. The macOS evidence consists of cross-built code and decoding. MSC-015, MSC-024 and MSC-026 remain partial. [Requirements and evidence](NATIVE_ABI_CORRESPONDENCE.md)

- The probe decodes eight generated frames per configuration in optimized and retained-check scalar builds across all five target descriptions. Execution yields 23 observations per configuration on direct Linux x86-64, QEMU AArch64 and Wine Win64. Both macOS configurations are encoding and cross-link evidence. AArch64 runs a 4,106-parameter stack call and Win64 runs a 524-parameter call that exercises the outgoing stack guard-page probe.
- The machine checker verifies seven conditional affine obligations and the four padding induction cases. The validation harness exercises the production extent helper over 20,607 residues at low and high addresses and measures 42 Fil-C runtime arena requests with alignments from 1 through 64 bytes.
- Ten invariants remain partial. MSC-015 gains concrete stack and allocation evidence. MSC-024 gains two independently triggered Linux mapping failure checks. Whole invariant proofs, whole production translation boundary proofs, and independent external review remain at zero. [Qualification details and proof scope](NATIVE_ALIGNMENT.md)

## Target evidence

Local execution used Arch Linux x86-64, kernel `7.3.8-arch1-1`, Intel Core Ultra 9 288V, and `/opt/fil/bin/filcc` 0.687, revision `36f07a2f8f8141b3488d7ca20a680fd629886eeb`. The host compiler release build uses `-O2 -g`, and its debug build uses `-O0 -g -fno-inline`. Both use `-fdebug-compilation-dir=.` with strict C23 and the required warning policy. Host compiler build modes are distinct from debug information in generated platform binaries.

| Target | Observed mode and configuration | Unavailable or pending |
| --- | --- | --- |
| Linux x86-64 | Physical host. Core 1 Fil-C driver build and emitted C23 at Fil-C `-O3`, native scalar with retained checks and native optimized, with two host compiler build modes. Vector probes select SSE2 and AVX2 on hardware. The AVX2 probe also runs under QEMU `-cpu max`. | Wider arithmetic, optimization and runtime matrix. |
| Linux AArch64 | QEMU 11.1.4 guest execution. Core 1 native static-syscall and a native NEON vector probe. | Physical hardware runs, same-source native debug/ABI coverage and target Fil-C. |
| Windows x86-64 | Wine 11.23 Staging compatibility execution. Core 1 native optimized PE32+ output. | Physical Windows execution, same-source SIMD/ABI qualification and target Fil-C. |
| macOS x86-64 | The same-commit Intel runner is configured in GitHub Actions. | No current runner result. |
| macOS Apple Silicon | The same-commit arm64 runner is configured in GitHub Actions. | No current runner result. |

Remaining work includes the legacy suite migration, runtime failure and library precondition audits, weak-memory and synchronization semantics, expansion of the reference and certificate models, a refinement link to the actual compiler, and target release records. Capturing a log on one target does not qualify another target or a different revision.

[Reproduction and roadmap](SAFETY_VALIDATION.md) · [Independent review package](INDEPENDENT_REVIEW.md)

## Scope of the advanced increment

The model-checked fragments have traceability to 12 IDs (MSC-001, MSC-002, MSC-003, MSC-004, MSC-009, MSC-010, MSC-012, MSC-013, MSC-014, MSC-016, MSC-020 and MSC-021). This is a count of invariant links to finite model properties, including properties of abstract state transitions and data. These runs do not establish the complete compiler invariants. The machine-checked equality and bounds results cover model obligations for MSC-001, MSC-013, MSC-014 and MSC-025. They share the trusted inference rules and leave the actual production translation relationship open.

The coverage review gives implementation and regression links, mathematical assumptions and explicit remaining acceptance criteria for all 28 IDs. New direct regression evidence exists for alignment and overflow handling, Cell attributes and Sync, guarded expression traversal, guarded declaration inventory, and native LIR bounds observation. The ten explicitly partial entries remain open. The physical Linux x86-64 qualification report can be associated with a clean isolated candidate. Cross-target runner results qualify their declared emulated configurations only. Same-candidate results on physical Linux AArch64, Windows x86-64 and both macOS architectures remain pending.

[Coverage review](SAFETY_COVERAGE_REVIEW.md) · [Refinement prototype](COMPILER_REFINEMENT.md)

## Completion and refinement increment

| Measure | Increment evidence |
| --- | --- |
| Whole invariants qualified / partial | 0 claimed fully qualified / 10 tracked as partial. All 28 retain regression traceability. |
| Machine-checked universal model theorems | One Core 1 fixed-read lemma covering the full 32-bit index domain in two symbolic leaves. Whole compiler invariant proofs remain at 0. |
| Translation evidence | One closed Core 1 typed-AST/optimized-LIR projection checked independently. One native image matched the driver image byte for byte and executed with the expected result. Whole compiler-stage proofs remain at 0. |
| Core 4 | Two conditional paths compared on the Fil-C driver, emitted C23 at Fil-C `-O3`, retained-bound native and optimized native. The cross-target gate adds both paths on QEMU AArch64 and Wine Win64. |
| Core 5 | 67 reachable states, 134 scheduler choices, 30 blocked acquires, and 4 terminal states. Fil-C POSIX lock handoff and thread-local isolation have direct runtime probes. |
| Existing gate coverage | Seven legacy Fil-C unit suites are now in the focused plan, with zero/short/EOF/error reads and a forced native mapping failure. |
| Physical qualification | Direct Linux x86-64 execution only. Reproducible cross-built probes for Linux AArch64, Windows x86-64, macOS Intel and macOS Apple Silicon are ready for physical runs. |
| Independent external review | Pending. |

[Ten partial-invariant results](PARTIAL_INVARIANT_RESULTS.md) · [Fixed-read lemma](FIXED_ARRAY_PROOF.md) · [Hardware probes](HARDWARE_QUALIFICATION.md)

## Layout correctness increment

- Packed pair size is 9 bytes, alignment is 1, and field offsets are 0 and 1. The two-element array occupies 18 bytes. Fil-C and native runs agree for the supported packed field, copy and by-value operations. Both macOS probes cross-build. Ten invariants remain partial and zero whole invariants qualify through machine proof. [Packed layout and limitations](PACKED_LAYOUT.md)
- Two fixed-array lemmas cover all 32-bit indices and thirteen affine obligations cover conditional access, subslices, same-width conversion range and packed stride. One independently parsed source probe is checked against both actual LIR projections. Whole production translation boundaries proved remain at zero. [Model theorems](AFFINE_SAFETY_PROOFS.md) · [Refinement boundaries](COMPILER_REFINEMENT.md)
- The Core 4 oracle checks that early return captures the value before ordered cleanup. The Core 5 message-passing fragment checks twelve abstract candidates and rejects one stale outcome when release and acquire synchronize. Physical target qualification and independent external review remain open. [Reference semantics](SEMANTICS.md)

## Production translation validation increment

- Six actual first-pass transformations validate for their full Word64 input domains. Two additional production functions are unsupported. The checks cover modular arithmetic, constant conversion, and a fixed local array update. They compare the observed production input and output in a standalone Fil-C checker. [Translation model and acceptance theorem](TRANSLATION_VALIDATION.md)
- Eight affine transfer identities are machine-checked. Six linked SysV x86-64 functions match their validated observations, including supported return and stack behavior. Whole production translation boundaries proved and whole invariants proved remain at zero. [Completion table](TRANSLATION_QUALIFICATION.md)
- Packed measurements remain covered. The independent native model checks bounded aligned stack accesses for its accepted functions. Ten invariants remain partial, and full physical target qualification remains open. [Packed layout](PACKED_LAYOUT.md)

## Validator soundness increment

- The standalone Fil-C proof kernel checks arithmetic transport, word-log lookup, typed writes, trace composition and terminal observations. The executable correspondence has a written specification and 12 contract cases. Five invalid derivations exercise the kernel's rejection paths. [Proof and correspondence](VALIDATOR_SOUNDNESS.md)
- Six production first-pass pairs and six linked SysV bodies remain validated. Two production functions remain unsupported. The machine checker now corroborates each accepted span with its linked unwind record. No whole production pass or complete safety invariant gained a proof. [Pass and artifact coverage](TRANSLATION_VALIDATION.md) · [Outstanding invariant obligations](TRANSLATION_QUALIFICATION.md)

## MSC-024 ownership and client paths

[Additional source inventory and theorem](FRONTEND_FLOW.md) extends the [binding candidate](OWNERSHIP_CORRESPONDENCE.md) with 68 additional body patterns, an indirect-origin and demand argument, conditional effect traces and a finite check of the arena client's control flow. The original nine-gate criteria and every historical denominator remain applicable. MSC-024 is partial.

## General lifetime and control increment

The [lifetime and control correspondence](GENERAL_LIFETIMES.md) adds independent normal-return equations and collecting path checks, actual production region and loan solver execution, and a checked AST/safety-MIR/native-LIR control and destructor subject. [Function inventory](verification/lifetime-function-inventory.tsv) preserves separate production evidence classifications. The general alias, suspended-parent, lifetime-summary and complete lowering obligations remain conditional.

### GD9

[Typed holders and implicit effects](GD9_STORAGE.md) · [Original acceptance matrix](verification/gd9/completion.tsv) · [Local measurements](verification/gd9/results.json). MSC-024 remains partial. The new certificate covers one guarded destructor with two possible surviving targets.
