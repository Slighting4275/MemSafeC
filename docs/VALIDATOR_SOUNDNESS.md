# Machine-checked soundness of the straight-line LIR validator model

For every admitted arity $0 \le n \le 4$, every tuple $x \in (\mathbb Z/2^{64})^n$, and every pair of admitted guarded LIR traces, equality of the model validator’s symbolic terminal observations implies equality of their concrete terminal observations. The two traces can have different instruction counts, SSA numbering and private layouts. The proof kernel checks the universal acceptance implication and the two structural inductions it uses. The correspondence between this mathematical model and the executable artifact validator remains a separate obligation.

## States and observations

- A Word64 is an element of $R=\mathbb Z/(2^{64})$. Its unsigned representative lies in $[0,2^{64})$. Input tuples have four coordinates in the kernel, with unused positions zero and unreferenced by admitted traces. Admitted inputs range over all assignments to the declared coordinates.
- An affine form is $(c_0,c_1,c_2,c_3,c_4) \in R^5$. Its denotation is $c_0 + \sum_{i=0}^{3} c_{i+1}x_i$ in $R$. A literal has zero variable coefficients. An argument has one unit coefficient. Addition and scaling are componentwise. A factor with zero variable coefficients supplies the representative of its literal. Left shift by $k<64$ multiplies by $2^k$ in $R$. Right shift of literal $w$ by $k<64$ is the unsigned quotient $\lfloor w/2^k\rfloor$. Both sides use the same factor or literal result. The proof needs no further algebraic law about shift.
- A word location is either an SSA register key or a private flat local-word key in a disjoint namespace. Each machine represents word values as a finite write log. Lookup searches from newest to oldest and returns zero for absence as a total function. Admission forbids absent reads. The symbolic log stores affine forms and the concrete log stores Word64 values.
- Address registers and slot metadata are carried by a common typed admission state. An address records a unique slot’s base, word length and byte offset. A slot extends the active allocation by a nonzero length within 256 cells. Address addition requires a literal displacement at most the remaining bytes. The metadata may hold one-past addresses. Load and store require offset divisible by eight and word index strictly below the slot length. Load also requires initialization. A store marks exactly that cell initialized. Source and target have independent metadata. Within each trace the symbolic and concrete metadata agree.
- Each trace ends with a return of a defined word or the model’s terminal trap. The observations are the tagged alternatives `Ret(word)` and `Trap`, with no further effect. Local logs are private. Admission failure and unsupported syntax are validator statuses. Only the explicit admitted `TRAP` denotes a trap in these semantics.

## Guarded elaboration and executable correspondence

The paper semantics admits typed, straight-line instruction sequences using the original artifact guards. The guarded elaboration records resolved keys and literal operands. Bounds, definition sites, slot metadata, and captured argument ordinals are input-independent. The checked constant-read lemma discharges the value-dependent premise used by elaboration. If the symbolic value at a key equals `lit(w)`, the corresponding concrete read is `w` for every tuple. This applies when affine cancellation first made a register constant. Each successful guard therefore authorizes the same operation in both executions of the abstract trace.

| Artifact instructions | Checked word-model actions | Executable correspondence to audit |
| --- | --- | --- |
| `ARG`, `CONST` | Write the selected input or a literal. | `evaluate` checks the ordinal, updates the capture set, and writes a canonical `TvAffine`. |
| Word `COPY`, `LOAD`, `STORE` | Read one resolved key and write the word to another. | `word`, `define` and `local_index` enforce valid places. The dense arrays in `Machine` implement last-write lookup if the address and initialization bookkeeping agrees with the model. |
| `SLOT`, address `COPY` and address `ADD` | Metadata update with an unchanged word log. | The capability fields `base`, `length` and `offset` track the declared layout. The guard-to-capability correspondence has a written argument. |
| Word `ADD`, `SUB` | Modular addition and subtraction. | `tv_add` and `tv_scale` implement coefficientwise operations. At Word64, scaling by `UINT64_MAX` is negation. |
| `MUL`, `SHL`, `SHR` | Scale by a proven literal or fixed shift factor, or write a proven literal shift result. | `tv_constant` checks zero variable coefficients. Count guards and C23 unsigned evaluation must implement the declared word operations. |
| `RET`, `TRAP` | Return the read word or terminate at the trap tag. | `observe` requires the sole terminal at EOF. `check` compares arities, trap tags and, for returns, coefficient vectors. The auxiliary coefficients used by the x86 model start at zero and the LIR cases never assign them. |

