# Core 1 fixed-array read preservation

For every Word index i in [0, 2³² − 1], and every initialized three-element array A of Words, assume A is live and independently known to occupy an authorized sequence of twelve bytes starting at its base. A Word occupies four bytes. Under the Core 1 read rules, evaluation either produces Bounds without touching A, or returns A[i] and its single memory operation is wholly within A. If address formation needs an actual machine address, that base and its one-past extent must be representable.

## Operational rules

- If i is less than 3, the guard succeeds and the operation reads the half-open relative byte range [4i, 4i + 4). The returned value is the Word stored there. Initialization and absence of competing mutation are hypotheses.
- If i is at least 3, the operation yields Bounds before address formation or a read.

The cases are disjoint. The certificate covers the whole index domain with two adjacent closed intervals. Its checker verifies ordered coverage with neither gaps nor overlaps, the rule's guard on all members of each interval, and the last read endpoint. For a read interval [l,h], monotonicity of multiplication by four and addition gives 0 ≤ 4l ≤ 4i and 4i + 4 ≤ 4h + 4 ≤ 12. For a trap interval, its lower endpoint ≥ 3 implies the trap guard for every member. All checker endpoint calculations use 64-bit values with representable bounds. The checker rejects a partition with a hole, an out-of-bounds read leaf, and an in-bounds trap leaf.

The checked partition establishes the universal claim for this read rule. It does not enumerate 2³² concrete executions and does not depend on an interval certificate for a particular program. For enclosing Core 1 syntax, structural induction gives the conditional preservation corollary: evaluating operands that produce a Word can invoke the read theorem at any occurrence, while propagated traps perform no new read. That structural induction is a documented mathematical argument. The checked proof is the fixed-read lemma.

Trusted assumptions are the stated operational rules, integer monotonicity, the checker and Fil-C execution, the relationship of the stated rule to the Core 1 reference operation, and the live initialized object hypothesis. Relating a production address calculation, its guard and its allocation to those assumptions is a distinct compiler proof obligation. This theorem establishes one model-scoped obligation within MSC-001 and MSC-013. Zero whole compiler invariants are counted as proved.

`make verify-proofs` runs the proof checker independently of the compiler and also runs the separate refinement tools. [Partition certificate](../verification/fixed_array_bounds.cert) · [Independent theorem checker](../verification/check_bounds_theorem.c) · [Compiler boundary](COMPILER_REFINEMENT.md)
