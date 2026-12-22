# A continuation after argument disposal

[Assessment](report.md) · [Replay and remaining inference](acceptance.md) · [Original quantifiers](../gd37/freeze.md)

## D · Statement at the root loader

Use the unmodified production sources at bd9da6432b324611d5d5ed3beb492695b5d9c7af, checked against [the GD37 manifest](../../../verification/gd37/source.sha256) and the GD26 lexer. Import [GD38](../gd38/) and [GD39](../gd39/suffix.md) with their own quantifiers. The first covers a direct K window. The second permits a finite distinct object chain before K, optionally with one initial extra star and backing renewal. The present extension takes a different arm at 559. The following two new languages do **not** require an object predecessor.

Take the following bytes, LF after each definition, no trailing bytes. The displayed instance has one formal, one data token and no intervening spaces in the final argument.

~~~c
#define M(a) K
#define K(x) x ## z
M(u)(wid)
~~~

* Unused family. Replace a by a nonempty comma-separated list of distinct names with no spaces, either an initial segment of a,b,c or p followed by six decimal digits per name. No formal can coincide with a predefined key, M, K, define, x or z. The algebra handles every positive representable count. This specific production alphabet admits up to a million distinct formals. Use exactly as many argument fields, separated by top-level commas. Each field is a balanced token word of u, v, w, wid, star, nested parentheses and nested commas. Permit spaces between tokens preserving these boundaries, including empty fields. Separate consecutive names. No directives, newlines or other tokens in this word.
* Survivor family. Replace the first line exactly by `#define M(a) a`, and the first argument exactly by K. There is one successful child entry. This use of K has spelling and span at byte 37. The formal at byte 13 names a. No K definition descendant is substituted by M here.
* In both families replace the final wid by r stars, p spaces, w, l copies of i, d, for natural r,p,l. The ordinary host, file, stream, sequential access, allocator, zero initialization, arena, interner, line, LP64 size, successful representation and recursion guards from GD38–39 apply. Earlier logical keys survive successful rehash. All issued size and vector bounds must fit, including the initialized token arrays, final sentinel, full-width byte intervals and checked capacity doubling. Abort has no ordinary successor.

For every such successful production prefix, the collected records and their shared raw backing are private through last use. The predecessor returns the scheduled K followed by exactly the lexical suffix. The working stack retains its allocation event during scheduling. Every private nonnull cleanup operand is the base of its current event and is consumed once. The continuation can read the same spelling owner through its original loan. With work r+6 ≤ 1,000,000 the first K fold reaches the paste queries. Subsequent copies additionally require l+3 ≤ 1,048,576 and successful allocation. This stops before a generated-token theorem. Parser, charge and refusal shapes below are separate local implications. Full coverage of all callers is open.

## E · Where the cut comes from

The reviewed transfers are in [pp.c](../../../src/front/pp.c). The checker validates their symbolic consequences. It does not parse C. At 102–155 the adjacent opening parenthesis selects function syntax. Each fresh formal extends the distinct prefix. The single body word is copied by 51. No redefinition or directive changes the active branch at 1133. Names are looked up after both definitions. The three initializer names in any order and the two predefines precede define, M, formals, K, x and z. For x extra formals, M has logical id 7, the last formal 8+x and K 9+x. In the identity case K first appears in its own definition. The later word may already occur in an unused argument. Its key need only differ from K’s formal x and right operand z.

At 610,612,590 the next logical item is at length minus one. At 593 the caller pops M. It is defined and has null hide. At 595–597 the guard reads the top without consuming it. At 554 the full family exists even if the first charge fails. On success 422 removes the opener. The loop invariant at 425 has y completed separators, z raw appends, t+1+s unread tokens and original post-opener length y+z+t+1+s. Index y names an initialized record. Its start plus count is z. Depth counts unmatched internal openers. Only depth-zero comma advances the index and records a new start z. Excess fails before the write. Only depth-zero close consumes neither raw nor separator count and returns the closing hide. Too few fails here. Empty stack before a match diagnoses unterminated input. All other tokens append, with depth changing only for open and positive-depth close. Each step removes one token. This proves first match by induction on the unread length. It yields the correct cut for (u,v) as one nested field, for empty M(), and for arbitrary balanced prefixes. The last successful separator count is the number of extra formals.

## F–H · Typed intervals, generations and rights

