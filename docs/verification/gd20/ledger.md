# Accounting and evidence limits

GD19 named one remaining composite condition for h. The pre-edit ledger in the review at analysis/before splits it and its supporting arguments into eleven local obligations with stable identifiers. These are GD20 measurements of the GD19 starting point. They were never eleven published GD19 assumptions. The local and strict indexed inventories are unchanged. The graph shares GD-01 with both, reuses the discharged padding arithmetic and requires neither local-loop bitset import. The two loan helpers do not establish the storage frame for h.

|Measure|GD19 reconstructed|GD20 replay|
|---|---:|---:|
|Unresolved composite production premise|1|1|
|Open subsidiary obligations including applicability|11|5|
|New local rules accepted|0|6|
|New local premises added after baseline|0|0|
|Net local obligations replaced|0|6|
|Net top-level production premises eliminated|0|0|
|Direct edges / reachable ordered pairs|36 / 114|36 / 114|
|Trusted nodes including kernel|3|3|
|Machine-checked standalone nodes, arithmetic and abstract frame|2|3|
|Potential upstream callers, proved / open|0 / 10|0 / 10|
|Entry sites, applicability proved / open|0 / 4|0 / 4|
|Candidate write rows, universally proved / unproved|unmeasured|0 / 6716|
|GD19 stack constructors, conditional|4|4|
|Additional byte action cases checked|0|7|
|Remaining complete production induction|open|open|
|Universal production families|0|0|

The eleven comprise six rule obligations and five production applicability groups. Node counts are by proposition, not statement frequency. Of the new rules only the abstract frame implication stands alone. The others use declared source interpretations and represented inputs. The graph counts dependency pairs, not theorem instances. No numerical assignment of exact relevant writes is justified. The slice overcounts and can omit indirect targets. The full AST projection is available separately. No claim is made that the five groups are a logically independent minimum.

|Originally open node|Replacement replayed in gd20_check.c|Still needed for application|
|---|---|---|
|init|source20 and inherited initializer decoder establish empty embedded arena before interner binding|valid caller objects and effects after binding|
|extent|intervals and inherited allocator decoder give bounded suffix or fresh prefix|valid chunk list, service, supported alignment and subsequent write confinement|
|frame|intervals and history establish pointwise noninterference for disjoint subranges|production alias or separation evidence|
|chain|prepend, history and GD19 push/pop check the abstract extension and byte-class invariant|faithful mapping of every operation and live reference|
|suffix|positive count and array bound entail a representable last index and decreasing count with GD19 loop operands|valid vars allocation and initialized prefix|
|table|source20 and transitions check empty, failed and successful allocation before publishing the MIR function table|valid TU, stable counts and output storage|

All six use the GD20 certificate and the shared trusted foundations in rules.md. The certificate graph records the exact subject and dependencies. These are local results. The composite shared-arena production frame remains an assumption.

## Outstanding production obligations

1. **merge** — For every successful source parse, retain readable, initialized, disjoint declaration vectors through the merge. Prove the sum and each destination subrange are representable. In src/driver/frontend.c, frontend_parse computes total and later executes memcpy(fe->tu.decls + at, units[i].decls, units[i].decl_count * sizeof(ScDecl *)). The local difference proof needs the real lengths and owners. The first focused producer subgoal is that at src/front/parse.c line 2148, every step of out_tu->decls[--index] = tag->decl has index equal to the remaining finite all_local_tags length, positive for a non-null tag and within the allocated extent. Track insertions, aliases and local_tag_count through all parser branches, prove count addition representable and lift a list-length invariant across loop iterations. This establishes one required subrange, not the whole frame.
2. **prior** — Establish that the other writers before pass_mir, including callbacks, preserve the arena generation, headers and published storage. Include main resuming after layout output and the review path through sc_review_choose and check_choice. The dispatch result alone gives no alias contracts.
3. **nested** — Recover live object bounds for reallocating arrays, stores via lc, expression helpers, deferred actions, labels, switch queues, diagnostics and pointers into the arena. The context scan excludes explicit rewrites of selected fields. It cannot identify all derived aliases.
4. **control** — Compose these contracts across caller cuts, return edges, recursively lowered statements and deferred plans. The required induction is over syntax and finite traversal prefixes, with a justified invariant for reentry. Lexical pairing cannot supply its premise.
5. **consumer** — Show that all published scope links are valid for the correct activation throughout downstream reads before frontend teardown. Include the region checker and error exits.

The limitation is the missing translation from production lvalues and control flow to bounded regions and live value invariants. No violation in the merge or tagging code is inferred from an absent proof. A missing proof about a concrete write cannot be replaced by testing larger inputs.

A separate review tool, build/final/tag_audit.c, checks the abstract parser suffix calculation. It binds the omitted initialization fields, count increment in sc_parse_block_item, fresh-list constructor, traversal field and predecrement store to the preprocessed parser. Starting with count equal to list length, a **completed and framed** insertion adds one to each. For any number of tags and ordinary declarations, let r be remaining tags and w the already written suffix. Index r−1 is nonnegative on a nonempty list, with slack w + ordinary to the last slot. Advancing through all and decrementing index preserves the equation. Fifteen operand substitutions fail. To replay this supplemental calculation inside a review run build/final/tag_audit build/gd20/front/parse.i. The review tool does not participate in promotion. The smallest residual is the **frame across the insertion**, especially the call to sc_intern between incrementing local_tag_count and linking the tag. Show that it and the two intervening allocations preserve the saved list, counter and allocation ownership through all derived writes. Also prove count representability. Token occurrence counts do not discharge this. No further elimination is counted.
