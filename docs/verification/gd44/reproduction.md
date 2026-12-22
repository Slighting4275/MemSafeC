# U and W · Reproduction

Read [storage policy](../../STORAGE.md), [storage results](storage.md), [GD43 reproduction](../gd43/qualification/reproduction.md), [GD41 receipts](../gd41/preflight.md) and [historical prerequisites](../gd37/qualification.md). The qualification subject is bf1d47e1bfec68087dc5b4b8428141c8664ee368, whose direct parent is 21c22a80dd3a9ad463e8573a98640dff4291bc93. Use separate clean source and evidence roots. D below is the absolute path of this evidence directory in the later documentation checkout. Use G for the absolute verified guard and L for a **new** absolute log prefix in a private mode-0700 directory on the same filesystem. Keep TMPDIR there outside the builds. Use fresh names for every retry. Require the reserve, forecast and separate reaction margin in [the storage register](storage.md) and any stricter current limits. No repeat of historical deduplication. Retain all failures and require a complete fresh attempt for each retry.

## Independent development subject

Run these in the clean implementation with the pinned flags and default build directory. Export the current reserve in whole GiB, at least 66, before invoking the guard. Keep tool overrides unset, GIT_OPTIONAL_LOCKS=0 and umask 027 inside the private root. Use C.UTF-8 for LANG and LC_ALL. The original host allowed CPUs 0–7. All long operations must use the storage guard. Preserve the complete dependencies and each original demand.

~~~sh
export QEMU_LOG=guest_errors
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
sha256sum --quiet -c "$D/original.sha256" "$D/implementation.sha256"
"$G" 30 "$L.admission" --capture /usr/bin/true
"$G" 2 "$L.guard" --capture make -f verification/storage.mk verify-storage-guard
"$G" 1 "$L.policy" --capture make verify-filc-policy
"$G" 1 "$L.base" --capture make verify-gd37-base GD37_BASE=bf1d47e1bfec68087dc5b4b8428141c8664ee368
"$G" 2 "$L.deps" --capture make -j6 verify-gd37-tools verify-gd43-dependencies verify-gd44-dependencies build/tests/gd41_receipts
"$G" 1 "$L.dist" --capture make dist
"$G" 5 "$L.incremental" --capture make -j6 verify-gd44-incremental
"$G" 5 "$L.focus" --capture make -j6 verify-gd44
sha256sum --quiet -c "$D/incremental.sha256"
head -48 "$D/incremental.sha256" | cmp - docs/verification/gd43/incremental.sha256
~~~

Recheck the preserved decisions in the clean, touched and missing-artifact runs. Keep the established QEMU guest diagnostics and cadence6 wrappers during qualification. Follow the original [GD43 independent demands](../gd43/preflight.md) from their independent demand section. Require the 86 with empty stdout and exact [original diagnostic](../gd43/original.stderr). The 48 historical incremental hashes are a prefix. Additional entries are forward.cert, status.tsv and observations.tsv. For each command require an intact guard terminal record and compare the complete streams, including the final line endings. Stop on any disagreement.

~~~sh
"$G" 1 "$L.derive" --capture build/tests/gd44_derive
cmp "$L.derive.stdout" "$D/forward.cert"
"$G" 1 "$L.all" --capture build/tests/gd44_check "$L.derive.stdout" --all
cmp "$L.all.stdout" "$D/status44.tsv"
"$G" 1 "$L.retirement" --capture build/tests/gd44_check "$L.derive.stdout" --retirement
head -1 "$D/status44.tsv" | cmp - "$L.retirement.stdout"
"$G" 1 "$L.fold" --capture build/tests/gd44_check "$L.derive.stdout" --fold
sed -n '2p' "$D/status44.tsv" | cmp - "$L.fold.stdout"
"$G" 1 "$L.induction" --capture build/tests/gd44_check "$L.derive.stdout" --induction
"$G" 1 "$L.rename" --capture build/tests/gd44_derive --rename
"$G" 1 "$L.renamed" --capture build/tests/gd44_check "$L.rename.stdout" --rename
cmp "$L.renamed.stdout" "$D/status44.tsv"
"$G" 1 "$L.tight" --capture build/tests/gd44_derive --tight
"$G" 1 "$L.tightened" --capture build/tests/gd44_check "$L.tight.stdout" --tight
cmp "$L.tightened.stdout" "$D/status44.tsv"
"$G" 1 "$L.regress" --capture build/tests/gd44_regress
cat "$L.induction.stdout" "$L.regress.stdout" "$L.all.stdout" | cmp - "$D/markers.expected"
"$G" 1 "$L.observe" --capture build/tests/gd44_observe
cmp "$L.observe.stdout" verification/gd44/expected.tsv
~~~

## Independent qualification

