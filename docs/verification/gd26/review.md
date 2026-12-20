# Independent GD26 replay

Use the pinned /opt/fil/bin/filcc 0.687 installation at 36f07a2f8f8141b3488d7ca20a680fd629886eeb. Check the component hashes and detached package identities before execution. Use a new empty directory for each tarball and preserve permissions with tar -xzpf. Run the local source commands with unchanged project settings in the root of the extracted source. Set the translation revision to the implementation commit, even when reading this from a later documentation checkout.

~~~sh
make verify-filc-policy
make -j6 verify-bindgen-orders verify-bindgen-lifetime
build/tests/gd25_check prefix
build/tests/gd25_check lifetime
make -j6 verify-bindgen-vector verify-bindgen-lexer verify-bindgen-dynamic
build/tests/gd26_check lexer
make -j6 verify-bindgen-consumers verify-bindgen-route
build/tests/gd26_check route
make -j6 TRANSLATION_REV=1bed9a9f5aa2ba3f052477b1532bbc7466f32be1 verify-proofs
~~~

Builds use strict C23 with -Wall -Wextra -Werror. The [55 preprocessed units](units.sha256) are checked from the implementation root after building. The [full binding list](subjects.sha256) also requires the separate origin review files and is checked at the review root. The [predecessor envelopes](../../../verification/gd26-base.sha256) freeze the exact GD25 proof. The 330-byte lexer and 96-byte route candidates are generated separately and read independently. The checker replays the predecessor obligations, consumes the decoded transfers, tests the induction substitutions, checks the proposed join and rejects promotions. Its final B row must still be open. A zero exit is a successful replay of those claims. See [the proof limits](rules.md#trust-and-limits) and the [route ledger](route-ledger.tsv).

## Review containers

Use the following sequence in each freshly unpacked review26 directory. The historical pass creates directories and requires a fresh tree. The two newer passes are separate so that an initialization replay cannot stand in for a lexer or route proof.

~~~sh
sha256sum --quiet -c SHA256SUMS
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c build/final/repro-subjects.sha256
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
make -rR -f build/final/offline.mk offline-gd24
make -rR -f build/final/offline.mk offline-gd25
make -rR -f build/final/offline.mk offline-gd26
sha256sum --quiet -c SHA256SUMS
cd build/final
sha256sum --quiet -c detached-all.sha256
sha256sum --quiet -c ../../analysis/gd26-docs/raw.sha256
~~~

Expect 72 successful and 12 classified unsupported historical observations, followed by independent runs of GD25 and GD26. The last command in each offline task must complete. Historical refusal results are checked against their predicted status. The compact review keeps analysis/ORIGINAL_MODES and uses 440 or 550 for large files under build. Before replay, reconstruct each archive from its own extraction with this command run one directory above review26. Compare the complete result with the corresponding tarball using cmp.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review26 | gzip -n -1 >reconstructed.tar.gz
~~~

For the hardware package substitute probes for review26, verify hardware.sha256, payload.sha256 and runtime.sha256 inside probes and retain the stated physical-target classifications. The four detached package hashes and final replay checks are recorded in the documentation commit, outside the sealed payload.

## Separating the review evidence

Build supplemental tools only in a disposable copy of the original-mode review after the payload checks. The underlying T2 and spelling proofs are under their inherited [contracts](../gd24/rules.md). The older review transfers are reconstructed by the targets described in [GD25 replay](../gd25/review.md), using subjects26 in additional.mk. GD26 integrated the earlier scanner and consumer reasoning in gd26_scan.h, gd26_consumer.h and gd26_cuts.c. The three additional GD26 review programs are separate from the committed proof targets. They use the same strict Fil-C build rules.

~~~sh
make -rR -f build/final/bridge.mk bridge
make -rR -f build/final/directive.mk directive
make -rR -f build/final/frames.mk frames
sha256sum --quiet -c analysis/gd26-docs/directive.sha256
sha256sum --quiet -c analysis/gd26-docs/frames.sha256
~~~

The original helper sources, manifests, failed and corrected attempts, workflow exits, safety and release logs and solver exports are in build/final and analysis. frames_directive.h is directive.c with its main renamed for the checker's use. The [combined inventory](sealed26.list) corresponds to treeA, treeB and treeC under build/final. The [comparison](cmp-sealed26.log) records pairwise matches as a bit mask. Only 7 means equality across all three. The raw manifest retains three versions of each difference. The review does not assert bit-reproducibility of arbitrary host executables or qualify unsupported workflows.

## Detached checks from the validation checkout

The documentation follow-up supplies [four detached hashes](packages.sha256), [replay file hashes](review-replay.sha256) and [the run log inventory](workflows.sha256). From ~/src/memsafec-msc024-gd26-validation run the following.

~~~sh
sha256sum -c ../memsafec-msc024-bindgen-lexer-lifetime/docs/verification/gd26/packages.sha256
sha256sum -c ../memsafec-msc024-bindgen-lexer-lifetime/docs/verification/gd26/review-replay.sha256
~~~

The workflow manifest uses paths relative to analysis/logs in either extracted review. The historical [GD25 digests](previous.sha256) use the GD25 validation checkout as their root.
