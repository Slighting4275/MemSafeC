# GD43 · From a scheduled token to its raw use

[Scope A](freeze.md) · [Assessment B](report.md) · [Implementation](../../../verification/gd43/) · [Acceptance and review](review.md) · [Replay](preflight.md)

All sites refer to [pp.c](../../../src/front/pp.c) at fc65944f94096c374bd1024355610f97a14a6432. Read the equations below with the GD31 host contracts and GD33 R. This file distinguishes a proof about direct token flow, a conditional proof about one compatible world and a restricted application. Giving a token a constructor class does not give it a current read ticket.

## C · Production roots and constructors

The private [bindgen](../../../src/tools/bindgen.c) caller, the preprocessing entry at 1185–88 and recursive file entry at 964 feed file processing at 1035. The file loop handles path checks, loading, lexing, directives and ordinary windows. Only the historical general prefix 1056–1076 is closed. All later rows are internal implications. The [independent reader](../../../verification/gd43/ports.h) checks 35 line-specific substrings against a hash-bound unit, searches the pinned unit for unaccounted calls of eight named functions and compares an independent least fixed point against every proposed set. It also requires [ordered production guards](../../../verification/gd43/closure.h), the pinned subject digest, actual subject hashes, historical acceptance and the independent 240-call closure. This is a specialized translation of selected operations. C typing, the choice of ports, their transfer meanings and the file-loop argument below still require review.

|Input or constructor|Actual operation and class bit|Payload obligation|
|---|---|---|
|Ordinary source, include, embed limit|1152 then 650, 930, or 998 then 868. At 610 copy token, span, default null head then 612. Lexical 1.|Registered file, current file key and high/low words. Direct output shortcut near 643, header copy 927, emitted embed bytes 1026 and final EOF 1193 do not seed this stack.|
|Conditional expression|1099 or 1116 → 883–904 → 868. Retain unchanged tokens or change defined to integer with computed value. Prepared 2.|Preserve actual original spelling and metadata through prepared-vector stores. Newly set value alone does not reconstruct span.|
|Object/function body|143 and 155 after parameter processing, arena copies 48–54. At 480 use original span then replace diagnostic span 482. Lexical 1.|Keep the definition and original source alive across includes.|
|Predefined integer|1185–86 → 83–89, builtin 4. File-less case can require 301–302.|Formatting and current interned decimal view.|
|Argument, cache, optional|520 first selects raw. 528–530 can switch to current cache. 534–536 copy and edit first space. 498,501–502,508 handle optional recursion and copying.|Propagate input class. Keep parent ID and ordered copy event distinct. Never give an output the raw backing.|
|Stringification|504 or 523 → 351–392. Quoted 8.|388 interns value, 389 interns spelling. Preserve both histories, each exact length and current inverse.|
|Paste|502 or 561 → 462. At 307 select right if left is EOF, otherwise left, inheriting left spacing. Two markers give EOF again. If neither is a marker use 332–344. Scanned 16, fallback preprocessing number 32.|Marker selection retains the selected key and head. A new scan has two ordered parents, an intersection head and a canonical key. A fallback need not be an identifier.|
|Marker|514 or 540, bit 64, can survive a fold. At 570 skip before 579.|Carry spacing across skipped entries. No such constructor enters the pending word through this path.|
|Recursive output and rescan|414 seeds from 408. 600 can feed cache, 536 can copy again. 579 and 590 are the only direct input pushes.|Prove at each introduction, including older callers and kept suffix. Partial output must not become consumable via the flag.|

For each directed edge take the incoming set, union constructor additions, subtract only justified exclusions, and require inclusion in the target. Start every set empty. Monotone finite union adds at most seven bits per place. The independently iterated least solution has pending, popped, raw and selected masks 63. Cycles cannot create classes on their own. These are possible classes under the model. Reachability of every combination does not follow. The slot type contains a scalar token, scalar span and symbol, a hide pointer and an operator flag. The hide node contains a name and next pointer. In the pinned direct constructor fragment the base heads are null. Cons at 269–270 uses fresh arena storage with the prior head as tail. Intersection reuses equal heads or conses common elements, union adds absent names. Copy and tail preserve the null-or-arena class. No direct slot copy acquires the address of its enclosing slot, a table bucket or scanner input. The field scan is specialized to these pinned declarations. This class argument does not exclude an indirect overwrite or prove the arena still live.

