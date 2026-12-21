# GD38 independent acceptance and continuation

Read [the theorem and its scope](lexical.md) before using the status table. The [earlier hypotheses](../gd37/freeze.md), [constructor demand](../gd35/operands.md) and [host restrictions](../gd27/boundary.md) apply unchanged.

## Replay on a stable checkout

Use the [storage rules](../../STORAGE.md). In a fresh checkout after recording the opening forecast, first build the small monitor with `make -f verification/storage.mk storage-guard` or use the already verified guard. Set LOG to a fresh absolute filename in private evidence storage. Budget here is a deliberately conservative example for the focused build, in GiB. Recalculate on the current filesystem.

~~~sh
build/tests/storage_guard 6 "$LOG" make -j6 verify-gd38
build/tests/gd38_derive >build/gd38/rederived.cert
cmp build/gd38/lexical.cert build/gd38/rederived.cert
build/tests/gd38_check build/gd38/rederived.cert
build/tests/gd38_regress
build/tests/gd37_seed_replay build/gd37/seed.cert
build/tests/gd37_check --remaining build/gd37/argument.cert
~~~

The one checker validates the source, lexer, width, hide, permissions, seed reversal, collection, publication and residual in that order. No switch can skip earlier steps. The guarded aggregate also runs the actual seed observer, the GD26 lexer and GD28 spelling prerequisites, GD37 and its historical readers. For the full campaign follow [preflight](preflight.md). For standalone replay supply the GD36 inventory printed by `build/tests/gd36_check --inputs`, the GD37 manifest and files it lists, GD37 reader and argument certificate, GD38 executables and lexical certificate. Run from the extracted root. For the finite observer and rejection controls also include the GD37 seed tools, inputs and generated seed certificate. Use independent writable copies. Keep all files stable throughout.

The derived stream is an untrusted proposal. Version GD38/1 has ordered, LF-terminated records and no suffix. Natural coefficients have canonical decimal syntax up to four digits, no sign, no leading zero on a positive value. Each affine row lists the coefficients in x,y,z,t,spare,1 order. See [the reader](../../../verification/gd38/check.c) for grammar, [source rules](../../../verification/gd38/source.h) and [route rules](../../../verification/gd38/route.h) for elimination. Coordinates are fresh at each new universally quantified lemma. The largest coefficients admitted to substitutions are bounded by previous equality checks. These bounds are on proof encodings only. The independent checker recomputes the equations from its own premises. Exit 0 accepts precisely the printed scope, 1 identifies the current record and rule at detection, which can follow the altered row, 2 is a prerequisite, usage or I/O problem. The [negative controls](../../../verification/gd38/regress.c) require exact diagnostics, including a read failure distinguished from false mathematics.

|Classification|Acceptance|
|---|---|
|Observed execution|A seed observer trace alone|
|Independently checked finite|Four such runs and ten negative controls at the unchanged GD37 scope|
|Conditional implication|Stack rank for a general guarded prefix, separately from service and control applicability|
|Universal local|File copy and table arithmetic, constructor intervals, loan algebra and reverse slot equation under their stated premises|
|Restricted production|K-stars family in [E–O](lexical.md), via reviewed pinned-C transfers and checked obligations|
|Original domain|Open. The historic GD35 demand returns 75, GD36 and GD37 production demands return 86. No new acceptance depends on the value of the historical elimination count.|

## S · Trusted core

|Layer|Before|GD38 change and limit|
|---|---|---|
|Primitive mathematics|GD31 live events, initialized typed point access, two shares, retirement and GD36 natural affine equality and order|No axiom added. GD38 composes Store31, Drop31, join, combine, release refusal and checked substitution. The event symbols are an injective renaming of simultaneous roles. They carry no physical observation.|
|Source interpretation|Reviewed C transfers, allocation freshness, host streams, ABI, interner contracts, pinned layouts and hash binding|The same type of review is now also required for the registration and K-stars grammar, source writes, guarded control and service exclusions in E–K. File hashes establish revision binding. Source semantics still require review.|
|Inputs|Prior checker and stable complete inputs|GD37 reader runs and checks its entire subject plus GD36 replay. GD38 pins the subject manifest and the 330-byte GD26 certificate by digest. Standalone uses this established lemma. The aggregate rechecks it.|
|Discovery|No acceptance authority|derive.c and regress.c remain outside acceptance. No observer truth flag, postulated live token or required zero-elimination result.|
|Acceptance code|Existing GD26–37 readers and shared process harness|Adds check.c (105 lines), source.h (116), route.h (236), 457 physical lines including comments. The new control interpretation requires review. It provides no independent C front end. No earlier checker removed.|
|Host, services and attribution|Physical object attribution, completeness of supplied observations, actual service applicability and absence of hidden effects as recorded in [prior trust](../gd37/trust.tsv)|No global assumption removed. The direct derivation does not require complete observer traces. Indirect effects and recursive return obligations are still outstanding.|

