# U · Independent replay

[Proof](proof.md) · [Limits](acceptance.md) · [Campaign](validation.md) · [Storage safeguards](../../STORAGE.md) · [GD41 receipt protocol](../gd41/preflight.md)

## Source replay

Start at clean **0f32304ed5cd7a5d50ab06d7a7c7b5083268b957** or its independently verified distribution. Use the default build layout from its root. Read the storage policy, check current pressure and headroom and reserve the planned simultaneous peak before any large phase. Use an absolute private path for TMPDIR on the same filesystem. Set L to a fresh absolute log prefix there, outside the build and all older attempts. Keep the evidence directory outside Git. Obtain the manifests from this evidence commit separately and set D to the absolute path of its gd42 directory. Do not copy them over the candidate.

~~~sh
export MEMSAFEC_RESERVE_GIB=66
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
sha256sum --quiet -c "$D/implementation.sha256"
make -f verification/storage.mk storage-guard
GUARD="$PWD/build/tests/storage_guard"
"$GUARD" 2 "$L.guard" make -f verification/storage.mk verify-storage-guard
"$GUARD" 5 "$L.focus" make -j6 verify-gd42
sha256sum --quiet -c "$D/incremental.sha256"
build/tests/gd42_derive >"$L.proposal"
cmp "$L.proposal" "$D/service.cert"
build/tests/gd42_check "$L.proposal" --logical
build/tests/gd42_check "$L.proposal" --physical
build/tests/gd42_check "$L.proposal" --retire
build/tests/gd42_check "$L.proposal" --inductive
build/tests/gd42_check "$L.proposal" --restricted
build/tests/gd42_derive --rename >"$L.other"
build/tests/gd42_check "$L.other" >"$L.renamed"
cmp "$L.renamed" "$D/status.tsv"
build/tests/gd37_check --services build/gd37/argument.cert >"$L.services"
cmp "$L.services" "$D/services.tsv"
"$GUARD" 1 "$L.mutations" build/tests/gd42_regress
build/tests/gd42_observe >"$L.trace"
cmp "$L.trace" "$D/observations.tsv"
build/tests/gd42_check "$L.proposal" --original
~~~

The last command returns **86**, empty stdout and the exact tab-separated stderr line below.

~~~text
GD42 unresolved	03a	425 arbitrary scheduled TokenRep
~~~

The independent reader imports the earlier proofs and checks the entire proposal before selecting the requested projection. A successful local mode certifies its stated projection under its premises. Compare the [three status rows](status.tsv). The first four proved classes give 15. The original demand derives the nine required classes from the pinned direct-call inventory. It needs 511. The five missing classes are arbitrary scheduled tokens, general publication, additional writers, unrestricted frames and all exits. They have no accepted proof constructors yet. The difference drives the demand. Writing 511 into the certificate is invalid. A future actual proof requires new checked cases. The weak and stronger historical demands and their scopes are unchanged.

## Diagnostic controls

[regress.c](../../../verification/gd42/regress.c) makes 367 distinct mutation trials by position or targeted alternate proposal, followed by six protocol and demand checks. It compares status, empty stdout, stderr length and all bytes. Each semantic rejection returns 1 with the tab-separated fields GD42 reject, the one-based row number and the exact row name from [the proposal](service.cert). The generic affine mutation samples the leading and constant coefficient. The finite tuple mutation varies each member. These controls test those inferences, without claiming exhaustive alteration of all possible functions or programs.

|Boundary|Representative altered terms and required reason|
|---|---|
|Symbol|probe.hit, miss.second, recall.address (32), join.old.bytes. Reject hash-only equality, another append, recalled physical pointer or changed meaning.|
|Bytes|origin.left (68), origin.right, sentinel, allocation, survivor.extent. Reject different producer, gap or lost coordinate.|
|Retirement|entry.edges, token.pointers, active.roots and release (99). Reject retained input, omitted root or reordered or duplicate free.|
|Borrow|IH.size (136), field.byte, older.share, failed.access. Reject nondecrease, changed hole, conflicting older access and failed consumption.|
|Raw|B.copy (188), B.hole, consumer.slot. Reject another occurrence, wrong argument and consumer.|
|Composition|actions (192), service.count, domain (197). Reject omitted, repeated or conflicting service, incompatible join and unsupported promotion.|
|Other errors|Wrong binding 5, malformed row 3, missing end 4, I/O 2, unsupported demand 87, well-formed unresolved demand 86.|

The physical counterexample changes **only** line 115. Copy is node 1, with the same two initialized segments and separate sentinel. Node 0 is the canonical owner. The post-release read in scanner.h calls access31 before testing the claimed identity. It encounters the retired event. The externally visible location is the exact survivor.owner judgment. The code does not print a separate Stale31 suffix.

~~~sh
sed '115s/^survivor.owner 0$/survivor.owner 1/' "$L.proposal" >"$L.stale"
build/tests/gd42_check "$L.stale" --physical
~~~

Require exit 1, empty stdout and exactly

~~~text
GD42 reject	115	survivor.owner
~~~

Retain the original logs even on a failed check. Never accept an interrupted run on a matching prefix. To rerun the build-dependency experiment use a separate clean checkout with a new log and run the guarded target below. The touched inputs are copies inside a trial. Hash the retained decisions before retiring that trial.

~~~sh
"$GUARD" 5 "$L.incremental" make -j6 verify-gd42-incremental
~~~

## Full campaign and restored layouts

Use [the GD41 prerequisite and attempt instructions](../gd41/preflight.md) with the GD42 revision, distribution, guard and recorder. Replace the focus with verify-gd42 and keep every older invocation. Check the separate source inventories, guard integrity and same-device private staging. The policy inventory and GD30 chain must run before comparisons. A sealed review layout is independent of the historical private inputs for replay. Follow [the reconstruction steps](validation.md) and verify the archive, mode inventory and every supplied digest both before and after using the writable copies.
