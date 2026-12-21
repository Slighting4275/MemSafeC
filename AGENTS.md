# MemSafeC repository instructions

Every milestone starts and ends with a [storage report](docs/STORAGE.md). Inventory existing storage before development. Budget each phase, enforce the free-space reserve and monitor long runs with the storage guard. Stop when the budget cannot fit. Keep independent builds isolated and all verification requirements intact. Automatically retire only new disposable scratch after successful verification and evidence retention. Historical files, worktrees, archives, evidence and failed attempts require a path-specific proposal and explicit owner approval before cleanup or deduplication.

Implement executable project code in strict ISO C23 and compile it exclusively with Fil-C. Use only `/opt/fil/bin/filcc` 0.687 with `-std=c23 -Wall -Wextra -Werror`. Run `make verify-filc-policy` and retain the driver pin, disabled implicit rules and strict flags through recursive and extracted builds. See [build policy](docs/FILC_POLICY.md). Preserve compatible release, debug and instrumentation options.

This applies to compiler and runtime changes, verification, proof checking, reference interpretation, regressions, benchmarks, static analysis, code generation, reports, development tools, automation, build helpers and packaging. Author executable logic in C23. Keep build and CI configuration declarative. Documentation, data formats and existing Safe C23 source fixtures are permitted. Safe C23 fixtures test supported input behavior. Preserve the standalone native backend, checked-source-only policy, deterministic cleanup, existing test criteria and the freeze on unnecessary built-ins.

Use `make safety-validation` for the Fil-C-only validation plan. Legacy compatibility suites contain external-toolchain comparisons from earlier releases. Preserve their regression cases and migrate them to the Fil-C workflow with equivalent executable checks. Do not run a foreign compiler as a workaround. Record the exact scope of a proof, exhaustive state-space result or regression run and link it to stable safety invariant IDs. Full validation requires current, matching release and platform evidence.

[Architecture](docs/SPEC.md) · [Safety validation](docs/SAFETY_VALIDATION.md)

For MSC-024 bindgen work, start at the [verification dashboard](docs/VERIFICATION_STATUS.md). Read the latest assessment, first unresolved inference, premise ledger and replay instructions before extending a proof. Check the [intended base](docs/verification/gd37/publication.md) with `make verify-gd37-base GD37_BASE=<candidate>`. Query only the relevant refs and worktree paths. Run the [input preflight](docs/verification/gd37/qualification.md) before historical comparisons.

For MSC-024 use `make verify-filc-policy verify-gd4 verify-gd5` and the [replay instructions](docs/CONDITION_WITNESSES.md). For the full 269-subject comparison set IDENTITY_BASELINE to the validated parent executable and run `make verify-historical-decisions`. This target generates the corpus first. Keep independent builds in separate directories to avoid relinking an executable while a different Make process uses it. Keep legacy object inputs local and use them only in rejection checks.

For GD5 keep the dynamic borrow callback verification-only. Run the manifest check before offline semantic replay. Use [the state relation](docs/DYNAMIC_OWNERSHIP.md) when changing move, loan or exit handling. For the legacy ABI inputs follow [the input contract](docs/FILC_POLICY.md#legacy-rejection-inputs). Keep original certificate bytes, failed trials and later reproductions separate.

For [GD6](docs/GENERALIZED_OWNERSHIP.md) run `make -j6 verify-gd6 verify-evidence-preservation verify-filc-policy`. Keep verification callbacks out of ordinary builds. Preserve complete comparison inputs with `build/tests/gd6_snapshot` before a rebuild. Use separate roots for concurrent validation campaigns. Keep the original GD5 missing-binary disclosure.

For [GD8](docs/ALIAS_SENSITIVE_DEMAND.md), preserve the GD7 differential reference, per-word invariant, hidden-use diagnostics and independent graph search. Run `make -j6 verify-gd8 verify-filc-policy`. Keep administrative cut alignment explicit.

For [GD7](docs/LOAN_MULTIPLICITY.md), run `make -j6 verify-gd7 verify-filc-policy verify-evidence-preservation`. Keep SC_VERIFY_GD7 confined to extraction. Check the manifest before offline replay. Preserve the difference between independent future demand and production invalidation at use. Never rebuild a comparison subject before detaching its bytes.

For [GD9](docs/GD9_STORAGE.md), keep SC_VERIFY_GD9 and SC_VERIFY_GD9_COST verification-only. Run `make -j6 verify-gd9 verify-gd9-solver verify-gd8 verify-filc-policy`. Preserve the dense reference comparison and the full fallback for dereference ancestry. Use `make verify-gd9-scaling` for the 1,024-field shift.
