# Reproducing GD23

Use implementation 39ac11d671011a3d0a390456f02efd99018a68cf. The separate documentation commit records the final package digests. The pinned Linux host has /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb with strict C23 and all mandatory warnings, GNU Make, QEMU and Wine. Run commands inside a new permission-preserving source extraction. Keep a separate empty directory for each build.

~~~sh
make verify-filc-policy
make -j6 verify-production-component
make -j6 TRANSLATION_REV=39ac11d671011a3d0a390456f02efd99018a68cf verify-proofs
build/tests/gd23_check build/tests/gd23.cert
sha256sum build/tests/gd23.cert build/gd20/common/intern.i build/gd23/*.tsv
~~~

The primary target includes the GD20–22 prerequisites. Run those Make targets before using a checker directly. Inspect the [theorem](rules.md), [matrix](criteria.tsv) and [caller obligations](ledger.md). The final line reports class 5 with zero internal residual and caller mask 7. A syntax error, unsupported operation, wrong digest, invalid witness, failed prerequisite or incomplete run is a refusal to qualify. In particular exit 1 covers failed derivations, 2 a subject mismatch, 3 unsupported grammar and 4 invocation or input errors in the T2 checker. An interrupted run gives no result.

The additional review code is included in each review tree under build/final. To regenerate preprocessing, supplemental spelling and counting results in the disposable extraction, copy additional.mk, spans.mk, span_review.c, origin_review.h, callers.mk, caller_review.c, spelling.mk, spelling.c and origin_base.h into build/final. The last file is a local copy of gd23_origin.c with the entry point renamed. Confirm its identity and run the following commands.

~~~sh
sed 's/^int gd23_origin_main(void)/int main(void)/' build/final/origin_base.h | cmp - verification/gd23_origin.c
make -f build/final/additional.mk subjects23
make -f build/final/spans.mk span-review
make -f build/final/callers.mk caller-review
make -f build/final/spelling.mk spelling-review
~~~

Compare [subject digests](repro-subjects.sha256). Executable bytes can vary across Fil-C builds. Keep their raw values and compare all three versions. The [comparison file](reproduction.tsv) lists group, count, A=B, B=C, C=A and three-way matches after the TOTAL marker. The 738, 762, 783 and 805 inventories are nested. [Raw hashes](raw.sha256) include every GD23 tool and supplemental executable. The review has the complete detached manifest and comparison logs, source lists and raw artifacts. The retained comparison does not explain host variations.

## Sealed review

Check packages.sha256 from the final documentation in the validation checkout. Extract each review independently with tar -xzpf. From the directory containing review23 reconstruct the untouched package with the same tar and gzip options used by build/final/pack.mk, before running any replay that creates new files.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review23 | gzip -n -1 > rebuilt.tar.gz
cd review23
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c build/final/repro-subjects.sha256
make -f build/final/offline.mk offline-gd23
sha256sum --quiet -c SHA256SUMS
cd build/final
sha256sum --quiet -c detached-all.sha256
~~~

Compare rebuilt.tar.gz byte for byte with the corresponding original or compact archive. Compact retains analysis/ORIGINAL_MODES for direct comparison with the original MODES. Each workflow has 72 accepted translation observations and 12 expected unsupported cases. The replay regenerates mathematical witnesses, compares actual production results, repeats the independent supplements, checks the earlier baselines and replays sealed bundles in all three source builds. Use a fresh extraction for another run. The analysis directory contains the pre-seal report, validation logs, original certificates and source identity records. Distribution files at the root represent the exact implementation. The post-seal report and outer hashes live in the documentation commit to avoid self-reference.

For hardware, extract the separate archive with tar -xzpf, enter probes, and run sha256sum -c on hardware.sha256, payload.sha256 and, on the pinned host, runtime.sha256. Follow its README.md for physical observations. Record OS, machine identity, source and input hashes and retained traces. Neither a cross-build nor local replay supplies an absent physical execution.