|Production resource|Representation and transfer|
|---|---|
|554 family F|One fresh calloc event. For every i below n, [48i,48i+48) contains start, count, embedded expansion [48i+16,48i+40) and mark at 48i+40. No disposal right for a member. A zero-count macro instead takes the historical null arm.|
|445 raw R|One vector for all records. A separator creates an index, never an interior pointer. Initially null. Append stores at old length. Any current initialized coordinate is below capacity. First allocation has 16 slots. On successful doubling the old prefix retains values at the same indices and only the new event may be freed. No raw pointer survives this growth. Failure to allocate aborts.|
|520,408,414|Only the singleton survivor needs a raw view. Read the current raw event at start 0. Split its ticket 2 into 1+1 during seeding. Preserve the enclosing F fields outside the selected output. Child output borrows the 24-byte embedded descriptor, never the whole family's retirement capability.|
|Child and cache C|New child input consumes its sole K at 593, so no next token exists at 596. The parent's pending opener belongs to a different descriptor. 600 appends one K by value to C, 603 frees the child input, 415 leaves recursion and 416 marks. Only a true return reaches 529–530. Rejoin the raw views.|
|Input, body B|For pending length s, arbitrary pending cell j<s is below the matched close at s. Any raw data read was above s. Projection into three distinct 88-byte points orders them at 0,88,176. In empty cases omit the unused data observation. 579 writes only the vacated close, since capacity bounded the original s+3+interior length. No operation in between can resize this input.|
|Shared file and hide|The file point has retained and active GD31 shares. The latter moves down sequentially. Copies confer no tickets. Hide cons uses a fresh initialized 16-byte arena point, separate from every vector. No private free has arena disposal authority.|

The projected token points are observations of the relevant prefix and spare, not physical capacity claims. The private doubling schema uses the 16→32 case and the symbolic inequality 1+cap ≤ 2cap. The actual raw release checks the fit and renewed projections separately. Opaque service and output root points stand for compatible resource classes under the transfers below. Stored indices are stable across growth. There is no borrowed raw pointer until collection stops.

## I · Continuation requirements

[Five GD32 exits](../gd32/rules.md) stay distinct. A 412 hit needs a previously completed cache. Refused 413 leaves a fresh unmarked field. Successful 414 leaves, marks and permits acquisition. Failed 414 leaves and marks possible partial output but grants no subsequent use. Terminal 414 entails no leave or return. Only a fresh singleton successful child is needed here. Re-entry with arbitrary marked contents remains outside the proof. The historical widge → widget, [widget] and two parent publications, and [start] followed by invalid +x are preserved at their existing finite scopes.

Working backwards from 598, success needs a readable scheduled head and untouched suffix. Failure still needs the earlier caller resources and the right to dispose of input at 603. It requires no new pop. 584 needs private B or null. 583 additionally needs R or null. 582 needs F with all embedded reads finished. 581 needs F and the remaining cache operands. These are sufficient conditions. No weakest-precondition claim.

The checker covers the shapes entering this sequence. Before any charge succeeds F already exists. Parser failure may have no raw allocation or a filled prefix and has no cache or B. Entry refusal in the singleton case leaves R and F. Publication refusal can follow a completed child with C still live. Neither false result schedules the replacement. A prior work budget of zero or one models a local refusal, whereas the root example starts with room. Errors and diagnostics obey the existing reviewed non-retention contract. Failed recursive children with an arbitrary partial cache need their own producer proof. A failed allocation that aborts is terminal.

## J · Incoming references by constructor

Use one event injection for the whole path, retaining the GD38 file point at 1. Service represents the active pp state and reachable source manager, raw lexical array, source vector, macros, arena, interner, options and diagnostics. Output includes the live outer expanded descriptor at 649 even when empty. Service and output are quotient roots. The checker validates their projected dependencies, not a field-by-field heap extraction. The reason the projection suffices for private disposal in this domain is the following incoming-edge induction.

|Source and guard|New or retained reference and last use|
|---|---|
|51,102–155,610–612,649–650 before allocation|Definition bodies and parameters are arena copies. Source and suspended caller roots predate F,R,C,B. Freshness excludes edges into their future events. Lookups read names and hide nodes, without storing an argument address.|
|554–560|Only the activation holds the calloc base. All records initialized. Calls receive F or selected subobjects temporarily. No table insertion. The source pointer into 610 belongs to the suspended frame and remains live.|
|422–445,235–245|Local current is by value. Embedded starts and counts are numbers. Append may replace R before any interior can escape. Replacement invalidates old rights. The descriptor alone receives the new base. Tokens carry file coordinates, scalar keys and possibly hide pointers. No slot address is a token field.|
|408,520,528,414|The singleton selects a temporary pointer into sealed R and a pointer to F[0]. The child receives that slice by value and writes only to F[0].expansion. Its input copies R's token dependencies. In particular the child never receives the parent's pending stack as its own input.|
|593–603,415–416,529–530|On singleton child input the function guard cannot consume the parent's opener. The only append stores K in fresh C, rooted by F. No new macro call, formatting, interner insertion or paste. Child input freed after its last read. No returned pointer. The mark is a scalar write. Local borrowed raw and cache views expire with substitution.|
|480–482,534–546,561|The unused body copies a definition spelling with the call span. The used arm copies the lexical K by value from C. The first-space edit preserves all links. The one-token fold cannot paste. B receives neither C nor R as a pointer.|
|563–579|Both intersection inputs are null. Allocate one arena node (M,null). Union with null retains this node. 571 changes spacing only. A single surviving K takes the in-capacity stack slot. Its only dependencies in this projection are the source and the node. The lower prefix keeps lexical null hides.|
|Calls and external contracts|Allocator bookkeeping is outside program roots. Under the ordinary host contracts no service retains allocator arguments, a borrowed stack pointer or a diagnostic argument. The charge, lookup and recursion services receive the state or diagnostics, span and scalars. Their actual counter and diagnostic effects are allowed. No pointer to F,R,B,C is reachable through those inputs. The child output store to F is the one private edge that persists until 581.|
|581–584,598,603|Active owner operands are separate from future caller roots. Compute transitive reachability after consuming just the current operand. Cached data pointer bits remain in a visited record, but no operation evaluates them again. A later descriptor, or any interior even of zero length, is still a root if readable. Returning false retains disposal obligations, then exits the rescan loop.|

