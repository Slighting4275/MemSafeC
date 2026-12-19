# Contributing to MemSafeC

Use strict ISO C23 for all executable project code, including the compiler, runtime, tests, proof and model checkers, validation tools, benchmarks, build and release helpers, and automation. Build with Fil-C, exclusively `/opt/fil/bin/filcc` 0.687, using `-std=c23 -Wall -Wextra -Werror`. The build preserves compatible debug and optimization flags. Keep build configuration declarative and executable logic in C23. Existing Safe C23 fixtures remain compiler inputs.

Run `make verify-filc-policy verify-gd2 verify-gd3 verify-gd4 verify-gd5` before the broader verification gates. Follow the [build policy](docs/FILC_POLICY.md) for temporary objects and independent replay. Never rely on implicit compilation or linking.

Start with `make release debug` and `make safety-validation`. The validation report preserves commands, toolchain and host information, outcome, source status and test logs. Include same-source evidence for any backend or target affected by your change. Preserve tests for diagnosed failures and compare the exact defined result, trap or diagnostic. See the [legacy matrix](docs/verification/gd3-legacy.tsv) before using retained fixtures. Keep unsupported outcomes visible.

Keep new or changed safety rules connected to the permanent invariant IDs. State whether an artifact is a regression, finite model result, reviewed mathematical argument, or a certificate checked against definitions. Scope reports to the stage or model that was checked. A proof about a model requires an additional correspondence argument before it can support a compiler claim.

[Safety invariant matrix](docs/SAFETY_INVARIANTS.md) · [Reference semantics](docs/SEMANTICS.md) · [Independent review](docs/INDEPENDENT_REVIEW.md)

For [condition witnesses](docs/CONDITION_WITNESSES.md), preserve the ordinary GD3 image comparison. Keep the standalone verifier independent of the extractor. Use separate build directories for concurrent validation and retain the hashes printed by `make verify-build-dependencies`.

[GD5 replay](docs/DYNAMIC_OWNERSHIP.md) depends on the exact source and generated images. Preserve the independent path rule when changing projection code. Report proof failures, unsupported cases and resource limits separately. See the [archived test input instructions](docs/FILC_POLICY.md#legacy-rejection-inputs).

### Replaying projected ownership

Use `make -j6 verify-gd6` and `make verify-evidence-preservation` with the required Fil-C driver. Read the [admission and substitution conditions](docs/GENERALIZED_OWNERSHIP.md) before changing a witness. A changed pin needs a new independent semantic review. Feed relative file paths, one per line, to `build/tests/gd6_snapshot build/evidence` and keep the directory it prints. Hash those copies before and after comparing. Separate validation roots keep legacy Wine prefixes and runtime output paths independent.

### Borrowing changes

For [GD8](docs/ALIAS_SENSITIVE_DEMAND.md), run `make verify-gd8` and `make verify-gd8-scaling`. Use a verified GD7 executable for the GD8 code-generation baseline. Include both destructor-only and defer-only uses when changing holder lifetimes.

Run `make -j6 verify-gd7 verify-historical-decisions IDENTITY_BASELINE=/path/to/verified/gd6/safec23` and the [GD7 replay](docs/LOAN_MULTIPLICITY.md). Include a case where one holder dies while a sibling from the same site is still used. Check the conflicting write and the permitted write after the final read. For changed call effects, exercise aliased inputs and outputs. Keep the [legacy outcomes](docs/verification/gd7/legacy.tsv) separate from the nine gates.

For changes to loan roots or scheduling, follow the [GD9 equivalence argument](docs/GD9_STORAGE.md). Keep the original predecessor order, the first invalidation reason and every alias-sensitive fallback under differential test.

For destructor changes run `make -j6 verify-gd10 verify-gd9-solver verify-filc-policy`. Check surviving reads, invalidations, unchanged siblings and the terminal prefixes. Derive expectations from the [source semantics](docs/GD10_REFERENCE.md) before changing a certificate digest.
