# Independent GD39 acceptance

[The theorem](suffix.md) · [Exact implementation](ancestry.txt) · [Full qualification](validation.md) · [Production status](status.tsv)

## Stable local replay

Read [storage](../../STORAGE.md) first. Set GUARD to the absolute path of a verified project storage_guard, LOG to a new absolute private log on the same filesystem, and BUDGET to a sufficient whole-GiB forecast. Use a fresh default build directory. Never overlap edits with a replay. Prefix long phases individually and use a fresh log each time.

~~~sh
"$GUARD" "$BUDGET" "$LOG" make -j6 verify-gd39
build/tests/gd39_derive >build/gd39/independent.cert
cmp build/gd39/independent.cert build/gd39/suffix.cert
build/tests/gd39_check build/gd39/independent.cert
build/tests/gd39_regress
build/tests/gd38_check build/gd38/lexical.cert
build/tests/gd37_check --services build/gd37/argument.cert
build/tests/gd37_check --suspended build/gd37/argument.cert
build/tests/gd37_check --remaining build/gd37/argument.cert
build/tests/gd37_seed_replay build/gd37/seed.cert
~~~

The derivation command produces all stages. One reader accepts the entire derivation in order, with no stage bypass. To see only one result, first save the successful full reader output, then display the required TSV row. The standalone reader requires the [GD38 inputs](../gd38/acceptance.md), including the accepted GD38 stream and executable. Include every file from the GD36 input inventory. Use only fresh writable copies of a restored review. No external solver is used.

