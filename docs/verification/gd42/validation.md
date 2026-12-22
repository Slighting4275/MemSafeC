# X and Y · Qualification and reproduction

[Findings](review.md) · [Preflight](preflight.md) · [Ancestry](ancestry.txt) · [Packages](packages.sha256) · [Historical inventory](history.tsv)

## X · Revision and gates

**0f32304ed5cd7a5d50ab06d7a7c7b5083268b957**, direct child of 42058d7b25a47abf05098d12dc7f0ee4916a17d4, with no intermediate implementation correction commits. Implementation patch SHA-256 **59aabdeead879a8a035fcb295966886c6a296f6992f90fd015986a79a79dca04** by git diff --binary between those objects. The [112 implementation inputs](implementation.sha256) are independently bound alongside the full source distribution. All implementation corrections were made before this object. No candidate input changed during qualification.

* The [17 installed identities](../gd35/runtime.sha256) and approved Fil-C 0.687 revision matched. Policy checked 344 dry-run commands including the four GD42 tools, ten rejected overrides and two rejected implicit rules. No production, optimization or language changes. Verification uses the existing -std=c23 -O2 -g -fdebug-compilation-dir=. -Wall -Wextra -Werror policy through /opt/fil/bin/filcc.
* [45 decisions](incremental.sha256) agreed in clean, touched and regenerated builds. The first 42 entries are the prior file verbatim. The new three are observations, service certificate and reader status. The trial exercises bindgen.c, token.h, lexical, source, arena, interner, preprocessor and proof inputs. It regenerates missing older material, the new certificate and patched observer include. The observer applies the patch with zero fuzz. The marker header also reaches the older inspector through report.c.
* Three independent dist commands used the clean detached Git worktree A and two fresh output directories. [All streams](distributions.sha256) agreed by cmp. For B and C use tar -xzpf with one stripped component, independently. Every tree matched 3,081 source hashes, type inventories and the stated permissions. Private roots 0750. Tracked files 0640 in A and 0644 in B and C, nested extracted directories 0755. No shared file inode for writable inputs.
* All three preparations checked the eight negative ABI inputs, both corpora, the GD30 private prerequisite chain, 294 generated subjects, 1,433 historical subjects, four exports and four diagnostics. Each used its own fixtures and Wine prefix. The original GD40 worker delays remain inside the deadlines. QEMU_LOG=guest_errors stays in the supervised environment. Focus includes GD35–42, older replay and staging, seed and universal-scope entry. Standalone interner invariant, interner history and verify-proofs also ran in A.
* The pilot isolated wrong digests, dry runs, missing, fabricated, copied and truncated receipts, markers and retries from the official matrix. The three gate auditors revalidated launch and environment, revision, source digest, working directory, commands, elapsed limits, stream and child outcomes before issuing their records. A digest identifies retained evidence. It cannot replace checking the evidence.

|Mandatory command|A|B|C|
|---|---:|---:|---:|
|verify-proofs|0|0|0|
|verify-invariants|0|0|0|
|verify-semantics|0|0|0|
|verify-backends|0|0|0|
|verify-optimizations|0|0|0|
|verify-coverage|0|0|0|
|safety-test|0|0|0|
|verify-vector-targets|0|0|0|
|verify-cross-targets|0|0|0|

The [27 original accepted rows](gates.tsv) are the three machine audit outputs with the private directory prefix removed. Their [matrix](matrix.tsv) agrees with the preceding milestone. Exactly nine per subject, all first attempts, all 189 file hashes verified, no signal or stop, zero adopted processes, complete drain and largest reported gap 115,711,341 ns. Child and guard zero throughout. No omitted or unexpected resource-limited final result. Limits stayed at timeout --kill-after=2 300, with six Make jobs in A, four in B and C and three for cross on every subject. The [58 receipt manifests](receipts.sha256) include support, expected nonzero, interrupted and retry attempts, with protected exclusive transcripts. Unfinished attempts contribute no accepted rows.

Linux x86-64 ran on host. Cross validation includes 21 passes per subject and reference parity over eight programs, four inputs and two backend configurations. Linux AArch64 uses QEMU, Windows x86-64 Wine, Intel and Apple Silicon macOS encoding checks. The separate x86-64 AVX2 and AArch64 NEON vector runs used QEMU and returned the expected 82. No physical signoff follows for any of the four outstanding platforms.

[Safety](safety.json) recorded 7/7, including proofs in 207.321 s. [Cross-enabled release](validation.json) recorded 9/9 local passes, proofs in 171.410 s and cross in 132.952 s. Both showed stable_inputs, clean_commit and local_gates_passed true, fully_validated false and full_target_evidence missing. The input digest was 9e481f4d97670c1e28801c3dbfd28b763be338007accfb6dbee9a3b3030d62e3. Safety returned zero. Release reported pending same-source target evidence, reporter exit 1, Make 2. No release readiness.

## Other workflows

|Command|Actual complete outcome|
|---|---|
|make test|Second attempt after a storage stop. Make 2, zero failures, four unsupported groups. Foreign record dumps across four targets plus the three below.|
|make pre-tag|Make 2, zero failures, three unsupported groups. Mach-O runtime, argv and owned arrays lack the foreign Linux image trampoline. No tag.|
|make fuzz-replay|Make 2, runner 1, direct runner 1. [261 resolutions and 60 exact exclusions](fuzz.tsv) with stages 33/24/3.|
|make verify-saved-decisions|0. 321 rows, 57 diagnostics and zero mismatches. SC0806 for case-006206.sc on x86_64-linux-gnu, aarch64-linux-gnu and x86_64-windows-msvc accounts for three unsupported rows.|