The 240 GD37 direct calls and 6,723 private writes are inventories. The table supplies the narrower semantic interpretation for these paths, including indirect field writes. Arbitrary generated tokens, earlier aliases from a more general suspended parent and indirect writes by a recursive 414 are outside this argument.

## K–L · Retirement rule and induction

**A, local.** Fix one state with live event o and a continuation whose directed references include every subsequent observation and live permission. Separate the consuming base operand from future roots. Require exclusive whole allocation and a separate disposal ticket, current generation, no outstanding loan, and no future path into o, including through embedded pointers. Removing this operand cannot create an edge. GD31 Drop consumes exactly o. All retained paths and their final typed intervals therefore still denote the same events, and all tickets outside o survive. The least closure in the reader grows monotonically over finite role bits. It retains indirect dependencies even if direct descriptor roots have been removed. Event replacement is a different transition requiring a fresh event and explicit transport.

**B, production.** The constructor induction above derives the private graph for this predecessor. Source and arena are independent of private storage. The only path into C after substitution is its embedded field. R has only its descriptor and B only its descriptor. Fresh disjoint private events are justified by overlapping lifetimes, with dead event names injectable even on address reuse. At a raw move all old private interior loans are absent. Project the current event before checking 583. Ordinary successful histories have either all null caches or one populated cache. A null operand requires no ticket.

**C, indexed.** At i∈[0,n] the first i field reads are finished, those tickets are spent, F still exists, and every later cache is null or has its own whole-event right. R and B remain current. Use n−i as measure. At i<n set n=i+1+y. The read at offset 48i+16 ends before the flag. Every j=i+1+z<n has a disjoint field and independently fresh live backing if nonnull. Project one such later record and its retained interior. Read the operand once and remove only that edge from future reads. Apply A or null. Restore the same invariant at i+1. For y=0 the next index is n. Free F only now, then R and B in that order. Zero records skip the loop. Reserved empty and partially initialized private events are covered locally because release checks the whole extent and no initialized token read is required. Multiple populated caches require the indicated separation and last-use premises. They have no new arbitrary production producer. A transfer without the corresponding right cannot instantiate this rule.

**D, original.** The quantified 05c ranges over every applicable activation, service history and retirement. The preceding initiation proof handles precisely the two new producer families. It cannot instantiate the general recursive child case.

## Worked cases and boundary checks

The private root-loader observer from the qualified revision separately checked the emitted tokens and EOF. The checker establishes the cut and the resumed first operand demand only. Complete outputs in this table are finite observations.

|Invocation|Producer and observed result|
|---|---|
|`M(u)(wid)`, `M(wid)(wid)`|Unused single field. Both yield widz. Equal spellings at different offsets do not permit substituting one origin for the other.|
|`M((u,v))(wid)`|The nested comma is data. One unused argument, widz.|
|`M(u,v,w)(wid)`|Three unused fields under M(a,b,c), widz.|
|`M()(wid)`|One empty field, null raw storage, widz.|
|M with 17 space-separated copies of u, then (wid)|The 17th token requires the first raw doubling. Observed widz.|
|`M(K)(wid)` with identity M|The singleton child emits K into the embedded cache. Observed widz.|
|`M(u) + wid`|The plus blocks invocation. The observer checks the full K, plus, wid sequence. Only the non-consuming lookahead has a new local proof.|
|`M(u)()`|The empty terminal argument uses a placemarker and yields z. Outside the nonempty final word theorem.|
|`M(J(u))(wid)` with identity M and J(b) K|Observed widz. The [nested proof obligation](acceptance.md#first-remaining-production-inference) stays open.|

At the matching delimiter, the local prefix relation can frame extra unread slots below the suffix. Following `M(u)(wid)` with additional tokens does not change the depth-zero close in this parser. Their own processing, charge, roots and final interactions are outside the two exact source languages. The same distinction applies to a longer mixed object/function chain. The GD39 object step introduces a nonnull hide list. For a function invocation one must account for the intersection with the closing token's hide and the possible prior output, work charge and backing change before applying the resumption step. No mixed-chain composition follows just from the projected equal head symbol.
