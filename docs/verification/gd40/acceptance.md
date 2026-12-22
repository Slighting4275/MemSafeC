# GD40 acceptance, dependencies and continuation

[Theorem](ownership.md) · [Assessment](report.md) · [Preflight](preflight.md) · [Status](status.tsv)

## Stable replay

Build in a fresh default checkout of the implementation. Read [the storage policy](../../STORAGE.md). GUARD is the absolute path of a verified project guard, LOG is a new absolute private file on the same filesystem. Reserve the forecast before launching. Keep production source, proof inputs and tools stable. Each further long command needs its own new log.

~~~sh
"$GUARD" 5 "$LOG" make -j6 verify-gd40
build/tests/gd40_derive >build/gd40/independent.cert
cmp build/gd40/independent.cert build/gd40/continuation.cert
build/tests/gd40_check build/gd40/independent.cert --restricted
build/tests/gd40_derive --rename >build/gd40/independent.rename
build/tests/gd40_check build/gd40/independent.rename
build/tests/gd40_regress
build/tests/gd40_check build/gd40/independent.cert --original
~~~

The last command must exit 86 with the exact unresolved 05c diagnostic. Replay in a restored layout starts with the existing binaries and build files in its isolated run copy. Use [GD39 replay](../gd39/acceptance.md) for the imported reader and earlier independent paths. Exit 1 identifies a malformed or invalid numbered row, 2 an input or prerequisite failure, 87 an unsupported demand. A missing source transfer cannot be added by appending a success row. Exit 0 requires a complete derivation, end-of-input, independent GD37 and GD39 replays and subject binding. A restricted success never authorizes a universal demand. The coverage mask records only two necessary producer cases. It is not an exhaustive partition of the original problem.

## M–N · Production simulation and joins

A state observation uses a single sequence of allocation events with logical roles, one file loan, current stack positions, and a live continuation. Allocation names may be uniformly renamed if all uses agree. Every local coordinate projection is at one cut in that same execution. The proof has three distinct interfaces.

1. Read [the proposed coefficients](continuation.cert). GD36 affine equality and coefficientwise inequality check symbolic substitutions over naturals, on the original guarded C domain. The eight parser rows give action, depth slope and constant, separator and append deltas for each kind and depth class. The structural checker obtains the guards from the reviewed source cases. During argument matching, each pop strictly decreases unread length. Scheduling can increase stack length. No infinite stuttering is used.
2. The [retirement checker](../../../verification/gd40/retire.h) projects a fixed number of arbitrary coordinates. Every active role has an owner event. Role edges include every *future private dependency* under [the source argument](ownership.md). The file references use one compatible borrowed point, and newly scheduled links use an initialized arena point. The new raw event dominates the projected retired one. Reuse capacity when the current prefix fits. Earlier doublings are alpha-renamed by the same step. The first 581 step and its arbitrary successor require the last read and disjoint sibling obligations independently of any supplied set of remaining references. These are local lemmas, not an inferred graph of the entire C heap.
3. At successful return only one body element survives. M's invocation span is separate from definition K's spelling. The child K instead retains its own span and spelling. Intersection of null lexical histories is null, cons adds M, and union with the surviving null history keeps this node. K differs from M. For x extra parameters carry K's actual key 9+x and the unused definition ancestor 6+2x. After selection, restricting to M and the live names at and above K permits a translation by −x on the latter. The discarded formal interval is [8,8+x]. No later test compares K to a discarded formal. The singleton child uses the identity translation. A surviving source token needs no pointer to either argument vector.

Write D=15+2x+z bytes and N=7+2x tokens for the first definition, where z counts extra formal bytes. U contains n=x+y tokens and n+t bytes including top-level separators and spaces. Definition z of K is at ordinal N+8 and byte D+18. The invocation M is at N+9 and D+20. The matching close is at N+11+n and D+22+n+t. The first suffix opener is one later on each axis. For M(wid)(wid) the equal names begin at bytes 37 and 42.

The GD38 local consumer needs initialized lexical spelling, the relative order inside the suffix, and z's earlier spelling. Its old call slot cannot simply be renamed to the scheduled occurrence. Embed its definition coordinates by adding N and D. Embed suffix ordinals by N+n+2 and bytes by D+n+t+2. The old head position is only an index origin at the matching close. The returned head obtains eligibility from the separate K and hide derivation. The variable suffix offset law is pointwise and preserves differences, lengths and end bounds up to the registered byte count. At r stars the remaining length after 593 is r+3. Slot zero is the closing parenthesis. 422 and 425 consume the original opener and data. Reapply GD37 at 445 and the GD38 publication induction. The initial two charges are 558 and one successful 536 or 546. Emitting the child K at 600 does not spend a macro charge. For K, adjacency selects raw at 520, 534–536 publishes each argument token, and 546 supplies HASH2 and z. 561 reaches 462 after r+4 additional units. The optional 502 and 508 paths are not taken. 652 needs a successful whole expansion that this first-paste theorem does not establish.

## O · Dependencies and architecture

[The original edge inventory](../gd35/cycle.tsv) fixes the direction. P03→P05 is an earlier 408 borrow, P05→P03 a 414 continuation. P03→P09 is the producer of selected slices. P05→P09 frames optional recursion. P06→P12 is a same-state spelling requirement and P12→P06 a shared-service update. P09→P12 follows the completed publication loop, P12→P09 follows optional folding. P05→P12 protects the in-place destination and P12→P05 supplies scheduled descendants. Allocation, stream and host contracts are external. Recursive induction requires a strict subderivation. Same-state requirements must hold simultaneously.