## D–G · Common state, storage, order and sharing

At each execution prefix first fix **one** heap and witness W, then quantify over its outstanding occurrences. W includes descriptor owner and typed location, allocation history, current backing event, capacity c, active n, initialized high water h, active slots, any valid interiors, retained resources and loans, service epochs and continuation. Require 0 ≤ n ≤ h ≤ c, stride 88 and alignment 8 under the pinned layout. An empty input may still own storage. The physical active prefix equals reverse(S) with S in consumption order. Each slot maps to a term containing its constructor event, ordered parents, token fields with full spelling words, hide chain and scheduling event. The active interval owns cells. External payloads are keyed separately by owner, event, interval and value function, with every usable incoming edge counted. A fresh logical publication can share one physical spelling. Tag changes are permitted only under consistent renaming. A successor must transport W, including the unchanged context.

[The affine reader](../../../verification/gd43/pending.h) uses GD36 coefficient equality on arbitrary nonnegative coordinates, subject to the concrete length and address bounds. Separate schemas bind fresh variables. With suffix R, compacted word Q, k completed pushes from the end of Q, the active word in memory is

~~~text
reverse(R) ++ reverse(Q[|Q|-k .. |Q|))
~~~

The base is the incoming carrier. The next capture is Q[|Q|-k-1], appended at |R|+k. For R split into x earlier positions, one distinguished occurrence and y later positions, the cell stays at y and its rank becomes k+x. For Q split at z with t later survivors, the cell is |R|+t. Its final rank is z. The 590 instance has zero old suffix. The equations work for zero prefix, empty replacement and empty suffix. Empty Q with nonempty R additionally edits only the next token's spacing at 577. At 567–575, i equals used plus discarded count. Capture before overwrite and used ≤ i protect the unread suffix. A marker accumulates gap, the first survivor takes name spacing, later survivors take accumulated gap including their own space. Reset after each survivor. At 563 intersect name with closing head for function invocation, otherwise start from name head. Cons the macro, then union each old sub-head in production traversal order. The reader checks the ordering sites and Boolean equations. The exact C list induction remains written.

At 235–245 a fit writes at n, leaves event and capacity alone, and extends h only if n=h. While n<c the old watched index is strictly below that store. The alternative n=c requires size checks, zero to 16 or doubling, exclusive base disposal and no needed incoming interior. At a successful replacement transport the initialized prefix into the fresh event, invalidate every old designator even at the same address and use a newly read base. A failed allocation or rejected bound aborts before a new slot. The first positive capacity and possible doubles are checked in [familyLimits43](../../../verification/gd43/family.h). GD31 checks normalized point access and release. Whole-buffer transfer of typed values, freshness outside the projection and absence of other live interiors remain hypotheses.

|Two distinguished occurrences|Rule|
|---|---|
|Same term and event|Use one slot until pop. A second read requires current access again.|
|Distinct indices or typed fields|Prove interval separation, including the embedded expansion and protected neighbours. Reuse after pop assigns a fresh event of publication even with the same backing.|
|Same spelling, symbol, hide membership or constructor|Keep each ordinal, publication and parent. Equality of bytes or symbol proves none of these equalities.|
|Copy descendant|Create a fresh child edge. Keep old payload key, renew any changed metadata and head, preserve the parent's outstanding reads.|
|Overlapping payloads|At every point require compatible values and sum of shares ≤2. Disjoint points compose. Share one retained ticket across sequential readers.|
|Owner changes or dies|Require actual transport or discharge first. Forgotten, stale and zero-width retained interiors cannot license a free.|

[world.h](../../../verification/gd43/world.h) folds GD31 shares, checks ternary associativity with failed joins on the equality classes of three values, and tests actual overlaps, including three halves. The pointwise projection reduces any larger ledger by folding the older total first. It is a condition on the complete ledger. Recovering the ledger from every concrete frame is open. On transfer to a local keep the aggregate number of required edges. A second live copy adds one edge, relocation transfers, final local retirement removes only that contribution. The printed witness uses representative fresh names. Names in separate sorts may coincide numerically. The retained byte and the one-past empty range now check the same live event.

## H–I · Pop, collection and consumers

