# Refinement of the executable LIR validator

The checked unit supplies six real functions linked into `check_translation`. It covers affine addition, scaling, equality, constant detection, terminal observation equivalence, and the final LIR decision. The proof establishes these functions’ source semantics on their declared inputs. Parser admission, address bookkeeping, the remainder of LIR evaluation and machine-code validation still require implementation proofs.

## Exact proof subject

Fil-C preprocesses [translation_values.c](../verification/translation_values.c) and its [interface](../verification/translation_model.h) into `build/tests/translation_values.i`. The ordinary validator links the object compiled from that file. The independent [source checker](../verification/check_validator_refinement.c) consumes the same preprocessed file. The checker needs neither the optimized machine implementation of those functions nor a second hand-translated implementation to reconstruct their behavior. The build and Fil-C still supply the correspondence from the checked C23 source to the executing object.

The checker matches the public enum and structure declarations and consumes every function body in the unit after those declarations. It trusts the preceding Fil-C system header declarations of exact-width unsigned types. Fil-C checks the unit's integer-width assertions when compiling the same file. The release report saves the preprocessed subject and hashes it together with the compiled object, the verifier, and the linked validator. The hashes establish artifact identity under the assumed build process.

## Values and states

| Executable representation | Mathematical representation and conditions |
| --- | --- |
| `TvAffine.constant` and ten `coefficient` words | A vector over $R=\mathbb Z/2^{64}$. Project the constant and the first four coefficients to the guarded LIR model. The six auxiliary coefficients serve the machine decoder's callee-saved symbols. A well-related LIR value has six auxiliary zeros and no coefficient for an undeclared incoming argument. |
| `TvObservation.arguments`, `trapped`, `value` | An arity and a tagged `Trap` or `Ret(affine)`. The value payload is irrelevant in a trap. Observation arity is an unsigned integer in C. Admission restricts it to 0 through 4. The proof compares it exactly even for observations outside that range. |
| `Machine.reg`, tags, and captured ordinals | Defined word registers project to register keys in the affine log. Address tags carry a slot base, length and byte offset in a separate admission state. Undefined registers have no live value. Each ordinal is captured at most once. |
| `Machine.local`, `initialized`, `allocated` | A dense last-write view of the guarded model's private cell log, with disjoint register and cell keys. A live cell belongs to a specific slot. A valid access is aligned, strictly in range and initialized before reading. |
| `uint64_t` word operations and conversions | Affine helpers use unsigned C23 addition and multiplication modulo $2^{64}$. The supported nonnegative `int` literal conversions are exact. Word shifts, decimal conversion, register index conversion, address arithmetic and the signed production-immediate conversion lie outside the source checker. |
| `TvStatus` | The declared sum of verified, invalid, and unsupported. Invalid takes precedence over unsupported. Only two successful observations can proceed to the equality branch. A defined terminal trap is an observation on a verified path. An invalid or unsupported parse is a status and supplies no such observation. |

The refinement proof checks the affine and terminal observation rows for the six functions. The relationship for the machine state after parsing and evaluation is a specification for the remaining proof. It requires the real interpreter's register and cell arrays to agree with the model log and its slot layout, including updates after stores and initialization across allocations.

## The implementation theorems

| Function | Universally checked source-level result |
| --- | --- |
| `tv_add` | Every result coordinate is the modular sum of its input coordinates. |
| `tv_scale` | Every result coordinate is its input coordinate multiplied by the supplied Word64 factor. |
| `tv_same` | True exactly when all eleven coordinates are equal. |
| `tv_constant` | True exactly when all ten variable coefficients are zero. |
| `tv_observations_match` | True exactly for equal arities and either two traps or two returns with equal coefficients. Successful comparison implies equality after projecting to the guarded model. With zero auxiliary coefficients the projection reflects equality as well. |
| `tv_translation_decision` | The status is invalid if either parser status is invalid, unsupported if both avoid invalid and either is unsupported, and otherwise verified exactly for matching observations. Its verified result implies both input statuses are verified and the projected model observations agree. |

The decision proof covers all nine pairs of status tags. Word, flag and arity inputs in each case remain symbolic. Cases are complete over the declared status datatype. The projection check makes no finite sampling assumption about Word64 values.

