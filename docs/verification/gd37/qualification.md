# GD37 follow-up · Qualification inputs and replay tools

The [original validation record](validation.md) describes the historical three-build campaign. The checks below reproduce particular results and guard the order of subsequent runs. Use the default build directory on the qualified Fil-C host. Keep simultaneous campaigns in separate source trees. Start with a fresh build when checking generation from scratch.

## Public checks

~~~sh
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
make -j6 verify-filc-policy verify-gd37-preflight verify-gd37-tools
make -j6 verify-gd37
~~~

The [Make rules](../../../verification/gd37/qualification.mk) run the existing lifetime and width producers before checking the 294 generated subjects. The lifetime run includes simulation and primitive generation. The preflight also requires GD21 write preservation and [the lexical check](retro.md). The tool audit checks compilation and linkage dependencies using the GD36 audit. Run the historical decision comparison separately with `make verify-historical-decisions IDENTITY_BASELINE="$baseline"` and the correct baseline executable. Do not start another Make invocation writing the same fixtures during these commands.

## Restricted input comparison

The full comparison additionally needs retained GD29 evidence and the two historical subject directories. Keep those outside Git. Set environment variables without putting private names in a public transcript.

| Variable | Required input |
| --- | --- |
| `GD37_CORPORA` | Directory containing `alias8` and `corpus12`. May be omitted when both are already staged under `build/final`. |
| `GD29_REVIEW` | Review root with the original analysis, A and history directories |
| `GD29_SOURCE` | Path to the retained GD29 source archive **relative to the checkout root**, as required by the historical private reader |

~~~sh
make -j6 verify-gd37-qualified-inputs
~~~

This target depends on `verify-gd37-preflight`, `verify-gd37-solver` and `verify-gd30-private`. Run the other public checks separately. The latter uses the existing `verify-write-preservation` dependency. Run it once per independent valid review root. No positive comparison gets credit for a missing file. If running negative private controls, first obtain the successful positive comparison in that same build. Keep the original inputs untouched. Avoid dry-run command logs with private variables set.

The historical subject manifest has identity `5a3141fd238546d45012a08cd559486603b8f33763b7070a2df02a0d9d2c97e6`. The manifest reader derives the four ordered lists of 921, 512, 920 and 919 entries. They overlap. The two retained corpora supply 576 and 512 files. With the 294 generated and 51 tracked inputs they account for 1,433 distinct subjects. Existing staged files are preserved. Any hash mismatch blocks exports. The [original reference](../gd35/solver.sha256) checks each export and its diagnostics separately, even when the internal solver exits successfully.

## Local evidence tools

Build with `make -j6 gd37-qualification-tools`. The programs are under `build/tests`. The [source directory](../../../verification/gd37/qualification) contains portable copies or adaptations of the historical [helper inventory](helpers.sha256). The original digests describe the archived versions. An adapted helper has its own identity. Use trusted local inputs and new output paths. Never commit invocation plans, raw address dumps or private logs.

| Program | Use |
| --- | --- |
| `gd37_run` | Read trusted tab-separated log path and space-delimited command pairs on stdin. It executes programs directly, exclusively creates logs and writes per-command statuses. Treat the plan and status as sensitive. |
| `gd37_compare_plan` | From the original campaign root, check the eight plan/status pairs and log existence in the GD37 layout. The two private command families are redacted. Check any other command text before sharing. |
| `gd37_inspect` | From an extracted build pass the nine-row gate status file and a fresh output directory. Apply the reporter's omission checks to saved logs. This is offline review of existing executions. |
| `gd37_triples` | Pass a label and three roots. Supply one relative file per line on stdin. Bits 1, 2 and 4 compare AB, BC and CA. Read the matching counts in the total row. A successful read permits differences. |
| `gd37_audit35` | Classify differing files from the historical gd35 comparison format. With an exclusion file, the fuzz mode checks totals, stage counts and excluded name/target pairs. Use `verify-saved-decisions` for the separate decision check. The counter alone cannot validate individual PASS identities or exclusion-to-stage mapping. |
| `gd37_labels` | Run beside the fixed gd33 raw syntax reference with A, B and C dumps as arguments. Check a bijection for the historical address spelling, including the non-label bytes. |
| `gd37_publication_pair` | Run in a disposable source tree with the original `build/final/publish/safec23` already built. This runs the GD37 local forced-relink stress test. |
| `gd37_publication` | Use only via the [explicit host check](publication.md). |
| `gd37_subjects`, `gd37_solver` | Use the Make prerequisites above to ensure the corpus has been generated and verified. |

## Reconstruct the historical review packages

The [archive recipes](../../../verification/gd37/qualification/archive) target the preserved GD37 layout at `5b1e11724e1588bbeb0b3fb1925237d18f605645`. They do not package the follow-up under that historical identity. Use fresh scratch directories on the same qualified host and retain the original modes. Set `recipes` to the absolute path of this archive directory. Use the original local A, B and C builds and the trusted `package.list`, `source-files.sha256` and `implementation.sha256` in the staging root. Prepare `review-stage/review37` with the original analysis directory, README, orders.mk and replay.mk. The two Makefiles in the archive directory match those originals.

~~~sh
umask 027
make -rR -j3 -f "$recipes/review.mk" stage-A stage-B stage-C
make -rR -j2 -f "$recipes/pack.mk" check-primary check-compact
sha256sum primary.tar.gz compact.tar.gz
~~~

Each build supplies its own `gd36_check --inputs` inventory. Staging takes the union with the package list and rechecks the result after extraction. The primary and compact checks repack and compare bytes, then replay in separate writable copies. For hardware reconstruction, run `make -rR -f "$recipes/seal.mk" rebuild` in a fresh copy of the hardware root containing the historical `build/final/probes` tree and `inherited/hardware.sha256`. Compare all three identities with the [original packages](packages.sha256). Hardware package reconstruction cannot establish physical platform results.

The supplementary recipes for preprocessing, relinks, probes and comparisons retain their historical input layouts. Use disposable trees for them. For `compare.mk` set `TOOLS` to the absolute directory of the follow-up executables and supply the original comparison lists, manifests, resume directory and reference dump. Its subject generation targets expect a copy of `additional.mk` beside A, B and C. The fixed denominator of 170 concerns only its original archive comparison.
