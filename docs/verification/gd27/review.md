# Independent GD27 replay

Use the source distribution for implementation 499a073b6fdb3d4c68479a9d67d2fd2d53ac7017. Check the distribution against packages.sha256 in the documentation checkout. Extract in a fresh directory with tar -xzpf and keep its permissions. The compiler is /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. Verify runtime.sha256 against the installation. Preserve the declarative build configuration and C23, Wall, Wextra and Werror settings.

~~~sh
make verify-filc-policy
make -j6 verify-bindgen-orders verify-bindgen-lifetime
build/tests/gd25_check prefix
build/tests/gd25_check lifetime
make -j6 verify-gd26
build/tests/gd26_check lexer
build/tests/gd26_check route
make -j6 verify-gd27 verify-bindgen-route
sha256sum --quiet -c verification/gd27-production.sha256
build/tests/gd27_generate >build/proposed.cert
cmp build/proposed.cert build/tests/gd27_child.cert
build/tests/gd27_check >build/independent.tsv
cmp build/independent.tsv build/gd27/child.tsv
make -j6 TRANSLATION_REV=499a073b6fdb3d4c68479a9d67d2fd2d53ac7017 verify-proofs
~~~

The checker reads the actual 177-byte proposal and verified predecessors. The child, processing and final targets use a common checker, so invoking several targets does not create several independent theorems. The cache target runs ten production regressions. A successful checker still reports B and C open. Verify [certificate hashes](certificates.sha256) relative to the built tree. The complete [subject inventory](subjects.sha256) requires the review additions.

## Review archives

Extract original and compact separately in new directories. Before executing anything in either review, reconstruct it from one directory above review27 and compare complete bytes with that archive.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review27 | gzip -n -1 >reconstructed.tar.gz
~~~

Run the following in each fresh review27 root. Historical checks create working directories. Use one fresh extraction per replay. The compact copy stores the earlier modes in analysis/ORIGINAL_MODES. It uses 440 or 550 for large build files.

~~~sh
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c build/final/repro-subjects.sha256
make -rR -f build/final/offline.mk offline-gd24
make -rR -f build/final/offline.mk offline-gd25
make -rR -f build/final/offline.mk offline-gd26
make -rR -f build/final/offline.mk offline-gd27
sha256sum --quiet -c SHA256SUMS
cd build/final
sha256sum --quiet -c detached-all.sha256
sha256sum --quiet -c ../../analysis/gd27-docs/raw.sha256
~~~

The historical result has 72 accepted outcomes and 12 expected unsupported outcomes. GD25, GD26 and GD27 have separate comparisons. Rebuild review-only programs in a disposable original-mode copy after checking integrity. Earlier supplementary instructions are in the GD26 report. The GD26 checker driver name guard changes two source bindings. The adjusted manifest is under analysis/gd26-docs. Production units and the predecessor certificate identities remain unchanged.

~~~sh
make -rR -f build/final/nested.mk nested
make -rR -f build/final/pointers.mk pointers
make -rR -f build/final/process.mk process
make -rR -f build/final/payload.mk payload
make -rR -f build/final/frontier.mk frontier
make -rR -f build/final/paste.mk paste
sha256sum --quiet -c analysis/gd27-docs/subjects.sha256
~~~

The six supplementary replays cover the variadic family, pointer operands, processing control, definition and parser extents, scan bounds and temporary paste effects respectively. See rules.md for their premises. Review-only sources are in build/final. The final cumulative inventory is final27.list and cmp-final27.log. A mask of seven denotes byte equality between all three builds. Earlier comparison files preserve intermediate inventories. Raw differences are covered by raw.sha256, relative to the review's build/final directory. No normalization is required.

## Hardware and detached checks

Reconstruct the hardware tar in the same way with probes in place of review27. Verify payload.sha256, hardware.sha256 and runtime.sha256 from the extracted probes directory. Use the included hardware instructions for actual physical runs. Simulation and cross-builds do not change those requirements.

From the validation checkout under ~/src/memsafec-msc024-gd27-validation verify packages.sha256 and review-replay.sha256 supplied in the GD27 documentation commit. The previous.sha256 paths are relative to the preserved GD26 validation checkout. Verify workflows.sha256 from analysis/logs in each review. The external seals, archive replay hashes and final report are in the documentation follow-up. They are outside their own payloads.
