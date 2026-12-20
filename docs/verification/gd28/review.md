# Local reproduction

The implementation is f827544f684cf459a545d5c9f4e3d6d953d68f45. Its parent is b69748c0625702b29f1a948eebfc9ccf52f6b81d. Use the clean detached validation checkout under ~/src/memsafec-msc024-gd28-validation. The branch with this document adds no code. Keep that distinction when checking the source archive.

The installed driver is /opt/fil/bin/filcc, Fil-C 0.687 at 36f07a2f8f8141b3488d7ca20a680fd629886eeb. The build requires -std=c23 -Wall -Wextra -Werror and the existing configuration flags. The native compiler remains the producer for native target fixtures. Read the [original qualification](../gd27/review.md), [new scope](rules.md), [specific decisions](obligations.tsv) and [trusted base](trust.tsv).

From the detached checkout set D to the documentation directory and check the detached evidence.

```
D=../memsafec-msc024-bindgen-spelling-lifetime/docs/verification/gd28
sha256sum --quiet -c "$D/runtime.sha256"
sha256sum --quiet -c "$D/packages.sha256"
sha256sum --quiet -c "$D/review-replay.sha256"
sha256sum --quiet -c "$D/certificates.sha256"
sha256sum --quiet -c "$D/production.sha256"
sha256sum --quiet -c "$D/subjects.sha256"
sha256sum --quiet -c "$D/repro-subjects.sha256"
sha256sum --quiet -c "$D/solver.sha256"
```

Extract each review into a separate fresh directory with tar -xzpf. Preserve executable modes and hardlinks. From each review28 directory use the following commands. The replay creates new observation files. Redirect its log outside that directory.

```
make -rR -j3 --output-sync=target -f replay.mk replay
sha256sum --quiet -c SHA256SUMS
```

The replay checks the complete payload and modes before execution, checks the two raw inventories, replays history/review27 through its GD24–GD27 drivers, reproduces the comparison masks and runs the three independent GD28 trees. The history run must show 72 accepted and 12 expected unsupported observations. A, B and C here denote builds. Each new tree must show another 24 accepted and four expected unsupported, reconstruct certificates and compare GD25–GD28 output, including the six imported checks. The additional review programs are under build/analysis/extension in each tree. To rebuild these on a fresh extracted implementation use its build/analysis/extension/check.mk, observe.mk and domains.mk with targets suffix, observe and domains respectively. Use prefix.mk with target direct after rebuilding the production objects. The domain interpreter and negative suffix interpreter are separate from the committed verifier.

For a fresh source build extract the source distribution with tar -xzpf into an empty directory. Run the following at its root. The wide test requires memory for more than four GiB of source. The reference run was separate from the other focused checks.

```
make -j6 TRANSLATION_REV=f827544f684cf459a545d5c9f4e3d6d953d68f45 verify-proofs
make verify-filc-policy
make -j6 verify-bindgen-route verify-gd28
make verify-gd28-wide
```

The full command plans and stdout, stderr and exit records are in analysis. The retained compared implementations A, B and C include the generated proof inputs and executables. Each raw difference is addressed by tree and original path. Run sha256sum -c analysis/gd28/raw.sha256 at review28. Historical raw paths are relative to history/review27/build/final. The inherited verifier uses the retained project sources and Fil-C runtime. GD17 review tarballs and the early GD5 executable remain unavailable. A retained statement about them is historical evidence only.

Reconstruct either tarball from its own unpacked directory before replay. From its parent use GNU tar and gzip with the original hardlink layout. The compact tree may have more hardlinks. Contents and permissions must match independently.

```
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - review28 | gzip -n -1 >reconstructed.tar.gz
```

Compare with cmp against that archive. For hardware substitute probes for review28. In the extracted probes directory run sha256sum -c on payload.sha256, hardware.sha256 and runtime.sha256. See README.md in that kit for separate physical results to collect. No external qualification is implied.

The documentation displays the four empty final TSV fields explicitly. A pair of quotes in regress.tsv means an empty spelling. The word none in unwind.tsv means no release in that immediate continuation. In that table o, *, a, r, b, i, s and e mean optional, each expansion, argument array, raw, body, stack input, prepared source and expanded output. The sealed files preserve the original empty fields, as do the executable comparisons. Follow the relative paths in each checksum file. The raw manifest refers to an extracted review root and the production, reproduction and workflow manifests refer to the validation checkout.
