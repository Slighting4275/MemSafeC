# Independent GD20 replay

Use a fresh empty directory for each extraction on Linux x86-64 with GNU tools, QEMU AArch64 and the pinned Fil-C installation. Check the published local digest table in the documentation checkout. Preserve permissions. From inside review20 run the following commands.

```sh
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c analysis/verification/gd20/subjects.sha256
(cd build/final && sha256sum --quiet -c detached-all.sha256)
make -f build/final/offline.mk offline-gd20
sha256sum --quiet -c SHA256SUMS
(cd build/final && sha256sum --quiet -c detached-all.sha256)
```

The target uses the bundled binaries and the historical replay workflow. It checks the original GD19 witness using analysis/before/lower.i, the updated GD19 witness on production lower.i, the AST projection, GD20 inference and refusals, a supplemental tag calculation, and three sealed translation trees. Expect 24 successful observations and four explicit unsupported outcomes per tree. A successful replay reports incomplete h correspondence.

For reconstruction use a separate untouched extraction. From its parent directory run the following and compare against the matching original or compact archive. The compact archive includes analysis/ORIGINAL_MODES.

```sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review20 | gzip -n -1 > reconstructed.tar.gz
```

For an independent build, extract the source archive with tar -xzpf and --strip-components=1 in an empty directory. Verify the 17 distribution hashes. Run make verify-filc-policy and make -j6 verify-universal-scope-entry. Compare build/tests/gd20.cert, build/gd20/result.tsv and the pinned inventory digests. The complete verify-proofs run also requires the retained build/gd4-inputs rejection fixtures and TRANSLATION_REV=2539d762ceffa9d5cb52bd2f4a0aeae6199db79d supplied as a Make variable. Use separate roots. The full local campaign includes two such extracted builds under build/extractB and build/extractC. No historical GD17 review tarball or early GD5 executable is reconstructed.

The graph, ledger and mathematical notes are in analysis/verification/gd20. The production effects and AST subjects are in build/gd20. The comparison logs use 1 for A–B, 2 for B–C and 4 for C–A. All raw snapshot bytes are retained in build/final/treeA, treeB and treeC. A and B differing does not mark C as missing. The hardware package is separate. Verify payload.sha256, hardware.sha256 and runtime.sha256 from its probes directory before following README.md on each physical host.