592 tests length even when ok has become false. At 593 capture the top by value. 596–597 require eligibility, absence of suppression and, for a function, a nonempty remainder headed by an opener. Otherwise 600 emits. 598 lends the input to a new activation. After allocation and successful 558 charge, the function arm reaches 559. Only now may 422 consume the opener. 424 requires positive n. At 425 decrement then capture current from n−1. By reverse order that index denotes the head. Using a local value holds its dependencies independently of later overwrites of this slot. The poststate has n−1 active slots. Neither the 593 macro name nor the 422 opener is a 445 payload of this call.

|425 outcome|Disposition|
|---|---|
|Depth-zero right parenthesis|Save closing hide at 428 even on subsequent error. Reject a nonvariadic zero-parameter call with data, or positive fixed count with index+1 below it. Otherwise accept. No append.|
|Depth-zero comma with nonvariadic or index below fixed count|Advance index. Reject nonvariadic excess before any next start write. Otherwise set next start to raw length.|
|Depth-zero variadic-tail comma|Data. Do not advance index.|
|Opening, nested closing, other nested punctuation, remaining kinds|Update depth on opening or closing. All reach the data path, with no special EOF check here.|
|Null family|The count write is skipped. Provisional data may be appended but cannot constitute an accepted nonempty slice.|
|No remaining element without close|448 reports unterminated invocation. No next pop.|
|Charge, allocation, syntax or later child failure|Short circuit as in 554–561. Ordinary failures run cleanup. Abort has no normal successor.|

The digit tables partition depth and the order of index against the final fixed position including zero fixed, before last, last, optional tail and variadic last. From least significant digit use open, close, comma, other. Codes 1 and 2 are close success and error, 3 and 4 split success and error, 5 plain data, 6 opening data, 7 closing data. After opener let N be remaining length. Before a close or exit, raw length d plus separators b plus remaining r equals N. A data pop transfers one r to d and a split transfers one to b. Counts and depth stay bounded by performed pops. A valid current record has start plus prior count equal to d. The count increment 444 is provisional until 445 commits the value at d. A later successful append preserves earlier occurrences by the fit or replacement rule. No caller may use a count from a nonreturning failed push. The [GD37 collection argument](../../../verification/gd37/collection.h) still supplies the family bounds and missing-tail reasoning.

For an accepted nonempty record k and j<count, seal the mapping at start+j. Reacquire the current base on 408, including the call from 520. Empty count returns null. Stringification can read the raw view at 357 and 379. Adjacency uses it at 534. Ordinary substitution goes through 528 and possibly 414 with another 408. After success 529–530 switch to cache storage. One read never proves last use. The record can be used repeatedly or not at all. 536 publishes a selected subtoken, 546 a replacement token, 508 an optional survivor. 502 and 561 run distinct folds. 462 still requires the actual current pair and writable left destination. After final successful scheduling or on an ordinary failure, 581 drops cache backings, 582 family, 583 raw and 584 body. Only the current input may resume or unwind to 603.

## J · Service effects and interference

See the [direct address-flow arguments](confinement.md) for the lifetime of a sealed raw base and the two query pointers at 388–389. Use the [effect matrix by callee and host operation](effects.md) together with the per-site call list.

The [240 exact call rows](../gd42/services.tsv) are the checked GD37 inventory starting from expansion. The table below maps each row by caller, site and effect, adding roots outside that closure and direct stores. Use these classes in combination. D means disjoint given the listed separation, P means overlapping with a preserved predicate, T means transfer with reconstruction and U means an unresolved production obligation. A P, D or T inside a rule still needs the actual guard and footprints. No assumption of disjointness from a successful run.

