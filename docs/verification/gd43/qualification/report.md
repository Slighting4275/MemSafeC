# GD43 · Exact-revision local qualification

**Local engineering checks complete. Full release validation and original 03a remain open.** The [initial cutoff](../validation.md) recorded three full preflight refusals and zero mandatory launches. After [storage recovery](storage.md), a separate campaign exercised the original implementation. None of the original focused passes count toward the mandatory total.

[Results](results.tsv) · [Matrix](matrix.tsv) · [Commands](gates.tsv) · [Receipts](receipts.sha256) · [Reproduction](reproduction.md) · [Artifacts](packages.sha256) · [Mathematical scope](../report.md)

## Exact object and inputs

|Object|Identity|
|---|---|
|GD42 evidence parent|f3387b7303835eb7bfa0c10560dd6d0f335b794a|
|GD43 implementation|fc65944f94096c374bd1024355610f97a14a6432|
|GD43 original documentation child|e9dec98b79cb86fee4c06d637d9c87494d3f28df|
|Implementation binary diff SHA-256|a928904796504e4406be8951df2484aca64a37094cebfd73fa952b5d3dbb8229|
|Documentation binary diff SHA-256|17f2681f90338e51b515188fb9f7e4c5f31cee8232b8c3b644ea6f0120b183eb|
|3,136-entry source manifest SHA-256|9785e30f724203cfd87071a146614defe3da8dd844f1a711b7fd25f93bd6c0ac|
|Reporter input SHA-256|c3f0ee72fffcf7582a011b7c35faecad5465756081ee0ca216726ac07081f8b2|

Each listed Git object directly follows the preceding one. The existing development branch also has 46ddb52a15e85a1a0e9f1cff87f8b2287217f5a2 and 28bfbace4adae6205ea5e01354d139638dbe660d. The cumulative difference from the original documentation child is in README and CHANGELOG only. Preserve that branch. This supplement uses its own branch directly from the original documentation child. Verify the supplement's identity and its documentation-only diff externally to avoid self-reference.

Requested model and effort were gpt-6.3-astra and xhigh. Local settings exposed both values. The session identified Codex based on GPT-6. Serving identity and effective effort have no independent runtime attestation. Verified all [five skill files](../../gd42/skills.sha256) at 1.3.2, Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb and [17 installed components](../../gd35/runtime.sha256). The compiler flags, language features, optimizations and executable determinism policy are unchanged. Auxiliary implementation is strict Fil-C and stays in private evidence.

The separate development checkout passed storage guard controls, base, dependencies, policy, incremental and focused checks. Verified 348 command forms, ten override rejections and two implicit-rule rejections. Direct dependencies 1/18/5/10, observer chains 52. The clean, touched and missing-input trials reproduced [all 48 decisions](../incremental.sha256), including GD42's first 45. Bindgen, token definitions, previous transitive dependencies and QEMU guest diagnostics remain pinned.

## What ran

|Subject|Numbered gates|Separate checks|
|---|---:|---|
|A clean detached implementation|9/9|Explicit policy, focused chain, demands, independent proof and interner checks, hardware preparation, safety and cross-enabled release|
|B permission-preserving extraction|9/9|Explicit policy, focused chain, demands, hardware, historical and service replays|
|C independent extraction|9/9|Same as B, independent source, object and output trees|

For each layout the input checks covered eight negative ABI inputs, both historical corpora, the GD30 private prerequisite chain, 294 generated comparisons and all 1,433 solver inputs. The latter comprise 1,088 staged, 51 tracked and 294 generated subjects. Four exports and their four diagnostics matched. The [28 backend, vector and cross rows](targets.txt) match all three layouts and GD42 A after replacing only six-character generated directory suffixes in the three named fixture families. Retain AVX2 and NEON under QEMU, Wine and the encoding-only macOS classifications.

The [94 selected reservations](selected.tsv) include 27 numbered passes and 67 supporting commands. A separate checker re-read the exact arguments, metadata, timestamps, outcomes, sample gaps, adopted exits and drain status. The [95 receipt hashes](receipts.sha256) also cover B proof attempt 1, interrupted by the guard. The [storage register](storage.md) records the complete failure and fresh attempt. Only B proof attempt 2 contributes to the 27. All other selections were attempt 1. The recorder's complete flag indicates zero status. Expected nonzero diagnostics need their own classifications. Every timed command retained its 300-second limit. The deliberately invalid recorder pilot is separate.