The local restricted parent contains entry/READY.md, preflight/OPENING.md, preflight/COMMANDS.md, plan/README.md and arch/README.md. Use the retained corpora, previous manifests and tools from the named local runs. Do not point new logs or build outputs into existing evidence. In a fresh parent, adjust only absolute run-local paths, receipt pins and guard identities derived from independent builds. Rehash all source after extraction. Use strict /opt/fil/bin/filcc -std=c23 -O2 -g -fdebug-compilation-dir=. -Wall -Wextra -Werror for private readers. Preserve all additional project flags. A higher current reserve also requires matching private receipt-reader constants.

After the independent development checks, create a second clean detached A. Check that A/build, B and C are absent. Follow the guarded setup, distributions and pilot of plan/qualify.mk. Make three archives separately at A's default location, dist2 and dist3. Compare with each other and the development stream. Extract the second and third via tar -xzpf with a single enclosing directory stripped. Compare source hashes, modes and detached state and reject shared writable fixtures. Keep each receipt control isolated. Verify all manifests before and after every subject.

Execute the guarded main, extract-B, extract-C, extra and prep steps sequentially. See [gate commands](gates.tsv). Keep the 300-second timeout, two-second kill grace and six jobs for A, four for B/C and three on each cross gate. All three require an in-tree audit. Also run the private Fil-C receipt reader for each [actual selection](selected.tsv), enforcing exact attempt, arguments, diagnostic, timestamp and final disposition for every row. The standalone safety and release reporters, each hardware preparation, separate prebuilt proof, interner and scope checks and all earlier demands are mandatory. Reconstruct the two legacy trees from clean source. The X historical and T legacy targets have independent inputs. Run sequentially, then checks. Read the legacy selection and compare the trial, relink, target, unsupported, saved-decision and replay outcomes in [qualification](qualification.md). A nonzero Make status requires the entire underlying classification. Use public.mk accepted and audit with the actual reservations. Never use this run's recorded successful selection to hide a different run's failure.

## Rebuild the packages

Use the private archive.mk in arch. Invoke one target at a time with make -rR -f arch/archive.mk. Its actions are already guarded. Run prepare, probes, legacy, subjects, compare and retain. Verify the 165-input subsets against prior manifests, then the complete ordered current lists. Run make -rR -f units.mk all under a separate 3 GiB guard. Preserve all extra units and differing raw files. Run stage, primary, compact and post. Finally run make -rR -f units.mk verify under a separate 2 GiB guard. Use [package digests](packages.sha256) only for this run's originals. A fresh run must reconcile the source identity and independently validate each new review stream against its own reconstruction. Raw executable identity is not guaranteed across builds.

For an existing review, set P to the absolute verified archive. Work in a fresh empty private directory per package with G, L, D and TMPDIR outside it. The following is the primary recipe. For compact use gzip -n -9 instead of gzip -n -1. Run under the same environment, reserve and admission requirements. First verify the original digest and exact 17 runtime files. Check every guard result and command exit, including pipeline inputs. Require empty error output for ordinary demand calls. The embedded replay separately checks historical nonzero demands.

~~~sh
"$G" 6 "$L.unpack" --capture tar --checkpoint=2048 --checkpoint-action=exec='/usr/bin/sync -f .' --checkpoint-action=sleep=1 -xzpf "$P"
"$G" 6 "$L.rebuild" --capture tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review44
cmp "$P" rebuilt.tar.gz
"$G" 6 "$L.replay" --capture make -rR -j1 -C review44 -f replay.mk all
cmp "$P" rebuilt.tar.gz
sha256sum --quiet -c "$D/replayed.sha256"
~~~

In review44 verify the entire SHA256SUMS stream with sha256sum --quiet -c SHA256SUMS, compare find . -printf '%m %p\n' sorted in LC_ALL=C with MODES, and compare the files themselves with the originals on both sides of the replay. The campaign additionally used arch/sequence.mk to impose A then B then C under -j3. Each run copy is writable and independent, with no shared files. Check all three inputs before and after, proof regeneration, alternative proofs, controls, observations, original 86, all 51 incremental decisions, the six and five ordered markers and all status and failure identities. Retain the original replay logs in addition to the matching [replay outputs](replayed.sha256). Require exact agreement for every [reviewed path](restored.tsv) and [every staged member](restored-all.tsv) in the original, primary and compact copies. Each alternate restoration needs a full fresh attempt if interrupted.

The hardware target uses the four directories from the accepted A hardware preparation, the full earlier GD41 result followed by its shorter excerpt, and the GD42, GD43 and GD44 decisions. Reconstruct probes with the primary tar metadata and compression settings and verify the payload, toolchain and modes. Compare all seven expected traces on host, QEMU and Wine. These are local comparisons only. For all packages keep original streams, differing objects and syntax dumps, label comparison records, complete failures, launch records and evidence hashes. Only the approved policy for freshly generated disposable material applies after all checks succeed.