|Group and enabling guard|Read, write and reference change|Success, failure, interference and required continuation|
|---|---|---|
|bindgen, 1035–1152, recursive include|Read path, options, streams and directive state. Register files, grow listings, change macro and diagnostic tables, recurse.|U. Fresh registration must retain every old content interval and identity. Error returns and skipped windows need exact coverage.|
|Lexer, source spelling, prepared input|Read registered bytes, intern identifiers and values, write lexical vector and spans, transform defined, free prepared vector.|D/T for registered family points. U for all kinds and old interiors. Lex failure cannot seed an invented token.|
|235–245 and every push caller|Read descriptor, capture value before store, overwrite spare or allocate and replace on equality, extend length, transport every initialized incumbent.|P/T for the projected vector. U for all incoming references and private ownership. Both overflow and allocation refusal stop.|
|249–257, 558, diagnostics and recursion guards|Read work and limits, mutate work counter or depth, may write diagnostics and streams, then push only on accepted charge.|D if counters, stream state, diagnostic, arena and source writes respect current roots. U for full effects. Refusal unwinds a partial prefix.|
|261–287, 563–577|Read both live lists, allocate arena intervals, create next links, edit copied heads and spacing. Rewrite compacted prefix and possibly the pending top.|P/T under allocator and list invariant. U for fresh intervals and all aliases. Equality shortcut preserves actual pointer identity.|
|290–302|Read generated inverse or source view, otherwise format number and query interner. Result can outlive a table generation.|P under live epoch and physical ticket. U for full-width bounds and both queries across every caller.|
|305–348 and lexical helper calls|Bypass the scanner for a marker. Otherwise read spellings, check length, allocate, copy, terminate, register copied input and scan. On recognition or fallback, interning and intersection at 340–341 can run in either order. Both precede aggregate publication. Release text, source and tokens on both ordinary outcomes.|T for GD42 identifier application at its exact domain. P for checked extension below. U for other input classes, fallback and every failure. Rejection gives no paste result.|
|351–392, 504,523|Two passes over the actual raw or optional slice. Obtain lengths and current views, allocate two buffers, write value and escaped spelling, intern both, free in reverse creation order.|U for common frame across both passes, early limit failure and release. Retain prior byte-loop theorem.|
|Intern, arena and manager callees|Hash, compare, mutate buckets, rehash, replace entries, allocate independent arena intervals, update lists, return interiors or inverse views.|P/T for completed GD42 extension with physical premises. U for general entry, failed partial states and escaping views. Fatal failures have no ordinary return.|
|408–445, 554–559, 598|Allocate zeroed records, lend input, consume opener and arguments, write metadata, retain closing head, append raw and transfer local.|T with typed separation. U for all incoming producers. Rejected arity, exhaustion and earlier refusal reach cleanup.|
|411–417,498,528–530|Acquire current raw interior, lend embedded descriptor, suspend all older readers, possibly change backing, write flag even after returned failure.|T under the tagged loan and compatible stack. U for all writer guarantees. A hit, denied entry and failed child have different dispositions.|
|451–550,560–561|Read definitions and argument records, create optional vector, recur, fold into writable left, append replacement via 508,536,546, dispose optional data.|T for direct class and ordinal propagation. U for general 12b and variadic effects, including partial writes, nested syntax errors and marker processing.|
|579–603|Consume compact prefix in reverse, release cache/family/raw/body, resume, pop or output. Child errors keep performed emissions and free input.|P/T conditional on complete reverse edges and GD40 order. U for all surviving roots, exact words and cleanup.|
|607–652, expression and header exits, parser and terminal cleanup|Own wrappers and consumer vectors, transfer token fields to output, free private backings. Later teardown can invalidate every old reader.|U beyond established cuts. No pending ownership claim past actual end of lifetime.|
|External primitive effects in call inventory|11 stop, 9 fresh, 3 fresh-zero, 5 replace, 22 release, 5 copy-bytes, 1 set-bytes, 4 checked-store, 1 interior, 5 read, 7 classify, 2 convert, 2 format, 16 stream, 1 stack-test.|Apply host contracts only on correct arguments. D requires disjoint footprints, P stable values and live rights, T an explicit rebuild. Unknown footprints remain U.|

For each protected observation combine the locations needed **to find it** with those needed to read it. The rely relation admits disjoint action, a proved stable overlapping update, or an identified transport step with its new observation. A concrete guarantee must refine this relation for each observer, including an older suspended alias. An interior surviving into a replaced generation violates the rely even if every byte compares equal. Apply the same condition at failed exits. The reader's effect classification supplies **demands** for frame proofs. It does not establish arbitrary service guarantees. In particular direct call extraction does not decide aliasing of stream state, helper writes, allocator metadata, indirect host activity or all possible pointer introductions.

## K · Generated information

The [publication check](../../../verification/gd43/publication.h) takes a durable identifier at an explicitly assumed successful publication cut. Write its arbitrary key as 1+y with z later entries and its byte function as a term on a nonempty interval of width t+1+s. The arbitrary byte has prefix t and suffix s. Require the same entry index, length, value term and spelling owner, both shares, live event, current inverse and same interner instance and epoch. Check hit, miss without entry growth and miss with entry relocation. Count changes by zero or one. GD42's separate probe proof covers collisions, full key comparison and bucket replacement even before a hit. Re-read the entry after movement. The resulting spelling points into arena storage, independent of scanner and mutable entry array. Reject both destruction and retired bytes even if the logical meaning compares equal. The later-count equation quantifies its insertion count separately from the original offset and coordinate variables.

