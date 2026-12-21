# From a popped object name to the first paste

Read [the frozen quantifiers](../gd37/freeze.md) and [the GD38 spelling theorem](../gd38/lexical.md). The subject is the private bindgen preprocessing path at commit `3a311f0fafe04d71c988aa882b33be715436503e`. The [reader](../../../verification/gd39/check.c) proves obligations under the [reviewed source transfers](acceptance.md). It has no claim to infer C semantics from a digest.

## D · Two production domains

GD38 quantifies over the bytes actually returned by the root loader. Concatenate `#define K(x) x ## z`, LF, `K(`, r stars, p ASCII spaces, w, l copies of i, and `d)`. End there. All three parameters are natural. The proof covers each performed prefix under the existing path, stream, fresh allocation, initialized copy, sequential access, zero representation, interner and LP64 contracts. All size, vector, line-count and arena checks still apply. On successful guards it derives the dynamic lexical ancestors of every raw star and word through last raw read, and both spelling queries at the first 462. Work r+4 must fit 1,000,000. The later copies also require l+3 ≤ 1,048,576 and allocation success. No conclusion about the generated token after scanning.

GD39 retains this direct theorem. Add a second language of returned root bytes, with the same r,p,l and suffix from the opening parenthesis. Let h≥1. Choose h pairwise distinct names A₀ through Aₕ₋₁, either all single ASCII uppercase letters other than K, or all M followed by exactly six decimal digits. The second alternative admits more distinct names than can reach the paste under the work bound. Aₕ denotes K. For i=0,…,h−1 write exactly `#define `, Aᵢ, one space, Aᵢ₊₁ and LF. For b=1 insert one star immediately before A₁ on the first line only. Otherwise b=0. Follow these lines by the unchanged K definition with LF, then A₀ and the suffix. There is no space between that optional star and its target.

~~~c
#define M K
#define K(x) x ## z
M(wid)
~~~

This is h=1, b=r=p=0, l=1. The family also includes A → B → C → K. For every admitted finite prefix, successful forwarding preserves the lexical pending sequence and its source loan. Each successful hop schedules a definition descendant with the prior diagnostic span and a longer hide history. On reaching the last guard, the same suffix satisfies the GD38 consumer and GD37 collection steps. Under successful allocation and representability conditions, **2h+b+r+4 ≤ 1,000,000** reaches the two queries. The bound on the later copies is unchanged. The union of the two checked languages is strictly larger than GD38. Its new witness begins with a definition for M and executes 598 before K, which the old entry and its ordinary-emission lemma both exclude.

## E · Registration and lookup

|Producer and guard|Derived entry on continuation|
|---|---|
|bindgen.c 59–80, span.c 56–139|The root manager is fresh. The actual read prefix, including a short read when applicable, becomes file 1's fresh content and separate zero terminator. Reuse the GD38 proof on these bytes.|
|lex.c 393–415, 707, 715|No escape, comment, BOM or splice. Every chosen name is a single non-keyword identifier. Digits extend the initial M. Hash at line start, spaces, LF, single stars and delimiters, the one double hash, and the w run have the established GD26 edges. The optional star cannot start *=. The window excludes EOF.|
|pp.c 1179–1188, 1056–1076, 1133|Three reserved keys in any allowed order, then the two built-in macro names occupy ids 1–5. Each directive starts at BOL, ends at the next BOL, stays at active depth zero and uses define (id 6).|
|pp.c 103–155, 48–70|Each A has no adjacent opening parameter delimiter. Its body is one identifier, or star then identifier on the first line. No forbidden name, parameter or HASH2. The arena copy retains its lexical ancestor. K has adjacent parenthesis, exactly x, no variadic flag, body x HASH2 z. Existing keys never shadow these names.|
|intern.c 75–114, pp.c 39–45|By first insertion Aᵢ has id 7+i, including K at i=h. Its definition row is 2+i. Each RHS first introduces its target, then the next LHS reuses that id. After K, x, z and the word have ids 8+h,9+h,10+h. The second x reuses its id. Keep logical meanings over table growth, with no retained entry pointer. At most 1,000,010 distinct ids. Starting at 256, 512 and 32, capacities no larger than 2²⁰ entries, 2²¹ buckets and 2²⁰ macros suffice even for the next probe. Rehash precedes probe at the 7/10 threshold.|
|pp.c 1149–1152, 641–652|The first ordinary token is A₀ and a defined identifier. No direct output bypass. The whole invocation forms the expansion window. No further definition runs in this window.|

