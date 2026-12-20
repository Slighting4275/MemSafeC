# Local replay of GD30

Use the detached implementation 3970e377144e59baa97ca6978797c57ed90bc323 and the installed Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. The [inputs](runtime.sha256) pin the driver and installed components. No alternative compiler or executable script is required. All example commands below start from the GD30 validation checkout. Keep local archives, private tables and detailed logs on the approved host. Verify physical checks only on the corresponding machines.

## Checks on the local validation record

Set D to this documentation directory in the branch checkout. The detached implementation predates these documents.

```
D=../memsafec-msc024-bindgen-frame-composition/docs/verification/gd30
git rev-parse HEAD
git status --short
sha256sum --quiet -c "$D/runtime.sha256" "$D/subjects.sha256"
sha256sum --quiet -c "$D/production.sha256" "$D/units.sha256"
sha256sum --quiet -c "$D/current.sha256" "$D/certificates.sha256" "$D/solver.sha256"
sha256sum --quiet -c "$D/distributions.sha256" "$D/builds.sha256" "$D/workflows.sha256"
sha256sum --quiet -c "$D/packages.sha256" "$D/reconstructed.sha256" "$D/replays.sha256"
```

These commands check the retained bytes. A fresh build can have different Fil-C object or executable hashes. Check the proof outputs, source bindings and observations independently. Use the legacy input contract from docs/FILC_POLICY.md and validate the exact 159 files and 167 mode entries first. Keep the three inputs under build/gd4-inputs, build/m6c-baseline and build/native-coverage local and separate across roots. Never run independent builds in the same root.

## Offline archives

Use a fresh empty directory for each extraction. Use permission-preserving extraction, including for source. Do not reuse a directory after the first replay because it has additional observation files. Run these commands in the validation checkout with unused destination names.

```
mkdir -m 700 build/new-original build/new-compact build/new-probes
tar -xzpf build/final/msc024-review-3970e37.tar.gz -C build/new-original
tar -xzpf build/compact/final/msc024-review-3970e37.tar.gz -C build/new-compact
tar -xzpf build/final/hardware-3970e37.tar.gz -C build/new-probes
make -rR -j3 --output-sync=target -C build/new-original/review30 -f replay.mk replay >build/new-original.log 2>&1
make -rR -j3 --output-sync=target -C build/new-compact/review30 -f replay.mk replay >build/new-compact.log 2>&1
build/new-original/review30/analysis/replay-count 4 <build/new-original.log
build/new-compact/review30/analysis/replay-count 4 <build/new-compact.log
```

The outer replay first checks the full manifest and modes, checks the raw instances, checks files and directories by device, inode and link count, then makes and reverses a one-byte change in each selected disposable fixture. It runs the older review and current build roots under their own makefiles. It rechecks the stored bytes and backing independence on return. The compressed originals stay outside every writable root. The 72 accepted and 12 expected unsupported results per generation concern the historical translation and validation runner. GD25 through GD30 certificate and observer checks are separate targets. Inspect the replay log and require a zero exit in addition to the counts.

From inside build/new-probes/probes check payload.sha256, hardware.sha256 and runtime.sha256 with sha256sum -c. Follow the included instructions. Hardware runs need an exact supported target, unmodified probes, the correct expected outputs and independent physical evidence for each outstanding machine.

For byte reconstruction run the following command from each extraction parent before replay. Compare the resulting archive with its sealed counterpart. Replace review30 with probes for hardware.

```
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review30
```

## Fresh source and private evidence

In a separate permission-preserving source extraction, stage validated legacy inputs as above. Retain the isolated Wine environment, the existing resource limits and the 300-second cross-target timeout.

```
make -j6 TRANSLATION_REV=3970e377144e59baa97ca6978797c57ed90bc323 verify-proofs verify-filc-policy
make verify-gd30 verify-bindgen-frames
make verify-gd28-wide
```

For the private target, place a freshly extracted local GD30 review in a sibling directory named private and point at its GD29 history. GD29_SOURCE is relative to the current working directory. The checker joins it to the current directory before opening it. An absolute source argument fails closed. The archived GD29 table must be present at its exact path inside the review. Its digest is in [write-detail.sha256](write-detail.sha256). The routine verifies the 55 production units, the historical tables, the stable identities and every row before printing aggregates. A missing or mismatched private input means the evidence was unavailable or inconsistent.

```
make verify-gd30-private GD29_REVIEW=../private/review30/history/review29 GD29_SOURCE=../private/review30/analysis/previous.tar.gz
```

## Replaying the original GD29 publication candidate

The [GD29 archives](previous.sha256) remain sealed in the GD29 validation checkout. Preserve the separate historical failed linked rehearsal specified by ../gd29/linked-attempt.sha256. On a disposable extraction of each GD29 review run the following with CHECKER set to the new build/tests/gd30_isolation. Run it from that extraction's review29 directory.

```
find . -printf '%D %i %n %m %y %p\n' | "$CHECKER" trial 29
```

The original archive fails this preflight on retained linked fixtures. For that extraction only, separate all affected files before executing any witness. Use a fresh destination outside review29.

```
find . -links +1 -type f \( -name route.h -o -name deep.h -o -path '*/build/tests/primitive*' \) -print0 >../linked.files
mkdir -m 700 ../copies
xargs -0 cp -p --parents -t ../copies <../linked.files
cp -Rp --remove-destination ../copies/. .
find . -printf '%D %i %n %m %y %p\n' | "$CHECKER" trial 29
sha256sum --quiet -c SHA256SUMS
make -rR -j3 --output-sync=target -f replay.mk replay
find . -printf '%D %i %n %m %y %p\n' | "$CHECKER" audit 29
sha256sum --quiet -c SHA256SUMS
```

Skip detachment for the corrected compact GD29 archive after its successful preflight. Do not copy whole writable trees with hard links. Check the four original package hashes again after replay.