The model proof starts from a successfully elaborated abstract program. The table identifies obligations to derive the guards, typing, slot calculations and parser behavior from the executable validator. The artifact bounds of 256 registers, 256 local cells and 1,024 instructions constrain admission and parser resources. The induction theorems apply to arbitrary finite logs and traces.

## Checked simulation

Write `lift(S,x)` for the concrete log obtained by evaluating each affine write in symbolic log `S` on input `x`. The initial logs are empty and the layouts have no defined registers, captures or allocated cells. A related concrete state has pointwise-equal words and the same initialization and address metadata as its symbolic state. The proof uses the stronger log relation, so the last write to each location and every untouched location are preserved.

1. **Lookup.** The empty log maps to the empty log, and both defaults are zero. The constructor case checks a new write using the mapped-choice lemma, which splits the Boolean equality of the queried and updated keys. On unequal keys the parent hypothesis applies to the strictly shorter log.
2. **Expression.** The kernel checks every expression constructor, covering four arguments, literal, read, addition, subtraction, constant-left and constant-right multiplication, left shift and literal right shift. Polynomial normalization proves the arithmetic cases. The other parts are definitions over the same literal shift and factor values.
3. **Step.** A metadata-only step leaves the word log already related. A word write applies the expression equation and the defining equation for lifting a write. A constant-read guard uses the auxiliary theorem with its literal equality premise.
4. **Trace.** The end case preserves the initial relation. For a head step followed by a tail, the step equation establishes correspondence at the next states. The induction hypothesis applies to the tail at the new symbolic state. That hypothesis generalizes the initial log and input tuple before induction.
5. **Terminal.** Both return and trap commute with lifting. By congruence, equal symbolic observations denote equal concrete observations. The certificate checks this implication using symbolic equality as a local premise for arbitrary separate traces and terminals.

Within each trace the step simulation pairs projected word steps and permits an unchanged word state for metadata steps. Between two traces the relation is their common symbolic observation. One side may take arbitrarily many additional private steps. Preservation applies at observable termination under the declared absence of other effects.

## Kernel and trusted assumptions

The [readable certificate](../verification/validator_soundness.cert) records exact theorem statements, conditional premises, case splits and induction variables. The [fixed model](../verification/soundness_model.h) defines sorted terms and first-order equations. The [separate checker](../verification/check_translation_soundness.c) has no dependency on the compiler, its exporter, the translation validator, the instruction decoder, or any proof generator. Its normalizer constructs an equality argument by rewriting both goal terms. Reproduce it with `make verify-validator-soundness`. The same target contributes to `make verify-proofs`.

| Checked rule | Mathematical justification and scope |
| --- | --- |
| Sorted substitution and congruence | Replacing equal terms of the same sort in any term preserves equality. Repeated pattern variables must receive the same term. Normalizing to the same term supplies equality by symmetry and transitivity. |
| Definition unfolding and folding | Each equation is a reduction for the declared constructors or arithmetic definitions. Lookup decreases the word log and execution decreases the instruction trace. The reverse lift equation is the same equality used in the opposite direction. |
| Exhaustive constructor split | Every value of a declared algebraic datatype has one of its listed constructors. Constructor fields are arbitrary fresh values with the declared sorts. |
| Structural induction | The only recursive proof cases here are a prior log and a tail trace. The kernel pins the hypothesis to the immediate recursive field and leaves other parameters generalized. A nonrecursive case gets no induction hypothesis. |
| Premise substitution | A local equality is usable only in its current goal. The two conditional theorems are never registered as unconditional rewrite rules. |
| Word polynomial equality | Distributivity gives a finite sum of commutative monomials over $R$. Modular coefficients are compared exactly. Other word terms are atoms, so equality holds regardless of their values. Resource limits fail closed. |

Trust remains in the declared algebraic datatypes and definitions, the implementation of sorting, matching, induction and polynomial normalization in Fil-C C23, Fil-C execution, and the written bridge from artifact instructions to the guarded semantics. The kernel rejects a false equation, wrong update key, missing acceptance premise, removed induction and ill-typed goal in its negative controls. Independent verification of the checker and external review remain pending. The theorem leaves compiler producer fidelity, ELF decoding correctness, general control flow, nonlinear arithmetic, external memory effects and subsequent production passes outside its scope.
