# GD41 reproduction preflight

[Acceptance](acceptance.md) · [Storage policy](../../STORAGE.md) · [Previous prerequisites](../gd40/preflight.md) · [Restricted input contract](../gd37/qualification.md)

## Proof replay

Use a new default checkout of 0a2a23cbf6b34d92b81fa95dfca4602d85d49526 or one of the verified independent distribution extracts. Keep the original subject, Makefile and verification directory unedited. From a later documentation commit, use its manifests from outside the clean source directory. Only the documented default build layout supports the following replay. Reserve the phase budget and check the file system in advance. Use the installed Fil-C 0.687 driver and the approved flags. Check the immutable [runtime identities](../gd35/runtime.sha256), then build the guard from this revision with `make -f verification/storage.mk storage-guard`. Set GUARD to its absolute path and L to a fresh private absolute log prefix on the same filesystem. Existing logs must never be reused.

~~~sh
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
export MEMSAFEC_RESERVE_GIB=66
"$GUARD" 2 "$L.guard" make -f verification/storage.mk verify-storage-guard
"$GUARD" 5 "$L.focus" make -j6 verify-gd41
build/tests/gd41_derive >build/gd41/independent.cert
cmp build/gd41/independent.cert build/gd41/stack.cert
build/tests/gd41_check build/gd41/independent.cert --local
build/tests/gd41_check build/gd41/independent.cert --inductive
build/tests/gd41_check build/gd41/independent.cert --restricted
build/tests/gd41_derive --rename >build/gd41/other.cert
build/tests/gd41_check build/gd41/other.cert >build/gd41/other.tsv
cmp build/gd41/status.tsv build/gd41/other.tsv
"$GUARD" 1 "$L.regress" build/tests/gd41_regress
build/tests/gd41_observe >build/gd41/independent.tsv
cmp build/gd41/independent.tsv verification/gd41/expected.tsv
build/tests/gd41_check build/gd41/independent.cert --original
~~~