Recall across several completed operations follows by transitivity on the same key and epoch, recomputing each physical access. Never recall an old bucket address. Value equality at one position stands for equality under arbitrary position choice and a compatible byte-function interpretation. Mapping the term to every actual initialized byte remains a premise. Partial OOM states do not imply a completed new key. GD42's [scanner, interner and confinement derivation](../gd42/proof.md) remains at its original scope. In particular it checks the wrong scanner owner control separately. The new point rule neither reinterprets that grammar nor inherits a universal scanner theorem from a subprocess exit.

## L–M · Loans, roots and last use

A compatible external frame could be empty at an exclusively borrowed point. Framing alone therefore would not detect converting a borrowed right into ownership. Preserve a tagged obligation separately. An element of the suspension stack retains call ID, lender, child, record owner and event, [48i+16,48i+40), immutable raw identity, spelling term, permission, current output and return condition. The child receives two writer units and no ownership of the enclosing allocation. Preserve the lender's latent disposal and the protected siblings. For a raw read split two into one and one, retain the caller half and recombine only after the read. A live 520 interior persists across 528 until switch or unwind. A new frame at 414 is distinct from the 598 input loan.

For output prefix x and child emission j the new position is x+j. An earlier slot stays in place. A changed generation must be transported into the returned descriptor. Check both a zero suffix and a nonempty failed suffix. The five cases are hit, refusal before entry, successful return including empty, immediate returned failure and partial returned failure. Only the first and third can proceed to successful output reads. Returning the top tag once and re-establishing the same raw and current key gives a local restoration step given the emitted word and correctly matched call. The checker tests changed-parent equations, the raw loan and both return edges. It does not derive the exact emissions or implement an unbounded concrete C call stack.

For an arbitrary older prefix extend by one well-formed new frame only if all point totals remain compatible, the shared heap agrees, its inputs are live, the new field is genuinely distinct from older loans and every effect respects older roots. Add the contributions including duplicates and all earlier outstanding debts. A child step preserves the union under precisely these frame conditions. Matched return subtracts only its own contribution, reattaches current output and re-establishes the lender. This is written induction over compatible extension. Pairwise adjacency cannot prove its global premise. Unfinished prefixes keep their loans open.

For each retiring allocation track a conservative multiset of usable predecessors indexed by holder, field, interior and event. Allocation starts private. Assignment adds an edge before use, overwrite discharges only the superseded one, bulk copy transports or duplicates according to whether the old observer survives. Include local values, nested calls, suspended views, raw, expanded and optional storage, hide tails, source registrations, canonical entries, scanner, diagnostics, service metadata, scheduled and returned tokens. A stale pointer bit with no remaining usable observation differs from a required interior. Retain the base for the authorized free itself. At 581–584 require sole disposal, complete retained roots and no surviving dependency on the retiring object. The GD31 release application checks projected roots and the GD40 ordered retirement theorem supplies the conditional order. Completeness from the original production roots remains open.

## N–O · Induction and restricted production result

[closure.h](../../../verification/gd43/closure.h) checks queue, in-flight, building, sealed, waiting, reading and cleanup cuts. The proposed fact sets must cover initiation, all 17 modeled edges and backward demands. In-flight replaces a slot with a local. A committed store restores a slot. Sealing adds final positions. A read opens a view and can repeat. Suspension adds the tagged loan. Success restores a sealed caller. A failed child restores before cleanup. A failed read or an unused family may go directly to cleanup. No failed output read is inferred. Noncollection branches follow the separate argument table. Obligations are born by publication and collection, retained through ordinary uses and discharged by justified consumption or cleanup. They are never defined by testing whether the token remains valid.

For a finite prefix, the base requires representation at the first actual introduction. Given the predecessor, the last classified step supplies exactly the transported witness subject to the listed rely conditions. A strictly shorter prefix is the induction hypothesis. A completed child summary applies only to its strict subderivation. No termination argument enters. Equivalently a shortest bad prefix must end at a failed initiation or an uncovered or incompatible transfer. The equations prove implication over the modeled actions. Arbitrary production initiation, all aliases, every enabled C successor and whole-stack matching remain outside this machine result.

