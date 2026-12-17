# Core 1 compiler refinement prototype

The compiler correctness goal is preservation of defined observations at each translation. A returned value and its preceding ordered effects, a first defined trap and its preceding effects, and divergence are distinct observations. The Core 1 grammar is pure and structurally terminating. Its precise observation is a Word or a tagged trap. CompCert describes a whole-program preservation theorem and composes pass-level semantic simulations. MemSafeC uses the same requirement decomposition and currently has evidence at only the boundaries documented here. [CompCert semantic preservation](https://compcert.org/man/manual001.html) · [CompCert simulation development](https://compcert.org/doc/html/compcert.driver.Compiler.html)

The proof-carrying prototype gives the producer a small, versioned evidence format and puts the checks in a separate Fil-C executable built without frontend, optimizer, encoder or linker objects. This follows the producer and consumer split in proof-carrying code. The consumer validates a theorem about the supplied terms and compares one closed compiler projection with its typed subject. The bundle records source and artifact digests. Independent authority for the manifest and stage projections remains a separate requirement. [Proof-carrying code](https://dl.acm.org/doi/10.1145/263699.263712) · [Consumer](../verification/check_refinement.c) · [Producer](../verification/produce_refinement.c)

## Mathematical rules and trust

Let D be the record's closed interval of possible input Words. The heap is the immutable, initialized Core 1 array of exactly three Words. A checked read evaluates its index and reads only a valid cell. For reasoning about target terms, an unchecked read gives the same value at a valid index and produces a distinct invalid observation at an invalid index. The accepted source is restricted to checked constructors. Equality means identical outcomes under every input in D and every initialized array, including the same trap cause. Word arithmetic uses width 32. The checker grants no new assumptions via a derivation step.

| Rule | Premises and conclusion |
| --- | --- |
| Identity, symmetry and transitivity | Equality is an equivalence relation. Premises refer to earlier checked steps and their actual ordered endpoints. Rules compose only matching endpoints. |
| Congruence | Matching constructor, access mode and corresponding equivalent children imply equivalent results. Literal payloads must match. Left-to-right trap propagation and the lazy conditional rule apply on both sides. |
| Constant folding | Literal addition is modulo 2³². Literal unsigned division uses a positive divisor. The result literal must equal the mathematical operation. |
| Addition identity | Adding literal zero on either side has the other operand's result or trap. The dropped literal evaluates without effects or traps. |
| Constant branch selection | A literal condition selects the corresponding arm. An unselected arm contributes no observation, including when it would trap. |
| Bounds check removal | The checked and unchecked reads have the same index term. The interval checker proves that term evaluates to a Word in an interval with upper bound < 3 under D. The same cell is then read in either form. |

Soundness of the interval rules follows by structural induction over the topologically ordered terms as described in the reference semantics. Soundness of the equality derivation follows by induction on the numbered steps using those premises and the Core 1 observation rules. The C23 verifier checks the finite derivation and ordering constraints. The rule soundness argument, parser implementation and Fil-C execution are trusted. There is no general induction tactic or machine proof of verifier correctness. Unchecked target evaluation, malformed finite terms, compiler stage projection, and actual source-to-machine correspondence require their respective validation. [Reference semantics](SEMANTICS.md) · [Rule checker](../verification/refinement.c)

The decimal format starts with version 1, term and step counts, source and target node numbers, and input lower and upper bounds. Each term records constructor, literal, up to three predecessor indices, unchecked flag and interval claim. Each step records rule, two term endpoints and up to three earlier step indices. Counts are bounded at 128 nodes and 256 steps. Invalid references, forbidden source modes, false conclusions, extra tokens and malformed numbers fail. All index terms and the final endpoints refer to the supplied record. A security decision about another program requires independent binding to that program and independently established input premises.

## Production stage boundaries

| Boundary | Present evidence and remaining obligation |
| --- | --- |
| Source semantics → parsed AST | The producer feeds one self-contained unsigned fixed-array fixture through the normal checked frontend. Parsing correspondence for other programs remains unproved. |
| Parsed AST → typed AST | The producer requires the declared array extent and initialized Word elements, checks the typed literal operands, and observes the checked frontend's bounds annotation. Type checking has no formal preservation theorem. |
| Typed AST → MIR | The production frontend reaches the checked stage. There is no semantic correspondence proof for MIR or its ownership, liveness and control decisions. |
| MIR / typed AST → LIR | The two LIR builds of that fixture have one bounds trap with retention and zero with ordinary lowering. The verifier checks the projected Core 1 terms; the LIR scan observes structure and does not prove full LIR behavior. |
| LIR → optimized LIR | The Core 1 certificates certify corresponding model rules for folding, identity, branch selection and check removal. Production rewrite binding, copy propagation, DCE, CFG, register allocation, loops and SIMD remain open as implementation proofs. |
| LIR → instruction semantics | Existing deterministic selection checks and scalar/vector execution samples. Formal instruction semantics and lowering correspondence remain open. |
| Instructions → executable observations | Core 1–3 differential programs and target execution records. ABI, loader, runtime and machine correspondence remain open as proofs. |

The clean release gate requires same-candidate target evidence. A successful term certificate or bounded state exploration cannot substitute for that evidence. [Optimization obligations](OPTIMIZATION_VALIDATION.md) · [Verification dashboard](VERIFICATION_STATUS.md)

## Artifact binding and closed LIR witness

The producer records the source, typed-AST and MIR projections, lowered and optimized LIR projections, raw native instruction bytes, compiler version, two linked images and the certificate in one bundle. It compares its native image byte for byte with an image independently produced by the normal driver and executes that image to check the closed result. The manifest hashes these artifacts and the actual driver and producer executables. The consumer recomputes the hashes with caller-supplied executables. This checks integrity and version identity against the supplied manifest. It is an unsigned record and the producer and its serialization remain trusted for artifact authenticity and completeness.

For this single straight-line `probe` function, the standalone consumer interprets its restricted optimized LIR projection. It admits one twelve-byte allocation, literal constants, relative displacement, aligned four-byte stores, an initialized load and a Word return. It checks the initial array contents and the relationship of the typed input and certificate terms, then compares the returned value. It rejects unsupported or out-of-bounds projected operations. A mutation with a fresh manifest and a one-past LIR load is rejected by the interpretation, independently of the manifest check. This is a closed, artifact-bound check relating a typed subject to one LIR projection. It does not establish a whole AST-to-MIR, MIR-to-LIR, LIR optimization, encoder, or loader theorem. [Independent witness interpreter](../verification/lir_witness.c) · [Universal model lemma](FIXED_ARRAY_PROOF.md)
