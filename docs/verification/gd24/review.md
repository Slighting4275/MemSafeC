# Independent GD24 replay

The exact implementation is ce79946f22365500de5aea3a9b9b884255e42298. Use an empty, permission-preserving extraction of the source distribution for each build. The qualification host uses Linux x86-64, GNU Make, QEMU, Wine and /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. Use the checked flags and runtime from this tree. Keep the original 300-second cross-target limit.

~~~sh
make verify-filc-policy
make -j6 verify-production-component
make -j6 verify-t2-incoming-edges verify-t2-caller-applicability verify-component-composition verify-pp-text
make -j6 TRANSLATION_REV=ce79946f22365500de5aea3a9b9b884255e42298 verify-proofs
cmp build/gd20/common/intern.i build/obj-release/common/intern.i
build/tests/gd23_check build/tests/gd23.cert
build/tests/gd24_check keep
build/tests/gd24_check grow
build/tests/gd24_check callers
build/tests/gd24_check join
sha256sum build/tests/gd24*.cert build/tests/gd23.cert
~~~

The targets establish prerequisites in the same root. Each edge has its own witness. The join imports both certificates, reruns the original T2 proof, checks the outcome and consumer substitutions, and replays the spelling theorem and refusal tests. Check the resulting TSV files in build/gd24 against the [records](join.tsv). Both components must report Class 5. The residual mask is 7. A missing file, unsupported syntax, failed identity or inference check, interrupted process or resource limit gives no qualification. Run [the original GD23 checks](../gd23/review.md) against the original tree for a separate historical comparison.

## Additional review material

The review trees include build/final. For an independent rebuild, copy only additional.mk, spans.mk, span_review.c, origin_review.h, callers.mk, caller_review.c, spelling.mk, spelling.c, origin_base.h, route.mk, route_make.c, route_check.c, stable.mk, spelling_base.h, stable_make.c and stable_check.c from there to build/final in the disposable source extraction. Check the entry point renames and regenerate.

~~~sh
sed 's/^int gd23_origin_main(void)/int main(void)/' build/final/origin_base.h | cmp - verification/gd23_origin.c
make -f build/final/additional.mk subjects24
make -f build/final/spans.mk span-review
make -f build/final/callers.mk caller-review
make -f build/final/spelling.mk spelling-review
sed 's/^int spelling_parent(void)/int main(void)/' build/final/spelling_base.h | cmp - build/final/spelling.c
make -f build/final/route.mk route
build/final/route_check build/final/route.cert
make -f build/final/stable.mk stable
build/final/stable_check build/final/stable.cert
~~~

The identifier and stringification proofs are supplemental. Their sources and certificates are in both review packages, outside the implementation distribution. Compare the [certificate hashes](certificates.sha256), [subjects](repro-subjects.sha256) and [three-way comparison](reproduction.tsv). TOTAL rows show group, count, A=B, B=C, C=A and three-way equality. The 738, 762, 783, 805 and 833 inventories are nested. Host executable variation remains unexplained. Preserve [all detached instances](detached-all.sha256) including the [new and supplemental tools](raw.sha256) when repeating the comparison.

## Sealed packages

Check the four outer hashes in packages.sha256 from the final documentation in the validation checkout. Extract each review separately with tar -xzpf. Before creating any new files inside review24, reconstruct the package from its parent directory and compare rebuilt.tar.gz byte for byte with the corresponding archive.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review24 | gzip -n -1 > rebuilt.tar.gz
cd review24
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c build/final/repro-subjects.sha256
make -f build/final/offline.mk offline-gd24
sha256sum --quiet -c SHA256SUMS
cd build/final
sha256sum --quiet -c detached-all.sha256
~~~

Compact retains analysis/ORIGINAL_MODES for comparison with original MODES. Require 72 successful sealed outcomes and 12 expected unsupported outcomes in each workflow, plus independent mathematical and production replay. Start each replay from a fresh extraction. The root represents the validated implementation. Analysis contains the original campaign material, final validation and legacy logs and pre-seal documentation. Final archive hashes and post-seal logs are recorded separately to avoid self-reference.

For hardware, extract preserving permissions, enter probes and verify hardware.sha256 and payload.sha256. On the pinned host also verify runtime.sha256. Follow README.md and retain exact machine, OS, binary hash, command, raw output and status for each physical run. Independent local replay leaves external review and physical evidence requirements open.