### A mixed family with two provenances

Use the exact ASCII source below with q≥1 single-space-separated u tokens in the first definition, r≥0 further copies each preceded by one space after A on the last line, LF between lines and no final LF. The sample has q=3 and r=1.

~~~c
#define A K(u u u
#define K(x) x ## z
A u)
~~~

The first definition's unmatched opener is stored by 102–155. It becomes K's invocation opener only when scheduled ahead of the existing suffix. Require the original host contracts, the registered initialized source with representable extents and low diagnostic coordinates in this application, GD38 lexical cases, successful allocations, service separation, no unrelated interference and the work bounds below. The [reader](../../../verification/gd43/family.h) checks literal template geometry, both ordinal arms, normalized file and hide points, arbitrary active index and publication positions. Full lexical induction and the embedding of these selected points in one actual heap are written obligations. A fresh term table binds a cell to its complete point, distinct even from a sibling with the same birth site. The second store is an opaque other term.

The first u has offset 12. K's line begins at 12+2q. Invocation begins at 32+2q. The initial five symbols are followed by define, A, K, u, x and z. K is eligible under the singleton A head. The input at 590 has A, r copies and a close. After popping A retain r+1. The body contributes K, opener and q copies to 579. Now q+r+3 are pending. Let n=q+r. Every watched j<n has physical index n−j before pop, first after K and opener and then after j data pops. A definition copy has ordinal 5+j and spelling byte 12+2j, invocation diagnostic span and singleton A hide. A suffix copy has ordinal q+15+(j−q), byte 2q+34+2(j−q), original span and null hide. These constructors cannot be interchanged. All have symbol 9. The close at physical zero ends collection. The sole start is zero. Raw slot j then has exactly the captured payload. 520 selects n through 408. Adjacent paste takes raw, never the cache. 535 changes only the local first space.

|Endpoint|Required work on this isolated invocation|
|---|---|
|A scheduled|q+3 ≤ 1,000,000|
|K entered, collected and raw view selected|q+4 ≤ 1,000,000|
|Actually reach 534 at j|q+4+j ≤ 1,000,000|
|Successful 536 for j|q+4+j < 1,000,000|
|All substitutions through the first operand pair|2q+r+6 ≤ 1,000,000|

The affine checks establish the charge expressions. Their concrete inequality guards are part of the written domain. For q=1, r=999996 the last j=999996 is selected by the view but the preceding append refuses before that last 534. No unconditional use of every selected token follows. Successful pop and collection for both arms are the new restricted result. Further arbitrary generated operands, paste consumption and teardown remain separate.

## Production contrasts

[Exact observer rows](../../../verification/gd43/expected.tsv) follow the [eleven source spellings](../../../verification/gd43/observe.c). The [hooks](../../../verification/gd43/observe.patch) observe actual success paths. The [observer](../../../verification/gd43/trace.h) tracks push births, physical index and event, compares live words, checks unchanged sibling metadata and pending prefixes, and reads durable keys after scanner destruction. The birth column at 445 and 408 names the incoming schedule parent. A new raw location and record rank identify the copy. Observer 408 rows inspect the view obtained at 520. They do not log an extra production read at 414. The copy check after 536 reconstructs the preceding argument read. Birth alone does not encode the entire constructor DAG.

|Case|Output|Discriminating fact|
|---|---|---|
|A|widzq|Lexical widz before one paste. No child.|
|B|widz|One M loan and one paste. Preserve GD42's separate derivation.|
|C|widzq|One child. At 347 key 15 and operator spelling 15+2. Birth 12 on child input, then 14 at parent 579 physical 1 with K@3 over PASS@2. After 584, 425 captures 14, 445 raw 0 and 520 obtains [0,1). Second fold yields key 16 with USE@4 over PASS@2 on rescan.|
|D|widzq|Same collected generated spelling. Constant USE body leaves it unused. One paste only.|
|E|widz|Ordinary selection. Two sequential loans. No second paste.|
|F|widz widzq|First generation at span 71+1 becomes second raw argument at index 4. The intervening generation at 69+1 reuses key 17 with a different constructor. Three pastes.|
|G|widz widzq|One cached generation. Distinct publications 16 and 14 have the same key 17 with K@3 and K@4 sharing DUP@2. Comma is popped but never collected.|
|H|widz widzq|Second argument lexical. The generated key hits the spelling already interned.|
|I|result|The second paste reuses 14 for widzq. Rescan expands the eligible macro.|
|J|16 copies of widz then widzt|17 common descendants, 136 pair checks. Both input and raw move once.|
|L|30 copies of u then uz|q=30,r=1. Two input replacements and one raw replacement. Both arms occur.|

