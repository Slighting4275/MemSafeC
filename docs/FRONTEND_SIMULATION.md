# MSC-024 · Finite frontend simulation

Run `make verify-frontend-certificates` for derivation replay and production predicates.
Run `make verify-frontend-simulation` for those checks and the translation and backend comparisons.
The implementation is conditional. A selected evaluation derivation specifies child order,
edge choices and primitive steps. Establishing such a derivation and all its atomic
contracts for an arbitrary production input remains open.

## Gap and result

The [expression](EXPRESSION_SEMANTICS.md) and [statement](STATEMENT_SEMANTICS.md)
models check local endpoint, order, continuation and cleanup equations. The interval
certificate verifier and Boolean laws alone cannot bind a recursive premise to
a strictly smaller derivation or quantify over an unbounded sequence of back edges.
The new checker implements mutual induction on finite derivations and inductive
invariants for synchronous transition systems. It checks a proof supplied separately
from its producer. Its rule soundness argument below remains trusted.

For each of the 14 least relations in `verification/simulation_rules.h`, for every
finite derivation from source cut c to d with projected word w, and **every** MIR
configuration m related to c, there exists a finite MIR fragment from m with word w
ending related to d and with the indicated terminal status. Quantification includes
the incoming concrete history. This is a theorem about composition given the typed
primitive contracts below. Four finite transition models independently discharge
specific local preservation obligations for arbitrary input lengths.

## Interpretation

A cut includes position and continuation, activation stack, environment, values,
temporaries, storage, origins, loans, authority, demand, cleanup stack, arenas,
outputs, status and history. An object key includes activation, declaration or
temporary site, construction occurrence, root, allocation generation, epoch and
projection. A new loop construction or recursive activation gets a fresh occurrence.
Each leaf records initialization, ownership, partial move and guard. A deferred
action retains resolved declaration keys and reads current values at execution.
Terminal cuts have no subsequent step.

A MIR position includes function, block, instruction offset and possible terminator.
MIR configurations additionally carry local and temporary maps, places, summary,
analysis facts and pending obligations. Use the 25 interpretations in
[frontend preservation](FRONTEND_PRESERVATION.md). Project the ordered storage,
origin, loan, demand, move, initialization, cleanup, call, arena and control
observations, retaining identities and relevant diagnostics. Ordinary computation
can stutter only for an empty projected word with a preserved relation. A chosen
path may traverse several blocks. Alternative conservative edges need no concrete
execution. Native LIR and generated C23 separately consume checked syntax.

R(c,m) uses **one** history for all components. Position and pending continuation
agree via the selected fragment boundary. Keys agree via live maps, guards agree
with concrete pending responsibility, and for each query at this boundary
must ⊆ concrete ⊆ may. Apply the upper bound to possible moves, loans, invalidity,
origins, demand and possible cleanup, the lower to definite initialization,
guaranteed authority and known variants. Exact selected observations use equality.
Abstract joins may lose associations. No Cartesian product of facts is asserted
realizable. The base requires a typed activation with live canonical argument roots,
matching local maps, epochs, initialized arguments, incoming ownership and
authority, caller aliases, region and cleanup contracts. Empty stacks and exact
initial bit images are covered by the invariant checks. Arbitrary external
references and function entry maps still require witnesses.

## Derivation calculus and replay

The trusted table `sim_language` gives the complete ordered grammar. E is value
evaluation, D place evaluation, G aggregate leaves, T temporary expiration,
L selected sequence, S statement, K cleanup, R return capture and cleanup,
A frame operations, H outward scope traversal, W condition-first iteration,
F increment-bearing iteration, P live prefix and X terminal prefix. Read each row
as a constructor with one proper subderivation per uppercase symbol and one
primitive transition per lowercase symbol. Empty rows are identities. Input trees
are evaluation witnesses, including selected children only. They need not be syntax
trees. See [constructor mapping](verification/simulation-coverage.tsv).

