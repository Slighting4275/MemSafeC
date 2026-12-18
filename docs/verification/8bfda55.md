# MSC-024 · Verified summary scaling

The direct chain is 833a0413b99f27a531a7c804b3ec32de222933db → documentation 999f1daca7e6a3037f10bf95d5526e206c0402f9 → implementation 8bfda5536a5414fe4d09806fc7a2c4463b7f33a8. The isolated verification/msc024-verified-scaling branch starts at the documentation commit. All paths below are relative to the verified-scaling worktree root.

[Theorem and proof boundary](../VERIFIED_SCALING.md) · [Performance](scaling-performance.md) · [Counters](scaling-counts.tsv) · [Paired samples](matrix.tsv) · [Measurements](scaling-measurements.json) · [Release result](8bfda55.json) · [Dependencies](storage-dependencies.tsv)

## Decision

The 16-leaf recursive benchmark took 102.646 ms on fresh parent code and 4.549 ms on the candidate (22.56×). The largest cost was rediscovering the same disjoint writer relationships across rows. Slot indexing with row-local pending ranges eliminates 22,880,256 inner origin probes on this subject. The 50,000 function analyses cost 0.46% more. Matrix process peak rose 4,532 KiB. Unknown inputs still require wide unions. The wider parent timeout is recorded separately. The solver schedule, bitset implementation, language, backends and runtime are unchanged.

|Dependency|Prior prerequisite|New evidence|Remaining boundary|
|---|---|---|---|
|S05 → S11|Enumerate represented overlapping peer members|Singleton arithmetic, unknown range and fallback partition|Actual projection and generation fidelity|
|S11 → S07/S08|Repeat full closure after growth|Positive implication, one firing per range per frozen row, least-set sandwich and equal sweeps|Exact initialized topology, stable writes within a row, valid storage|
|S11.7 → S06/S09|Preserve own-writer feed and final origins|Both activation witnesses and equal returned rows, same-box execution exits 2|Original restricted coverage and authority contracts|
|S11.10 → S12.10/11|Preserve reads, mutations and retained rows|Equal operator images with live write reads between queries|General destructor, opaque and surviving heap effects|
|S10 → S12.16/17|Faithful events and execution|Unchanged decisions and traces|Unrestricted frontend, lowering and executable correspondence|

The algorithm proof replaces reliance on recomputation for the represented relation. No independent physical-storage or general program correctness assumption was discharged. All [12 S05](call-domain.tsv), [10 S11](call-effects.tsv) and [18 S12](destructor-effects.tsv) classifications retain the preceding limits. The previous 1,317 functions remain in the [1,321 inventory](scaling-function-inventory.tsv). Counts moved from 222/76/67/53/72/0 to 226/80/71/55/76/0 for patterns, structural, restricted, conditional, bounded and executable respectively. Earlier inventories remain separate.

## Validation

/opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb with -std=c23 -Wall -Wextra -Werror and release -O2 -g or debug -O0 -g -fno-inline. The clean stable implementation passed make verify-summary-equivalence, benchmark-summary-scaling, verify-surviving-effects, verify-destructor-effects, verify-interprocedural, verify-canonical-roots, verify-origin-completeness, verify-alias-correspondence, -j6 verify-proofs, safety-validation and -j6 prepare-hardware-probes, each status 0. Separate code generation identity passed 2,928 comparisons.

VERIFY_CROSS=1 taskset -c 0-3 make -j6 release-validation returned 2. All nine gates in build/verification.GNxb02/report.json returned 0 with zero omissions, retaining isolated Wine workers and the 300-second limit. The release driver reports missing same-source target qualification. Seven-gate report in build/verification.SpM8g4. Linux x86-64 physical, AArch64 Linux under QEMU, x86-64 Windows under Wine and Intel and Apple Silicon macOS cross-built only.

Accepted/rejected counts were authority 7/12, projected 5/7, origin 14/24, roots 11/11, calls 15/15, destructor 18/18 and surviving 16/16. All 86/103 matched parent bytes and exit decisions, including previous corrections and required conflicts. Cleanup traces matched 25 drops, 16 defers and three terminal prefixes per backend. Surviving traces matched 13 normal and two terminal writes per backend. The historical 32,768 graphs with 11,840 covered, 384 hits, 1,024 inclusions, 520 unchanged cells and 384 extras remain. Call collection retained 70 prefixes, 599 returns, 1,195 writes and exits each, 641 demands and 8,749 alternatives. Origin collection retained 38 points, 132 bindings, 28 ancestors and 48 required plus 48 extra invalidities. Root results were 140 exact, 36 conservative and four incoming leaves. Prior nine origin rules, 25 statement kinds, 4,096 lifetime graphs, 49,152 boundary states, 196,608 queries, 23 LIR checks, 7 exit and 12 move checks, arena helpers and linked evidence retain their scoped interpretations. Full outputs are in build/review/proofs.log and summary.log.

## Reproduction

Use build/package with DIST_REV set to the full implementation ID and distinct output directories. The two source archives matched completely. Both permission-preserving extractions built with status 0. See build/review/archive/REPLAY.md for commands, including source manifests, the hardware hashes, mathematical replay and archive reconstruction. Use a fresh directory and tar -xpzf.

|File under build/review|SHA-256|
|---|---|
|first/safec23-8bfda5536a5414fe4d09806fc7a2c4463b7f33a8.tar.gz|0f72d8170901c21c7f0959596fbbd9eb5d9d38c33bb7f15684a67636d56ea433|
|msc024-review-8bfda55.tar.gz|7b0886d002c24902324ea43d3f6733d6c0f8f83316b0d050b78b09eb8eb33db2|

Verified 2,647 checksums and 2,872 modes after extraction. Reconstructed bytes matched. Package counts reflect the current replay files, with earlier logs retained separately. Previous source and review digests matched, with 2,679 checksums and 2,904 modes rechecked. All 80 probe and 17 installed hashes verified.

Two-build preprocessing matched 224/224. Three-build agreement was 16/16 preprocessed validator subjects, 30/30 borrow inputs including all prior 25, 28/47 combined validator files, 5/6 lifetime, 6/6 semantic and 3/3 authority files. Host objects matched 50/113 and tools 4/54 historical and 4/57 expanded. Raw trees retain all 116/170 differing files. The separate supplemental configuration matched 100 objects and 100 executables. Native lifecycle images (2), arena LIR snapshots (9), and paired cross programs (44) agreed. Host-bound manifests differ. Native cleanup and generated C agreed, while the cleanup Fil-C executable differed across builds. Surviving fixtures and summary replacement matched. All three extracted evidence sets replayed 24 successful and four expected unsupported outcomes each. Host determinism remains open.

The ten partial invariants remain MSC-015, 017, 019, 020, 021, 023, 024, 025, 026 and 027. Outstanding work includes complete physical targets and aliases, unrestricted effects and demands, ownership, cleanup and epoch coverage, validator and optimizer soundness, register allocation and linked machine correspondence outside admitted subjects, runtime and OS services, ABI qualification, physical runs of this commit and external review.