[Safety](safety.json) returned zero, 7/7 with proofs in 231.892 s. [Release](validation.json) had 9/9 local passes with proofs in 188.525 s and cross in 132.186 s. Each JSON row records status zero and no reported omission. Both reports have stable inputs, clean commit and local gates passed, with fully_validated false and missing full target evidence. The release reporter returned 1 and Make 2. The exact two-line diagnostic agrees with the pending same-source platform branch and the recipe at Makefile line 606. Neither a dirty input nor an incomplete local gate diagnostic occurred. Linux AArch64, Windows x86-64, Intel macOS and Apple Silicon macOS physical qualification remain outstanding. Independent external assessment also remains open. No release claim.

## Legacy outcomes

|Command|Observed result and independent comparison|
|---|---|
|make test|Make 2, zero failures and four unsupported groups. Matched 24 unsupported rows, including foreign record dumps on four targets and the three groups below.|
|make pre-tag|Make 2, zero failures and three unsupported groups. Matched 20 rows for Mach-O runtime, argv and owned arrays without the foreign Linux trampoline.|
|make fuzz-replay|Make 2, runner 1 and independent direct runner 1. Both direct streams match GD42. Both sets of replay rows match the [261 resolutions and 60 exact exclusions](fuzz.tsv) with stage counts 33/24/3.|
|make verify-saved-decisions|Zero, 321 rows, 57 diagnostics and zero mismatches. All decision rows and totals compared. SC0806 on case-006206.sc accounts for x86_64-linux-gnu, aarch64-linux-gnu and x86_64-windows-msvc.|

The unsupported-row comparison normalizes only the private root and generated six-character directories. Both exclusion audits agree with GD40, GD41 and GD42. All [294 compression rows](../../gd35/compression.tsv) agree. The [100 workflow records](workflows.tsv) comprise two 44-command plans, eight historical and engineering plans and four private controls. Both original private layouts passed and the missing and altered inputs returned 1. The [16 GD42 service commands](service-runs.tsv) are additional. Retain all earlier demand contracts, including unresolved exits 86.

The historical build counted 136 accepted and 133 rejected decisions, 269 total. All 183 units times 16 configurations matched for 2,928 generation comparisons. Private writes remain 6,723 with 27 conditional, 129 unresolved and 6,567 unclassified. The [concurrent publication test](replacements.txt) exercised 2,472 launches and 32 replacements. Three fixed-object relinks and the final publication image shared SHA-256 42e77996e40d99da60d3d3c6b44f1a133374962b4646013bd426e089a6ab53e2. Retain the [historical inventories](../../gd42/history.tsv) and [GD42 packages](../../gd42/packages.sha256), including the earlier disclosures about the unavailable GD5 executable and GD17 archives.

## Mathematical boundary

The existing chain retains GD31's controlled judgments, GD33 event order, GD34 hide allocation, eight GD35 certificates, 15 plus 14 rejections and two consistent renamings, the GD36 and GD37 families, GD38 production checks, GD39's 18 rejections and I/O control, GD40's 79 and three diagnostics, GD41's 397 and six, GD42's 367 and six, and GD43's 101 and eight. Independent calls rederived and renamed the certificate, reproduced six ordered markers and matched the 1,387 observation rows for 11 cases. The original demand returned 86 with empty stdout and [exact stderr](../original.stderr) on A, B, C and each restored replay. The value 63 describes possible origins. The missing-fact mask 1276 cannot provide the missing resources.

The strongest results remain **Level 4 conditional and Level 3 restricted**. No new production theorem follows from repeating them. The [original ledger](../freeze.md) keeps 9/12 open, 3/18 historical scoped discharges, 0/5 cycle closures, 0/5 universal 12b components and zero gross and net elimination. No transfer or reopening. The affected trusted implementation remains 4,340 lines. The earliest general implication is current ownership on each introduction at 579 or 590 before the guarded pop at 425, followed by preservation across every applicable service. See the [unchanged derivation and remaining inference](../proof.md).
