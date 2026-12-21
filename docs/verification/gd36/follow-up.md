# MSC-024 · GD36 verification follow-up

Implementation `b78dcd41d965eb3e4f1d1b9425d2d4ed0220fafb` follows the [original GD36 report](report.md) at `02fa5888100f2ff22b55c6698fbfb822c8497981`. The production compiler, historical certificates and qualification denominators are unchanged. This work concerns the verification tools. **The original 12b caller theorem remains open.**

## Replay from the source tree

Use the pinned Fil-C installation and the default build directory. The staging target includes the normal GD36 verification, the GD35 replay and the Make prerequisite audit.

~~~sh
make verify-filc-policy
make -j6 verify-gd36-stage
build/tests/gd36_check --inputs
build/tests/gd36_check --explain build/gd36/operand.cert
build/tests/gd36_regress
~~~

For a named staging directory, run the following after the build. Supply a new directory each time. Reuse of an existing directory fails before copying.

~~~sh
build/tests/gd36_regress --stage build/gd36/example
cd build/gd36/example/restored
build/tests/gd36_check --conditional build/gd36/operand.cert
build/tests/gd36_check --instance build/gd36/operand.cert
build/tests/gd36_regress
~~~

Run the [two demands](replay.md) separately. The historical `--demand` rejects the weak implication with exit 75. The GD36 `--production` reader checks the proof before returning 86 for unresolved premises.

## What changed

### Operand history

The [proposer](../../../verification/gd36/derive.c) alone computes the proposed operation map. The [shared header](../../../verification/gd36/witness.h) supplies vocabulary and types. The [reader](../../../verification/gd36/transition.h) checks each column against the operation's effects. It independently checks carrier uses against the pinned interpretation, including the cache writes and mark on return. [Composition](../../../verification/gd36/composition.h) requires compatible restrictions, complete coverage and the previous backward demands. Only accepted restrictions feed [occurrence transport](../../../verification/gd36/lineage.h).

Each symbolic binding records which cut supplied each column. Captures refer to the preceding state. On the successful cached path, the return at 528 supplies the enclosing state and current inverse history for the reload at 529–530 and capture at 534. An already expanded argument can retain the same values. A failed expansion does not justify publication. A growing append replaces the backing generation and interval while retaining the earlier token's spelling event. Both 466 and 573 overwrite initialized cells. A compacted left occurrence retains the captured history.

The composed sequence exercises symbolic preservation steps. It does not assert that every execution follows that sequence. The source classification, child contract, spelling storage and compatible entry permissions remain premises. Neither a fresh symbolic term nor agreement between projections proves existence of the returned heap. See [the original production obligations](handoff.md).

### Replay inputs

The [input module](../../../verification/gd36/inputs.h) reads the GD36 source pins, the GD20 evidence pins and the pinned translation inventory. It pairs each preprocessed unit with its syntax dump before launching nested readers. `--inputs` adds the tools, fixtures and outputs for standalone replay. Make records the resulting file list in `build/gd36/replay.inputs`. This list covers the standalone commands above. The earlier review archives include additional historical tools and comparisons.

The [staging check](../../../verification/gd36/stage.h) compares a primary copy with a fresh copy restored from a compact layout. Only files under `build/tests` share inodes between the compact tree and its peer. The two replay trees require separate regular files, matching modes and matching hashes before and after replay. In each replay tree a missing `backend/abi.ast` must fail preflight with the exact path even when the local copy exists. After restoration the two trees must reproduce the derivation, conditional output, finite instance and both refusals. These are directory-level checks. No historical package is rewritten.

### Finite retirement

The [record reader](../../../verification/gd35/live.c) retains wire syntax, row counts, fixture observations and failure attribution. The [retirement module](../../../verification/gd35/retirement.h) selects each target from the prior activation or rooted prefix. It checks the cache, argument family, raw vector and replacement in order when present. GD31 permission checks and both GD34 closure checks precede retirement. Owner labels remain reserved after retirement. Embedded descriptors retain their enclosing family identity. The model still depends on the supplied finite roots, physical attribution and applicable service contracts.

