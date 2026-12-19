# GD16 independent replay

Use a fresh Linux x86-64 directory per archive. The validation tree uses build/final/msc024-review-773f444.tar.gz and build/compact/final/msc024-review-773f444.tar.gz. Check the outer digest against the external inventory first. Extract with permissions and retain the directory name review16. The compact version retains the original mode list in analysis/ORIGINAL_MODES. Keep archived executables isolated from production workloads.

Run these commands from the extracted review16 root with GNU tools, QEMU AArch64 and the pinned Fil-C distribution available. The replay expects fresh output directories. Use an untouched extraction for each retry.

```sh
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c analysis/verification/gd16/subjects.sha256
make -f build/final/offline.mk offline-gd16
sha256sum --quiet -c SHA256SUMS
(cd build/final && sha256sum --quiet -c detached-all.sha256)
```

Reconstruct from a second untouched extraction in its parent directory. Emit to a different filename and compare to the corresponding original or compact archive. Replay creates new files and must follow reconstruction if the same tree is used.

```sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review16 | gzip -n -1 >reconstructed.tar.gz
cmp reconstructed.tar.gz msc024-review-773f444.tar.gz
```

The offline target regenerates and checks the GD16 occurrence proof, source dispatch, allocation transfer and padding discharge, runs the GD15 independent witness checker, recomputes the graph audit, applies the preprocessed helper and stream interpreters, runs the extended GD14 support check, replays historical objects and verifies the sealed trees. The ordinary tree uses translation.QvIqR0, arena-lir.UmGVOd and register-allocation.byRgCr. Extracted builds B and C each have a single set. Each tree expects 24 successful and four explicitly unsupported outcomes. See analysis/verification/gd15 for the mathematical scope, analysis/logs for job records, build/failure15 for controlled service exercises and build/final/probes for hardware instructions.

To rebuild the mathematical checks independently, extract the included source tarball into an empty directory with tar -xzpf and --strip-components=1. Confirm /opt/fil/bin/filcc --version matches 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. Use make -j6 verify-filc-policy verify-gd16. Compare build/tests/gd16.cert against the archived object, then run build/tests/gd16_check with that file as its argument. For the full proofs copy the archived gd4-inputs directory into build and set TRANSLATION_REV=773f44491c73bf7372e464f2b2456f62051d7814 when invoking make -j6 verify-proofs prepare-hardware-probes. The unmodified source checkout has the historical GD15 dashboard. The GD16 analysis was added after the implementation commit.

The tables under build/final use bit 0 for A–B, bit 1 for B–C and bit 2 for C–A. A mask of 7 means equality of all three byte streams. Review the raw treeA, treeB and treeC files and preprocessing results before attributing binary differences. The early GD5 executable was unavailable. Rebuilt artifacts are labeled by their build tree. No host compilation determinism or independent external assessment is inferred.
