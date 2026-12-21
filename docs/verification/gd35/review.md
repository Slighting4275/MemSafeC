# Local replay

Use the implementation commit `c75a3543b151a85014ed290836843cc743f1c27e`, whose direct parent is the GD34 documentation commit `a27786da81009a2f4d408fe04532ca73418eb2c8`. [Ancestry](ancestry.txt) includes the superseded trial, validated GD34 implementation and prior documentation. The previous branch stayed clean. [Implementation identities](implementation.sha256) exclude subsequent evidence. Use separate clean directories for concurrent builds.

Matt Pocock's diagnosing-bugs skill was read from `~/.codex/plugins/cache/mattpocock/mattpocock-skills/1.3.2/skills/engineering/diagnosing-bugs/SKILL.md`. Both package.json and the plugin manifest record 1.3.2. SHA-256 was `849198df88cdb65fd0d97236604c1fca7ff2f22d2f705f9724a800d0266b118d`. The repository instructions, glossary, ADR inventory, existing qualification, ownership, trust, premise and replay records were consulted. The local [driver and component manifest](runtime.sha256) includes the driver in the 17 files. Fil-C 0.687 reported revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb.

[Diagnostic identities](diagnostic.sha256) cover the original 64 files relative to the retained diagnostic directory. The red, audit and step variants and the separate witness were copied before testing. No interrupted follow-up was used as a result. Run red/probe inputs/min.h twice in that directory. The witness exits 74 with bindgen=1 and one missed pop. audit/probe inputs/min.h adds the 41-edge check. step/probe inputs/min.h exits 0. Removing the invocation or using the plain declaration loses the non-null cut. The new regression first failed on the uncorrected graph. Its witness follows automatic descriptors independently of the registration list. The status distinguishes missing state from bindgen failure.

## Build and inspect

From a clean implementation source root run the following. The full Make target invokes the historical chain. For a distribution use the explicit translation revision as in the next section.

~~~sh
/opt/fil/bin/filcc --version
sha256sum -c docs/verification/gd34/runtime.sha256
make -j6 verify-gd35
make verify-filc-policy
sha256sum -c verification/gd35/inputs.sha256
build/tests/gd35_derive >build/gd35/repeated.cert
build/tests/gd35_replay build/gd35/repeated.cert
build/tests/gd35_descriptors
build/tests/gd35_observe min
build/tests/gd35_regression
build/tests/gd35_observe >build/gd35/repeated.word 2>build/gd35/repeated.err
cmp build/gd35/repeated.word build/gd34/word.cert
cmp build/gd35/repeated.err build/gd34/word.cert.err
build/tests/gd34_replay build/gd35/repeated.word
build/tests/gd34_adjacent build/tests/gd34_replay
~~~

Run these negative checks separately. Their expected exits in order are 74, 74, 73 and 75. The last command deliberately refuses the general implication using abstract rivals. A successful ordinary proof replay establishes only the conditional statement in [proof.tsv](proof.tsv).

~~~sh
build/tests/gd35_control min
build/tests/gd35_control
build/tests/gd34_registered
build/tests/gd35_replay --demand
~~~

The six order targets use ABC, ACB, BAC, BCA, CAB and CBA. For example, run `build/tests/gd35_orders BAC` and compare both streams against the historical bytes. The diagnostic on partial.h is expected. Both observers are generated under build only. The staged GD34 code and historical inputs remain unmodified.

## Distribution and review

Use make dist in each of three clean implementation worktrees. Compare the three archives using cmp. For each new extraction use a private parent, umask 027, an empty directory, and tar -xzpf with --strip-components=1. Preserve the [legacy input contract](../../FILC_POLICY.md#legacy-rejection-inputs) in every build, including the separate rejection, coverage and saved-decision directories. Keep the Wine prefixes separate. Run these commands inside each extracted root.

~~~sh
export WINEPREFIX=$PWD/build/wine-isolated WINEDEBUG=-all
rev=c75a3543b151a85014ed290836843cc743f1c27e
make prepare-legacy-wine
make -j2 TRANSLATION_REV=$rev verify-proofs
make -j2 verify-invariants
make -j2 verify-semantics
make -j2 verify-backends
make -j2 verify-optimizations
make -j2 verify-coverage
make -j2 safety-test
make -j2 verify-vector-targets
timeout 300 make -j3 TRANSLATION_REV=$rev verify-cross-targets
make -j2 TRANSLATION_REV=$rev prepare-hardware-probes
build/tests/gd35_replay build/gd35/fold.cert
build/tests/gd34_replay build/gd35/word.cert
~~~

Each incremental review contains A, B and C and a source distribution. The shared historical reviews remain separate. In a fresh directory under a private parent, extract a review with tar -xzpf. Reconstruct it before replay, using the archive path as the comparison operand. A replay writes outside review35. Repeat separately for each archive. Use the same tar metadata with probes in place of review35 for the hardware kit. Check payload.sha256, hardware.sha256 and runtime.sha256 from probes. Historical probe commands concern only the corresponding retained images.

~~~sh
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review35
make -rR -j3 --output-sync=target -C review35 -f replay.mk all
~~~

Keep the sealed records separate from writable replay results. The runtime check on the exact host and each raw file identity remain additional premises. Raw syntax trees contain run-specific node labels. The local label comparison is supplementary and never replaces a raw digest.

## Supplemental local diagnostic

The two supplementary trees are independent copies of the generated observer files and the three GD35 headers or translation units used by the observer. They are retained beside the validation roots as output-check and output-trial. They are excluded from the candidate. Set E to the local evidence root. From an implementation root after verify-gd35 run the following, keeping the source root as the working directory for each invocation. The checksums apply to the retained binaries before relinking. To rebuild into a fresh copy use the final three commands with H pointing to the copied diagnostic and the appropriate source files.

~~~sh
(cd "$E/output-check" && sha256sum -c SHA256SUMS)
(cd "$E/output-trial" && sha256sum -c SHA256SUMS)
"$E/output-check/output" min
"$E/output-trial/output" min
H=$(mktemp -d)
cp "$E/output-check/"{*.h,*.inc,observe.c,run.mk} "$H/"
make -rR -f "$H/run.mk" H="$H" "$H/output"
"$H/output" min
~~~

The absence witness returns 76 and the trial returns 0. Compare each stdout to the [retained minimal word](diagnostic-runs.sha256) at review35/analysis/min-new.cert. An invocation from the evidence parent returned 1 on the missing relative header and was excluded. The trial uses the same commands with output-trial in the copy step.
