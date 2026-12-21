# Local reproduction and trust boundary

Use the exact detached implementation b7f2a967346ac194302de4a9b7b7b739ac591abc. Its directories in ~/src are memsafec-msc024-gd34-validation-final, memsafec-msc024-gd34-test-final, memsafec-msc024-gd34-legacy-final and memsafec-msc024-gd34-aliases-final. Keep validation outputs local. The restricted evidence and earlier artifacts are separate inputs. [Historical procedure](../gd33/review.md) applies to historical packages. Never overwrite a prepared tree during reproduction.

## Source replay

From a clean local implementation worktree run these ordinary commands separately. The Make target builds every new executable with the pinned driver, compiles the mutation subjects separately from production and compares the native and serialized runs. Only the prebuilt standalone checks below omit the full historical Make prerequisites.

~~~sh
/opt/fil/bin/filcc --version
sha256sum -c docs/verification/gd33/runtime.sha256
make verify-filc-policy
make -j6 verify-gd34
sha256sum -c verification/gd34/inputs.sha256
build/tests/gd34_derive >build/gd34/native-again.cert 2>build/gd34/native-again.err
cmp build/gd34/native-again.cert build/gd33/word.cert
cmp build/gd34/native-again.err build/gd33/word.cert.err
build/tests/gd34_replay build/gd34/native-again.cert
build/tests/gd34_replay docs/verification/gd33/word.cert
build/tests/gd34_adjacent build/tests/gd34_replay
build/tests/gd34_repro build/tests/gd34_replay verification/gd34/early.cert
build/tests/gd34_regression build/tests/gd34_derive build/tests/gd34_copy
build/tests/gd34_regression build/tests/gd34_derive build/tests/gd34_registered
build/tests/gd34_regression build/tests/gd34_derive build/tests/gd34_cleanup
build/tests/gd34_prefix
~~~

A normal run emits the expected SC0029 diagnostic for the unsuccessful header. Replay returns 1 for the early certificate when supplied directly. The repro driver expects that exit and therefore returns 0. The observer mutants must return 73. Successful controls alone cannot satisfy the driver. The extra prefix program directly calls the included uninstrumented pp.c functions using constructed caller states, a 16-token prefix, six symbol histories and a second set of partial, empty, repeated and stringified calls. Its output columns are call, initial key count, preexisting widget flag, final buckets, result, length and emitted suffix. The displayed TSV uses `<empty>` for an empty final field. Raw files in each archive preserve the terminal tab. It checks the untouched prefix. It is a lower-level test and makes no claim that every constructed heap is reachable through bindgen.

## Exact diagnostic bases

Matt Pocock's diagnosing-bugs 1.3.2 was read from ~/.codex/plugins/cache/mattpocock/mattpocock-skills/1.3.2/skills/engineering/diagnosing-bugs/SKILL.md. SHA-256 is 849198df88cdb65fd0d97236604c1fca7ff2f22d2f705f9724a800d0266b118d. The root repository AGENTS.md, user instructions, glossary and ADR inventory were checked first. The six ADRs concern other compiler features.

The retained branch verification/msc024-bindgen-heap-refinement at ~/src/memsafec-msc024-bindgen-heap-refinement was clean. Its parent chain is 5e95b077c2236291228f60caff1bf8eeee59a0c1 → e3e5ae8f7f26f32e526b439f5d242b3c569b760a → 829eb5f5e1b16662b73569ed276684bd7275e108. The last change contains README, CHANGELOG, specification and GD33 records only. The detached baseline under ~/src/memsafec-msc024-gd34-base and new branch verification/msc024-bindgen-token-lifetime at ~/src/memsafec-msc024-bindgen-token-lifetime both started at that documentation commit.

Under ~/src/memsafec-msc024-gd33-diagnosis, diagnose-gd33/diagnosis.md and owners/README.md identify that same base. [Diagnostic identities](diagnostics.sha256) include the red tests and candidate files. The first two relative build/tests entries refer to the detached baseline. The next two GD34 binaries were preserved in ~/gd34-local/ab before the C integration. The original relative word path denotes the baseline. The saved [negative results](base-red.log) and [matrix](matrix.status) refer to these standalone instances.

~~~sh
cd ~/src/memsafec-msc024-gd34-base
D=$HOME/src/memsafec-msc024-gd33-diagnosis
git apply --check "$D/diagnose-gd33/gd33-replay.patch" "$D/owners/owners.patch"
"$D/diagnose-gd33/repro" build/tests/gd33_replay "$D/diagnose-gd33/early.cert"
"$D/diagnose-gd33/adjacent" build/tests/gd33_replay
"$D/owners/regression" build/tests/gd33_derive "$D/owners/changed"
"$D/diagnose-gd33/probe/inspect" build/gd33/word.cert
~~~

The first three driver runs after the patch check intentionally return 1. The last reports Good with empty or disjoint inputs, Escape for the interior, Retire for absent authority and Stale for the wrong event at F6 and F10. The original point test supplies a whole token from the initialized prefix. The new countermodel supplies a strict interior byte.

The checker and observer sources were copied from GD33 into verification/gd34. Both patches were applied with git apply -p3 --directory=verification/gd34. The patched checker and three observer files matched the retained candidates before further edits. A changed only replay.c. B changed derive.c, extract.c and events.h. The additions for C share the checker entry point and observer insertion sites with A and B. The earlier registration still runs first. Union validation follows the compacting store, before scheduling, and the cache loop now checks each concrete drop inside its original loop. Only the surrounding context of the supplied copy mutation changed. The two new streams do not overwrite any GD33 binding.