The final command **must return 86** at the current revision with tab-separated fields GD41 unresolved, 05c and 414 arbitrary shared stores and suspended roots. No stdout. Compare [stack.cert](stack.cert), [observations](observations.tsv), [status](status.tsv) and [42 hashes](incremental.sha256). The execution-only witness for the generated-key gap is described in [the continuation](acceptance.md#smallest-failed-implication-and-acceptance-criterion). An altered proposal that merely changes the domain to include arbitrary production must fail as a numbered inference.

## Before a full run

1. Verify the base via `make verify-gd37-base GD37_BASE=56c7b1b1778bf754edc0715c613ceb9679190604` and direct history. Check clean tracked inputs, candidate object, hooks, compiler manifest, the five installed skill identities and the storage policy. Run `make -j6 verify-gd41-incremental` in an isolated, guarded development build. It uses a fresh trial directory and checks clean, touched and regenerated inputs. Do not mix the trial with the detached validation build.
2. Build clean detached A. Run `make dist`, then repeat with distinct BUILD_DIR values build/dist2 and build/dist3. Compare complete tar streams. Extract the second and third into fresh B and C with `tar -xzpf` and one stripped component. Require agreement on all tracked files, content, modes, type inventory and writable independence. No shared fixture inode. Keep the original source and a file manifest generated in a clean extraction before producing any build directory.
3. For each root stage eight ABI negatives, both corpora, GD29 source archive and restricted review inputs as in GD37. Supervise `make -j6 verify-historical-artifacts verify-gd37-qualified-inputs gd37-qualification-tools` and `make prepare-legacy-wine`. Use the GD40 extraction input plan with -j3 for this preparation on B and C. The initial -j6 B preparation stopped on metadata pressure. Require verify-gd30-private in the prerequisite chain, 294 generated entries, 1,433 identities, four exports with diagnostics. Check the 17 driver components again. Set QEMU_LOG=guest_errors. Use the checked private GD40 cadence adapter for initial Wine worker starts under the existing deadlines. Delay worker one by six seconds and worker two by twelve inside the old limits, with checked syncfs. Use fresh per-build logs. No global changes to PATH or compiler flags.
4. Run focused checks through verify-gd41 including the earlier replay, stage and seed targets. Keep A's policy, interner, standalone proof, safety, cross-enabled release and probe commands separate. Preserve the two historical standalone demand refusals from GD36 and GD37 in each extraction in addition to GD41. Run the legacy and alias plans in two further separate extracts. Verify exact fuzz streams, saved decisions, private input controls and compression comparisons before any disposal.

## Attempt records

Set P to a fresh absolute private evidence directory on the same filesystem, outside all builds. Install no packages. Copy the verified storage_guard there under the name guard. Place the candidate source archive there as safec23-REV.tar.gz with the full revision substituted, and the untouched extraction's relative SHA-256 file inventory as source-files.sha256. Keep a fixed copy of gd41_attempt as attempt. Use D for the archive digest, R for the full candidate revision and S for the last component of the actual build directory, A, B or C. Use a stable private TMPDIR on that filesystem. Run the following commands from the corresponding build. Make override variables, inherited parallel job flags, alternate driver settings and output overrides must be absent. If launching from Make remove inherited Make variables before invoking the recorder. The private plans in the evidence directory preserve the exact environment choices. Use fresh roots for reproduction.

~~~sh
"$P/attempt" support "$P" "$S" "$R" "$D" policy make verify-filc-policy
"$P/attempt" run "$P" "$S" "$R" "$D" 1
"$P/attempt" verify "$P" "$S" "$R" "$D" 1 1
~~~

Numbers 1 through 9 select proofs, invariants, semantics, backends, optimizations, coverage, safety-test, vector targets and cross targets. Each invokes timeout --kill-after=2 300 with Make and TRANSLATION_REV. A uses -j6, the two extracts use -j4, cross uses -j3. Run serially. A supporting attempt can legitimately return nonzero. Its summary flag records zero success only. Inspect the actual status and detailed output. Preserve every refusal. For an interrupted gate wait for the guard to drain descendants and check the pressure record and prerequisites. Run the whole same index again with a new reservation. Do not copy old streams to a different directory or supply a status file to the auditor. Resume only at the same verified revision and in the original root.

After all gates, give the auditor exactly nine accepted attempt numbers in gate order. The example assumes no retry. Verification uses the original working directory, device/inode, source, policy, environment, reservation and all seven original files. It must run before retiring the builds. A new audit writes a separate directory. The [matrix](gates.tsv) removes only the restricted root path. Trusted private storage and an honest launcher are required. These are local integrity records, without a signature or external attestation. After verified retirement recheck the retained hashes and stored audit products. To repeat live source and inode checks start a new campaign.

~~~sh
build/tests/gd41_audit "$P" "$S" "$R" "$D" 1 1 1 1 1 1 1 1 1
~~~

## Reconstruction

Compare the guarded [packages](packages.sha256). Preserve raw differences before retiring builds. Produce subjects for every path in [review](review.tsv) and [extended](extended.tsv). Verify each original against both restorations. Include every selected source, observer patch and generated include, binary, preprocessed unit and all 42 decisions. Merge the full replay inventory from the GD36 reader into each stage. Keep the private inputs outside the published Git tree. In separate empty roots extract primary and compact preserving permissions. Before replay, reconstruct each with the following canonical settings from its extraction parent. Compare against the original bytes. Restrict hardlink compaction of the new compact stage to the test binaries. The independent writable replay copies must have no shared file inodes.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review41
cd review41
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
"$GUARD" 5 "$L.replay" make -rR -j3 --output-sync=target -f replay.mk -f ../../sequence.mk all
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
~~~

Use a unique L for each extraction. The additional private sequence.mk contains only `B: A` and `C: B` on separate lines. It orders the independent copies. To control metadata peaks use the GD40 extraction pacing option. Rebuild the hardware archive with the same tar settings and root probes. Stage seven checked .want files and a fresh output directory before executing. Keep a separate Wine prefix. Compare all seven outputs for each of the three execution environments and verify the payload, hardware, runtime and mode lists again. Physical qualification on four other hosts remains a different requirement.

For the successful compact reconstruction both extraction passes used GNU tar with `--checkpoint=2048 --checkpoint-action=exec='/usr/bin/sync -f .' --checkpoint-action=sleep=1` and `-xzpf`. Use an empty target and a new guard log for each attempt. The sync is an ordinary flush on the staging filesystem. Do not change the gate limits. If a replay stops, seal its partial bytes and metadata, verify the original archive, manifest, modes and rebuilt archive, then restart with three fresh writable copies. Never use a successful comparison on an interrupted replay as completion.
