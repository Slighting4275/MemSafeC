# Safety validation and implementation roadmap

Run `make verify-gd3` for the [comparison and ownership checks](CROSS_PROJECTION.md). These checks also run under verify-proofs. The [legacy comparison matrix](verification/gd3-legacy.tsv) is separate from the [nine-gate report](verification/3a43d8e.json).

Use the [pinned Fil-C policy](FILC_POLICY.md) and [GD2 replay](INDEPENDENT_SEMANTICS.md). The [308bd26 gate report](verification/308bd26.json) records the clean implementation candidate.

## Baseline review

The baseline checkout was `d756f9d` with existing preprocessing edits. The shared frontend implements type, range, thread, move, borrow, region and flow checking. Both code generation paths use the checked source. Existing test categories include positive and negative language cases, structural IR and encoding tests, exact trap and diagnostic regressions, cross-backend differential execution, generated lifetime/control-flow expectations, ABI comparisons, debugger checks, and emulator and native target smoke tests.

The existing engineering specification combines requirements, historical results and implementation notes. The new [safety model](SAFETY_MODEL.md), [invariants](SAFETY_INVARIANTS.md) and [TCB inventory](TRUSTED_COMPUTING_BASE.md) establish separate requirements and traceability. Historical results apply to the configuration and source under which they were generated. The [dashboard](VERIFICATION_STATUS.md) records the current evidence.

## Incremental milestones

| Milestone | Baseline and gap | Acceptance criteria |
| --- | --- | --- |
| 1. Specification and TCB | Engineering prose, ADRs and test suites exist. Permanent invariant IDs, coverage gaps and a current evidence inventory were missing. | Every requested safety topic has an assigned invariant, enforcement location, evidence pointer and open gaps. Cross-references resolve, the focused gate passes, and the TCB lists both code paths and the OS interfaces. |
| 2. Operational and typing rules | Design notes specify many source operations. They need independently checkable rules with explicit observable behavior and exclusions. | Publish a finite first core with closed grammar, type judgment, outcomes and a source embedding. For each extension, define the transition rules and distinguish rejected, implementation-defined and unmodeled behavior. |
| 3. Proofs | The baseline had automated tests with handwritten expectations. | Implement and review a Fil-C certificate checker for typed intervals and bounds. Specify termination and determinism of the expression semantics and exhaustively explore the declared finite ownership and lifetime model. Extend through initialized mutable storage, ownership and cleanup, loans and regions, then concurrency. Prove each extension before assigning it model coverage. |
| 4. Independent interpreter | Existing runtime and lifetime generators compute independent expectations for particular scenarios. | Build a strict C23 reference with Fil-C, independent of compiler IR. Match its value, trap and effect outcomes against driver Fil-C, emitted C23 compiled at -O3 with Fil-C, and retained-check/optimized native output. Add SIMD-selected tests with affirmative code-generation evidence for the applicable semantics. |
| 5. Optimization validation | Pass-specific tests and differential suites exist. They do not cover every transformation's preconditions. | Publish an implementation inventory and obligations, with exact trap ordering and guarded fallback evidence. Add translation or refinement evidence where available and label remaining testing coverage. |
| 6. TCB audit | Main architectural responsibilities are documented. Runtime and OS trust is distributed across both backends. | Map each reachable runtime entry point to its preconditions, callers, effects, failure behavior and target support. Confirm the policy rejection paths and document platform assumptions. |
| 7. Unified evidence | Make and the C23 suite registry provide reusable entry points. | Check the invariant inventory and run the model, proof, backend and optimization gates through Make. Emit machine-readable and human-readable results linked to the exact inputs. |
| 8. Target matrix | Linux x86-64 host execution, QEMU AArch64, Wine Win64 and macOS smoke infrastructure exist. | Record tool and OS/CPU details, execution method, options and status for each required combination. Report physical targets without same-source evidence as open. Prove SIMD selection for SIMD evidence. |
| 9. CI and release | Focused Linux safety, manual physical macOS smoke and tag packaging workflows exist. | Run the new gates in CI alongside existing checks. Bind required evidence to the candidate commit, configurations and artifact hashes. Block full-validation status on failed, missing, skipped or stale evidence. |
| 10. External review | Historical review notes are repository artifacts. | Publish reproducible specifications, proofs, manifests, limitations and candidate records. Record independent reviewer identity or affiliation if approved, inputs, scope, findings, and rerun instructions with permission. |
| 11. Transparency | Prior release summaries report individual test matrices. | Publish separate counts for regression traceability, executed results, model proofs and implementation proofs, with a verified commit only when all required evidence belongs to that clean commit. |

## Reproduction