| Configuration | Adjacent swaps rejected | Post-union clone | Valid certificate |
|---|---|---|---|
| Baseline | 0/17 | accepted | identical |
| A | 17/17 | accepted | identical |
| B | 0/17 | rejected | identical |
| A+B | 17/17 | rejected | identical |
| Integrated | 17/17 | rejected | identical |

The integrated checker checks the specific observation position error on every adjacent swap and a combined wrong-origin and early-schedule mutation. [Boundary results](swaps.txt) are in crossing order. These tests bypass the Make digest check to isolate semantics. The old checker accepts the isolated chronology change while the patched one rejects it at observation 5, expected after 40 events, found after 41. The [separate historical files](faults.status) cover changed occurrence, stale generation, erased prefix and premature free. The historical clone bytes match the good certificate. No certificate-only test can distinguish those two histories.

## Isolated order and registered-owner cross-check

The separate [supplement](supplement.sha256) lives in ~/gd34-local/final/extra-matrix. The retained GD33 initializer supplement was differenced against the unmodified baseline subject and driver. Its exact ordering changes were applied without fuzz to B. For each order the baseline and B observation bytes and errors were compared to GD33, then both standalone checkers consumed each output. All 24 outputs matched the per-case record. A further copy of B reuses the first of two separately registered nodes with equal name and tail, synchronously recording that substitution on stderr. B emitted the original certificate, which A accepted. The same replacement in the final subject exited 73 with "wrong union constructor" before scheduling. The auxiliary C observer changes are kept locally, outside the implementation.

~~~sh
cd ~/src/memsafec-msc024-gd34-base
export E=$HOME/gd34-local/final
export H=$E/extra-matrix
make -rR -j3 -f "$H/add.mk" all-orders
"$H/registered/run" >"$H/repeat.cert" 2>"$H/repeat.err"
cmp "$H/repeat.cert" build/gd33/word.cert
cmp "$H/repeat.err" "$H/reg.err"
"$E/../ab/gd34_replay" "$H/repeat.cert"
~~~

## Reproduce an extracted build and the retained packages

For each new extraction use an empty directory under a private parent and tar -xzpf. The source archive contains a top-level directory. From the extracted source root set a separate WINEPREFIX and use the exact revision as a **command-line** Make variable. The legacy tests use the prepared local fixtures. These commands require the existing local Fil-C, Wine, QEMU and sandbox setup.

~~~sh
export WINEPREFIX=$PWD/build/wine-isolated WINEDEBUG=-all
rev=b7f2a967346ac194302de4a9b7b7b739ac591abc
make prepare-legacy-wine
make -j2 TRANSLATION_REV=$rev verify-proofs
make -j2 verify-invariants
make -j2 verify-semantics
make -j2 verify-backends
make -j2 verify-optimizations
make -j2 verify-coverage
make -j2 safety-test
timeout 300 make -j3 TRANSLATION_REV=$rev verify-cross-targets
make -j2 verify-vector-targets
make -j2 TRANSLATION_REV=$rev prepare-hardware-probes
build/tests/gd34_replay build/gd34/word.cert
~~~

Verify packages from ~/gd34-local/final. The retained check-primary and check-compact folders already contain independent extractions. To repeat in new directories, place each beside those folders with the same nesting. The archive recipe writes its observations to the parent directory. The supplemental order targets are retained beside the archives.

~~~sh
cd ~/gd34-local/final
W=$HOME/src/memsafec-msc024-bindgen-token-lifetime
sha256sum -c "$W/docs/verification/gd34/packages.sha256"
mkdir -m 700 repeat-primary
tar -xzpf primary.tar.gz -C repeat-primary
make -rR -j3 --output-sync=target -C repeat-primary/review34 -f replay.mk all
make -rR -j2 -C repeat-primary/review34 -f ../../order-review.mk run
cd extended
sha256sum --quiet -c "$W/docs/verification/gd34/raw.sha256"
../triples gd34 A B C <../extended.list | cmp - ../extended.tsv
~~~

Repeat the extraction and two make commands with compact in place of primary. For a byte comparison before replay, run the following from the directory containing the extracted review34 folder. The same tar settings were used for both packages.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review34
cmp rebuilt.tar.gz ../primary.tar.gz
~~~

For GD32 use a private enclosing directory with umask 027 for the replay itself, preserving modes on extraction. In each review32 use make -rR -j3 --output-sync=target -f replay.mk replay, redirecting both streams to ../replay.log, then analysis/replay-count 6 with that log on standard input. For incremental review33 use its own replay.mk and analysis/replay-count 1. Keep inventories separate. For hardware use the README in probes and check the three manifests there. Hardware cross-builds alone cannot discharge physical requirements.

The [diagnostic rerun identities](rerun.sha256) include the unmodified candidate subjects and the private reporting observer in build/point under the branch checkout. Its extra prints expose lengths, logical allocation numbers and token spellings on the two public test headers. Run it from the prepared validation directory. It is a diagnostic build. The final integrated build executes the range and counterexample tests without the extra reporting.

~~~sh
cd ~/src/memsafec-msc024-gd34-validation-final
W=$HOME/src/memsafec-msc024-bindgen-token-lifetime
"$W/build/point/observer" >build/gd34/repeat-point.cert 2>build/gd34/repeat-point.log
cmp build/gd34/repeat-point.cert build/gd33/word.cert
cmp build/gd34/repeat-point.log "$W/docs/verification/gd34/retained.txt"
~~~

For historic source identities run sha256sum -c with the absolute path of the **documentation checkout's** docs/verification/gd33/production.sha256 from the GD33 implementation worktree. That implementation predates its documentation.

The committed path lists diagnostics.sha256, rerun.sha256 and sources.sha256 start at the home directory. Run sha256sum -c from there. Logged commands in the documentation abbreviate the local home directory with a tilde. Hashes in logs.sha256 cover the original private logs. No path substitution was made inside the raw inputs.
