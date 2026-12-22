# GD41 semantic controls

[Accepted proposal](stack.cert) · [Checker boundaries](acceptance.md#u--independent-rejection-boundaries) · [Runner](../../../verification/gd41/regress.c) · [Guarded replay](preflight.md)

The runner reads the accepted proposal afresh and writes each changed proof to a new file. Each substitution below changes just the named row with valid numeric syntax. The expected result is exit 1, empty stdout and one stderr line with the three tab-separated fields `GD41 reject`, decimal row, and exact key, followed by LF. No cryptographic integrity failure precedes that check. These are the 22 targeted alternatives included in 397, alongside 375 tuple or affine coefficient mutations.

|Row|Key|Replacement payload|Lost obligation|
|---:|---|---|---|
|14|field.dispose|1|Descriptor cannot be freed independently of its record|
|17|ancestor.write|2|An older ancestor cannot keep the suspended field writer|
|25|source.older|1|Older shares overdraw the same read budget|
|34|retained.event|0 0 0 1 0 1|A transported rank needs the replacement event|
|45|caller.roots|18|The closed older stack remains a root|
|46|shared.links|2060|A shared edge cannot acquire inner cache ownership or retain its address|
|47|value.links|76|A copied value cannot point back into raw storage|
|48|selection.520|0|The surviving interior pointer cannot be omitted|
|49|params.414|66|Child must receive the enclosing field edge|
|55|retire.order|9 11 10 12|The family cannot retire before its cache|
|56|map.family|5|The child family cannot be the parent family|
|58|map.output|7|An inner destination cannot take the outer slot|
|74|nested.family|25|Fresh inner allocation cannot equal the live lender|
|82|IH.size|1 1 0 0 0 1|Same-size recursive evidence is circular|
|92|return.family|29|Restoration targets the lending family|
|93|return.child|31|A backing cannot stand in for the borrower|
|96|return.right|0|The parent still needs its disposal ticket|
|101|return.event|0 0 0 0 1 0|Rebuilding with a stale backing loses the current output|
|109|failure|1 1 1 1 1|Marked failed caches cannot be consumed|
|185|copy.parent|0 0 0 0 1 0|The same symbol at another rank loses occurrence ancestry|
|198|history.reuse|1|Equal hide contents do not permit reuse of an old constructor|
|233|domain|7|The two leaf proofs do not discharge a third production class|

The runner also requires the six independent diagnostic contracts below. Each stderr message ends with LF, with tabs between the logical fields shown. These cases do not count as semantic mutations.

|Status|Condition|Message fields|
|---:|---|---|
|5|Altered source subject|GD41 invalid source binding|
|3|Bad initial byte|GD41 malformed · 1|
|4|Removed end row|GD41 missing end|
|2|Directory supplied as proof|GD41 proof I/O failure|
|87|Unsupported demand|GD41 unsupported demand|
|86|Original production demand|GD41 unresolved · 05c · 414 arbitrary shared stores and suspended roots|

Rows use the accepted proposal's coordinates. The source.bytes alteration first conflicts at row 185 in the original development log, before further additions changed numbering. In the qualified proposal the expected diagnostic is word.bytes at 218, three rows after source.bytes at 215. The runner computes the actual line from the proposal. Rejection of changes to fixed transition tags checks the stated transition contract. It cannot detect an unlisted source operation or establish arbitrary C control-flow coverage. The independent source and lifetime review remains necessary.