Let the two admitted executable observations represent the symbolic results of the mathematical interpreter on two corresponding guarded traces. When the real decision returns verified, the checked projection theorem gives equality of those observations in the mathematical model. The already machine-checked [model acceptance theorem](VALIDATOR_SOUNDNESS.md) then entails equal concrete return values or terminal traps for every admitted Word64 tuple. This is a compositional implication with an explicit premise on the parser and evaluator. Establishing that premise for each real artifact accepted by `check_translation` is the next implementation obligation. The typed interface and optional machine mode impose additional checks beyond the LIR decision.

## Trusted rules and proof construction

The checker evaluates typed, pointer-free C23 syntax with scalar fields and two by-value aggregates. It admits fixed, ascending unsigned loops with a recorded literal or enum bound, pure expressions, single scalar field writes, a Boolean accumulator, and conditionally returned status tags. Loop bodies are interpreted once per position for the ten coefficient fields. The fixed loop dimension is a program constant. All field values remain universally quantified. Other syntax fails before a proof result.

- **Source interpretation.** Member access selects the declared projection, a scalar assignment replaces that projection, and each recognized loop performs its ordered sequence of assignments. Nonnegative `int` literals convert exactly to the admitted word or arity type. Boolean operations are pure in this grammar. Interpreting the skipped Boolean arm symbolically leaves no effects and has the same value denotation. A preceding function proof can be instantiated at well-typed arguments instead of reinterpreting its body. Only verified affine and observation equality are usable this way.
- **Word equality.** The [small logic module](../verification/validator_logic.c) interns symbolic inputs and Word64 operations. Ordering operands exploits commutativity for unsigned addition and multiplication in $R$. Identical terms imply equality. The checker can decline to prove a true equality that requires other arithmetic laws.
- **Propositional equality.** A word equality is an atom identified by its unordered pair of word terms. Identical terms yield true by reflexivity. Other atoms are abstract Bool inputs. Ordered Boolean decisions use Shannon expansion, eliminate a test with equal branches, and intern identical decisions. Using arbitrary Boolean valuations overapproximates even correlated word equalities. Equality of the resulting decisions implies equality for every concrete word assignment.
- **Status cases.** The proof uses one constructor per status tag and combines only return paths still reachable at each conditional. The nine cases establish the post-admission status relation without unverified facts about which input pair occurs.

Trusted operations are lexical and typed interpretation of the defined C23 subset, fixed-size aggregation, symbolic substitution and term equality, the semantics of unsigned addition and multiplication, and Boolean decision construction. The proof checker, Fil-C's preprocessing, compilation and runtime, the system's exact-width type declarations, and the Make linkage are trusted. The checker is independently replayable and has not itself been independently verified. Seven negative controls reject arithmetic, comparison, status and out-of-grammar mutations, with invalid theorems distinguished from unsupported source.

## Production constant folding and linked code

The existing `tv_constant` production witness observes two literal Word64 definitions, one addition and a return before the first pass, followed by a literal return after it. In that shape valid literal addition is total and effect-free. The checked executable arithmetic and observation procedures support the model's general equality result, and the sealed witness validates the concrete fold for that real before/after pair. The runtime equivalence includes both return and trap tags in admitted model programs. This particular fold cannot trap. The C optimizer's constant recognition, single-definition and trap guards, signed immediate conversion, and faithful export have yet to be proved. Coverage remains six real first-pass pairs, two explicitly unsupported cases, and zero completely proved production translation boundaries.

The same validator still compares six linked SysV x86-64 functions to LIR observations, with each span corroborated by a read-only ELF unwind record. It also uses refined affine arithmetic helpers. Register allocation, RAX and callee-save correspondence through allocation, source-function identity, unwind emitter fidelity, the ELF mapper, and x86 instruction decoding still have separate proof obligations. No AArch64 decoder coverage is added.

## Reproduction

Run `make verify-validator-refinement` with `/opt/fil/bin/filcc`. It compiles the proof subject and proves its six interfaces, three observation projections or implications, and nine status cases. Run `make verify-proofs` to replay the guarded model proofs, the executable contracts, the production LIR certificates and the linked x86-64 checks. A clean archived candidate can supply `TRANSLATION_REV=<verified-commit>`. [Independent review instructions](INDEPENDENT_REVIEW.md) · [TCB inventory](TRUSTED_COMPUTING_BASE.md)
