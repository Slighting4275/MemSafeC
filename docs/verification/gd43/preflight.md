# U · Replaying GD43 locally

Use a clean **fc65944f94096c374bd1024355610f97a14a6432** or a verified extraction. All paths below start at its root. Keep these instructions and hashes in a separate directory D from the documentation commit. Keep fresh absolute log prefix L and private temporary directory under an owner-only evidence root on this filesystem. Read [storage policy](../../STORAGE.md) first. Independently verify Btrfs health, pressure, scratch identity and current headroom. Use a verified existing guard G for bootstrap. Never reuse a log path.

~~~sh
export MEMSAFEC_RESERVE_GIB=66
export QEMU_LOG=guest_errors
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
sha256sum --quiet -c "$D/implementation.sha256"
"$G" 2 "$L.storage" make -f verification/storage.mk verify-storage-guard
"$G" 1 "$L.policy" make verify-filc-policy
"$G" 2 "$L.deps" make -j6 verify-gd37-tools verify-gd43-dependencies
"$G" 5 "$L.incremental" make -j6 verify-gd43-incremental
"$G" 5 "$L.focus" make -j6 verify-gd43
sha256sum --quiet -c "$D/incremental.sha256"
~~~

Use the default build layout. The incremental target creates an independent trial, checks the first 45 historical entries verbatim, requires 48 decisions, touches source and verifier prerequisites and regenerates missing certificates, live inputs and observed includes. It renames only a completed trial. Inspect and retain a stopped trial independently. The ordinary target includes GD42 and its earlier prerequisites. A dependent campaign must be idle before editing inputs. The incremental run is separate from the clean focused run.

## Independent demand and control commands

~~~sh
"$G" 1 "$L.derive" --capture build/tests/gd43_derive
cmp "$L.derive.stdout" build/gd43/pending.cert
"$G" 1 "$L.origins" build/tests/gd43_check "$L.derive.stdout" --origins
"$G" 1 "$L.flow" build/tests/gd43_check "$L.derive.stdout" --direct
"$G" 1 "$L.induction" build/tests/gd43_check "$L.derive.stdout" --inductive
"$G" 1 "$L.mixed" build/tests/gd43_check "$L.derive.stdout" --restricted
"$G" 1 "$L.rename" --capture build/tests/gd43_derive --rename
"$G" 1 "$L.other" --capture build/tests/gd43_check "$L.rename.stdout"
cmp "$L.other.stdout" build/gd43/status.tsv
"$G" 1 "$L.regression" build/tests/gd43_regress
"$G" 1 "$L.marker" build/tests/gd41_receipts --markers
"$G" 1 "$L.observer" --capture build/tests/gd43_observe
cmp "$L.observer.stdout" verification/gd43/expected.tsv
"$G" 1 "$L.services" --capture build/tests/gd37_check --services build/gd37/argument.cert
cmp "$L.services.stdout" docs/verification/gd42/services.tsv
"$G" 1 "$L.original" --capture build/tests/gd43_check "$L.derive.stdout" --original
~~~

The last command must return **86**, empty stdout and exactly this stderr line with two tabs and a final LF.

~~~text
GD43 unresolved	03a	425 origins 63, outstanding facts 1276
~~~

The deficit decodes to bytes 4, meaning 8, hide chain 16, permission budget 32, reverse roots 64, current slot 128 and tagged loan 1024. It is a set of fact types, not a count of independent missing premises. An expected refusal leaves a guard inspection record. Keep the transcript. The historical GD42 demand is different and also returns 86. See [controls](review.md) and [historical standalone procedures](../gd42/preflight.md). Keep every earlier input including the service inventory, source manifest and GD41 and GD42 certificates and executables. Regenerate nothing in place in a sealed layout.

## Full campaign admission

The original focused work stopped at this preflight. The [later campaign](qualification/report.md) used the same object and thresholds. Use the [complete reproduction sequence](qualification/reproduction.md) and preserve [both storage records](qualification/storage.md).

First obtain fresh independent approval from the existing guard for the **whole** forecast, then every phase. The following is a preflight only.

~~~sh
"$G" 28 "$L.campaign" /usr/bin/true
~~~

A refusal blocks the campaign. Never lower the reserve, forecast or existing timeout. At adequate capacity use [GD41's exact receipt procedure](../gd41/preflight.md) and [GD42's current preflight](../gd42/preflight.md) with this implementation and distribution. Revalidate clean detached A, separately materialized permission-preserving B and C, device/inode separation and the entire new source, mode and implementation manifests. Use separate mutable layouts and sequential execution. Require the six GD43 markers, 101 semantic controls and eight protocol controls in addition to the original markers. Restore policy and private GD37 corpora, eight negative ABI inputs, both prerequisite corpora, 294 comparison inputs, GD30 private chain, 1,433 solver subjects, exports and diagnostics before a comparison. Do not mark a layout ready on a missing file. Use historical affinity, pacing and guest_errors, unique immutable attempts and the original 300-second gate timeout. Never infer a gate from a side effect. A stopped command needs independent prerequisite inspection and a complete fresh attempt.

Run the nine numbered commands via gd41_attempt and gd41_audit, the separate safety-validation and VERIFY_CROSS=1 release-validation workflows, prepare-hardware-probes and all legacy plans. Extend the restored layouts to include all new readers, certificates, decisions and source dependencies before the six primary/compact replays. Preserve previous 279 reviewed paths per build, 165 standalone inputs per subject, raw syntax units, preprocessor label checks and all 21 hardware comparisons. Recheck the original revision after any future executable corrections. No release, tag or external operations are part of this procedure.

## Rebuilding the review inventory

Use LC_ALL=C. Take column three from each historical GD42 review.tsv and extended.tsv excluding the final TOTAL row. Require the original sorted sets of 279 and 1,446 respectively. Union each with [the additions](review-additions.list), then require 309 and 1,476 or a documented superset, checking inclusion of the full old and new sets. The list contains required paths even when the archive stage has not run. Treat an absent preprocessed unit as a failure. On every restored subject compare the first 45 hashes in incremental.sha256 with GD42 and all 48 against that subject after replay. Verify the original diagnostic using cmp against [original.stderr](original.stderr) including its terminating LF. All input paths for the checker must be local to that restored subject.
