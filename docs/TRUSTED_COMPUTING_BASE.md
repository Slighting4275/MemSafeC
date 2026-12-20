# Trusted computing base

[GD26](verification/gd26/rules.md) adds specialized C23 inference rules for capacity, token generation changes, scanner progress, dynamic queries and lexical exit. Trust includes the hand interpretation of selected statements as branch and write summaries, the host ABI and ordinary service behavior. The [independent checker](../verification/gd26_check.c) replays proposed proof bytes under these assumptions. The separate [review evidence](verification/gd26/review.md) also relies on supplied argument regions, nonescape and write summaries. The [trust inventory](verification/gd26/trust.tsv) keeps these conditions explicit. Neither the complete private lifetime nor executable correspondence has been established.

[GD25](verification/gd25/rules.md#trust-boundary) adds trusted C23 transfer rules for fresh allocation events, retained pointers, line ranks, initializer sequencing, indexed T2 substitution, publication and selected consumer paths. The [source bindings](verification/gd25/subjects.sha256) and independent replay check an explicitly modeled subset. Trust includes the mapping of those operations to their effects, the induction rules, the ordinary host service contracts, the pinned Fil-C installation and single-thread execution. General lexer, recursive, indirect and final-use transitions remain open. The generator is untrusted. Supplemental review checkers have a separate [scope](verification/gd25/trust.tsv).

[GD24](verification/gd24/rules.md) imports the GD22 history and GD23 expression kernels. Its independent checker trusts the closed source decoder, type and layout checks, symbolic substitutions, finite partitions, affine implications and induction rules. The installed Fil-C headers, compiler, runtime, library memory and terminal behavior, ordinary successful unsigned decimal formatting, ABI and OS are separate foundations. The private file route uses a readable path, ordinary file services and a representable line count. Source hashes and AST reference checks establish identity and a direct projection. The [caller ledger](verification/gd24/caller-premises.tsv) retains unproved owner, alias and lifetime requirements. Generator agreement, local replay and finite witnesses cannot certify all production histories or machine execution.

[GD23](verification/gd23/ledger.md) trusts the pinned Fil-C C23 host, preprocessing and headers, the library semantics of read-only byte comparison, and the checker's closed expression grammar, symbolic transfers, memory-view interpretation, case splits, affine and bit rules and induction principle. Digest checks bind source identity. The independent checker recomputes the obligations from the production loop. It relies on the build to run the inherited checks and the separate production witness. Establishing the entry representation on every caller path, framing external writes and proving final-use lifetimes remain open production obligations.

[GD22](verification/gd22/rules.md) uses the pinned Fil-C host and its C23 object model, allocator and library contracts, plus the inherited source decoders and the new indexed, phase and fixed-point checkers. The generators supply witnesses that the checkers recompute or constrain independently. Review the link between each selected C expression and its abstract operation, including the case partitions, the finite injection argument and the interpretation of reordered or terminal paths. The call graph gives possible effects. Its coverage, the validity of every incoming buffer, alias preservation and final consumer lifetimes remain proof obligations. See the [dependency ledger](verification/gd22/dependencies.tsv).

[GD21](verification/gd21/rules.md) uses the Fil-C object layout, allocation and library contracts, source projections and local proof checker. The witness generator supplies untrusted operands. The checker and generator share the production declarations. Typed frame results require represented live inputs. Completeness of alias analysis, caller substitution and write extraction remains an internal proof obligation. [Replay instructions](verification/gd21/replay.md) distinguish the archived and regenerated certificates.

[GD20](verification/gd20/rules.md) replays GD19 and adds affine and byte-state checks, dispatch decoding, and a Fil-C AST inventory. Trust includes the source decoders, object model, replay kernel and host services. Alias confinement and extraction completeness remain internal obligations.

[GD19](verification/gd19/rules.md) relies on the scope lexer, allocator and walk decoders, cover checks, graph replay and shared SHA-256 implementation. Digest equality binds inputs. It cannot certify the decoders or establish indirect frame preservation.

[GD18](verification/gd18/rules.md) adds a release-source scanner, a type reachability and substitution checker, and a post-teardown observer. These rely on C initialization semantics, allocator contracts, Fil-C and the correctness of the decoders. Indirect write coverage and complete source event extraction remain open.

[GD17](verification/gd17/rules.md) trusts the host allocator and C representations, Fil-C compilation, the existing source interpreters, and the new drop, arena, carry and provenance checkers. The proof generator supplies untrusted witnesses. The decoded operations establish local laws. Completeness of frontend extraction, environment binding and cross-stage preservation are outstanding obligations.

[GD16](verification/gd16/rules.md) adds a checker for two distinguished object identities and an arbitrary origin, source interpreters for target dispatch and allocation transfer, and a padding proof. Their implementations, the interpretation of source and bit operations, Fil-C and the execution environment remain trusted. Soundness of the site model does not establish that every frontend path, call and cleanup is represented.

The [GD15 rules](verification/gd15/rules.md) rely on the closed C decoders, the mapping from concrete objects to support predicates, Fil-C and the execution platform. Independent replay checks a producer's evidence. It leaves the checker implementation, source extraction and external service contracts in the trusted base.

[GD13](GD13_RELEASE.md) replaces the supplied read result for the GD12 native callee with execution of its lowered instructions on the admitted paths. Fil-C, source and artifact extraction, interpretation of the admitted instructions, layout, the selected event relation and platform service contracts remain trusted.

[GD12](GD12_AUTHORITY.md) trusts Fil-C execution, the diagnostic and generated-C observers, the closed input grammar, preprocessor fidelity, stream contracts and local resource-limit behavior. The exact bitset count now follows from widened arithmetic for every uint32_t input.

[GD4](CONDITION_WITNESSES.md) adds verification-only lowering callbacks, the observation writer and the standalone condition interpreter. The mixed-width transfer checker runs against live graphs. Its register, slot and conversion rules and the host C implementation remain trusted. See the [added dependencies](verification/gd4/gd4-new.tsv).

[GD3 replay](CROSS_PROJECTION.md#dependency-graph-and-replay) adds a standalone interpreter for comparison witnesses. Its trusted inputs include production record extraction, enum definitions, the signed-order partition and the target ABI. The producer cannot supply a success flag. See [measured limits](verification/3a43d8e.md).

[GD2 replay](INDEPENDENT_SEMANTICS.md#replay-and-trust) adds a trusted raw-byte grammar and action checker. It removes the GD1 extractor from the expectation path for the selected subjects. Production solvers, stable inputs, compiler execution and the [Fil-C policy](FILC_POLICY.md) remain trust boundaries.

The [GD1 replay boundary](GENERAL_DERIVATION.md) includes the shared checked-tree readers, lexical extraction and interpretation of the move domain. Recomputing the solution removes trust in proposed initialization facts. It leaves host execution and general elaboration open.

[Primitive replay](PRIMITIVE_REFINEMENT.md) trusts the quotient definitions and closure checker, source graph extraction, checked-tree and MIR access, key comparisons, projected-event rules and terminal service contract. It validates a proposed cut map against both representations. Shared extractor errors and omitted semantics remain possible.

[Unified simulation](FRONTEND_SIMULATION.md) trusts the grammar, primitive contracts, ordinal proof checker, finite transition definitions and invariant checker. Replay checks the supplied derivation independently of the producer. Instance evidence additionally trusts the evaluator, production object access and comparison harness.

[Statement verification](STATEMENT_SEMANTICS.md) additionally trusts the Boolean abstraction, rule checker, checked-node access, event comparator, deterministic generator and fixture oracles in verification/statement_rules.h, frontend_model.h and statement_model.h. The source matcher reads Fil-C preprocessing. Correct token interpretation, endpoint synchronization, export fidelity and general C execution remain assumptions. No new inference primitive enters the kernel.

[Expression verification](EXPRESSION_SEMANTICS.md) additionally trusts the checked-record accessors, scalar evaluator, affine certificate construction, Boolean rule encodings, source recognizers, trace matching and probe contracts. The independent scalar interpretation consumes shared checked syntax. General type elaboration, provenance, runtime and executable correspondence remain open.

[Frontend checks](FRONTEND_PRESERVATION.md) add verification/frontend_rules.h and verification/frontend_model.h. Trust includes the grammar-to-rule mapping, predicate lifting, checked-tree integrity, location and ID provenance and the independent interpreter. No production artifact export or additional runtime dependency is required.

[Summary scaling](VERIFIED_SCALING.md) adds the source and Boolean case checks in verification/scaling_rules.h. Trust includes the mapping from C to those propositions, the written induction over the range permutation, stable entry and topology, helper contracts and valid arithmetic. The differential collector and timing drivers supply finite evidence only.

[Surviving effects](SURVIVING_EFFECTS.md) trusts the Boolean coordinate encoding, selector partition, two-bit normal-path algebra and restricted C decoder in verification/surviving_rules.h. The forward collector, frontend fixtures and trace interpreter supply finite comparisons. Typed projection fidelity, complete events and arbitrary surviving heap changes remain assumptions.

[Cleanup effects](DESTRUCTOR_EFFECTS.md) additionally trusts the source decoders and finite transition interpretation in destructor_rules.h, the manual connection to C execution and, for bounded traces, destructor_cases.h and the process harness. Complete body extraction and external effects remain open.

The [call proof](INTERPROCEDURAL.md) additionally trusts call_rules.h for the paired membership encoding, Boolean closure and bit routing, the manual loop interpretations and the mapping of emitted operations to effect witnesses. Complete body extraction, opaque contracts, destructor demand and the host toolchain remain open. See the [S11 ledger](verification/call-effects.tsv).

The [canonical-root argument](CANONICAL_ROOTS.md) trusts the C transcription of guard and scan semantics, Boolean closure and affine kernel, grammar admission and Fil-C. It replaces the need to assume distinct address and result buffers for indirect region reads and supplies a copied-parent witness for aligned contained derivations. Caller alias contracts, layout, hidden demand and scratch validity remain explicit in the [ledger](verification/storage-dependencies.tsv).

The [block and caller theorem](BLOCK_TRANSFER.md) now derives the local monotone transfer contract for the restricted production grammar. The source decoder, rule semantics, memory and diagnostic contracts, region analysis, MIR completeness, alias coverage and runtime services remain trust boundaries.

The [borrow refinement](BORROW_REFINEMENT.md) reduces assumptions about thirteen source bodies under restricted C semantics. Trust remains in the source reader, rule interpretation, statement and call contracts, origin and epoch coverage and the two frontend projections. The solver theorem assumes monotone silent block transfer.

This inventory describes the trust required to turn accepted source into a safe executable. An execution configuration uses the shared rows and its selected backend, runtime and platform. Independent validation has a separate trust boundary.

| Component | Safety responsibility and assumptions |
| --- | --- |
| Fil-C host toolchain and its runtime | Compile all compiler and validation C23 correctly. Host safety instrumentation and its runtime protect compiler execution within their documented scope. A logically incorrect transformation can still produce invalid native code. The host loader, libc, target C implementation and tool invocation are trusted. |
| Driver and frontend orchestration | Select valid configuration and target facts, ensure every supplied unit reaches the checked stage, recheck any review edits, and propagate failures before emitting or executing code. |
| Lexer, preprocessor, parser and AST | Preserve source meaning and enforce syntax restrictions after macro expansion, including checked-source-only policy. Includes and embedded byte inputs must enter by their permitted rules. |
| Semantic analysis and type/layout tables | Enforce object, pointer, call, lifetime, arithmetic and layout rules, resolve builtins and inter-unit declarations, and limit sizes and alignments to representable values. |
| Move, borrow, region, flow and thread checkers | Reject use before initialization and after move or invalidation, invalid escapes, overlapping conflicting loans, invalid refinements and access that lacks synchronization authority. |
| AST annotations and MIR | Represent actual evaluation, place overlap, lifetime origins, branch and cleanup edges. Facts used by later stages must apply to the actual emitted access. |
| Range analysis and LIR transformations | Preserve dominance, invalidate facts on relevant writes, prove any guard removal, and preserve cleanup, trapping order and values. |
| Native LIR and backend | Lower typed values and cleanup to machine operations, honor ABI and target features, and preserve checks through allocation, instruction selection, encoding and relocation. |
| Native linkers and runtime entry | Construct ELF64, PE32+ and Mach-O images with correct executable permissions, import resolution, startup layout, stack and unwind metadata as required, and runtime trap/exit paths. |
| C23 emitter and external C23 backend | Sequence C operations, use checked arithmetic and memory access, emit only justified alias/nonnull assumptions, and avoid undefined C behavior. Fil-C or the selected external C23 compiler must honor emitted semantics, flags and attributes. Its assembler, linker and supplied runtime libraries are also trusted. |
| Runtime shims and standard library | Implement allocation, bounds checks, cleanup, and I/O at their declared type and extent, including on failure. Lowered code must supply the preconditions, such as live buffers, initialized compatible layouts, sufficient alignment, current arena generation, disjoint copy ranges, and terminated strings where required. |
| OS interfaces and platform ABI | Trust the documented kernel, loader, libc or OS imports for memory allocation, synchronization, file I/O and ABI behavior. Trust the selected ISA, enabled features, data model, calling convention, stack, TLS and relocation rules. |
| Build and distribution | Trust the provenance of the source, headers, compiler, platform libraries and packaging inputs used to produce the exact executable under review. Archive integrity and provenance are distinct from behavioral evidence. |

## Concrete interfaces

- The shared frontend rejects `__unsafe` after expansion and rejects unchecked foreign calls. The driver rejects `--link-obj`. Legacy object interop in ABI tests is controlled test evidence. The public build path compiles checked source and uses compiler-provided runtime bindings. External tools invoked on standalone emitted C can assemble a different trust boundary. [Checked-source policy](SPEC.md#q8--checked-source-and-foreign-boundaries) · [Policy tests](../tests/no_unsafe.c)
- The runtime implementation is spread across the generated operations, portability header, arena support and native helpers. A pointer/length pair establishes a capability only when construction and every subsequent assignment preserve its backing allocation and extent. For byte-oriented calls, a short read initializes only the bytes documented by the interface. A checked copy requires source and destination extents and non-overlap. [C23 runtime](../include/safec23.h) · [Builtins](../src/sema/builtins.c) · [Native builtins](../src/backend/lir_builtins.c)
- The shipped `stdlib` files include C helpers and macros. Their presence does not establish that their raw implementation can be used as checked source on all targets. `arena.h` owns chunk capacity, alignment and release, `slice.h` relies on a valid slice to split, `str.h` relies on a valid terminated string or view, `vec.h` relies on an initialized and exclusively controlled vector including across reallocation, and `sync.h` delegates lock semantics to the OS. Each call path needs an audited reachability and precondition record. [Library headers](../stdlib/)
- Native and C23 paths use different allocation, runtime and object release mechanisms. Audit reachable cleanup behavior per path, including the engineering specification's native heap limitation. Test destructor side effects independently of physical resource reclamation. [Object destruction](SPEC.md#q5--hierarchical-ownership--deterministic-drop-glue)

The certificate evidence additionally trusts the C23 checker, its stated inference rules, the Fil-C host compilation and the correspondence between the checked symbolic model and the written rules. Differential validation additionally trusts the independence and correctness of its oracle and harness, process-status decoding, target/emulator configuration and artifact association. These assumptions concern the evidence. They do not become production compiler dependencies.

[Validation methodology](SAFETY_VALIDATION.md) · [Proof scope](SEMANTICS.md)

The Core 1 refinement consumer imports only the verification code and standard library interfaces. Its results depend on correct parsing of the evidence record, its inference implementation, the stated arithmetic and read semantics, and Fil-C execution. Fixing production AST/LIR observations to the same recorded subjects is an additional trust and validation problem. The C arena runtime additionally assumes the documented allocator alignment and successful storage allocation, with failure paths exercised by the dedicated regression. [Refinement trust boundary](COMPILER_REFINEMENT.md) · [Coverage review](SAFETY_COVERAGE_REVIEW.md)

## Legacy validation and artifact trust

The Fil-C-only `verify-coverage` gate now includes the existing target-layout, built-in registry, exit planning, arithmetic planning, recursive drop, overwrite and driver regressions. The legacy full matrix remains available as historical coverage. Its external Clang/GCC ABI references, externally assembled Mach-O shims, disassemblers, object inspection and debugger tools, QEMU and Wine have distinct evidentiary roles. External compiler and assembler comparison cases remain outside the Fil-C-only gate. The new native probe packages are built by MemSafeC, with the runners built by Fil-C. A source archive uses the existing Git, tar and gzip tooling. The SHA-256 manifest detects inconsistent artifacts; a trusted commit and independently controlled executable paths establish its provenance. [Refinement and trust boundary](COMPILER_REFINEMENT.md) · [Hardware qualification](HARDWARE_QUALIFICATION.md)

The native allocation-failure probe uses Linux `prlimit` to set a 32 MiB address-space limit before executing the generated 64 MiB allocation case. The probe trusts the launcher and kernel to enforce that limit. It requires the native trap signal and the output written before the attempted allocation. [Runtime probe](../verification/runtime_contracts.c)

Packed C23 lowering trusts Fil-C to implement the packed attribute and correctly generate scalar accesses with the reduced alignment. Emitted constant assertions check its layout against MemSafeC's computed size, alignment and offsets. The native targets must implement the admitted unaligned scalar operations on ordinary memory and realize the target ABI classifications. These are production assumptions. The affine proof checker additionally trusts exact coefficient arithmetic and the soundness of nonnegative linear combination. The LIR witness interpreter independently reads the restricted source fixture, while compiler-projection fidelity and machine-code semantics remain trusted or unverified. [Packed layout](PACKED_LAYOUT.md) · [Affine proofs](AFFINE_SAFETY_PROOFS.md)

The production translation checker is separate from the compiler. A proof kernel establishes guarded model acceptance by sorted equality reasoning, Word64 polynomial equality and structural induction on finite constructor terms. It trusts its declared semantics and its C23 implementations of those rules. The linked-image checker validates the reported range against the read-only unwind records before decoding bytes. Source-function identity, unwind emitter fidelity, the ELF loader, SysV entry preconditions and the restricted decoder remain trusted. [Proof kernel](VALIDATOR_SOUNDNESS.md) · [Translation evidence](TRANSLATION_VALIDATION.md)

Three checkers compose the guarded model, the affine and decision source semantics, and the parser and evaluator source rules. The evidence checks 23 project-defined acceptance-path functions drawn from three preprocessed units. It replaces the former assumption about parser/evaluator correspondence in the guarded artifact domain. The syntax-directed C23 rules and their implementations, induction and arithmetic rules, Fil-C preprocessing, compilation and linking, and standard byte-stream contracts remain trusted. The explicit token cursor removes formatted scan semantics from the direct LIR path. Bundle metadata still uses formatted scanning and SHA-256 manifests. Production export fidelity, compiler lowering and artifact association remain separate assumptions. [Source scope and inventory](VALIDATOR_ACCEPTANCE.md)

Native frame alignment relies on target entry stack conventions and correct encoder and linker behavior. Allocation relies on the OS supplying aligned, disjoint, zero-filled mappings and honoring their lifetime. The independent alignment run trusts the function boundaries, prologue decoder and four observer entry replacements. The alignment model checker trusts integer coefficient arithmetic and the low-bit carry recurrence. The checker proves conditional arithmetic obligations. Runtime observation and direct tests establish the recorded production evidence. [Native alignment assumptions](NATIVE_ALIGNMENT.md)

The native storage source check consumes the preprocessed release object input and trusts the supported C23 statement and word interpretations, output pointer validity, Fil-C preprocessing and compilation, and the release object's linkage. The spill checker trusts production debug-move locations as a map from LIR values to candidate instruction spans. It derives each checked displacement and width from machine bytes. The ABI observers trust the specified register and stack semantics and the platform loader. The arena model additionally assumes valid mapping ownership and matching release results from the documented OS interfaces. [Native source refinement and OS contracts](NATIVE_ABI_CORRESPONDENCE.md)

The arena checker establishes affine and ownership-projection derivations, plus syntax-directed checks for the C arena helpers and native arena lowering. It trusts the interpretation of matched C23 and LIR statements, checked frontend lifetime decisions, generic LIR primitives and OS resource framing. The independent register allocation checker trusts the exported projection's correspondence to the allocator's internal fields and the ABI and location primitive contracts. Its linked mode interprets a supported x86-64 body using ELF and unwind metadata. Fil-C translation of the checker, general encoder refinement, and physical platform behavior remain separate boundaries. [Arena and allocation TCB](ARENA_REGALLOC_CORRESPONDENCE.md)

The native arena induction checker trusts the introduction and elimination rules for finite lists, exact ownership ledgers, framed memory, the epoch predicates and conditional OS contracts. The production checker binds the nine dedicated arena generators/planners and three dispatch sites to their modeled source shapes. The linked arena checker trusts the ELF/unwind reader, admitted x86-64 instruction semantics, stable private frame conditions and simulated memory-service primitives. It proves the selected guard predicates on Word64 results and independently replays the fixed lifecycle fixture. Fil-C compilation, all remaining generated instruction correspondence, actual OS behavior and frontend lifetime semantics remain explicit dependencies. [Native arena refinement](NATIVE_ARENA_REFINEMENT.md)

The arena LIR checker independently consumes the production optimizer projections and accepts restricted construction and pass relations. Its trusted operations include the artifact reader, modular word transfer, CFG dominance and must-initialization analysis, symbolic guards, private-cell simulation, silent loop rotation and Horn inference of lifecycle transport. The observed image and ordinary image must agree with the linked lifecycle subject. The exporter, generic builders, complete frontend dataflow and origin tables, target selection, allocator correspondence, encoder and full instruction semantics remain open. The separate scoped frontend source rules trust valid bitsets, layouts and exit plans. [Compositional domain and inference rules](ARENA_COMPOSITION.md)

## MSC-024 frontend boundary

[Frontend flow](FRONTEND_FLOW.md) replaces assumptions about the source shapes of 68 additional bodies with exact token checks and conditional local arguments. The arena fixture now has independently evaluated client memory, branch, return and release observations in the initial and final LIR, plus a checked typed-tree to MIR event walk. The correspondence of those views on this fixture is narrower than whole-pass refinement.

Fil-C compilation and its preprocessing, the token matcher, affine and inference primitives, AST and artifact producers, completeness of issue/use and origin data, sound opaque and recursive summaries, destructor contracts and full intermediate representation construction remain trusted. The artifact-specific optimization and allocation checks do not discharge all passes or all live ranges. Selection, encoding, relocation, executable formats, runtime service failure, OS mappings and physical ABI behavior retain their previous obligations. Independent review should first check the witness projection and effect composition rules, then compare the exporter to production fields and extend the instruction and service simulation.

The [lifetime and control increment](GENERAL_LIFETIMES.md) independently evaluates the admitted checked AST subject, represented MIR branch and defer routes, and both original and final scalar LIR. The private region and borrow function tests compare finite semantic observations against independent oracles. General alias-sensitive summary construction, parent suspension coverage, AST resolution and export, host compilation, optimization beyond sampled subjects, native encoders, ABI and platform effects remain trusted separately.

## MSC-024 semantic preservation boundary

The [direct demand proof](SEMANTIC_PRESERVATION.md) derives finite path transport for represented edges. The new bitset checks bind two previously assumed loop and comparison shapes to the release preprocessing input. C semantics, count limits, allocation and byte equality remain premises. The backward checker and affine interpreter add trusted verification code. Their conclusions remove the need to extrapolate direct path duality from graph counts or to assume the high input bits are irrelevant for the two admitted scalar subjects.

Fil-C transformations, preprocessor and linker behavior, proof rules and artifact export remain trusted. Parser, AST identities, complete conflicts, summary effects, flags and cleanup construction require independent correspondence beyond the admitted cases. General optimization, selection, allocation, encoding, executable formats, loaders, ABI, runtime services and physical targets remain separate obligations. The [independent frame model](FRAME_INDEX.md) does not validate the host compiler. No bootstrap stage is used.

## Loan authority boundary at adf8580

[Loan authority](LOAN_AUTHORITY.md) replaces opaque equal-length bitset union and equality and state copy, join and equality assumptions with syntax-directed conditional results. Trust remains in preprocessing, token interpretation, the induction rule, allocation and array dimensions, canonical padding, memcpy and memcmp, diagnostics and Fil-C translation. Source coverage does not imply that the executed compiler implements the admitted C semantics.

The solver still depends on complete issue, projection, demand and cleanup extraction, accurate parameter and return origins, alias compatibility of simultaneous arguments, entry and exit regions, epochs and the specified effects of indirect writes. Separate MIR and LIR simulations, destructor bodies, transformations, runtime services, machine encoding, loader, hardware and independent review remain in the boundary. See [all 28 decisions](verification/adf8580.md#invariant-review).

## Storage simulation at e804788

[Storage correspondence](STORAGE_CORRESPONDENCE.md) reuses affine addition and the restricted C source reader. Trust includes matching the instrumented rule templates to the meaning of C operations, memory and layout contracts and the written induction lifting pointwise checks. Physical root alignment, complete origin and use events, summaries and cleanup effects remain [explicit dependencies](verification/storage-dependencies.tsv). A successful replay cannot independently certify Fil-C or operating-system behavior.

## Shared storage at 8b7656d

The [proof boundary](ORIGIN_COMPLETENESS.md#dependency-graph-and-trust)
adds operator decoding, Boolean transfer interpretation and finite closure
over the origin and carrier coordinates. Source grammar and mutation checks
guard this interpretation. The C loop arguments, root coverage at entry,
region summary derivation, frontend event completeness and independent
kernel review remain explicit obligations.

## GD5 execution boundary

The [standalone checker](../verification/gd5_check.c) and [dependency ledger](verification/gd5/kernel.tsv) retain trust in a reviewed closed source rule, artifact extraction, site labels, LIR field interpretation, private storage, helper summaries, target ABI and host execution. The generated C scan checks selected ordering under a byte pin. Replaying a checksum cannot validate the checker. See [GD5](DYNAMIC_OWNERSHIP.md) for the distinction between semantic scope generations and physical storage.

## GD6 projected ownership

The [replay boundary](GENERALIZED_OWNERSHIP.md) includes the hand interpretation of pinned bytes, observer fidelity, native slot representation, C statement expressions, the checker and the implementation environment. The independent service guard check assumes correct OS responses and terminal traps. The [additional premises](verification/gd6/kernel.tsv) identify the call, storage and projection obligations that remain. Only the wire types are shared between the core producer and checker. A hash binds bytes and conveys no semantic guarantee.

## GD7 holder inclusion

The source parser and solver reconstruction in gd7_check.c share only the wire declarations with the extractor. Replay trusts the manifest, reviewed source and administrative mapping, typed leaf layout, ABI, Fil-C execution and the contracts of the helpers outside the interpreted fragment. Generated-C cleanup helpers, external heap services and numeric backing addresses require separate evidence. The [kernel ledger](verification/gd7/kernel.tsv) records each boundary. The checker does not establish extraction fidelity by comparing two copies of the same observer.

## GD8 solver alignment

[GD8](ALIAS_SENSITIVE_DEMAND.md) trusts the pinned source interpretation, alignment of administrative MIR identities, observer, checker and basic C23, ABI and service contracts. The forward solution and future-demand search use independent equations. No production backward solver is assumed. Conflict batching requires stable origin rows and pure total overlap queries. See [GD8-01 through GD8-11](verification/gd8/kernel.tsv).

### GD10

The [destructor substitution checks](GD10_REFERENCE.md) trust the observer's serialized solver states, the independent checker's closed grammar and administrative numbering, and the allocator test seams. Unique storage and generation correspondence require separate justification. The transfer loop also requires finite valid rows and the imported weak assignment and bitset contracts. Per-target OS failure behavior and linked caller preconditions remain partial.

### GD9

The [offline validator](GD9_STORAGE.md) trusts the C23 execution environment, observer fidelity, administrative local convention and fixed type encodings. The root index relies on immutable loan places and allocated ancestry rows. Neither internal replay nor a matching LIR result verifies the host ABI, allocator, service-failure handling or linked code in general.

### GD11

The [runtime checks](GD11_RUNTIME.md) trust Fil-C, the source and artifact bindings, allocation and OS contracts, the C interposition boundary, the LIR intervention and trace readers, and terminal signal interpretation. Supplemental PE and LIR checkers require correct instruction semantics and matching target layout. The failure model cannot independently certify its own mapping from machine state or the absence of a pending alias. [Dependency changes](verification/gd11/ledger.tsv) and [extracted references](verification/gd11/reachable.tsv) keep these limitations visible.
