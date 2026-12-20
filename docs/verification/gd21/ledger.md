# Production applicability

The local and strict graphs remain those in docs/verification/gd20. The primitive graph is verification/gd20.tsv. The new supporting graph in build/gd21/result.tsv is separate and uses the GD20 replay as its root. Its 23 direct edges and 110 reachable pairs are not added to the inherited 36 and 114 because this graph summarizes the inherited graph and includes open applications. The eight local groups are layout, typed frame, probe, interner, insertion, history, suffix, and copy. These are component checks, not eight eliminated assumptions. The original composite and all five remaining groups remain. No new obligation or trust node is counted. No pending condition has been converted into an external service contract.

|Measure|GD20|GD21|
|---|---|---|
|Original / remaining subsidiary obligations|11 / 5|11 / 5|
|New obligations / internal assumptions|0 / 0|0 / 0|
|Gross / net subsidiary closures in milestone|6 / 6|0 / 0|
|Gross / net composite eliminations|0 / 0|0 / 0|
|Composite remaining|1|1|
|Direct / transitive pairs|36 / 114|36 / 114|
|Trusted nodes|3|3|
|Callers proved / open|0 / 10|0 / 10|
|Entry sites / MIR initializers|4 / 76|4 / 76|
|Candidate write rows|6716|6716|
|Proved irrelevant / universally relevant|0 / 0|0 / 0|
|Conditional bindings|33 group labels only|27 matched under new criteria|
|Unresolved / unclassified|no separate partition|129 / 6560|
|A–T checked locally|A B E T|A B E T|
|Universal|no|no|

The two former nested field stores in sc_parse_block_item are replaced by two additional aggregate AST rows. They are not new independent proof obligations. No new previously missed site is asserted. No old row is dropped from the baseline. The projected comparison in build/final/writes-before and writes-now uses file, function, operation and expression. Historical rows in analysis/gd20 are for comparison only. Any reapplication of the new matcher there is syntactic only. GD20 labels and GD21 conditional bindings are not comparable coverage figures. Old and current raw ASTs, effect rows, and source locations permit independent inspection. Row numbers are AST dump rows, not C line numbers. Operator projections omit some operands and call rows cover only selected memory calls as candidate writes. The call inventory includes other references. A may-call graph overapproximates some static names and may miss indirect calls. Unclassified includes potential aliases. No proof of extraction completeness or blanket disjointness follows.

## Residuals

* MERGE remains open. The producer must establish a represented, live unit and preserve every earlier unit through subsequent calls to frontend_parse_source. At src/common/intern.c in sc_intern_n, the read of intern->entries[existing] after loading existing from intern->buckets[slot] needs a live initialized entry with 1 <= existing <= count and a live string prefix. The capacity proof alone cannot derive this from actual earlier preprocessor and interner writes. Establish the occupied-slot-to-entry relation across initialization, rehash, hit, miss and every frontend call with access to the same instance. In sc_parse, the output of sc_parse_top_decl must be readable and distinct from protected tag declarations before d->tag_tokens and the other metadata stores. Prove the token copy's range and the effects of recursive returns. The production theorem cannot inherit these premises from a successful test.
* PRIOR remains open. Frame source management, diagnostics, symbol and type analysis, pass dispatch, resume and review paths across every reachable writer.
* NESTED remains open. Connect reallocating context arrays, deferred actions and expression helpers to live owned ranges and scope links through recursive lowering.
* CONTROL remains open. Derive applicability at all four sites and restoration cuts over all ten potential upstream callers, including dispatch and recursive returns.
* CONSUMER remains open. Show last required uses through region checking and failure paths precede teardown of the corresponding owner.

Original M1 and P2 gain local storage and construction checks. M2 gains guarded failure paths. P1 and V1 have no new full runtime result. H1 still requires four matching physical executions. R1 awaits external assessment. All remain incomplete.
