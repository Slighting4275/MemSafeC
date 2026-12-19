# MSC-024 GD4 condition witnesses

[Results and reproduction](verification/adac849.md) · [Premises](verification/gd4/gd4-premises.tsv) · [Added dependencies](verification/gd4/gd4-new.tsv) · [Routes](verification/gd4/gd4-routes.tsv)

## Where a decision comes from

Safety MIR records reads and an initialized result, then a pair of labeled edges. It does not execute an integer comparison. In [lower.c](../src/mir/lower.c#L180), sc_mir_term_condition publishes the branch. sc_lower_expr at line 442 publishes the result of sc_lower_expr_impl after evaluating its children. Both callbacks require SC_VERIFY_CONDITION. The if and while sites are lines 1300 and 1354, short circuit is line 880. Release and debug builds retain neither callback. These sibling projections all start from the checked frontend.

    source bytes → independent grammar and value rule → truth and continuation
          ↓
    checked AST → observed expression returns + MIR terminator → origin + move solutions
                → original LIR → optimized LIR → symbolic paths
                → generated C23 → typed comparison form
    recorded observations + source + generated C23 → standalone verifier

The observer requires pointer equality with the statement condition and consecutive returns for its left operand, right operand and result. It records the actual local numbers, site, opcode, function, block, successors and statement count. sc_moves_fixpoint supplies two masks of INIT at block output. The verifier demands the independently expected masks, ordered reads, result initialization, declaration coordinates, successor effects and matching branch. No truth bit supplied by the extractor determines the answer. The ordinary GD3 image must also equal the observer build's GD3 image byte for byte. This checks agreement for those subjects. Callback fidelity, serialization and the connection of the observed build to ordinary production remain trusted.

## Restricted branch rule

Admission fixes the source bytes in [gd3.sc](../verification/gd3.sc) and [gd4.sc](../verification/gd4.sc). The old grammar verifies twelve comparisons. The two additional bodies are climb and mix. Parameters are distinct initialized local cells 0 and 1 in a fresh activation. A dynamic key is the activation, static condition and natural visit index. In that environment read x then y exactly once, promote as specified below and evaluate the source relation. The true continuation is the first label, the false continuation the second. Consumers use the same operands and result. For mix the two returns are 17 and 29. For climb the true side updates x and the false side returns 17. At the branch, both parameters and the comparison result are definitely initialized (mask 7). The loop's two body temporaries can also be initialized on reentry (may mask 31). They cannot supply input operands in the witness. There are no borrowed, arena, owned or deferred resources in this scalar rule. A separate ownership test cannot populate these components of this theorem.

[gd4_width.c](../verification/gd4_width.c) checks live production projections for eight conventional integer types in every ordered pair and six comparisons. Promote smaller integers to signed 32 bits. The common width n is 64 if either operand has width 64 and 32 otherwise. The comparison is unsigned iff a source operand of width n is unsigned. Extend each input to n using its own sign, then canonicalize to the comparison register using the common sign. The checker compares this specification to sc_arith_plan and follows every bit through private slots, loads, copies, extensions and constant shifts. Input bit labels are distinct even above a narrow argument. An induction on instructions establishes that equal labels give equal values for every assignment. It checks the opcode, JNZ input and both constant returns in each LIR phase, the checked parameter types and identities, MIR events and return sites, and emitted C operand capture and common type. This is symbolic verification of those generated graphs, conditional on the transfer rules, ABI and C23 type semantics. It runs separately from offline replay. Explicit casts, enums, nonstandard widths, arbitrary arithmetic, masks and native 128-bit lowering remain outside this result.

## Loop invariant and dynamic instantiations

At the condition in climb let X and Y be arbitrary unsigned words. Entry links these to the two argument cells. On the original body edge require the two private addresses and their contents X and Y. On the optimized edge require register 12 to contain X and register 1 to contain Y. Clear every other symbolic fact before checking the inductive step. Under X < Y, X cannot equal UINT64_MAX. Hence X+1 is exact. The body must compute that value, preserve Y and test the new pair either at the original header or on the rotated optimized edge. The true edge reestablishes the invariant with X replaced by X+1. Both false edges reach the verified constant return. The MIR write and reentry and generated C loop must realize this recurrence. Base plus closure yields preservation for every finite prefix, including zero iterations. This gives no termination result for arbitrary loops.

The seven trace records specialize the schema at (1,4) and (2,4). Only the first call occurs in main. Replay recomputes the activation switch, counter reset, visit increments, current and next values, live mask, empty loans and drops, and destination. Even two true visits with identical static coordinates cannot exchange records. Nested loops, break, continue, effectful updates, loop-carried loans, exceptional exits and terminal cleanup require further invariants.

## Ownership, demand and effects

[gd4_state.c](../verification/gd4_state.c) checks a pointwise induction using the production sc_mv_join and sc_mv_join_may. Start with unreachable and append a concrete uninitialized, initialized, moved or dropped coordinate. After a nonempty list, definite INIT means every row owns that coordinate and possible INIT means some row does. Closure is checked for every incoming abstract value. Apply the argument independently at every root of a finite product of distinct independent cells. Concatenating disjoint products preserves each coordinate. Retain the same selected row across all coordinates. A Cartesian product of possible facts would admit invalid combinations. The model needs linear work in rows times roots and one pair of summaries per root. The closure checker itself uses a constant finite alphabet.

Given the selected row's live bit, sc_record_owns and sc_exit_drop_plan must select always, skip or the named flag, and select exactly when live. This assumes the runtime flag equals that bit and one cleanup visit per responsibility. The Pair fixture separately checks generated flag identity and transitions, branch operands, conditional moves, both cleanup results and four negative flag edits. The fifteen two-root disjunctions remain exhaustive. This does not prove arbitrary member layout, partial-field transfer, nullable or aliasing subobjects, repeated flag allocation or exactly-once execution of arbitrary destructor bodies. Replacement still requires operand evaluation, capture, installation and destruction in that order.

For loans and empty the observed branch must use the flag parameter. GD3's children and joined backward demand are checked with that condition site. Existence of a demanded descendant on either successor prevents unconditional restoration. General loop demand, generation invalidation and physical origin inclusion remain open. Existing S05 arena and packed-layout proofs retain their original premises. S11 solver convergence cannot supply body effects and S12 selection cannot supply surviving writes.

The effects fixture checks call locations, an optional RHS edge for AND and OR, and an independently constructed trace for six inputs and down(4) through its base case. These are bounded observations. General recursive frames, mutual recursion, returned origins and terminal prefixes remain conditional. The values fixture compares all 65,536 int8/uint8 pairs against widened comparisons and checks 100 pairs of binary64 encodings by independent rank, treating signed zeros as equal and the two quiet NaNs as unordered. It covers signed minimum subnormals, units and infinities. No signaling-NaN, exception, conversion, rounding or universal floating theorem follows.

## Replay boundary

The little-endian host image in gd4_format.h contains version 4, fourteen Origin records, two GD3 Subject images and seven Step records, in that order. Replay also needs the GD3 image and both original and emitted source pairs. Exact size and independent source matching bind this format to those inputs. No certificate proves its own extraction. The checker uses gd3_check.c, enum and record headers, host file operations and Fil-C. It does not invoke the production frontend or the proposal code. The live width, flag and solver tests are additional checks. Replay returns 0 on success, 1 on invalid evidence, 2 for unsupported source, 3 on capacity exhaustion and 4 for usage or I/O failure. The build fails on any nonzero result. The twenty GD3 edits and twenty-eight GD4 edits cover malformed identities, order, masks, edges, signedness, width, back edge, activation, visit, live state, cleanup and result. No universal primitive family closes. The next dependency is an independently checked mapping of each condition result to the matching concrete activation and ownership row through a loop with a conditional move.

### Run the standalone checker

Generate once with `make verify-gd4`. With the files from the same build, run the two offline decisions without invoking the extractor.

```
build/tests/gd4_check verification/gd3.sc build/tests/gd3.c build/tests/gd3.cert verification/gd4.sc build/tests/gd4.c build/tests/gd4.cert
build/tests/gd4_flags verification/gd3_state.sc build/tests/gd4-state.c
```

The qualification package also contains a five-outcome probe. The original input returned 0, deleting the last byte returned 1, substituting the GD3 source for GD4 returned 2, appending a byte returned 3 and a missing image returned 4. The overlong-file probe is a deliberate capacity failure outside the accepted proofs.

### Traversal and exclusions

The production dispatch for condition labels also includes the ternary at lower.c line 1047, the second while-family route at 1369 and for at 1399. None inherits the climb invariant automatically. The source-to-branch proof has no rule equating switches, jumps, traps or cleanup exits to a two-way comparison.

The independent [address recurrence checker](../verification/gd3_address.c) admits the preprocessed function only with the complete expected enum. On a finite well-formed tree with valid list extents and active union members, the result is the disjunction of call markers along the listed paths. Calls return true immediately. Take follows its place. The empty initializer list gives false and appending a child adds its bit by OR. The eight fixed arities reduce by the checked truth valuations. Recursive calls and tail assignments decrease tree height, and list scanning decreases the remaining count. All remaining tags return false by the actual dispatch. In particular, this theorem does not say arena allocation or generic syntax is effect-free. A new constructor breaks admission until independently classified. A shared production child table alone could not establish the roles or distinguish address capture from suppressed evaluation. The release traversal remains unchanged.