|Requested check|Proposal records and checked dependency|
|---|---|
|Source, seed and read permission|Recheck the GD37 pinned subject and GD26 digest through the shared imports, replay GD38, recover its source proof, borrow and seed recurrence. No conclusion is taken from the printed status.|
|Rescan and no-growth|pending.slot through stack.length. Validate the GD38 seed map, arbitrary position, separating interval, successor push, and capacity split.|
|Environment and forwarding|macro.index through step.work. Derive the ranks and charge recurrence, and rule out an earlier equal name by substituting any strict earlier index.|
|Permission, lifetime and history|partition through owner. Apply pointwise GD31 access, joined shares, exact spacing effects, indexed hide parent and member, rebasing and ordered release. Recheck terminal permissions at the returned point.|
|Consumer and charge|Four grammar sections cover the two widths and the two first-line cases. Fit and renewal both undergo per-event checks before comparing their consumer projections. Validate source and suffix coordinates, substitution in the GD38 word and star proof, charge threshold and first paste.|
|Residual|An exact end record and EOF precede output. The open row names the outstanding general obligations. See [gross and net accounting](report.md#s--premises). No assumption that a future proof must retain those counts.|

The [proposal](suffix.cert) is version GD39/1. Rows have canonical unsigned decimal fields of at most four digits and LF termination. Each affine row gives five coefficients and a constant. Coordinates are locally bound. In a consumer section these are r,p,l,k,d with d=h−1. At a watched star, simultaneously substitute r=k+1+v, d=fresh x. Other sections use fresh natural indices as declared in the reader. Equality is coefficient equality. Order is coefficientwise sufficiency on naturals. Terms are checked before further substitution. The arithmetic of the host reader handles small coefficients, never the evaluated production lengths. In particular the charge lemma groups r+2d as the unit-slope variable. Natural calculations are restricted by the performed production size and allocation guards.

Malformed proofs exit 1 with the precise row and rule, missing input or invocation errors exit 2, and a successful full check exits 0. The [18 negative controls](../../../verification/gd39/regress.c) include a false parent, wrong target, stale returned event, unearned write, wrong cleanup owner, missing charge, wrong source point and trailing promotion. The historic demands 75 and 86 remain separate. The finite production reader still checks four executions with ten rejection controls. It supplies no induction premise here.

## T · What must be trusted

|Layer|Before|GD39 delta|
|---|---|---|
|Mathematics|GD31 live allocation events, typed byte ranges, complete backing authority, equal-value share addition and release. GD36 affine terms, typed restrictions, simultaneous occurrence projections. Earlier stack, raw and lexical lemmas.|No new primitive resource axiom or solver. Derived indexed slice, spare refill, two-survivor move and resumption checks. No removal of a universal premise.|
|Source interpretation|Pinned C operation and branch semantics, GD26 classification, interner contracts, subject completeness and reviewed source transfer functions.|Additional reviewed grammar, table lookup, hide insertion, body effects, pop, push, ordered cleanup, emission and induction interpretations. Binding verifies subject identity. The checker does not parse the implementation to prove its transfer rules exhaustive.|
|Host|Live path, actual read prefix, specified stream, allocation, arena, copy, zero initialization, ABI and sequential execution contracts.|Retained. No termination axiom, assumption of numerical address stability, or promise of all allocations succeeding.|
|Attribution and observations|GD37 observer coverage and mapping limits, supplied event completeness and indirect-root questions.|Unchanged. The symbolic result does not rely on sampled addresses or the number of traces.|
|Trusted implementation|GD26–37 dependencies and GD38 acceptance files (457 physical lines including comments).|Shared GD38 check.c 32, kernel.h 77, route.h 247, source.h 116, total 472. GD39 check.c 220 and frame.h 175. Combined 867, net +410. Build orchestration, independent generator, rejection runner and reporting are outside this count.|
|Independent review|Existing local scope.|[Corrections and remaining boundaries](validation.md). Earlier assertions about compiler verification and external assessment retain their original scope.|

The loaded source relation is **pointwise**. Event names are injective renamings of simultaneous roles. In the GD31 token projection, delete whole intervening elements using the checked 88-byte inequalities. The protected occurrence and vacated slot become the first two points. Retain an additional spare point only for the second push that fits. On replacement, project and then re-embed the preserved prefix with the new event. The doubled projected extent witnesses the two-point move. The actual vector can have more slots. Full-authority views refer to a whole projected allocation. The distinct point values describe different positions. No whole-array uniform token value is required.

Hide nodes 5 and 7 represent successive fresh aligned subobjects under the arena rule. Node k+1 retains its parent k by the constructor interpretation. The symbolic head equations check rank, member and target at every step. A carried reference grants neither a new share nor a new disposal right. Each subsequent step reindexes the projected roles, including the retired private body. The first star is read at the initial hop only. The disjoint output transfer at 600 uses the earlier append and private-carrier contract. The checker validates re-embedding and side conditions under those interpretations. It does not implement an independent whole-C heap interpreter or prove arbitrary indirect effects.

## Exact continuation

The original [03a](../gd37/freeze.md) says “every accepted nonempty argument slice denotes the same ordered raw occurrences up to last read”. Quantify over every private bindgen execution under its ordinary host contract, performed finite prefix, dynamic successful read_args, argument with count>0, every j<count and each cut to last read, including failure prefixes. The payload and suspended service state must be compatible in the same heap. The new theorem covers the [two root languages](suffix.md#d--two-production-domains) only.

The smallest different transition to isolate is this proposed input, with no trailing LF.

~~~c
#define M(a) K
#define K(x) x ## z
M(u)(wid)
~~~

At this implementation the prefix through selection of an object M is checked. The new example is a **finite observed preprocessing execution** (see [the separate control](validation.md#u--historical-and-new-checks)). Its function-like definition and first invocation have not been independently proved reachable by the new grammar. Under that extension, 595–597 need a visible function and a pending opening delimiter. Before pop, logical M ( u ) R, R=(wid), occupies reverse(R), ), u, (, M in increasing physical indices. Let s=|R|. At 598 entry after pop, length s+3. The object case would skip 559. Here the successful charge at 558 permits the read_args call at 559 on a real one-element zeroed family. The decrement at 422 and two pops at 425 consume just three slots, stopping at s. The simple rank calculation yields this length. It does not frame the file and arena against raw allocation and later release.

The needed postcondition is K R, with K at s, an authorized definition constructor and retained invocation span, H=cons(M,intersection(null,null)). Require R untouched on the current event, live initialized spellings and null hides, restored input and source permissions and no retained reference into the child's argument or raw allocations. Input capacity is at least s+4, so a single push still fits. On this fresh input M spends exactly two work units through its successful return. A generalized step with prior charges needs a separate refusal case. With one unit left on entry, collection can succeed and leave a real raw token to dispose when the replacement charge fails. A failed or aborted prefix cannot license a later pop.

The current reverse induction, GD37 arbitrary raw position, GD38 pointwise source loan and GD39 separated write prove the conditional ranks. They do not prove the missing same-activation change from the two real argument owners to the ordered releases. The current object cleanup has zero 581 iterations and null 582/583. Changing the count alone would be a false instantiation. For success, derive intersection and cons at 563–564 and schedule at 579. Prove the one 581 iteration with a null cache, then dispose the actual argument, raw and body in order with 05c nonescape. Derive resumption with 05b, 06a, 12c and 12d. Separate ordinary returns from terminal allocation failures. Require rejection of a surviving raw interior pointer and stale generation. The unchanged loader and arena contracts suffice for the arithmetic and fresh storage. The gap is concrete child framing and control correspondence. It then becomes possible to ask about a demanded 414 child, where recursion and the exact emission postcondition are additional requirements.
