# Local GD32 replay

The exact implementation is 619553b19404bce39483aec1db4ef1bd633eec5c. Use the detached validation worktree with the GD32 documentation worktree alongside it. Each build requires its own directory, retained legacy inputs and isolated Wine profile. The driver is /opt/fil/bin/filcc 0.687 at 36f07a2f8f8141b3488d7ca20a680fd629886eeb with strict C23, Wall, Wextra and Werror. Preserve the target options, 300-second cross timeout and all memory protections.

## Candidate identities and evidence

Run from memsafec-msc024-gd32-validation. The verification subdirectory in the detached source contains the kernel. The documentation child holds the new reports.

```
D=../memsafec-msc024-bindgen-joint-induction/docs/verification/gd32
git status --short --branch
git rev-parse HEAD
sha256sum --quiet -c "$D/implementation.sha256" "$D/runtime.sha256" "$D/inputs.sha256"
find ./build/gd4-inputs ./build/m6c-baseline ./build/native-coverage -printf '%m %p\n' | LC_ALL=C sort | cmp - "$D/inputs.modes"
sha256sum --quiet -c "$D/production.sha256" "$D/units.sha256" "$D/certificates.sha256"
sha256sum --quiet -c "$D/current.sha256" "$D/builds.sha256" "$D/solver.sha256" "$D/packages.sha256"
sha256sum --quiet -c verification/gd32/inputs.sha256
build/audit/review32 | cmp - "$D/review32.tsv"
```

Keep the raw archive files and restricted evidence local. For a fresh build extract the source distribution with tar -xzpf into an empty directory. Restore the 159 approved input paths with modes and independent backing. Check inputs.sha256 and inputs.modes first. The generated unit hashes can be checked only after the build. Set WINEPREFIX to an unused absolute directory, run make prepare-legacy-wine and check readiness a second time. Use TRANSLATION_REV=619553b19404bce39483aec1db4ef1bd633eec5c for extracted source. The [technical handoff](handoff.md) has the focused replay. The [workflow ledger](workflows.tsv) records the complete validation scope. Generate proof prerequisites before offline checking. Keep stdout and stderr separate for fuzz accounting.

Check the private inventory from the validation worktree with the archived source and complete GD29 table retained under the GD31 extraction. This reuses the GD30 Fil-C reader. Its older printed label identifies the original comparison, extended to GD32 by the 55 unchanged units. Missing or modified evidence must reject. Do not copy individual restricted rows to the documentation checkout.

```
make verify-gd30-private GD29_REVIEW=../memsafec-msc024-bindgen-joint-induction/build/gd32-record/original/review31/history/review30/history/review29 GD29_SOURCE=build/audit/previous.tar.gz
```

## Review and hardware packages

Use a new extraction per run. The nested runner checks each generation, writable files, raw differences, proof certificates, observations and modes. The mutation and restoration trial is for disposable extractions only. Do not run it on the sealed staging directories.

```
mkdir -m 700 build/fresh-original build/fresh-compact build/fresh-hardware
tar -xzpf build/final/msc024-review-619553b.tar.gz -C build/fresh-original
tar -xzpf build/compact/final/msc024-review-619553b.tar.gz -C build/fresh-compact
tar -xzpf build/final/hardware-619553b.tar.gz -C build/fresh-hardware
cd build/fresh-original
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf ../original-copy.tar.gz review32
cmp ../original-copy.tar.gz ../final/msc024-review-619553b.tar.gz
cd ../..
make -rR -j3 --output-sync=target -C build/fresh-original/review32 -f replay.mk replay >build/fresh-original.log 2>&1
build/fresh-original/review32/analysis/replay-count 6 <build/fresh-original.log
make -rR -j3 --output-sync=target -C build/fresh-compact/review32 -f replay.mk replay >build/fresh-compact.log 2>&1
build/fresh-compact/review32/analysis/replay-count 6 <build/fresh-compact.log
cd build/fresh-hardware/probes
sha256sum --quiet -c payload.sha256 hardware.sha256 runtime.sha256
```

Before playback use the same deterministic tar command inside fresh-compact and fresh-hardware, changing the output path and using review32 and probes respectively. Compare each with the corresponding original. The hardware payload contains the candidate source and projected target images. Its own README describes physical runs. The local output comparisons use the recorded probe-runs.mk with an isolated Wine prefix and the expected .want files, followed by another checksum pass.

Review counts classify the inherited replay runner independently of the GD25–GD32 proof checks. Each generation GD27 through GD32 contributes three executions, 72 accepted results and 12 expected unsupported outcomes per archive. The frozen output checker prints 3/3/3. The independent GD30 reconciliation checks actual identity and disposition for four complete drafts, four stream errors and three empty failures. It rejects 33 alterations. The two totals have different meanings.

Host object and executable nondeterminism remains visible. No differing artifact was normalized. The GD17 review tarballs and the early GD5 executable remain unavailable. Later retained checks do not reconstruct those missing originals.

The descriptor review is a separate evidence helper, outside the implementation comparison inventory. From a fresh review32/A directory it can be rebuilt into the disposable directory above review32. Its source, the preceding attempts and its inherited bound.h are in analysis.

```
/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror -O2 -g -fdebug-compilation-dir=. -Isrc -Iinclude -Iverification ../analysis/descriptors.c -o ../../descriptor-review
../../descriptor-review | cmp - ../analysis/qualification/descriptors.tsv
```

After reconstruction, the local retained evidence can also be checked from the detached candidate root.

```
sha256sum --quiet -c "$D/distributions.sha256" "$D/reconstructed.sha256" "$D/manifests.sha256" "$D/workflows.sha256" "$D/replays.sha256"
```

The review archives contain the qualification tables as of sealing. The documentation follow-up adds package and replay digests and the final accounting. These post-seal records are checked outside the archives.