The C path spends three units before K with a two-token body prefix already present. The outer input has length zero but capacity 16. K spends four, PASS spends two more, USE four. The first token is a new scanner-derived value, spelling obtained through its generated key. K's output is copied through the cache. At PASS publication the old K name is consed above the PASS head. Reverse pushes fill the existing input as close, generated, opener, USE. Only then retire the cache, family, raw and body. The scheduled copy at row 137 survives PASS retirement at row 140. Its fields carry no cache interior in this trace. USE creates the raw copy and selects the view later at rows 145 and 147. This trace checks a particular run. It cannot prove all-root coverage. No GD43 trace exercises nested outstanding loans or partial child returns. The earlier restricted GD40–42 proofs remain necessary.

## P–Q · Dependency and premise ledger

Use the [original directed edges](../gd35/cycle.tsv), [facts](../gd35/facts.tsv), [full GD42 ledger](../gd42/acceptance.md) and [frozen domains](freeze.md). The arrows here point from a goal to its prerequisites.

~~~text
P03 → P05                      03a → 05c,06a
P05 → P02,P03,P12              03b → 05c,12d
P06 → P12                      03c → 12d,05c,06b
P09 → P03,P04,P05,P12          05b → 05c,03a       05c → P02,03b,12d
P12 → P05,P06,P09              06a → 06b,12c       06b → 12c,05c
09b → 03a,03c,12b,12c          12b → 05b,09b,06a,12c with 05c frame
12c → 06a,06b,05c              12d → 12b,12c,05c
~~~

|Candidate|Earlier producer and new implication|Independent boundary and missing leaves|
|---|---|---|
|03a, P03|590 or 579 → 425 → 445 → raw reads. Mixed family supplies a position and a conditional live carrier.|All constructors and external service frames still required at original scope.|
|03b,03c|414,600,416,529. A correctly tagged loan can be restored with changed output under approved edits.|Older root compatibility, actual emission order on every return and last-use discharge remain.|
|05b,05c, P05|235–245 and 581–584. Surviving direct hide fields cannot themselves convey vector interiors under checked origin rules.|All actual indirect references, frame authority and lawful free in failed and successful continuations remain.|
|06a,06b, P06|290–302,340,388–389. A carried generated key can outlive entry relocation given the current physical interval.|All writer entries, inverse and spelling ownership through arbitrary queries remain.|
|09b, P09|498–546 and 579. Separator and tail-comma classification and conditional reverse order.|Optional and variadic exact substituted words and their referenced payloads remain.|
|12b–d, P12|462,502,508,536,546,561,572. Consume actual operands only after required earlier producers.|12b.1 still needs exclusive left write after folds. .2 needs current text at all origins. .3 needs every durable construction. .4 needs arbitrary compatible ancestors. .5 needs one joint witness. No universal publication at either site.|

Earlier publication is a strict temporal predecessor. Reverse scheduling, compaction, argument collection and folds use shorter loop prefixes. A recursive return uses a strict subderivation. Joint heap, ticket and service compatibility are same-cut conditions. Stream, allocation and host premises remain external. None of the same-cut dependencies can be discharged by a later operation or circular summary. Each row retains its full historical domain. For every candidate gross, net, reopened, transferred and original assumptions newly introduced are zero. Extra restrictions on offsets, origin classes, lexical templates, service guarantees, complete projected roots and global compatibility belong exclusively to the new lemmas.

## Z · Earliest missing implication

### Why two successful projections cannot discharge 03a

Let E be the outstanding events obtained from committed pushes, current captures and raw stores by removing only justified dispositions. Let holders(e) include the current typed carrier, all live projections of its payload, each pending use and the relevant borrowers. The useful quantifier order at a prefix p is

~~~text
for every reachable p, there exists W(p) such that
    for every e in E(p), holders(e) are realized together in W(p)
    and the aggregate point permissions and loans are compatible.
~~~