Each lowercase symbol requires a local contract for its actual cut pair. From any
related input the operation can take its projected word and reestablish R at
the corresponding exit. This premise is per individual transition only. The alphabet
uses v for pure value work, r observation, b branch, q reference formation, d
projection, w installation, c capture, u destruction, m move, a call entry, t
temporary, k call completion, x frame exit, i binding, h/g scope push/pop,
f/s defer registration/selection, o/y/z arena creation/reset/release and j transfer.
l is one arbitrary live primitive step and p one final terminal step. Neither
stands for an arbitrary prefix. The contract line pins common history, freshness,
edge typing, effect alignment, order and live entry. Branch truth, lexical legality,
which actions belong to an edge, primitive word fidelity and actual update
compatibility are external unless separately checked. In particular an operator
name cannot certify evaluation order.

The file is ASCII with LF, starts with `sim_contract`, and ends with `sim_claim`
and EOF. Each clause occurs once with two digits (byte minus 33, radix 64),
its table name, a space and a postfix derivation. Within a clause of arity n
the implicit universal variables are cuts 0 through n, words 0 through n−1
and a related entry. Letters starting at A encode zero-based indices.
A slot [i,j] proves simulation along exactly the contiguous subword from i
to j exclusive. The slot binds the entire state and history at both cuts.

* Z i proves [i,i] by identity and empty concatenation.
* I r k i j specializes the proper child hypothesis r of sort k at its own
  endpoints i=r and j=r+1. M uses the corresponding declared primitive.
  Clause-local ordinal binding forbids free variables, capture or substitution
  from another clause. Repeated child sorts retain distinct ordinals.
* C a b composes earlier slots with the same middle variable and a live left
  result. Instantiate the right universal premise at the left existential exit.
  Concatenation is associative and preserves the whole ordered word.
* Q k a requires the correct sort and slot [0,n], terminal exactly for X.
  Slots cannot refer forward. Bounds are 16 premises and 33 slots per row.
  These limit proof schemas, leaving derivation depth unbounded.

Mutual induction is sound because every recursive premise has fewer constructor
nodes. Coverage and these slot rules prove all constructor conclusions under
their hypotheses. P starts at zero and extends by a proper shorter prefix plus
one step or completed fragment. X appends p and cannot be reused as a live child.
Thus cycles require no acyclicity premise on the execution graph. For W use
the header cut before the test, for do enter the body before W, for F enter
after initializer and execute the increment after body cleanup on continue.
Break omits the recursive call. Abrupt outcomes require an appropriate selected
derivation or primitive prefix, never a fictitious normal suffix. Distinct rules
with identical premise lists prove the same composition law. Target choice
still needs the edge contract. This includes switch matches versus fallthrough,
tag assumptions and the distinction between break and continue. Every finite
prefix of a divergent execution with these premises is covered. There is no
progress, eventual cleanup, infinite-trace or normal-return guarantee on a trap.

The checker supports fixed universal schemas and existential fragment composition.
Equality is syntactic cut identity, conjunction is simultaneous premises, alternatives
are constructors, inclusion uses pointwise Boolean implication. It offers no
unrestricted first-order substitution, quantifier search or general recursion.

## Local induction and compatibility

After the clauses come binding, ownership, ancestry and product, each with
16 four-digit lowercase hex row masks, target bit t in source row s.
The producer saturates reachable pairs, adding at most 256 bits per machine.
Replay independently checks initial images, the observation predicate at
**every supplied pair**, and closure for **every enabled source symbol**
using independently defined target transitions. Hence the relation contains
all paired runs by induction on input length. No bound on word length is used.
This proof concerns these quotients, whose alphabets and transition functions
are trusted definitions in `simulation_invariant.h`.

* Binding folds oldest to newest over match and selected-identity bits.
  Appending a matching declaration overrides a reverse suffix search,
  otherwise its result persists. Querying an arbitrary identity distinguishes
  absence, another result and this declaration. Apply to the complete reverse
  scans in sc_lookup_sym, sc_lookup_var and sc_lookup_decl under valid arrays,
  correct lengths, matching name or resolved declaration predicates and
  sentinel contracts. Each decrement starts above zero. Removing a suffix
  restores the prefix result. Fresh renaming leaves an older registered key
  unchanged. sim_stack checks the Boolean cons and current-value laws per bit.