### First rejected inference

With `--explain`, a certificate rejection reports three tab-separated fields on standard error, with exit 1 and empty standard output. For example, `reject    105    returned-frame` identifies the completed four-row restriction that failed. Rows count from one. A conflict can fail earlier at the first disagreeing restriction. Source preflight, internal assertions and I/O failures remain distinct from proof inferences.

[Rule and record checks](../../../verification/gd36/regress.c) and [historical transcript checks](../../../verification/gd36/transcripts.h) run separately. The ordinary success line retains the historical 24-case wording. Five further cases exercise a stale returned frame across all four restrictions, malformed syntax before an overlap check, a spuriously changed initialized prefix, a wrong cached source and a wrong family limit. Each trial uses a private file to prevent two runs from replacing one another's certificate. The GD35 suite separately retains 15 original and 14 lifecycle rejections plus two consistent renamings.

## Independent mutation experiment

In temporary copies, remove the suspended-state result bit from the old shared Resume rule and separately from the new proposer. Both changes produce the same altered proof, differing only in records 102–105. Its SHA-256 is `743e625aa1a88859d468ec3f26ef423a235a16ad4b5ba36eb9862f2c3b9e78fd`. The original unmodified reader rejects it. Rebuilding the old reader with the altered shared rule makes it accept the conditional proof. The new reader rejects the altered proposal at record 105. This experiment tests independence from a change in the proposer. Correctness of the reader's own effect interpretation still requires review.

## Checks on this implementation

The [historical qualification](validation.md) describes an earlier commit. The follow-up used the pinned driver and checked all 17 component hashes. The Fil-C policy covered 308 command lines, 10 override controls and two disabled implicit rules. The proof target retained the six accepted translations, two expected unsupported translations and six linked x86-64 correspondences. Both review perspectives rechecked the changes to cached return ordering, record coverage, historical transcripts and compact staging. The final reviews found no material issue in this scope.

The following commands ran on the implementation checkout.

~~~sh
make -j6 verify-filc-policy verify-gd36-stage verify-proofs
make safety-validation
cmp build/gd36/operand.cert docs/verification/gd36/operand.cert
cmp build/gd36/status.tsv docs/verification/gd36/status.tsv
sha256sum --quiet -c docs/verification/gd36/certificates.sha256
~~~

The GD36 certificate, status and all eight GD35 live files matched. The Make audit covered 21 executable targets. A dry run marking the six added headers newer scheduled the checker, regression runner and GD35 replay while leaving the proposer up to date. Additional manual runs of the complete GD36 regression executable from isolated copies of the primary and restored compact trees produced identical transcripts and matched all 165 input hashes. This number counts the current standalone paths, including source files. The earlier 230 count covers build paths in a different review package.

A second clean checkout of the same implementation ran the following commands.

~~~sh
make verify-filc-policy
make -j2 release verify-vector-targets
make prepare-legacy-wine
WINEPREFIX="$PWD/build/wine-legacy" timeout 300 make -j3 verify-cross-targets
~~~

The vector and cross-target checks passed. QEMU, Wine and macOS encoding checks retain their previous limits. No new physical qualification or external assessment follows. Neither the full historical release campaign nor the original three-distribution comparison is claimed for this follow-up.

## Qualification result

The [safety report](follow-up-safety.json) records a clean commit, stable inputs, seven passing gates and zero omitted cases. The separate vector and cross-target commands both exited 0. This covers all nine local gates across two checkouts of the same implementation. The reporter still records missing full target evidence and `fully_validated=false`. The [log hashes](follow-up-logs.sha256) identify the retained local transcripts.

During development, a no-execute temporary filesystem stopped the first baseline build. An overlapping test then replaced the old shared trial file during a baseline run. The isolated baseline retry passed. Private trial files remove that collision in the new runner. The new reader initially treated the compaction writes at 466 and 573 as extending initialization. The original certificate exposed both mistakes. Separating the two outcomes also caught a macro expansion that changed the historical diagnostic spelling. The committed reader passed the original and added controls after these corrections.
