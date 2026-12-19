# GD14 replacement and release model

MSC-024 B1 asks whether the compiler supplies a runtime operation with valid arguments. This record establishes two conditional steps toward that requirement. The production change concerns the order in which an assignment to an owned reference-bearing place affects analysis.

## Production order

After the right-hand side and slot evaluation, MIR copies the old reference lanes into a fresh temporary. CHECK_OLD records the move checker's ownership decision before the write. Region analysis skips destructor effects at this point. The ordinary write updates the destination and REF_STORE transfers the new lanes. CAPTURED refers to the same exit action and reads the saved lanes. Move checking skips this second event so reinitialization cannot retroactively make an empty slot eligible. The existing ownership guard still determines whether cleanup runs. On a successful replacement the backend saves the old value, writes the replacement and calls the old destructor. A trap ends the execution prefix.

For gd14.sc the two leaves of Box.watch hold ref and target. The event checker requires a dereferenced field projection, an adjacent capture, fresh temporary lanes disjoint from the original holders, matching source and store ranges, a strong two-leaf store, one eligible captured cleanup with both reads, and one static arena reset. It checks the five target configurations in the Makefile. This observes one checked MIR program. It shares the frontend and target parser. It does not infer the completeness of target discovery from the resulting holder list.

## One arbitrary leaf and generation

Choose a concrete allocation generation g independently of its address. A support bit says that a leaf contains a reference to g. Let O, R, E and P denote support in the prior leaf, replacement, destructor effect and another activation in its abstract row. A concrete store selects the replacement or keeps O. A subsequent destructor write selects E or keeps that intermediate result. The saved observation always uses O.

For each update require that a concrete hit implies a possible hit. A strong update requires a concrete hit and absence of surviving peer support in the row. The abstract image of an update is the union of the incoming support when possible and the previous row unless strong. The first image starts from O or P. The capture is the possible selection of that pre-state. These are explicit hypotheses on target discovery and strong updates.

The standalone checker enumerates the Boolean quotient of these coordinates. For each admissible pair of target selections and each pair of cleanup and future use bits, it applies the two concrete updates and the two abstract images. It checks preservation of concrete and peer support. It independently reverses the write, then the store, then adds saved demand. Intersection of this backward demand with the initial support equals intersection of the forward images with their observations. Therefore an absent intersection excludes dependent reads at those cuts. Extra abstract origins are conservative by monotonicity for fixed update masks.

Iteration follows by applying the step at each matching endpoint. A join takes union, so either branch's witness is preserved. This argument requires the transfer hypotheses at every step. The local algebra alone is insufficient to infer them from all production projections, deferred calls or cleanup edges.

## Multiple occurrences

The supplemental checker gd14_multiplicity.c fixes a static holder bucket and g. A concrete occurrence additionally carries its activation, local, loan occurrence and ancestry. Partition old occurrences into survivors S and removals D. Let I be incoming occurrences. Old multiplicity is S+D and new multiplicity is S+I. A transport removes from the source and adds to the destination using a common pre-state. A new allocation with a reused address has its own g.

The checker starts with empty prefixes and explores the two binary additions simultaneously, appending all eight combinations of the next S,D,I bits. The state records both carries and nonzero support for each input and sum. Every finite triple has a representation ending in zero carries by appending a zero column. Closure therefore covers arbitrary natural counts. At each completed prefix it checks that incoming support is represented and that killing a bucket requires zero survivors, as premises. Under these premises the successor support is covered. Applying the same partition to descendants of a fixed parent shows that an empty successor abstraction permits restoration with respect to those descendants. Unrelated restrictions on restoration are outside this step. The checker rejects killing on first exit, ignoring a return and restoring on first exit.

This induction tolerates repeated sites, nested activations and arbitrary counts of siblings. Mapping every real activation or transitive descendant to those buckets and proving the kill premise for each production transition remain open. The supplemental checker is separate from the candidate's automatic proof suite.

## Execution and trust

The generated C observer checks an empty head on entry, the arena identity, one initialized chunk, the returned data address, consumed extent, generation-tagged reads, the head at drain and an empty head after release. Output instrumentation replaces printing. The independent trace checker derives the three expected blocks from the fixture and checks the final empty drain. Its 209-byte record is a finite execution transcript. Transfer validity is recomputed by the checker. The transcript carries no independently general proof of arbitrary source programs. Native program output alone cannot certify internal pointer identities.

The remaining trust boundary includes Fil-C, the host ABI, the runtime allocator, external services, frontend extraction, coverage of all concrete targets and the completeness of cleanup and call summaries. A general B1 proof also needs generation-preserving lowering of each release argument. A1 and A2 require the service and failure contracts. A3 requires the outstanding target observations. The GD13 dependency graph and unresolved external assessment remain applicable.