Additionally, the actual successor relation must transport that witness. For every enabled step use the corresponding concrete world change on **all** holders, including those not mentioned by the instruction. A new schedule adds a fresh event with ordered parent links. The step 425 replaces the source carrier by the local while preserving the same pending use. Only the successful payload arm of 445 adds a raw descendant. Do not drop its ancestors' independent obligations. A release removes precisely the obligations whose last uses are established. For all other observations the resulting witness must contain the old requirement or its justified image. If a changed image is only a logical key, an outstanding physical read still needs a current read interval.

Here is the induction for those hypotheses. At the first introduction the constructor and typed store give a carrier. The initiation premise supplies its current dependencies, prefix owners and resource compatibility. For the successor distinguish a carried event, a new event and a disposed event by the actual action. For a carried event apply the appropriate step equation and its service guarantee. The positional equalities suffice for the logical address. Use the compatible ledger and current event for the physical read. A new event uses the action's constructor and a distinct publication label in the **same** ledger. For a disposed event check the relevant disposition branch and subtract only its contribution. All three cases use the post-action witness of the one predecessor step. Induction also applies if the last step is a call without a return. Under those conditions a sealed family has every earlier raw parent at the derived position on every view, until the justified final disposition. This is the lifting argument needed in addition to machine checking the affine, projected resource and control equations.

Two discriminators show precisely where the hypotheses matter.

* At the same physical spelling point let three live holders each claim one of two units. Every pair fits. In the combined ledger their sum is three, so the proposed shared witness fails. This is the older-reader mutation in world.h. Counting aliases alone cannot decide whether three independent tickets were claimed or a single read ticket was sequentially reused.
* Fix a live key, its full byte term and an identical pending word. In one projection give the reader the durable arena event. In a second give it a retired event containing historically equal bytes. A direct value graph and pop equation see the same publication, ordinal and key. The physical read fails in the second projection. GD42's retired-scanner control and GD43's dead-byte and retained-event checks require that additional information. Neither projection proves the bad case reachable in production. To rule it out from the original roots the missing service proof must derive the correct event and rights rather than assume the checker's projected input.


### Remaining production cut

At fc65944f94096c374bd1024355610f97a14a6432, given the genuine 590 or 579 publication and guarded 425 access, show that the **same current slot term** realizes R, including initialized byte functions, live symbol and hide owners, a complete predecessor account and read access in the entire older stack. Constructor set inclusion and a correctly bounded address leave these properties undecided. The earlier unsupported producer depends on the path. At 610 a prepared token can require proof back through 897–904. At 579 a surviving stringification can require current inverse and interval proof back through 388–391. A second gap after 445 exists even when the incoming occurrence is lexical.

The smallest one-token argument probe in A is USE(widz). For a discriminating scheduled generated occurrence use C above. At USE 425 input generation 1 contains the current key 15 at index 1, spelling widz, required canonical interval [0,4), H=K@3→PASS@2, raw and cache initially empty. The original scanner and PASS cache have ended. The observer has no physical allocation-event number for the interner arena interval. Its current event, byte permission and all incoming dependencies must be derived independently. Matching bytes in a retired input would be inadequate. At 445 raw becomes length one at its first event. 520 and the adjacent 534 require that same occurrence. There is no outstanding PASS loan then.

For the independent service gap use the [45-byte P(S(x),u) witness](../gd42/acceptance.md#exact-remaining-inference). At 445 the watched lexical u has ordinal four in the generation-one five-element raw word, source [42,43), meaning 12, null hide. The first empty cache is lent at 414 while the second is still empty. Preserve its raw and file shares across S's two passes, both temporary owners and queries and both frees. Return the first output into the right parent and re-establish the view for the second 520. A separate longer-input proof must handle the limit error at 358 and failed substitution without later consumption. This short witness cannot trigger that error. No global minimum or production defect is claimed.

The next necessary rule is a source-derived frame step for each **reference introduction**. Start with the 389 quoted spelling result. Relate every actual created location and interior to its current owner in the same heap, including older raw views, scanner and diagnostics. Prove disjoint or preserving writes, lender restoration and disappearance or valid transfer of retained edges before each release. Lift that step over the complete pending word and older callers. Admit an original row only when both producer and service proof leaves cover its frozen domain. Reproduce via [the original demand](preflight.md). Expanding a grammar alone cannot supply that inference.