* Ancestry skips strict descendants and decides actual identity at equal depth.
  A deeper destination fails. This uses a persistent unique parent chain with
  strictly decreasing depth and truthful comparison symbols. Equal depths
  alone permit sibling jumps. SC0221 remains mandatory.
* For each dynamic leaf the source bits are initialized, owned, moved and
  pending. Target bits are initialized, moved and guarded. The relation requires
  ownership iff pending, ownership implies live, and exact flag correspondence.
  Empty, plain and owned initial states admit init, move-out, expiry, observation,
  other-key, capture and installation as enabled by sim_leaf. Capture detaches
  the old responsibility from the receiver. The new installation precedes
  destruction in EDcwu. The captured key still needs a paired registration
  and discharge witness. Receiver-local induction alone cannot establish that
  transfer. Exactly-once execution additionally needs registration, guard
  fidelity, an executed exit plan and normal progress. A trap can stop cleanup.
* Product tracks two concrete bits at once against paired may and must masks.
  Set, clear, identity and joins with any peer singleton preserve the **same**
  selected concrete pair. sim_product checks the general pointwise transfer
  (x minus kill) union gen. Lower kill and upper gen bound may from above,
  upper kill and lower gen bound must from below. Join uses union for may
  and intersection for must. An unrelated dynamic key cannot consume a token.
  These laws apply only after establishing polarity, query identity, kill and
  generation bounds for the actual analysis.

Composition with S03–S05 needs one canonical root and compatible full and
prefix paths, barriers and indirect bindings. S06–S09 need the same loan
ancestry and first-edge authority, reachable inputs, fixed-point inclusion
and complete backward observations. Join inclusion preserves existing
overapproximations including path-relative extra facts. S11 needs argument
order, fresh frames, caller-visible substitutions, capture before cleanup
and surviving outputs afterwards. Summary application, body extraction and
opaque contracts remain distinct. S12 needs actual cleanup selection, mutation
effects and token keys. Arena steps require matching epochs and dependent
cleanup before release under the existing lifecycle contract. No OS mapping
or unrestricted alias theorem follows.

## Production and evidence boundaries

sc_check_stmt renames a hiding declaration when deferred code needs stable
binding. With a constant return the fresh C object can have no remaining
syntactic use. The emitter now accepts the rename marker alongside compile-time
use at ordinary and for declarations. The marker tracks the reason for renaming
even if another use exists. It suppresses only the declaration warning and
preserves initialization, addressability, cleanup and use of the resolved name.
The unchanged parent probe prints 3, and the return using the inner value
still gives 34. In deferred_nested the side effects print 7 then 8, the loop
defer prints 6, construction prints 4, destruction prints 5, deferred reads
print 4 and 3 after an increment and main cleanup prints 6.

sim_source checks preprocessed predicates, including both attribute sites.
The source evidence depends on tokenization, traversal and helper contracts.
Classification remains separate from proof replay. The new trusted code is
the clause specification, parser and inference rules, automata and Boolean
laws, source checks and their integration. The builder is unnecessary for
acceptance. CLI self-tests also expect canonical mutation sites. A changed
claim cannot change the checker goal. Negative tests include malformed binders,
missing clauses, forward proofs, wrong endpoints, terminal misuse, faulty
updates, joined polarities, stack decisions and missing initial rows.

The additional source interpreter runs four deterministic bodies (mask 0–3
for continue and arena/early return), n from 0 to 5, x equal to the mask.
It evaluates actual call bodies. Within a frame it numbers new bindings and
compares source and destination serials to the MIR path's independent named
initializations. Reused static names can denote distinct constructions.
The comparison uses real checked nodes, branches and in-memory MIR. The
exported witness trace supports regeneration and comparison. Parsing, export
fidelity, the evaluator and the backend observation harness remain trusted
for these finite results. Nested callee evaluation does not give a cross-frame
heap bijection. Unsupported forms outside these inputs gain no translation
classification. Cleanup and trap fixtures are separate backend observations.