The 24 and 20 unsupported diagnostic lines matched GD41 after normalizing only the private path and random six-character directories. Both complete separated fuzz streams match the direct run. The GD37 audit then checked the original exclusions. All [294 compression comparisons](../gd35/compression.tsv) matched byte for byte.

The [100 earlier workflow rows](workflows.tsv) include two 44-row independent replay plans, eight aliases and engineering checks and four private-input checks. GD36, GD37 and GD41 original demands returned 86 on each extraction. Two valid private layouts passed. The missing and altered controls returned 1. The [two new eight-row plans](service-runs.tsv) separately derive, compare, check, mutate, observe and exercise the original GD42 refusal. Both precise refusals agree. The historical weak demand, 73, 74, 75, 76, 77, 81, 82, 83, 86 and the remaining historical controls keep their existing domains. The earlier GD35 observer and operand corrections, eight certificates, 29 rejection cases, two consistent renamings, 17 event-order rejections, initializer orders, distinct widget publications and partial start relationship remain in the preserved replay chain.

The rebound run reports 136 accepted and 133 rejected historical decisions (269). Primitive evidence retains 6,723 records, 27 conditional, 129 unresolved and 6,567 unclassified. Code generation matched on 183 units × 16 configurations (2,928). The local replacement exercise recorded 2,472 launches and 32 forced replacements. Three fixed-object relinks matched eaa08cc981162c23a924a12c71e3813cd0f2b5ac05b8a2c466abc0eb11a5b9ec. The older unavailable GD17 review archives and early GD5 executable remain unavailable.

## Y · Reproduction

The [review set](review.tsv) keeps all 253 earlier paths and adds fourteen tracked inputs, four executables, four preprocessed units, one generated include and three decisions. Only comparison mask 7 establishes agreement across all three. [The extended set](extended.tsv) retains all 1,420 previous paths. Keep the different ELF files, all three raw dumps for each of the 55 [syntax paths](ast.tsv), and the reference dump. For pp, [all three bijections](labels.tsv) relate 14,156 label occurrences, 11,221 distinct labels in 11,516 lines each. This establishes the label relationship for those dumps only. The full executable outputs are not deterministic.

|Item|GD41|GD42|
|---|---:|---:|
|Identical reviewed paths|215 / 253|239 / 279|
|Identical extended paths|1,179 / 1,420|1,196 / 1,446|
|Different ELF instances|723|750 (150 objects and 600 executables)|
|Raw differing syntax files|165|165|
|pp label bijections|3 / 3|3 / 3|
|Probe comparisons|21 / 21|21 / 21|

The first hardware staging command returned 2 at a comparison of the GD41 four-line documentation excerpt against its five-line original checker output. The missing leading line states conditional transfer under pinned C effects, host success and common service history. The original GD41 incremental manifest, all three reviewed copies and kit payload require SHA-256 f5f839a7ffafbb25f97bc857d21985e33ff305a13d9e68ae1bc390cd87888fda. That is exactly what all three new builds produced. The corrected private plan compared the full output to those original checksums and the suffix to the unmodified excerpt, then restaged from scratch. The preserved failed staging has no credit. The kit reproduced byte for byte, with 442 payload hashes, 51 hardware hashes, 17 runtime hashes and 478 mode entries. Seven reference traces agreed on each of host, QEMU and Wine. The four hardware directories are the ones selected by A's exact preparation receipt.

### Restore either review

Use an independent empty private root for each archive. Verify the package digest first. Keep the guard and log outside. Set K to the absolute archive path and ORDER to a separate absolute file containing the two Make prerequisites below. They preserve sequential subjects with the original replay command. The guard at GUARD is the verified candidate supervisor. Give each invocation a new log with a distinct L prefix. Use umask 027 and the checked environment from [preflight](preflight.md).

~~~make
B: A
C: B
~~~

~~~sh
"$GUARD" 3 "$L.extract" tar --checkpoint=2048 --checkpoint-action=exec='/usr/bin/sync -f .' --checkpoint-action=sleep=1 -xzpf "$K"
"$GUARD" 2 "$L.rebuild" tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review42
cmp rebuilt.tar.gz "$K"
cd review42
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
"$GUARD" 6 "$L.replay" make -rR -j3 --output-sync=target -f replay.mk -f "$ORDER" all
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
~~~

Replay uses fresh writable sibling copies with no preserved hard links or reflinks. The primary layout has separate files. Only equivalent executable files in the new compact build/tests trees may share an inode. Compare each restored subject against its own original, including bytes that differed from another build. A complete replay preserves all sealed hashes and modes and verifies the standalone inputs, all original decisions and exact diagnostic outcomes in each copy. The hardware archive uses the same canonical tar flags with root probes, its own MODES and payload.sha256, hardware.sha256 and runtime.sha256. No review archive is a distribution for publication.

### Measured restored layouts

Both [archived streams](packages.sha256) reproduced byte for byte and passed the pre- and post-replay checks, 10,159 file hashes and 10,666 mode entries per layout. Each original produced the same 165 standalone input paths required by its staged subject. Across all six writable copies the complete independent replay ran through GD42, including 397 older and 367 new altered proposals plus their separate controls, renamed derivations and the literal 86 diagnostic. The [279 reviewed paths](restored.tsv) and [all 3,381 staged paths](restored-all.tsv) matched the corresponding original in **each** build and both layouts. Only complete runs supplied these results.

The primary extraction was restarted after a guard stop. Compact extraction and reconstruction succeeded before an interrupted replay. A fresh compact extraction reproduced the stream again, but its first writable run stopped partway through B. After retaining the partial evidence, a full hash and mode check and a new canonical reconstruction verified the unchanged sealed extraction. The final successful run used fresh copies for A, B and C. See the [storage register](storage.md) for all stops. The original attempts remain separate.
