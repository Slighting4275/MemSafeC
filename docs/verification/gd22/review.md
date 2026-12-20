# Independent GD22 replay

The authoritative implementation is 4afc1783831576950d2b76b64552ec6562dbd4ea. The parent 7b081a10f303008a202e2a662eab0faf41b41c1b contains the first indexed witness. Each distribution contains the final implementation. The review root is review22. The local documentation follow-up and the review-only C23 evidence are separate from the validated implementation.

## Source rebuild

Use the installed /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb, Linux x86-64, GNU Make and the existing QEMU and Wine validation environment. Extract the distribution into a separate empty directory using tar -xzpf and enter the source root. Use a separate working directory for each build.

~~~sh
make verify-filc-policy
make -j6 verify-interner-invariant
make -j6 TRANSLATION_REV=4afc1783831576950d2b76b64552ec6562dbd4ea verify-proofs
sha256sum build/tests/gd22.cert build/tests/gd22_history.cert build/gd22/history.tsv
~~~

Compare with [the proof subjects](repro-subjects.sha256). The two certificates, history result and four GD22 preprocessing subjects agree across the three builds. The review helpers and their .i files are under build/final in each review tree. To rebuild the review checks in a disposable source extraction, copy span_review.c, origin_review.h, spans.mk, caller_review.c and callers.mk from the review's build/final to the same relative directory. After running the normal target, run both commands there from the source root.

~~~sh
make -f build/final/spans.mk span-review
make -f build/final/callers.mk caller-review
~~~

The first check covers selected source-manager and PP interval transfers. The second independently checks the projection of 40 call sites, the injection bound and selected formatting requirements. These are local evidence with the premises recorded in [the specification](rules.md).

## Sealed replay

Use the final detached [package digests](packages.sha256) from the documentation commit in the validation root. Check both review files, the hardware package and the distribution. Keep each review extraction in its own empty directory. Preserve modes with tar -xzpf and check the untouched tree before replay.

~~~sh
cd review22
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c build/final/repro-subjects.sha256
(cd build/final && sha256sum --quiet -c detached-all.sha256)
cd ..
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review22 | gzip -n -1 >reconstructed.tar.gz
~~~

Use cmp to compare reconstructed.tar.gz byte for byte with that review archive. The compact copy retains the original mode list as analysis/ORIGINAL_MODES. Compare this file to MODES in the original extraction. Compact permissions are verified against its own MODES. Then run the following commands once per extraction.

~~~sh
cd review22
make -f build/final/offline.mk offline-gd22
sha256sum --quiet -c SHA256SUMS
(cd build/final && sha256sum --quiet -c detached-all.sha256)
~~~

The replay creates extra scratch files. Start subsequent replays with a fresh extraction. The historical production translation results are 24 successful checks and four expected unsupported outcomes in each of three trees, or 72 and 12 per review. The GD22 steps regenerate both witnesses, check the production cuts and compare the full machine-readable history and argument projections. Status 0 on those checks means the conditional result, including its unresolved mask, was reproduced.

The main source and historical evidence are in the review root, build/final/treeA through treeC and analysis. The two independent sources are under build/extractB and build/extractC. The original GD19 and GD20 subjects and their regenerated forms are separate. analysis/gd22-records holds the checkpoint runs. analysis/gd22-extension holds the final logs and preserved development attempts. analysis/verification/gd22 records the qualification before sealing. The final package hashes, reconstruction counts and evidence from opening these packages necessarily live outside them. build/final/probes contains the hardware payload. Verify hardware.sha256, payload.sha256 and runtime.sha256 there. Historical GD17 review archives and the early GD5 executable were unavailable.

## Interpretation

The last four columns of [the reproduction inventory](reproduction.tsv) count A=B, B=C, C=A and three-way byte equality. Each set is measured separately and sets overlap. A differing subject retains all three raw instances in the detached trees. The two review tools are compared separately under supplements. No stripping, normalization or common-host reproducibility assumption is used. Host binary nondeterminism remains open.

To check the retained local results in the original validation checkout, run the following commands from ~/src/memsafec-msc024-gd22-final. The [outer replay checksums](review-replay.sha256) bind the two original workflow logs, two extracted replay logs and six extracted manifests. New logs can contain different working directories.

~~~sh
sha256sum -c ../memsafec-msc024-interner-invariant/docs/verification/gd22/packages.sha256
sha256sum -c ../memsafec-msc024-interner-invariant/docs/verification/gd22/review-replay.sha256
cmp build/extracted22/review22/MODES build/compact/extracted22/review22/analysis/ORIGINAL_MODES
~~~
