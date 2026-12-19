# Independent GD18 replay

## Local evidence map

All paths below are under ~/src. The documentation worktree is memsafec-msc024-cleanup-extraction, the validation worktree is memsafec-msc024-gd18-validation, and the legacy checkout is memsafec-msc024-gd18-legacy. The latter two contain the exact implementation. The local job records are in gd18-records. No external review has been performed here.

|Evidence|Location relative to the indicated root|
|---|---|
|Mathematics, ledgers and source inventory|Documentation docs/verification/gd18, including rules.md, report.md, assumptions.tsv, local.tsv, strict.tsv, dashboard.tsv, discharge.tsv, functions.tsv, graph.tsv and subjects.sha256|
|Executable rules|Implementation verification/gd18.mk, gd18_check.c, gd18_source.c, gd18_kernel.h, gd18_export.h, gd18_collect.h and gd18_generate.c in verification|
|Proof object and checked graph|Validation build/tests/gd18.cert and build/tests/gd18.tsv|
|Preprocessed production|Validation build/obj-release/common and build/obj-release/check, plus build/review/inventory|
|Qualification|Validation build/verification.B0ZUxS/report.json and build/verification.GJszFe/report.json|
|Legacy and retry logs|gd18-records/test.log, pretag.log, saved.log, fuzz.log, development.log, preflight.log and offline.log|
|Intermediate observations|Validation build/final/solver, build/final/alias17.log, build/final/before16.log and build/final/after16.log|
|Failure observations|Validation build/failure15 and build/tests/gd13-stream|
|Reproduction|Validation build/final/totals.tsv, cmp-*.log, treeA, treeB, treeC, preA, preB, preC, imagesA, imagesB and imagesC in build/final|
|Source|Validation build/safec23-a7824e87e1e38c431e07fed27d3fd40cfe4ac86e.tar.gz|
|Platform payload|Validation build/final/hardware-a7824e8.tar.gz and build/final/probes/README.md|
|Review archives|Validation build/final/msc024-review-a7824e8.tar.gz and build/compact/final/msc024-review-a7824e8.tar.gz|
|Review verification|Validation build/original-replay.log, build/compact-replay.log, build/final/extracted-replay.log and build/compact/final/extracted-replay.log|

## Fresh extraction

Compare archive size and SHA-256 against the external archives.tsv. Use an empty directory for each archive and extract with tar -xzpf. Keep the name review18. The compact version includes analysis/ORIGINAL_MODES. Run the following from review18 on Linux x86-64 with the pinned Fil-C installation, GNU tools and QEMU AArch64. Keep the extracted binaries isolated. Use a fresh extraction for every retry.

```sh
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c analysis/verification/gd18/subjects.sha256
make -f build/final/offline.mk offline-gd18
sha256sum --quiet -c SHA256SUMS
(cd build/final && sha256sum --quiet -c detached-all.sha256)
```

The offline target uses the packaged tools and regenerates mathematical witnesses separately from the recorded originals. It checks source refinements, GD14 multiplicity, GD15 interval and weak updates, GD16 padding and occurrence induction, GD17 endpoint and weak closure rules, diagnostic states, GD18 collector, substitution, reachability and both after-teardown observers. The three sealed trees use translation.JuMHtU, arena-lir.djaMUj and register-allocation.LBh9f8 in the original build and one corresponding set in each extracted build. Expect 24 successes and four explicit unsupported outcomes per tree. The local replay cannot establish the behavior of unobserved devices or target operating systems.

Reconstruct from the parent of a separate untouched extraction. Compare with the archive of the matching mode.

```sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review18 | gzip -n -1 >reconstructed.tar.gz
cmp reconstructed.tar.gz msc024-review-a7824e8.tar.gz
```

## Rebuild and compare

For a fresh source rebuild extract the source archive with permissions and --strip-components=1 into a new empty directory. Check /opt/fil/bin/filcc --version for 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb and verify the 17 hashes. Run make verify-filc-policy and make verify-gd18. Compare build/tests/gd18.cert and build/tests/gd18.tsv with the recorded versions. For the historical full proof suite also supply the retained build/gd4-inputs directory from the review package and set TRANSLATION_REV=a7824e87e1e38c431e07fed27d3fd40cfe4ac86e for the extracted source. Build commands, compiler output and unsupported cases are in analysis/logs. Per-path comparison masks use 1 for A–B, 2 for B–C and 4 for C–A. A mask of 7 means all three are identical. The older executable missing since early GD5 remains unavailable.

## Physical qualification

Verify payload.sha256, hardware.sha256 and runtime.sha256 from the probes directory. Use core, layout, abi and alignment for the four required target inventories. Collect native observations on Linux AArch64, Windows x86-64, macOS Intel and macOS Apple Silicon using the instructions in probes/README.md. Keep one observations.tsv, rows.tsv and services.tsv per machine with raw outputs, executable hashes, source identity and hardware identity. Record unavailable fields explicitly. Do not substitute emulation or a recompiled image from a different revision.
