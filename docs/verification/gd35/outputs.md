# GD35 follow-up — output descriptors and paste access

See the [current finite acceptance contract](replay.md) and [review findings](replay-review.md) for the added owner, event, source and edge checks.

This local change extends the observer and checker on the GD35 merge `82ecc6573e7164ab8f294ea239770225cc3a59b1`. It does not change the compiler. The [archived qualification](report.md), [historical inputs](../../../verification/gd35/inputs.sha256) and [eighteen review questions](facts.tsv) retain their original meaning. The additional subjects and result have [separate identities](../../../verification/gd35/resources.sha256).

## The missing destination

The [minimal header](../../../verification/gd35/min.h) succeeds in bindgen. The previous observation of the cleanup at [pp.c:584](../../../src/front/pp.c#L584) omitted an automatic object that was still in use. The backing walk at zero capacity has no allocation to visit. Line 600 subsequently appends the semicolon and line 652 reads the resulting length.

The [observer](../../../verification/gd35/physical.h.patch) records one additional descriptor per active outer expansion. The [witness](../../../verification/gd35/witness.h) independently captures the actual destination at entry to expand and the addresses of the automatic expanded variables at the three expand_line call sites. It checks the next append against that destination. Only the ordinary source-line route exercises all these checks in the supplied fixtures.

A recursive child has a different destination. At 414 the caller passes the expansion field of an argument. Its descriptor interval starts at `48 * slot + 16` and covers 24 bytes in the live argument family's current allocation. The witness searches the remaining initialized slots of suspended callers by typed address. It requires exactly one owner, a covering environment edge before traversal and inclusion afterward. Storage for an allocated token prefix has an independent backing owner and event. No interval gives permission to read structure padding or dispose of the enclosing argument.

| Observation | Previous outer coverage | Current outer coverage | Additional result |
|---|---|---|---|
| Minimal macro | 0/1 | 1/1 | 43 edges, one resumed pop and append |
| Selected header | 0/8 | 8/8 | Two resumed pops |
| Failed header | 0/7 | 7/7 | Partial output remains subject to cleanup |

The seven embedded observations revisit two destinations. Four observe one empty destination in the successful header. Three observe the other with the prefix `[start]` on failure. Giving an embedded descriptor a second identity fails. The four successful inner J counts progress from 62, 61, 60, 59 at GD34 through 64, 63, 62, 61 at original GD35 to 65, 64, 63, 62 after the additional outer edge. The omission is resolved for these observations. The wider 05c obligation also covers other state and possible indirect writes.

Each observed destination starts empty. An activation records the family and slot on entry, before the first cleanup snapshot. It increments the expected generation only when an actual append exhausts the previous capacity. The first append allocates 16 cells. Further appends within that capacity preserve the generation. The observer compares this history with the backing registry at each cut. A change to the registry alone fails even if the graph faithfully copies the changed number. The shared backing check for publication, optional selection and scanner return checks base, owner, event, capacity and initialized extent. After compaction the initialized extent can exceed the logical length.

## What the operand checks establish

The [syntax-tree check](../../../verification/gd35/descriptors.c) follows references by parameter declaration identity. All three uses of substitute's output parameter forward it to add_replacement. The fold has four data reads, one compacting assignment and one address passed as argument five of paste. All five uses of that parameter in paste are assignment destinations, including the field writes. Thus these direct uses cannot publish the destination pointer to a service. The checked push implementation is still the sole direct backing replacement.

The [resource replay](../../../verification/gd35/transport.h) requires the accepted fold certificate and the [service source checks](../../../verification/gd35/services.c). It reasons about arbitrary lengths admitted by the vector and overflow guards. At a write to cell d, the two byte intervals [0,88d) and [88(d+1),88n) partition the initialized storage outside the destination. The copy rule allows a self-copy after capture. In the paste arm, d is used−1, the operator is at i, and the unread right is at i+1. The coefficient checks put the operator, right and unread suffix outside the left write. A read share still held by another party prevents exclusive write permission.

For a valid earlier symbol j, the entry j is inside the transported prefix even when the entry array grows. A new key writes count+1. Rehash replaces bucket storage. Neither operation replaces the arena bytes referenced by the earlier entry. In an existing chunk the aligned start of a new allocation is at or beyond the prior used end. In a new chunk freshness supplies disjointness. A file view obtains no pointer into either table. Under the allocator contract, the occupied-prefix invariant, legal query inputs and no unmodeled writers, these steps preserve earlier file and arena spelling intervals. Induction over such operations permits a second query to intern new bytes without assuming that old entry pointers survive. These are source deductions with checked arithmetic and syntax, not a general C execution proof.

The [live checks](../../../verification/gd35/access.h) begin at actual publications. They carry the destination's backing owner, generation and initialized extent across appends, and check disjointness against other observed backing bases. At 462 the checker models each other initialized cell as a residual claim. It checks both captured operands, the actual left output address, both text results after the second query and the earlier symbol meanings after scanner cleanup. A failed scan must leave the original word intact. The [spelling witness](../../../verification/gd35/spelling.h) tracks the service, file or generated key, base, extent and exact interval. The line lifetime is a local observation epoch under the no-reset premise. It does not establish general allocation history by address equality.

| Fold | Left | Right | Outcome |
|---|---|---|---|
| Optional at 502 | 536, wid, file [82,85) | 536, ge, file [86,88) | widge |
| Enclosing body at 561 | 508, widge, generated [0,5) | 546, t, file [49,50) | widget |
| Failed optional at 502 | 536, +, file [88,89) | 536, x, file [90,91) | SC0029 |

At [line 508](../../../src/front/pp.c#L508), an [intermediate observer](spelling-trial.md) reconstructed the spelling from the copied value. Changing only the saved lifetime of the optional result before the copy passed twice with identical output and diagnostics. The regression now requires rejection before the append. The observer checks the completed fold, source backing generation, initialized slot, spelling and token value, allowing the spacing change at 506. The spelling bytes belong to a file or interner arena, separate from the temporary vector.

In the successful header the outer `int` is occurrence 1. The first paste takes 2 and 4 around operator 3 and produces `widge` at 5. The copy at 508 creates 6 with parent 5. The observer saves the expected parent before the append and retains it by occurrence after the optional storage is freed. Both publication and consumption check that exact parent. An earlier occurrence such as 1 fails even with identical spelling bytes.

## Independent fixture replay

The [reader](../../../verification/gd35/live.c) runs without the observer's activation, backing or slot tables. It checks the three headers byte for byte and uses the same preprocessed production grammar as resource replay. The two fixtures that exercise paste run in order in one process. Their certificate contains 19 occurrences and three paste attempts. Replay checks the expected call nesting and publication sequence, spelling text and intervals, and derives each successful concatenation from its operands. It reconstructs the source of the 508 copy before consuming the proposed parent. At each paste it rechecks read and write access, the two residual ranges and the absence of a reported interior loan under the GD31 rules.

For each cleanup, replay derives the required intervals from earlier entry and append events and the fixture's expected pending word. It checks direct edges, validates the retained set by GD34 closure and checks disposal of the designated owner. The full graph and proposed retained list travel separately. These checks still trust the observation of concrete addresses, service identities and effects outside the recorded state. They cannot exclude unobserved aliases. The reader limits owner IDs to 1–1023 and graphs to 256 edges for this fixture format. These bounds do not constrain the separate arithmetic argument.

The original GD34 word cannot distinguish a wrong copy parent or a spurious output growth. The new certificates are additional files. The six initializer orders assign the first three interner keys in different orders, so their graphs can differ in spelling extents. Each order has its own [digest](../../../verification/gd35/resources.sha256). The historical words and diagnostics still agree byte for byte. The original 15 negative cases perturb the paired record and require exit 84 at the specified row and operation. The corrective suite adds 14 rejected records and two consistent renamings across both fixtures.

The live witness is intentionally limited to non-EOF operands with file or generated spellings in these headers. It rejects unsupported origins. The abstract positions checker retains its separate empty and failure rules.

## Scope and replay

The new results narrow 05b, 05c, 06a and 12b. A full writer share is still conditional on exclusion of hidden aliases. Legal entry states, host formatting success, all scanner constructors and recursive service frames still need independent derivations. No general row closes, and the prefix remains 1056–1076. In particular, `--demand` still returns 75. It checks counterexamples to the weaker projection, not the new conditional argument.

Run from the project root with the pinned Fil-C installation.

~~~sh
make -j6 verify-gd35
build/tests/gd35_derive >build/gd35/repeated.cert
build/tests/gd35_replay --resources build/gd35/repeated.cert
build/tests/gd35_replay --live min build/gd35/min.live
build/tests/gd35_replay --live pair build/gd35/pair.live
build/tests/gd35_replay --live pair build/gd35/CBA.live
build/tests/gd35_descriptors
build/tests/gd35_regression
~~~

To derive a new paired record, pass a fresh path to `build/tests/gd35_observe --record PATH`. Append `min` for the minimal header. The historical word remains on stdout. The regression matches the entire omission sequence for each fixture, including the exact position of SC0029 between the eight success and seven failure observations. For individual negative controls run each command separately.

| Command | Required exit | Rejected condition |
|---|---|---|
| `build/tests/gd35_control min` | 74 | Input descriptor absent |
| `build/tests/gd35_replay --demand` | 75 | Position information alone |
| `build/tests/gd35_observe --omit-output min` | 76 | Outer destination absent |
| `build/tests/gd35_observe --duplicate-output` | 77 | Duplicate embedded owner |
| `build/tests/gd35_observe --loan` | 78 | A one-byte retained interior in the left slot |
| `build/tests/gd35_observe --readonly` | 79 | A readable left slot without write permission |
| `build/tests/gd35_observe --stale` | 80 | Spelling view with an earlier lifetime label |
| `build/tests/gd35_observe --stale-copy` | 81 | Stale optional result immediately before publication at 508 |
| `build/tests/gd35_observe --wrong-parent` | 82 | Earlier unrelated occurrence substituted at 508 |
| `build/tests/gd35_observe --late-parent` | 82 | Copied parent changed before the enclosing paste |
| `build/tests/gd35_observe --wrong-source` | 82 | Completed optional occurrence changed before selection |
| `build/tests/gd35_observe --false-growth` | 83 | Registry generation advanced without output growth |

These controls change only verification state. None demonstrates a production failure.
