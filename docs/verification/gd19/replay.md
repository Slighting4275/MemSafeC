# Independent GD19 replay

## Local evidence map

All paths below are under ~/src. The documentation worktree is memsafec-msc024-universal-primitive, the validation worktree is memsafec-msc024-gd19-validation, and the legacy checkout is memsafec-msc024-gd19-legacy. The latter two contain the exact implementation. The local job records are in gd19-records. No external review has been performed here.

|Evidence|Location relative to the indicated root|
|---|---|
|Mathematics, ledgers and source inventory|Documentation docs/verification/gd19, including rules.md, report.md, assumptions.tsv, local.tsv, strict.tsv, dashboard.tsv, discharge.tsv, functions.tsv, graph.tsv and subjects.sha256|
|Executable rules|Implementation verification/gd19.mk, gd19_check.c, gd19_scope.h, gd19_graph.h, gd19_walk.h and gd19_generate.c in verification|
|Proof object and checked graph|Validation build/tests/gd19.cert and build/tests/gd18.tsv|
|Preprocessed production|Validation build/obj-release/common and build/obj-release/check, plus build/review/inventory|
|Qualification|Validation build/verification.TKOKsr/report.json and build/verification.xq6FAF/report.json|
|Legacy and retry logs|gd19-records/test.log, pretag.log, saved.log, fuzz.log, negative-failed.log, preflight.log and offline.log|
|Intermediate observations|Validation build/final/solver, build/final/alias19.log, build/final/before16.log and build/final/after16.log|
|Failure observations|Validation build/failure15 and build/tests/gd13-stream|
|Reproduction|Validation build/final/totals.tsv, cmp-*.log, treeA, treeB, treeC, preA, preB, preC, imagesA, imagesB and imagesC in build/final|
|Source|Validation build/safec23-18f023e3fac5f054bfc88663d0debb4b8022bb27.tar.gz|
|Platform payload|Validation build/final/hardware-18f023e.tar.gz and build/final/probes/README.md|
|Review archives|Validation build/final/msc024-review-18f023e.tar.gz and build/compact/final/msc024-review-18f023e.tar.gz|
|Review verification|Validation build/original-replay.log, build/compact-replay.log, build/final/extracted-replay.log and build/compact/final/extracted-replay.log|

## Fresh extraction

Compare archive size and SHA-256 against the external archives.tsv. Use an empty directory for each archive and extract with tar -xzpf. Keep the name review19. The compact version includes analysis/ORIGINAL_MODES. Run the following from review19 on Linux x86-64 with the pinned Fil-C installation, GNU tools and QEMU AArch64. Keep the extracted binaries isolated. Use a fresh extraction for every retry.

```sh
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c analysis/verification/gd19/subjects.sha256
make -f build/final/offline.mk offline-gd19
sha256sum --quiet -c SHA256SUMS
(cd build/final && sha256sum --quiet -c detached-all.sha256)
```

The offline target uses the packaged tools and regenerates mathematical witnesses separately from the recorded originals. It checks source refinements, GD14 multiplicity, GD15 interval and weak updates, GD16 padding and occurrence induction, GD17 endpoint and weak closure rules, diagnostic states, GD18 collector, substitution, reachability and GD19 scope, selector and graph checks plus all five after-teardown fixtures. The three sealed trees use translation.p7g5bO, arena-lir.AlZeIb and register-allocation.czHViR in the original build and one corresponding set in each extracted build. Expect 24 successes and four explicit unsupported outcomes per tree. The local replay cannot establish the behavior of unobserved devices or target operating systems.

Reconstruct from the parent of a separate untouched extraction. Compare with the archive of the matching mode.

```sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review19 | gzip -n -1 >reconstructed.tar.gz
cmp reconstructed.tar.gz msc024-review-18f023e.tar.gz
```

## Rebuild and compare

For a fresh source rebuild extract the source archive with permissions and --strip-components=1 into a new empty directory. Check /opt/fil/bin/filcc --version for 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb and verify the 17 hashes. Run make verify-filc-policy and make verify-gd19. Compare build/tests/gd19.cert and build/tests/gd18.tsv with the recorded versions. For the historical full proof suite also supply the retained build/gd4-inputs directory from the review package and set TRANSLATION_REV=18f023e3fac5f054bfc88663d0debb4b8022bb27 for the extracted source. Build commands, compiler output and unsupported cases are in analysis/logs. Per-path comparison masks use 1 for A–B, 2 for B–C and 4 for C–A. A mask of 7 means all three are identical. The older executable missing since early GD5 remains unavailable.

## Physical qualification

Verify payload.sha256, hardware.sha256 and runtime.sha256 from the probes directory. Use core, layout, abi and alignment for the four required target inventories. Collect native observations on Linux AArch64, Windows x86-64, macOS Intel and macOS Apple Silicon using the instructions in probes/README.md. Keep one observations.tsv, rows.tsv and services.tsv per machine with raw outputs, executable hashes, source identity and hardware identity. Record unavailable fields explicitly. Do not substitute emulation or a recompiled image from a different revision.
