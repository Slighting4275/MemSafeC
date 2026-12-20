# Offline GD29 reproduction

Use the detached implementation 0aa7ee3eea03fc24fca798fb17078c80bc3b92da at ~/src/memsafec-msc024-gd29-validation. The documentation commit is separate. Check the [scope](report.md), [rules](rules.md), [original obligations](obligations.tsv) and [trusted assumptions](trust.tsv). Work locally with the pinned Fil-C installation. Keep the standard protections, build flags and resource limits.

From the validation directory, use the following checks against the final documentation checkout.

```
D=../memsafec-msc024-bindgen-append-trace/docs/verification/gd29
/opt/fil/bin/filcc --version
sha256sum --quiet -c "$D/runtime.sha256" "$D/subjects.sha256" "$D/production.sha256"
sha256sum --quiet -c "$D/units.sha256" "$D/certificates.sha256" "$D/solver.sha256"
sha256sum --quiet -c "$D/distributions.sha256" "$D/repro-subjects.sha256"
sha256sum --quiet -c "$D/workflows.sha256" "$D/packages.sha256"
sha256sum --quiet -c "$D/reconstructed.sha256" "$D/review-replay.sha256"
```

The previous package list is relative to the GD28 validation checkout. The two review tarballs have the same basename in build/final and build/compact/final. Use a separate fresh empty directory for each extraction. Preserve file modes with tar -xzpf and the original filesystem hard links. From each extracted review29 directory run the following.

```
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
sha256sum --quiet -c analysis/gd29/raw.sha256 analysis/gd29/delivery.sha256 analysis/gd29/heads.sha256
make -rR -j3 --output-sync=target -f replay.mk replay
sha256sum --quiet -c SHA256SUMS
```

The replay reads history/review28 and its review27 subtree before the final integrity check. Each generation supplies three builds with 24 accepted and four expected unsupported observations each. Check the historical 72/12 separately from the GD28 and GD29 repeats. Current builds compare GD25 through GD29 certificates, the retained GD28 supplements, the additional parser and table review and the two handoff reviews. The replay recomputes the three-way masks and the write reconciliation. New replay files are outside the original manifest. Use a fresh extraction for another pre-replay mode audit.

To reconstruct an archive, run the following from the parent of an untouched extracted review29, before replay. Compare its bytes with the corresponding original. The hardware archive uses probes in place of review29.

```
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf reconstruct.tar.gz review29
```

In extracted probes run sha256sum --quiet -c payload.sha256 hardware.sha256 runtime.sha256. Follow README.md for the physical machines. Check output hashes again after execution. A successful host replay cannot certify an unobserved target.

Extract the source with tar -xzpf in another empty directory. Preserve the layout of the extracted source. In its root use the following commands. The wide regression needs space for over four GiB of input.

```
make -j6 TRANSLATION_REV=0aa7ee3eea03fc24fca798fb17078c80bc3b92da verify-proofs
make verify-filc-policy
make -j6 verify-bindgen-route verify-gd28 verify-gd29
make verify-gd28-wide
```

The review programs for query and parser use build/analysis/extra/review.mk in each archived source tree. Rebuild from the extra sources in a fresh matching build with make -rR -f build/analysis/extra/review.mk review. For delivery and heads, compile analysis/delivery.c and analysis/heads.c with their sibling bound.h using /opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror -O2 -g -fdebug-compilation-dir=. -Isrc -Iinclude -Iverification. Run from the source root containing build/gd20 and compare the output with the corresponding TSV. Check the immutable GD28 paste contract first. Keep review results separate from the candidate.

In the documentation tables empty terminal spelling fields are shown as two quotes and empty immediate-release fields as none. The raw replay uses the original empty fields. In unwind.tsv the letters o, *, a, r, b, i, s and e denote optional, expansions, argument array, raw, body, private input, prepared source and expanded output.

The post-seal layout check uses the exact preprocessed body from each of the three roots. From that root the following printout is identical across A, B and C. The detached hashes in layout.sha256 refer to the retained validation checkout. This is a second ABI observation, separate from the typed witness used by the proof.

```
/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror -O2 -g -fdebug-compilation-dir=. -Xclang -fdump-record-layouts-complete -fsyntax-only build/gd20/front/pp.i
```

The implementation and documentation roots are ~/src/memsafec-msc024-gd29-validation and ~/src/memsafec-msc024-bindgen-append-trace respectively. The branch is verification/msc024-bindgen-append-trace. Additional clean detached roots under ~/src are memsafec-msc024-gd29-aliases, memsafec-msc024-gd29-legacy and memsafec-msc024-gd29-test. The complete [workflow exits](status.tsv) and [workflow hashes](workflows.sha256) distinguish the alias, legacy and standalone test runs. Use the supplied retained-input manifest and modes from analysis/inputs.sha256 and analysis/inputs.modes in the appropriate worktree before legacy replay.

### Writable review inputs

The first compact rehearsal linked equal files across independent builds. This also linked writable copies of build/gd25/route.h. During the blank-header test, the B runner read another runner's redefinition of defined and correctly reported SC0029. The production binding was unchanged. The replacement compact package separates the writable paths before archiving. In particular, each of the twelve copies of route.h has link count one. The same treatment covers deep.h and the primitive fixtures. Do not deduplicate those inputs after extracting the review. The requirement is for the replay workspaces to remain independent. The validation build retains the failed rehearsal for comparison.

The [detached count audit](count-audit.sha256) is an evidence supplement at the validation root. Run make -f Makefile -f build/analysis/count.mk review-totals there. It uses the pinned flags and candidate objects. It builds a separate observer that includes the original route test and checks its standard output and error against the original transcript. The additional route-totals.tsv records observed drafts, refused writes and empty streams separately. This supplement ran after sealing and is outside the three-way archive lists.

The final compact archive in build/compact/final was also retained in build/compact2/final during the retry. Its reconstruction and replay logs are under build/check29/retry and build/retry-replay.log. Check manifests.sha256 for the identity of both inventory files before and after extraction. Check linked-attempt.sha256 separately against the retained failed rehearsal. The rehearsal is excluded from the package list.

The local privacy hook rejected the first documentation commit because the complete projection table matched a stored private value. The Git evidence contains aggregate write counts. The full table is retained only in the local reviews, along with the prior inventories and the Fil-C reconciliation checker. The [write detail hash](write-detail.sha256) is relative to an extracted review29 directory. Its candidate replay reconstructs the row-by-row table as writes.tsv and compares it to analysis/writes.tsv. Keep those archives private.
