# Local replay

Use the exact clean implementation `e3e5ae8f7f26f32e526b439f5d242b3c569b760a` in `~/src/memsafec-msc024-gd33-validation`. The prepared GD32 baseline is `~/src/memsafec-msc024-gd33-baseline` at `619553b19404bce39483aec1db4ef1bd633eec5c`. Retain the original checkout layout, local legacy inputs and isolated Wine profiles. Use /opt/fil/bin/filcc 0.687 with -std=c23 -Wall -Wextra -Werror. The [runtime manifest](runtime.sha256) binds 17 components. No external prover is needed.

Run commands separately and check each status, including the producers. The following uses new filenames in ignored build directories. Run the first block in the baseline worktree.

```
make -j6 verify-gd32
build/tests/gd32_derive >build/again32.cert
cmp build/again32.cert build/gd32/joint.cert
build/tests/gd32_check >build/again32.tsv
cmp build/again32.tsv build/gd32/check.tsv
```

Run the next block in the GD33 implementation. The Make target builds all three standalone tools exclusively through the pinned driver and rechecks GD32. The alias is verify-bindgen-refinement. Full link dependencies are in [gd33.mk](../../../verification/gd33.mk).

```
make -j6 verify-gd33
build/tests/gd33_extract >build/again33.inc
cmp build/again33.inc build/gd33/subject.inc
build/tests/gd33_derive >build/again33.cert 2>build/again33.err
cmp build/again33.cert build/gd33/word.cert
cmp build/again33.err build/gd33/word.cert.err
build/tests/gd33_replay build/again33.cert >build/again33.tsv
cmp build/again33.tsv build/gd33/check.tsv
sha256sum --quiet -c verification/gd33/inputs.sha256
```

The expected diagnostic is SC0029 for the rejected +x paste. The [certificate](word.cert) retains GD32 text rows. Each additional event records operation, descriptor, shadow allocation event, live length, capacity, operation argument, occurrence, hide mask, generated key and spelling. A dash means no token. B starts a frame. S seeds the stack, P consumes a position including argument parsing, M selects a macro and R schedules a replacement. E emits to the frame destination. T returns from M and X returns from expansion. C records the cache result, H a hit, U a copied cache use and F a disposal. D and J use mask bits 1 and 2. The event text is a projection. The observer checks additional fields while storage is live. A fabricated event can also be supplied directly as part of a complete alternative certificate to gd33_replay.

## Review bundles

Verify [package hashes](packages.sha256) from the clean validation directory. Extract each review with tar -xzpf into a different empty, private directory and run the following inside each review33 directory. Preserve the isolated Wine setup for target checks. Never add the private payloads or working replay directories to Git.

```
make -rR -j3 --output-sync=target -f replay.mk replay >../replay.log 2>&1
analysis/replay-count 1 <../replay.log
sha256sum --quiet -c SHA256SUMS
```

The preflight checks modes, fixtures, runtime, payloads and raw differences. A reversible mutation tests isolation. Per-root commands rebuild the certificates by running the shipped generators, compare their bytes and run separate checkers, including analysis/schedule. The order supplement in analysis/orders serializes the three initial insertions in each permutation and compares all events, diagnostics and replay outputs to the ordinary build. The reported uses of the private verifier check digests and identity internally. Missing or corrupt local records prevent a fresh result.

The GD32 archive pair is the separately pinned historical dependency. Use [the earlier procedure](../gd32/review.md) on independent extractions, with analysis/replay-count 6 for the combined GD27–GD32 outcomes. See [packages](packages.md) for the inventory boundary.

Four [standalone file alterations](rejections.txt) also exercise the optional certificate argument. Their exit codes are all 1. From the A directory run build/tests/gd33_replay with ../analysis/faults/reorder, ../analysis/faults/stale, ../analysis/faults/erase or ../analysis/faults/free as the input. Expected reasons are 6 (occurrence), 3 (generation), 4 (length) and 1 (path) respectively. The full digest or byte comparison is necessary for certificate identity. The event decoder compares projected GD32 rows and added rows as two ordered streams. It does not independently enforce every cross-stream interleaving.
