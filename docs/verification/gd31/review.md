# Replay GD31 locally

Use the detached implementation at 05852bd9ab0e5856368682ff666569d252bcc284 and the installed Fil-C 0.687 driver at revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. The evidence-only child has this documentation. Commands below start in the GD31 validation worktree, with original local inputs available. The helper programs are strict C23 built with the same Fil-C. Do not publish the local review files.

## Check the recorded work

```
D=../memsafec-msc024-bindgen-heap-logic/docs/verification/gd31
git rev-parse HEAD
git status --short
sha256sum --quiet -c "$D/runtime.sha256" "$D/inputs.sha256" "$D/implementation.sha256"
sha256sum --quiet -c "$D/production.sha256" "$D/units.sha256" "$D/certificates.sha256"
sha256sum --quiet -c "$D/current.sha256" "$D/solver.sha256" "$D/builds.sha256"
sha256sum --quiet -c "$D/distributions.sha256" "$D/workflows.sha256" "$D/packages.sha256"
sha256sum --quiet -c "$D/manifests.sha256" "$D/reconstructed.sha256" "$D/replays.sha256"
```

Check previous.sha256 in the GD30 validation worktree. The retained GD30 archives are unchanged. The old GD29 linked rehearsal and its corrected retry remain historical. For earlier archives follow their own isolation instructions before replay.

For a new build use a fresh worktree at the implementation or extract one source archive with tar -xzpf into an empty directory. Do not mix builds. Use the same 159 checked legacy inputs and 167 mode records as GD30. Restore the approved inputs under build/gd4-inputs, build/m6c-baseline and build/native-coverage. Compare inputs.modes with the C-locale sorted file and directory mode listing. Use a separate absolute WINEPREFIX per build. Initialize with make prepare-legacy-wine and check readiness before execution. Use the recorded TRANSLATION_REV for source distributions. The local proof sequence includes these commands.

```
make -j6 TRANSLATION_REV=05852bd9ab0e5856368682ff666569d252bcc284 verify-gd31
make verify-gd28-wide
make verify-filc-policy
make -j6 TRANSLATION_REV=05852bd9ab0e5856368682ff666569d252bcc284 verify-proofs
```

The ordinary proof validates GD31 source correspondence, inference, model laws, orders, graph, instrumented example and independent replay. For full validation see workflows.tsv and the actual commands in the archive plans. The independent review supplements are in each archive's build/analysis within A, B and C. The supplementary source checks require the same production units and already built historical objects. Use the respective joint.mk, segments.mk, placed.mk and denotation.mk targets from a disposable build root. The primary command inventories count project compiler invocations, separately from reviewer and packaging programs.

## Check the archives

Keep logs outside fresh extractions. A replay creates files and should run once per extraction. Use separate unused destination names for later trials.

```
mkdir -m 700 build/new-original build/new-compact build/new-probes
tar -xzpf build/final/msc024-review-05852bd.tar.gz -C build/new-original
tar -xzpf build/compact/final/msc024-review-05852bd.tar.gz -C build/new-compact
tar -xzpf build/final/hardware-05852bd.tar.gz -C build/new-probes
make -rR -j3 --output-sync=target -C build/new-original/review31 -f replay.mk replay >build/new-original.log 2>&1
build/new-original/review31/analysis/replay-count 5 <build/new-original.log
make -rR -j3 --output-sync=target -C build/new-compact/review31 -f replay.mk replay >build/new-compact.log 2>&1
build/new-compact/review31/analysis/replay-count 5 <build/new-compact.log
```

Require zero exit for both Make runs and both counts. The count tool identifies revisions and subjects independently of interleaved output. Each of GD27 through GD31 has three runs with 72 accepted and 12 expected unsupported results per generation, summed across its three runs. GD25 and GD26 and the later proof and trace checks are counted separately. SHA256SUMS covers the payload and MODES. The latter binds the paths, permissions and directories. The replay checks the raw inventory and current builds, mutates and restores an independent writable fixture from each applicable generation, and checks sealed hashes and required modes again. A missing table, shared writable path, spurious edit or changed checksum is a failure.

To compare reconstructed archives, before any playback in each new extraction, use the GNU tar command below from its parent directory. Compare the resulting bytes to the corresponding package with cmp. Use probes as the final directory argument for hardware. From the extracted probes directory check payload.sha256, hardware.sha256 and runtime.sha256 before and after any execution. The kit's README describes the outstanding physical runs.

```
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review31
```

## Restricted inventory

The GD29 evidence nested below each history contains the complete local table. Its committed digest is in write-detail.sha256. Verify the actual source distribution and archive with gd30_private. A missing or mismatched table must be reported as unavailable. In an approved disposable review31 extraction use the following commands. The second program checks the GD31 file-and-caller projection and the nested observations independently.

```
cd A
build/tests/gd30_private ../history/review30/history/review29 ../analysis/previous.tar.gz
../analysis/inventory
```

Check the 55 preprocessed units against units.sha256 to transfer the aggregate unchanged write count to the candidate. Only the digest, permitted aggregates and replay procedure enter the Git record. The privacy hook remains enabled. The historical GD17 review tarballs and early GD5 executable are unavailable.

To inspect the independent decision and workflow checks, run analysis/decision and analysis/report-check from the review root. The first verifies the scope boundary and seven invalid reporting examples. The second checks the actual release report, unsupported test and pre-tag groups, the three stages of the baseline exclusions and saved decisions. Neither assigns proof credit to a review supplement. Packaging identities are in the documentation child to avoid a self-referential hash.