Let w be name width, D=10+2w. Each nonfinal line uses D bytes apart from the one bonus star. The final target is one byte. Thus B=D(h−1)+11+w+b bytes precede the K directive. Counting tokens separately gives N=4h+b. At step i, the target identifier is at byte Di+9+w+b, ordinal 4i+3+b. On a nonfinal line, width w, LF and the next eight directive bytes lead to the next LHS. On the final line K and LF end at B. The invocation starts at byte B+20, ordinal N+9. Its first argument byte is B+21+w = 22+Dh+b. z has byte B+18 and ordinal N+8. The word starts after r+p more bytes and has length l+2. Its ordinal is N+11+r. The source ends just after the following right parenthesis. These are natural coordinates for admitted extents. No folding of the high words into diagnostic spans is needed.

## F–H · Physical simulation and frame

|Cut|Invariant and step|
|---|---|
|610, 612, 590|Wrapper keeps each raw constructor, original spelling and null hide. Decrementing i from count to 1 and pushing tokens[i−1] puts logical index k in slot count−1−k. GD38 seed induction uses the length already pushed, then frames that point through every later append.|
|593|Write the logical word as Aᵢ R, s=length(R). The vector has descriptor d, length s+1 and capacity c=s+1+z for some natural z. Its current backing is a live event g with at least s+1 initialized elements. Decrement once, read slot s. Only the descriptor length changed. Physical [0,s) is reverse(R).|
|Pending point|Choose any occurrence with x predecessors and y successors in R. Then s=x+1+y and j=y. Its dynamic identity is the lexical call and raw ordinal, transported by the wrapper and push history. The point also retains its source event and spelling interval, logical key, initialization, permission and original hide. When R is empty there is no point to prove.|
|Child before 579|Object-like skips 559. 480, 546, 561 and 572 write only a separate body or arena. There is no argument, allocation of a cache, callback into 414 or update of the input descriptor. The survivor count is positive, so 577 is skipped. The length and capacity available for 579 are still s,c.|
|579, single slot|The test at 236 is equality. Since s<c it cannot grow. Write at s with full authority, advance to s+1. Because 88(j+1)≤88s, even the last pending slot has no byte overwritten. The old occurrence of Aᵢ is consumed. The new top has a different constructor, even on the same physical cell.|
|Local sequence law|For q survivors Q, after t reversed pushes the initialized logical word is Q[q−t:q] followed by R. The next index in Q has u predecessors, q=u+1+t. The write is at s+t. Starting at s, each push advances that coordinate once. At completion j still has exactly y successors, with x+q predecessors. Each push must have a represented value, authority and successful continuation. Earlier failure establishes only the prefix.|
|Noninterference|The induction frames R's indexed payload and disjoint points, and transports the changing length and backing. No rule frames the old descriptor as a constant. Complete Q construction and control effects remain separate premises for arbitrary replacements.|

## I–K · Referents, hide and authority

|Resource|Derivation and retention|
|---|---|
|Source bytes|The definition and invocation here occur in the same root registration by construction. Their offsets and occurrences differ. The invocation and argument are never identified with the RHS by text. Each sc_pp_text query performs its own manager lookup at 295. The GD38 point proof supplies the current initialized range for each. No registration, content write, transfer or source retirement occurs inside these branches.|
|Definition target|At 480–482 take the RHS symbol, high words and spelling from the definition. Change only the diagnostic span there. 546 publishes a nonoperator. At 466 compaction writes to self. 571 sets the first survivor's spacing from the invocation. A later survivor gets the accumulated gap. The target after a star is adjacent. BOL comes from the definition.|
|Hide list|H₀=null. At i, lookup checks all earlier members A₀…Aᵢ₋₁. Distinct insertion ranks exclude Aᵢ. At 563 the object arm uses Hᵢ. 564 creates (7+i,Hᵢ) on the arena. 572 takes union with a null second list and returns exactly this link. Hᵢ₊₁ points to it. Earlier links remain readable. The suffix keeps null hide. A repeated name can be suppressed and take 600, outside this induction.|
|Arena and interner|arena.c 83–111 advances within unused aligned space or links a fresh chunk. The macro bodies and prior hide nodes stay accessible. A fresh typed subobject need not be a new physical allocation. No new interning occurs inside an object hop. No source manager growth is inferred from vector growth.|
|Suspension|The enclosing expand activation owns its descriptor, backing and retirement right. It gives the child use of length, capacity, and data as required by push. Pending positions remain framed on spare writes. Whole backing authority is reassembled for replacement. No interior pending pointer is kept over realloc. The parent retains the source half share and the active path uses the other half sequentially. No additional spelling ticket is created on copy.|
|Return|GD31 join on the same value restores full source authority when the loan ends. The proof checks restorability at each cut. The continuation can use the loan again. The owner cannot retire across the active reference. Slot write permission alone never authorizes a drop. The argument, private body, source, arena and input backings have separate lifetimes.|

