# GD22 dependency accounting

The [global dashboard](dashboard.tsv) retains the prior denominators. The unchanged production definitions, graph and projected candidate writes compare byte for byte with the GD21 files. The [history output](history.tsv) connects five views. Run the normal Make prerequisites before reading the dependency results.

| View | Evidence | Direct edges | Reachable pairs | Unresolved |
|---|---|---:|---:|---|
| Local | [25 leaves](../gd21/local.tsv) |151|988|0 indexed imports|
| Strict | [27 leaves](../gd21/strict.tsv) |153|1,018|helper-union and helper-assign|
| h | [Primitive graph](../../../verification/gd20.tsv) |36|114|5 of 11 subsidiary goals and 1 parent|
| Typed storage | [Supporting graph](../gd21/support.tsv) |23|110|mask 31|
| Interner | [Node specifications](dependencies.tsv) |42|137|mask 7|

The last graph is new. Its 18 nodes include the inherited root, ten locally checked component nodes and seven open or dependent nodes. The root imports the older replay records, including their open classifications. It grants no acceptance for an unresolved result. Edges are checked against required predecessors. Strict order excludes cycles, and transitive masks propagate through both the production-history and parser goals. The graphs share dependencies and their counts must not be added. The [A–T decisions](primitive-h.tsv) preserve A, B, E and T locally. The six GD20 rules and eight GD21 groups remain available. Padding remains the sole strict historical elimination. No helper assumption was added or reclassified.

The original interner blocker is a single component of MERGE, not a twelfth h obligation. GD21 did not have a separate indexed graph of interner assumptions. GD22 retained this parent, made three inherited requirements explicit and discharged none of them across all production histories. No new independent premises or trust nodes were introduced. Gross and net interner elimination are both zero. The local model derives its initialized-prefix selection, vacant placement, cyclic visit and relative publication facts without taking those conclusions as input. They cannot be subtracted from the production assumptions.

## Production projection

The [source baseline](source-baseline.txt), [older name filter](call-projection.tsv) and [52 candidate write rows](write-projection.tsv) preserve the starting observations. The name filter returned 80 rows of the historical graph. The new projection reads effects at individual sites. These counts measure different things.

| Count in the unchanged GD21 and GD22 production units | Observation |
|---:|---|
|55 / 45|Units scanned / units declaring the interner type|
|43 / 3|Typed ScInterner member expressions internal / external to the implementation|
|3 / 40 / 86 / 3|Direct initialize / lookup-or-insert / accessor / destroy call sites|
|68 / 24|Distinct file and caller pairs for those 132 sites / for the 40 insertion-capable sites|
|335 / 18|Arena and other selected interner helper calls|
|48 / 4|Non-call candidate rows in intern.c / remaining historical free and realloc rows|
|394|Names with nonempty propagated possible effects|

Counts for the earlier source are retrospective because the source stayed identical. The exact count of applicable writers, operations or callers including all aliases is unknown. Universal credits for each are zero. A write can occur through an ordinary pointer even when no interner field name occurs. Three external member reads are visible in DWARF, type checking and object encoding. They neither establish the irrelevance of other writes nor exclude hidden aliases. The earlier 6,716 candidates remain fully accounted for, including 27 conditional bindings, 129 selected unresolved and 6,560 unclassified. All remain universally unresolved.

Rows beginning with site identify role, AST, row, file, function, effect kind and projected expression. Field rows locate typed projections. The possible-effect bits are read 1, extend 2, arena allocation 4, lifetime end 8 and initialization 16. The least union closure runs over 5,018 historical graph rows. Merging equal static names can overestimate effects. Omitted indirect edges can underestimate them. Seven frontend functions have mask 7 including sc_preprocess_file and sc_parse_block_item. The graph residual 7 has a different meaning. It combines open external writer, caller input and last-use proofs. The [operation and lifetime summary](operations.tsv) and [caller requirements](caller-premises.tsv) interpret the projected rows. The [40 operand records](argument-sites.tsv) use preprocessed line numbers and independently compare per-unit direct-call counts. No nonliteral is credited with full applicability.

## What would close the next step

At sc_pp_text, follow each raw token's file ID and byte interval through sc_pp_expand_line, substitutions, rescanning and both stringification passes. Prove an append to the source manager preserves the content reservation even when the array of file records moves. Reacquire the file record after any replacement. The step needs indexed simulation of source records, nested token vectors and their assignments. It also needs bounds on capacity doubling, the input length plus one and the line-index construction in src/common/span.c. The spelling arithmetic in the review discharges the effect of narrowing on range containment only. It does not prove equality of the bytes selected after narrowing.

The other explicit obligations are a frame for every intervening indirect write to shared arena metadata or published bytes and a last-use theorem for returned references. These include paths through error handling and translation-unit transitions. The first source-level dependency is not satisfied merely by assuming a valid table when sc_intern is called.