Run the commands from the repository root. Build the host compiler and all custom validation executables with Fil-C. The active host and the generated Fil-C backend can use different installations. Record both, plus target execution tool versions, emulation, host OS and CPU. The existing defaults use `/opt/fil/bin/filcc`. See the [build instructions](../README.md#building--testing).

- `make safety-test` runs the focused, deterministic safety gate.
- The legacy `pre-tag` and `test` plans preserve the earlier full matrix and its external-compiler comparisons. The registry in [test_plan.c](../tests/test_plan.c) lists the affected commands.
- `make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=lifetime SC_RUNTIME_FUZZ_SEED=0 SC_RUNTIME_FUZZ_START=0 SC_RUNTIME_FUZZ_COUNT=32` replays the fixed arena-generation sample. Use `control-flow` and count 48 for flow cases. Retain the first failing source, seed, case number, diagnostics, outputs and run context.
- For each additional configuration, capture the command, exact source revision and any dirty inputs, compiler and runtime versions, OS, CPU and feature flags, options, exit code, output streams, and trap classification. Distinguish structural verification, guest execution and physical hardware execution.

Positive cases must reach the expected result. Tests for rejection should match the specified diagnostic. Tests for trapping should match the expected platform trap and compare preceding effects as defined. A build error, missing emulator, arbitrary failure signal, or a silently omitted case is insufficient. A differential comparison against emitted Fil-C output can reveal backend drift while sharing frontend and emission assumptions. An independent oracle reduces the common-mode gap for its defined subset.

## Fil-C-only commands and release records

| Command | Evidence |
| --- | --- |
| `make verify-invariants` | Checks inventory IDs and linked files, and runs the existing approved coverage-limit check. |
| `make verify-semantics` | Checks the bounded arithmetic, ownership, loans and arena models, and the Core 5 mutex scheduler and POSIX handoff. |
| `make verify-proofs` | Checks Core 1 certificates, fixed-array theorems, affine and native alignment lemmas, native storage source refinement, the guarded LIR acceptance proof, production artifact witnesses and linked-image correspondence, and [conditional frontend cleanup rules](FRONTEND_CLEANUP.md). |
| `make verify-validator-acceptance` | Checks guarded acceptance through the actual LIR parser, evaluator and decision, including the model theorem and its earlier executable refinement. [Source proof](VALIDATOR_ACCEPTANCE.md) |
| `make verify-backends` | Runs the independent Core 1 corpus with release and debug host compilers and the Core 2–4 comparisons with the release compiler. |
| `make verify-cross-targets` | Runs Core 1, Core 4, packed layout, native alignment and aggregate ABI probes under the QEMU and Wine runners. Cross-builds and decodes both macOS targets' alignment and ABI probes. Missing or failing required execution tools fail this command. |
| `make prepare-hardware-probes` | Builds Core 4, packed layout, native alignment and native ABI probes for four physical targets. The alignment and ABI manifests record candidate, compiler, configurations and binary checksums. Record the actual executions separately. |
| `make verify-optimizations` | Runs native LIR, selection, range and lookahead regressions, scalar and SSE2 execution, and the deterministic control-flow suite. |
| `make verify-vector-targets` | Runs selected AVX2 and NEON probes under the corresponding QEMU runners. |
| `make safety-validation` or `make verification-report` | Runs the focused Linux plan, preserves commands and outcomes, and emits JSON and Markdown reports with before/after input hashes and host information in `build/verification.*/`. Use `VERIFY_CROSS=1 make safety-validation` to include both emulator gates. |
| `make release-validation` | Runs the local plan and reports incomplete release qualification while required same-source target evidence is unavailable to this gate. |

The project-wide Fil-C policy supersedes historical external-compiler invocations in `make test`, `make pre-tag`, and legacy comparison and benchmark workflows. Those cases remain in the tree pending migration. They should not be run as part of the Fil-C-only plan. Preserve their existing acceptance criteria when adding equivalent test coverage.

The tag packaging workflow depends on the Linux safety report and both macOS architecture jobs for the same revision. A package record verifies archive identity and integrity. It does not qualify the release's uncovered safety or target requirements. To mark a candidate fully validated, require a clean and stable source manifest, all required gates with zero failures or omissions, release artifacts tied to the same commit, and the documented target/feature matrix with matching actual execution records. The dashboard currently has no such candidate.

## Advanced validation increment

`make verify-coverage` runs additional Fil-C regressions for C arena alignment and allocation rounding, guarded expression traversal and declaration inventory, and transitive Cell alias and Sync rules. It is part of the unified report. `make verify-proofs` runs both the existing interval certificate tests and the independent refinement consumer on producer outputs and rejected mutations. `make verify-backends` retains Core 1 and adds restricted Core 2 and Core 3 reference execution. These gates cover only their stated configurations and scopes. [All invariant acceptance criteria](SAFETY_COVERAGE_REVIEW.md) · [Stages and verifier](COMPILER_REFINEMENT.md)

The machine-readable source manifest normalizes working-file permissions to tracked executable/non-executable or symlink modes. Qualification uses an isolated clean local commit that includes the candidate worktree inputs, preserving the developer's original checkout. The report for that commit distinguishes local gate success from full target qualification and remains outside the candidate source tree. The clean snapshot addresses the local source identity blocker. Missing physical execution and matching release evidence still block full qualification.

## GD6 evidence

The [GD6 report](verification/30021c9.md) separates the nine gates from the historical suites. `verify-proofs` runs the [closed loop theorem](GENERALIZED_OWNERSHIP.md) and the detached snapshot regression. Legacy pre-tag and test runs need the retained ABI inputs and their normal Wine initialization prerequisite. The [compatibility matrix](verification/gd6/legacy.tsv) keeps foreign comparisons and unencoded inputs visible.

## GD7 demand and ownership

`verify-proofs` runs `verify-gd7`. Use `make verify-gd7-replay` for the pinned certificate. The [mathematical specification](LOAN_MULTIPLICITY.md) lists the closed program, solver and emission assumptions. The [candidate report](verification/cfbea8e.md) distinguishes the independent backward calculation, forward implementation evidence, negative cases and unfinished physical qualification.

## GD8 alias and cleanup evidence

Run `make verify-gd8-replay` for manifest checks and mutation tests. Run `make -j6 verify-gd8` for production, backend and diagnostic checks. The full 128-holder benchmark is `make verify-gd8-scaling`. [Read the interpretation limits](ALIAS_SENSITIVE_DEMAND.md) before using these results. Preserve the detached snapshots and the original GD5 disclosure.

The GD9 proof target includes an independent [holder and cleanup replay](GD9_STORAGE.md), a generated C23 harness and original and optimized LIR executions. The legacy test plan still requires archived negative objects and saved cases as described in [the input policy](FILC_POLICY.md).