The chosen invariant couples current initialized words, private rights, file and hide dependencies and the next control requirement. Fresh introduction and token copies establish it for these producers. The consumer checks use the same loan and returned ancestor. The general five-way invariant lacks an initiation and step proof at arbitrary child entry. Safety of a finite prefix does not imply termination. Matching and cleanup decrease unread tokens and remaining records respectively. The singleton child cannot take another macro branch. An unrestricted child needs more than that measure.

|Approach|Decision before extension and result on review|
|---|---|
|A · Enlarge grammar only|A quick discriminator, but a case list cannot justify arbitrary 581 or failure. Keep fixtures outside acceptance.|
|B · Local actions|Reuse GD31 release, framing and replacement. Its release accepts a retained inventory and cannot derive root coverage. Derive incoming edges in the restricted transfer.|
|C · Continuations|Index the last required read independently of token liveness. This keeps the family through all embedded accesses, even after a failed charge.|
|D · Simultaneous induction|Use one restricted invariant. At recursive 414 a same-state conjunction alone would reproduce 05c. Leave this branch open.|
|E · Backward requirements|Compute closure starting from the consumer and pending operands. Check constructed forward shapes against the demand, including false exits.|
|F · Discovery|Affine candidates and role partitions suffice. A second solver or inferred global fixed point would increase the trusted boundary without supplying the missing recursive producer.|

## Research application record

Only the supplied design descriptions were used offline. No paper, program or proof environment was downloaded. The following are adaptations whose soundness depends on the stated MemSafeC transfers.

|Reference|Application and independent obligation|
|---|---|
|Calcagno, O'Hearn and Yang, Local Action|Retain disjoint obligations through GD31 Drop only after future reachability and disposal checks. A successful allocation needs a fresh-event extension, not fixed physical addresses.|
|Appel and Blazy, Cminor separation logic|Backward 598 demand distinguishes failure from pop. The implemented continuation is a projection with explicit pending reads, not the full Cminor logic.|
|Nipkow, recursive procedures|Use a smaller completed child only for the singleton. No unbounded recursion or termination rule follows.|
|Krebbers, separation algebras|Typed record and subobject offsets coexist with whole-event disposal. The LP64 layout and zero representation remain checked or assumed as specified.|
|Bornat and collaborators, permission accounting|Use existing 1+1=2 point tickets and a separate disposal right. Read sharing cannot license a store.|
|CompCert small steps|The eight delimiter transfers, loop successor and terminal demands connect local states. The reviewed C effect map remains trusted.|
|Rideau and Leroy, structural validation|Work backwards from next accesses. Reachability must agree with fresh construction. No weakest-precondition claim.|
|Besson, Jensen and Pichardie, proof-carrying code|Separate coefficient proposal from ordered independent validation. No assumption that invariant generation is complete.|
|N3096 §6.10.4 and GCC internals|Motivate lookahead and eligibility distinctions only. Actual branch meanings come from MemSafeC, with no claim about arbitrary standard preprocessing.|

## First remaining production inference

Test the same source revision with these bytes.

~~~c
#define M(a) a
#define J(b) K
#define K(x) x ## z
M(J(u))(wid)
~~~

The local production observer produces widz. This is a reachable execution, with no new independent entry proof for the three-definition grammar. At 414 the child input is J ( u ) in logical order. Unlike the accepted singleton child it pops a defined J with a pending opener and enters 598. The parent F₀[0] is live, its embedded C₀ at +16 is borrowed for output, R₀ is the sealed current four-token generation, and the outer stack still holds (wid). J allocates F₁, R₁ and B₁. The new scheduled token may depend on a hide cons for J. At 581–584 the ordinary future includes the suspended M activation and the child's own rescan and destination. F₀ cannot be disposed of or aliased to F₁, and the child output may legitimately change C₀'s event. These are dynamic events, not fixed address numbers.

Current facts give the local delimiter, publication and release implications and the GD32 return split. They do not prove that the **actual** arbitrary nested destination and suspended raw view form a compatible continuation invariant through another activation. Applying the accepted singleton lemma would require no pending child opener. Applying local Drop alone would assume the missing incoming roots. The surviving spelling must still refer to J's definition, J’s node must remain readable through union, which preserves membership by constructing a fresh J → M link, and the cache must be read from the event returned to 529. A failed child can leave a marked prefix without any consumption right.

The smallest useful result is a parametric extension of the argument-retirement step over an actual embedded output loan. Start from the 408 slice and 414 destination. Establish the disjoint fresh child partition from those producers, preserve all incoming future edges on every child transition including output replacement, prove both true and false return obligations at 415–417, then discharge the resumed read or disposal demand. Check the same service history and event injection in both projections. Use induction on strict child derivations with an inner unread-prefix invariant, never same-state circular assumptions. Replay the restricted and original demands above and reject a retained parent interior, stale output generation and marked-failure publication. This would remove this particular 05c obstruction. General 03a–c, 06a–b, 09b and 12b–d still require their other producers.

### Reproducing the discriminator

The portable proof path is the [stable replay](#stable-replay) above. To repeat the separate observation with the retained local materials, set TREE to a clean checkout of the qualified revision, EVIDENCE to the private GD40 directory and LOG to a new absolute log. Use a fresh private copy of the worked inputs, so the archived binary and its digest stay intact.

~~~sh
mkdir -m 700 "$EVIDENCE/observation-replay"
cp -p "$EVIDENCE"/worked/*.h "$EVIDENCE/observation-replay/"
cp -p "$EVIDENCE"/worked/Makefile "$EVIDENCE"/worked/production.c "$EVIDENCE/observation-replay/"
"$GUARD" 1 "$LOG" make -rR -C "$EVIDENCE/observation-replay" ROOT="$TREE" observe
~~~

The expected recursive.h observation is one identifier widz and EOF. That output does not authorize the overlapping parent and child views. The independent original demand must still return 86 for the historical proposal.