## L · Exit and resumption

|Guard or cleanup|Exact successor|
|---|---|
|558, 546|Charge one for entry and one per body append. On refusal before scheduling, the body is empty or contains just the first star. Return false after cleanup. The outer while stops, even with a nonempty suffix. A terminal allocator stop has no ordinary continuation.|
|581|Zero formal arguments and no variadic flag. The loop performs zero frees.|
|582|args is null. free leaves the preceding state unchanged.|
|583|raw.data is null. The same argument applies after 582.|
|584|Either null, or the fresh 16-slot body with one or two initialized cells. Drop only under that owner's retirement right. Scheduled values contain file coordinates and arena links, never a body pointer. The retained references survive the drop.|
|598, 592–593|On true return a positive survivor count gives another iteration. With b=1 on the first hop the star is on top. Its nonidentifier guard takes 600 into the separate output, under the represented GD29 append contract. The slot leaves logical length, with the physical high-water extent retained. The next top is the scheduled name. With b=0 there is no intervening emission.|
|595–598|The final top has K's id and a list of h distinct earlier names excluding K. The function guard looks at slot s−1, the preserved lexical opening parenthesis. Only now apply the shared consumer.|

## M · Consumer restriction

|GD38 input|Resumed proof|
|---|---|
|Head|K eligibility follows from the registered function, target symbol, hide exclusion and next kind. The exact lexical head, its spacing, BOL and null hide are unnecessary for these guards. Function hide intersection at 563 would occur **after** the first paste.|
|Window|s=r+3 and len=s+1. Parentheses retain their own invocation ordinals, spelling and null hides. The scheduled head is not assigned the lexical ordinal of the invocation. That ordinal is the origin for calculating the suffix ranks.|
|425 and 445|422 consumes the opening delimiter. For star k with r=k+1+v the pre-pop length is v+3. Before the word it is two. Each data pop increments the one zeroed argument and publishes once, then the closing pop accepts. GD37 transports ordinal k through either kind of raw push on the same file loan.|
|520, 534–536|The parameter precedes HASH2 and count is r+1. The nonempty adjacent arm reads raw[j] and appends at j. 535 may change the first spacing bit. No 529–530, child 414, 502 or 508 here.|
|546, 561, 462|Operator and definition z follow. Work for K is r+4. Before HASH2 all writes compact to self. Slot r is left destination, r+1 operator, r+2 right. The two text queries use the resumed word and z at distinct checked coordinates on one current file event. No claim after the first paste scan.|

The current descriptor and event, rank, constructor, access, control and predecessor are restrictions of the same transitions. This instantiates relevant GD36 views for Hide572, Schedule579, Raw536 and the guarded first fold. The 22 projections, 16 schemas and 13 combinations still require compatible data at every other instance. No existential splice between executions is used.

## N–O · Induction and growth

Induct on completed object hops i≤h. At i=0 the head is the invocation with empty hide, R is lexical and work is zero. At i>0 the top is the previous definition target with Hᵢ, R unchanged, work 2i+b and the optional first output already emitted. The rank inequalities give an eligible object if i<h. Apply the child step and cleanup above. The first hop alone can push a second survivor. The return reestablishes the induction hypothesis at i+1 with the current backing. At i=h apply the consumer restriction in Table M. Failure and abort prefixes do not need the next hypothesis. This is induction on finite derivations, with no termination assertion for arbitrary macros.

For b=1 the first reversed push still writes the target at s. The second writes the star at s+1. If z≥1 this fits. If z=0, the GD29 doubling guard precedes the product. Reassemble full rights including spare capacity. GD31 replacement preserves the initialized prefix on success and retires the old event, including on same-address reuse. Rebase both slot views, then append. The source event does not change. At r=12 the initial window has exactly 16 tokens. Growth from 16 to 32 is necessary in this case. At r=0 the second push fits. Further single hops preserve the resulting event.

For q=0 with nonempty R, 577 performs a read-modify-write of the first pending spacing bit. The separate local rule checks the four OR cases with write permission. A blanket unchanged-token theorem for empty replacements would be false. The general q law covers ordering given represented push inputs. It does not establish every way to construct Q or release its dependencies.