**Soundness of the additional deductions.** Nonnegative coefficient comparison implies pointwise order on natural valuations. Substitution is linear expansion of a partition such as r=k+1+s. The predecessor equations in K–L are valid at zero and preserved by one more successful append/pop. The full-width map distributes over disjoint bits. One byte proof generalizes by arbitrary choice of initialized coordinate, without creating a separate owner per coordinate. The control cut uses structural cases of the fixed prefix, the three parameterized runs and delimiters. Checks on offsets, label alignment, interner equality, slot ranks, file event and thresholds instantiate these rules. The checker does not independently prove memcpy's semantics, scanner case completeness from raw C, all caller effects or physical lifetime. Those are explicit parts of the source and host interpretation. The earlier four-run recognizer has no induction variables, so accepting its observations repeatedly could not discharge this implication.

## First open implication

**03a.** Every accepted nonempty argument slice denotes the same ordered raw occurrences up to last read. Use every private execution, finite prefix, dynamic read_args success, argument k with count>0, index j<count and intervening cut through the final read, including failure prefixes, per the [quantified specification](../gd37/freeze.md). Require the payload as well as the slot. No generalization from the number of matching fields.

On this implementation, fix the unedited constructor and consider the **first preceding 598** excluded by guarded(). A minimal illustrative predecessor is an active ordinary window `M ( wid )` after object definition `#define M K` and the same K definition. At 593 M is popped above the reverse suffix. The lookup at 595 succeeds, the guard at 596 holds, M is visible and object-like. Its expansion can push a scheduled K before the pending parenthesis. This is a source-derived candidate under successful scanning and directive processing. The checker does not prove reachability of that two-definition state. The direct single-definition predecessor is proved under the guards. At the smallest parameters r=p=l=0 the accepted window is K(wd), with wd in slot 1 above the closing delimiter and an empty raw vector before its first push. The separate observed nested cases do not establish this general predecessor.

The needed step is to transport the same registered file event, initialized byte point, ordinal, inverse and read ticket for each pending suffix slot across 598, including 572, 579 and 581–584, while realizing the exact successor stack and legal failure disposal. On an enabled K, 422 must consume the corresponding delimiter and 425 must still read that actual slot in the same activation heap. In a general invocation a child can consume part of the suffix itself. Restrict the first lemma to a non-consuming object macro. The single push at 579 for this definition exactly refills the slot vacated by M, so the input backing cannot change. A longer replacement may require renewal. The watched slot can remain a lexical token with null hide while the scheduled name requires a new hide history. Matching spelling or the old address cannot establish that join.

The rank induction handles 600 and read_args separators, but has no step for a new pushed prefix. The GD37 storage lemma needs the actual input occurrence and excludes a proof of referents. The constructor lemma has no inverse through a generated successor. GD36 restrictions require one compatible witness. GD32 return classes are conditional, and a recursive return cannot be assumed. This is a service/frame and concrete correspondence gap, with no identified contradiction or need for a stronger host assumption. No new infrastructure or wider fixture sweep is indicated.

**Smallest next objective.** For the object macro above derive the actual definition, one scheduled token, distinct source and replacement references, hide introduction, unchanged input backing and rejoined suspended file loan. Prove the prior initialized suffix at all performed steps and identify the new top. The fresh counter admits both charges and the simple body has no ordinary failure. Allocation abort has no successor. Use a separate case for longer or refused replacements. Accept only if the independent reader rejects a changed suffix event, a revoked loan and an invented hide parent, then applies the guarded rank result on the post-579 stack with the new K provenance and GD37 445 on the successful branch. This would address parts of 05b, 05c, 06a, 12b and 12d. General nested 414, 03b–c, 06b, 09b and 12c remain separate.

Other families still need their own introduction and service arguments. Prepared expressions at 868 may include rewritten defined results. Include and embed expansion at 930 and 998 has additional source and caller state. A cached argument from 414 needs successful result authority. Raw selection and ordinary copies preserve origin only with actual live referents. Optional copies at 508 need the surviving fold. Formatting at 301–302 and generated spelling at 340 and 389 need interner history. Paste scan at 325–346 cannot borrow a retired temporary. Stringification needs exact byte counts. Nested substitution and 579 require the actual merged or surviving history. These classifications overlap.
