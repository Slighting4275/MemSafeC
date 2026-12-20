# Independent GD25 replay

The implementation is c947dfbddde9114cf1d10102324f758ef8db03fc. The two review archives have a single review25 directory. The implementation source archive has one top directory. Use separate empty directories, preserve permissions with tar -xzpf and check detached hashes before running any bundled tool. Use the pinned host and ordinary local services described in [the foundations](rules.md). All compilation uses /opt/fil/bin/filcc 0.687 at 36f07a2f8f8141b3488d7ca20a680fd629886eeb, strict C23, -Wall -Wextra -Werror. Retain the project's flags and instrumentation. No installation is required on the qualification host.

## From an extracted implementation source root

~~~sh
make verify-filc-policy
make -j6 verify-production-component verify-t2-incoming-edges verify-t2-caller-applicability verify-component-composition verify-pp-text
make -j6 verify-bindgen-orders
build/tests/gd25_check prefix
make -j6 verify-bindgen-lifetime verify-bindgen-route
build/tests/gd25_check lifetime
sha256sum -c verification/gd25-base.sha256
make -j6 TRANSLATION_REV=c947dfbddde9114cf1d10102324f758ef8db03fc verify-proofs
~~~

The producer is gd25_generate. The checker recomputes the prior induction, imports the actual two GD24 edges, verifies the historical transport, reconstructs the source rules and reads the proposed proof bytes. It never invokes the producer. Files in build/gd25 have the results. A zero checker exit means the exact claim including the open flags was accepted. Look at the final rows for qualification. The GD24 command-line witnesses and the GD25 regression cases are finite observations only.

## From a freshly extracted review25 root

~~~sh
sha256sum --quiet -c SHA256SUMS
sha256sum --quiet -c build/final/runtime.sha256
sha256sum --quiet -c build/final/repro-subjects.sha256
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
make -rR -f build/final/offline.mk offline-gd24
make -rR -f build/final/offline.mk offline-gd25
sha256sum --quiet -c SHA256SUMS
cd build/final
sha256sum --quiet -c detached-all.sha256
sha256sum --quiet -c ../../analysis/gd25-docs/raw.sha256
~~~

Use a new unpacking each time. The historical target creates scratch directories and expects 72 zero results and 12 classified status-2 observations across the three builds. The independent GD25 target checks the source bindings and frozen proofs, regenerates both proposals, replays the prefix separately, checks the lifetime report, reruns the regression witnesses and repeats the supplemental consumer and lexer substitutions. The compact copy also carries analysis/ORIGINAL_MODES. Its large nonexecutables and executables use modes 440 and 550 respectively in build. The original tree retains original file modes. For byte reconstruction before replay, run the following in the directory containing only the newly unpacked review25 tree and choose a new output path.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review25 | gzip -n -1 >rebuilt.tar.gz
~~~

Compare the resulting archive to the matching detached identity. The same recipe with probes as input reconstructs the hardware archive. Check payload.sha256, hardware.sha256 and runtime.sha256 from probes. Use the packaged target instructions for physical evidence.

## Supplemental source and logs

The GD24 identifier and stringification review programs and GD25 consume and scan are separate review-only derivations. Build them in a disposable copy of the corresponding extraction with its build/final inputs, after verify-proofs. They use ordinary Make orchestration and Fil-C compilation. The checked-in GD25 targets do not depend on them.

~~~sh
make -rR -f build/final/additional.mk subjects25
make -rR -f build/final/spans.mk span-review
make -rR -f build/final/callers.mk caller-review
make -rR -f build/final/spelling.mk spelling-review
make -rR -f build/final/route.mk route
make -rR -f build/final/stable.mk stable
make -rR -f build/final/consume.mk consume
make -rR -f build/final/scan.mk scan
~~~

Review sources bind import25.h to verification/gd25_check.c by renaming its main to checked_route_main. The second translation unit cut25.c reuses the GD18 subject grammar. See [orders.tsv](orders.tsv), [lifetime.tsv](lifetime.tsv), [consume.tsv](consume.tsv) and [scan.tsv](scan.tsv). The compiler outputs in the latter two comparisons can differ. The checked inputs and textual conclusions agree. The original file lists are in build/final with raw snapshots in treeA, treeB and treeC. scan25.list is compared separately in the three live build directories. The comparison mask 7 means three equal file pairs. No path, section, time or object bytes have been normalized for comparison.

See analysis/logs for final workflows, retries and legacy logs, analysis/baseline for the GD24 rerun, analysis/dev for the frozen route and development history and analysis/gd25-docs for the qualification record before sealing. Packaging and extraction results necessarily follow sealing and are recorded separately in the documentation revision. Legacy classifications and hardware status remain independent of offline replay.

The detached package and replay files are relative to the validation checkout. Check them from that root, using the documentation checkout as the manifest source.

~~~sh
sha256sum -c ../memsafec-msc024-bindgen-route/docs/verification/gd25/packages.sha256
sha256sum -c ../memsafec-msc024-bindgen-route/docs/verification/gd25/review-replay.sha256
~~~
