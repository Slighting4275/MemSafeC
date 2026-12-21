# GD38 · From source bytes to a first raw argument

At implementation `92f9e0c6a15af83383db19deeda0304d990dabc4`, the restricted result is about actual private bindgen preprocessing. The [frozen GD37 statements](../gd37/freeze.md) still govern promotion. The checker assumes the reviewed interpretation of the pinned C operations below. It proves arithmetic, pointwise resource and occurrence obligations of that interpretation. It does not derive a complete C semantics from file hashes.

**Domain.** Use the original ordinary host contract, the verified LP64 layout, 8-bit bytes, live terminated path, correct streams, sequential access, successful allocations fresh even at reused addresses, specified memcpy and realloc prefix effects, and established zero representation. Quantify over performed finite prefixes of each execution, including allocation refusal and ordinary failure. A later conclusion requires reaching its guard. There is no successor of abort and no claim about termination.

**Family.** For arbitrary natural r, p, l, the actual bytes returned to the root loader must be the concatenation of `#define K(x) x ## z`, LF, `K(`, r stars, p ASCII spaces, `w`, l copies of `i`, `d)`, with no trailing byte. This restricts the input stream. The lexical result must be derived. For example r=p=l=1 gives the left operand in `wid ## z`. It is distinct from the historical `wid ## ge` example and the four [GD37 replays](../gd37/retro.md). No successful parsing of this header as a translation unit is needed. The statement covers admitted lengths up to the actual machine and source limits, with no added test bound.

For every successful such registration and subsequent returning producer up to the first fold, each of the r stars and the word has the same dynamic lexical ancestor, file event, initialized spelling and empty hide at the corresponding 425, 445, 520 and each performed 534 and 536. At the first 462 the two queries obtain views of the word and definition-site z in that same registration. The destination aliases the left body slot, distinct from raw, operator and right. Only after size and allocation success do the copies at 320–321 read the bytes. No result is asserted for the new token after the paste scan. This is a restricted 03a instance through the last raw read. It does not require 414.

## E · Source representation

Use the GD31 object world. A source is the pair of manager activation and positive file id. Its value is the current descriptor's path, length n, content allocation event g and indexed lines. The source owns its storage. On the content event the initialized interval is [0,n+1), with exactly [0,n) eligible for token text. Token coordinates allow lookup after descriptor relocation. The same name in a different manager does not resolve a reference.

|Producer|Forward result and justification|Failure or limit|
|---|---|---|
|bindgen.c 59–80, span.c 12–20|Fresh manager with zero files and eight entries, index zero unused. File 1 is the first registration. The arena and 256-entry interner are separate.|Open, seek or negative size returns NONE, no lexical successor. Allocation failures abort.|
|span.c 95–118|Write L=n+h for nonnegative ftell and actual nread. fread with element size 1 initializes n bytes, including short reads. L≤LONG_MAX leaves room for one byte. The temporary writes its own zero at n.|Empty input performs no fread. No proof of the unused suffix or equality of n and L.|
|span.c 56–93, 116–132|At a miss copy path and n bytes into fresh allocations, explicitly store the separate zero, publish the descriptor, build the index, then free only the temporary. For any coordinate j<n, the value term read at tmp[j] is stored at content[j]. The sentinel has a separate store. GD31 Store31 starts with initialization zero, then Drop31 frames the destination.|A caller of add_buffer alone must supply a terminated path and n readable bytes with n+1 representable. Both inputs must survive any preceding table renewal through the copies. It borrows those inputs. The file loader discharges the byte condition.|
|span.c 33–55|First pass starts at one, checks before each newline increment. Second pass stores the initial zero then one low-word start per LF. Counts agree because the source stays unchanged.|An excess line count aborts. Low-word offsets give no wide diagnostic theorem.|
|span.c 116–139|A hit checks equal length, path and bytes, then returns the prior id. Lookup through this manager returns the current entry for each id in 1..count.|Equal text alone never identifies the same backing. NONE and out-of-range ids have no entry.|

## F · Lifetime

|Transition|Preservation|Qualification|
|---|---|---|
|Add or hit|With count c below cap, c+1 fits. If c+1=cap, double only at permitted powers, otherwise abort before wrap. cap≤2^31. The new index is strictly above the retained prefix. Existing content allocations survive table renewal.|The checker enumerates the production powers and projects the retained prefix to an arbitrary point. Old descriptor pointers expire on every successful realloc, even at the same address.|
|Root dispatch and source lookup|sc_run_bindgen owns the manager around preprocess, parse and output. Its destroy at 120 follows return or error. No source registration, removal, content write or manager destruction occurs on the selected expansion segment.|The C call and effect classification is reviewed. Presence of the manager alone does not imply content preservation.|
|Includes and embeds, pp.c 172–205, 958, 1016, 1021|Path lookup can trigger file loading, reuse or table replacement. Reacquire by id. Other add_buffer inputs are copied under their own input contract.|No blanket promise for aliases to old entries or arbitrary nested callbacks.|
|Paste at 325–346|A fresh temporary manager copies generated text and is destroyed separately. Its file number has local scope.|The root proof stops before this operation. It cannot justify a surviving reference into that temporary.|
|span.c 21–31|Final destruction retires path, content and line starts once per live id, then the table. Counts reset. Destruction requires all dependent uses to be over.|Rejoining the two shares is possible. Absence of all surviving references at teardown is still P11.|

## G · Actual lexical constructors

Use the accepted [GD26 transitions](../../../verification/gd26_lexer.h) and [GD28 spelling rules](../../../verification/gd28/check.c) on the file selected at pp.c 1044. The 20-way case split comes from the scanner, independent of observed token frequencies. Each non-EOF constructor begins at lex.c 393–400 with this file, start, high offset, spacing and line flags. The source bytes need no owner transfer.

|Cases and guard|Final push|Spelling and secondary value|
|---|---|---|
|Space, LF, splice, line comment, closed block|None|Consume with no occurrence, changing flags as applicable.|
|Unclosed block, malformed char, unclosed string, unexpected byte|None|Diagnostic and false. Earlier prefix is disposable.|
|Identifier or keyword|415|[start,i), intern the whole range, keyword lookup on those same bytes.|
|Integer, overflow or invalid octal diagnostic, float|514|Full consumed range, independent of numeric payload and suffix conversion. SC0105 can still append.|
|Lifetime tick with identifier and no closing single-character quote|532|Spelling includes tick. Symbol query starts one byte later.|
|Closed character|554|Full quoted range. Value is decoded separately.|
|Closed string|606|Full quoted range. Interned decoded bytes can differ. Temporary decode storage is separate.|
|One, two or three byte operator|707|Exact decoded width in low length, implicit zero high length.|
|End|715|EOF span has zero length and a low-word offset. Excluded from the unedited non-EOF theorem and the window.|

## H · Full width

|Obligation|Derivation|
|---|---|
|Initialized interval|GD26 gives start ≤ i ≤ n on every emitting edge. Substitute n=o+d+s with o=start, d=i−start and s=n−i. Then d≤n−o and i≤n, strictly short of the end of allocated storage. A zero range is legal in the interval lemma. Emitting edges have positive minima.|
|Word origins|The common constructor writes low and high start. Each variable-length push assigns both halves of i−start. Punctuation uses at most three bytes. The spelling span carries the low words even when the diagnostic span changes.|
|Reconstruction|The masks for bits 0..31 and 32..63 are disjoint, and shifting the upper word back and ORing preserves each basis bit. These projections distribute over bitwise OR. Thus pp.c 297–298 reads exactly d and content+o. No unbounded arithmetic is executed by the production pointer formation.|
|Historical boundary|4,294,967,296 length and 4,294,967,297 offset remain GD28 regressions. This does not widen line indexes, diagnostic spans or EOF.|

## I · Constructor ancestry and initial hide

|Cut|Occurrence and meaning|
|---|---|
|1044|Use a dynamic lexer invocation and its raw append ordinal. Identical kind, symbol or text in two slots does not equate them.|
|610|The aggregate copies raw[i] and its original span, implicitly initializes generated_spelling to NONE, paste_operator to false and hide to null. 261–266 traverses zero nodes, hence no hidden name.|
|590, 425, 445, 534–536|Copies carry this ancestor. At 535 the first token inherits parameter spacing. No hide node is added.|
|51, 480–482, 546|The definition body is copied into the arena. The replacement wrapper keeps the original spelling while changing the diagnostic span to the call. HASH2 alone gets the operator flag. z and the word have distinct ordinals and offsets.|
|562–579|Later intersection, hide construction, union and scheduling require new history. No empty-hide inference for that output. Historical exit 73 remains in force.|

## J · Read permission

|Resource|Owner and borrowed projection|Return|
|---|---|---|
|Content byte|Fresh copy gives the manager both shares and separate disposal authority. At each arbitrary spelling coordinate retain one and lend one. GD31 combine31 checks agreement and NoWrite31. The one loan follows the active reader. Multiple token slots only refer to it.|Rejoin equal-value shares after the read. A retained reference still yields Escape31 at attempted retirement.|
|Descriptor and line metadata|Retained by the manager. File queries borrow the current lookup and cannot free it.|No stale descriptor pointer through table growth.|
|Lexical vector, 610 source and 590 input|Separate owning activations. Read through source while suspended. The child mutates its own stack, then lends the stack descriptor to read_args.|No authority to mutate file bytes follows from vector write authority.|
|Raw, family, body|Fresh macro-local descriptors and one 48-byte argument. GD37 gives storage for 88-byte elements and frame through replacement. 520 lends a view during substitution, body grows separately.|Fresh replacement events transport the sequence, never the spelling event. Cleanup at 581–584 is ordered. This does not grant universal nonescape.|

## K · Effect inventory and induction

This is a projection of the actual direct-root family up to the two queries. See [the 240 direct call occurrences](../gd37/services.tsv) for the different GD37 inventory. Source-level exclusion of other writers is by review of the pinned implementations and the prior named-write analysis. It is not a theorem about every indirect service. The following table distinguishes those source premises from deductions in [source.h](../../../verification/gd38/source.h) and [route.h](../../../verification/gd38/route.h).

|Operations and guards|Reads, writes, success and failure|Checked result and outstanding scope|
|---|---|---|
|bindgen 59–80, span 12–139|Separate manager, temporary, path, index and content. See E–F. No shared writer on the selected root.|Capacity arithmetic, point stores, reads, release and table renewal under C allocation and host transfer semantics.|
|1180–86, lexer 393–415, intern.c 75–114|Three names in six possible orders, two object macros, then define, K, x, x, z, K and the word. Reads spelling, writes entries, buckets and arena copies. The distinct variable name starts with w. Allocation failure is terminal.|The historical sc_intern_n rule needs readable query, occupied inverse, current counts and arena. GD26 supplies the earlier inverse. Logical results 6,7,8,8,9,7,10, at most ten names, no entry/bucket growth. Collision does not imply equality. No assumption of general physical immutability.|
|1044, lexer 341–715, tokvec_push|Read current descriptor and content. Write raw slot, replacing only the vector when full. No diagnostic path taken in this grammar.|GD26 steps and GD28 words, case map G. Diagnostic and early exit paths of other inputs do not imply onward delivery.|
|1056–76, 1133, 102–155, 48–70|The first hash is at beginning of line. LF starts the next K. Definition name K is distinct from builtins and defined. No space before the first left parenthesis. One parameter x, no duplicate, variadic use or edge paste. Arena copies params and body, macro table capacity 32 suffices for three. Abort has no continuation.|Checked fixed offsets and symbol equality plus reviewed directive and arena effects. Conditional directives, includes and redefinition are outside the family.|
|1149–52, 643–50, 607–14, 588–604|Active K is already bound. No 643 output. Read source, construct private descriptors. First push uses capacity 16, full push doubles after width guard. Failure aborts. Successful realloc preserves prior initialized elements.|Invoke the Class 5 sc_pp_push contract on exclusive descriptors and by-value initialized inputs. The file loan and previous ordinals survive. No 579 reschedule before this pop.|
|593–598, 550–560, 420–450|K is visible, next token is left parenthesis. One zeroed argument. 558 charges one. Each data pop increments the sole count and appends to raw. Closing parenthesis ends at depth zero, index+1=1. Wrong arity and exhausted input have no successful selection.|Stack and append induction below, with GD37 slot preservation. No unrelated child return is imported.|
|473–546, 247–59|Parameter 0 is adjacent to HASH2, no stringify, cache expansion or optional substitution. Read raw and body. Charge before each body append. Distinct raw/storage roles. Failure leaves precisely the performed prefix for disposal.|Checked indices, charge bound and definition-site offset. Spacing edit is reviewed. No claim of arbitrary repeated selections.|
|561, 454–469, 305–322|Before the operator the compactor stores to self. At 462 both operand structs are passed by value before a potential store to the left slot. 313 and 314 use the file arm of Class 5 sc_pp_text, with live id, interval and source loan. Oversize fails after both lookups and before the first byte copy. Otherwise fresh text receives two copies and a zero, or allocation aborts.|Proved positional and byte restrictions. The stringification loop's Class 5 result requires readable spellings and sufficient output and is unused here. No formatting, temporary scanner, generated hide or further fold theorem imported.|
|581–584 and failure|On a returning failed substitution or paste, skip 562–579. The one cache is empty. Free cache backing, family, raw and body in order, then input at 603 and source at 613.|GD37 storage scope and reviewed owner separation. A successful paste continues into other constructor families. No general lifetime claim after this cut.|

**Induction.** Work in the free natural variables of GD36's affine checker. A row is accepted only if its coefficients satisfy the indicated identities. Coefficientwise inequalities suffice for every valuation. Bounds on certificate numerals constrain encodings, never subject values. A one-step proof applies on each performed prefix before abort. No assumption of a shrinking rescan stack across recursive calls.

1. On a wrapped unedited window of length N=j+1+s, the reverse seed at 590 has placed exactly s tokens before pushing j. Its slot is s. After z further successful pushes the prefix is s+1+z for z≤j, from base s+1 and successor +1. The reverse induction keeps the same lexical ancestor even when backing identity changes.
2. In the conditional general decomposition E M ( P watched S, E consists entirely of 593→600 emissions, M takes the enabled function arm, and P is an admitted read_args prefix. Each earlier pass consumes one stack slot. P has t data pushes and u top-level separators. The watched slot is |S|, the next length is |S|+1 and raw length is t. Data advances both counts, a separator advances only consumed count. The invariant has no successor across early close, failed guard or an earlier 598. This **rank lemma** leaves general service safety open.
3. In the actual family E is empty. There are exactly 11 fixed non-EOF tokens through the second opening parenthesis. For r=k+1+s the kth star has window index k+2 and stack slot s+2. The next length is s+3. For the word the window index is r+2, stack slot 1 and length 2. The closing slot is zero. Neither kind is a delimiter. At each actual 445 the GD37 step starts with raw length q=k or r. The arguments are separate and no metadata field owns token bytes. Base q=0, successor q+1. A replacement preserves all q earlier elements. A single failed push never produces a new slot.
4. Body iteration j has j already published entries from raw. No prior body element, start zero. Read j, edit first spacing only, append at j. The word has leading space iff r=0 or p>0. It inherits parameter spacing only at r=0. The first star when present gains space. The actual charge r+4 fits exactly when r≤999996. Any refused charge stops publication before that store. For each nonoperator 466 maintains used=i, then the operator at r+1 selects left r and right r+2 with total r+3. The length test l+3≤1048576 applies to the copy only. It is independent of whether both queries were legal.

## L · Forward and backward cuts

|Consumer|Entry derived in this execution|Independent check and limitation|
|---|---|---|
|610|First expansion window begins at raw ordinal 9. K, left parenthesis, r stars, name and right parenthesis. Name ordinal r+11, offset 22+r+p, length l+2, total source 25+r+p+l.|Fixed token boundaries, run increments, GD26 kind and minimum. Interpretation of lexical class predicates and directive branches reviewed.|
|612|Successful wrapping yields exactly r+4 elements. Neither location, lifetime nor spelling loan is taken from the vector allocation.|Checked slot induction, no cached or prepared inputs.|
|590|Reverse publication at free suffix size. No previous macro re-entry.|Pointwise transport with checked prefix equations.|
|425|The popped occurrence is precisely the indexed constructor. 593 and 422 previously consumed K and its delimiter only.|The proof carries the source owner and event across the pop.|
|445|Existing GD37 step yields the current raw slot at q, no child. Closing accepts r+1 elements.|Rechecked event, interval, symbol and last index. Full recursive suspension still open.|

## M · Applying GD37

|GD37 input|Discharge for this domain|Residual|
|---|---|---|
|Represented stack top and order|GD26 emitting edge, wrapped window, reverse seed and exact pop rank|Arbitrary earlier substitution and scheduling|
|Initialized spelling, current generation, read authority|E–J, registered file event copied through the loan and read back on the same occurrence|Other spelling owners, general service interference|
|Fresh family, metadata index and count|One parameter, zeroed allocation at 554, no comma or nested delimiter, 444 and GD36 field separation|Other families and conditional cache authority|
|Current backing and no escape|GD37 425→445, private carrier proof, successful push, distinct fresh events under allocator contract|All indirect roots, returns and retirement|
|Suspended source and read-only raw|No earlier expansion or child 414. Immutable reads of raw and stable source lookup, separate body|No 414 restoration theorem beyond the GD37 conditional frame|
|Entry of Raw536|One nonempty adjacent parameter, start=0, j<count, charge on performing append|No complete 22-column heap instantiated for every schema|

## N–O · Remaining conclusions

|ID or point|GD38 result|
|---|---|
|03a|Direct family through last raw read only. Original universal domain open.|
|03b|No 414 in this family, no new general suspended-parent result.|
|03c|No arbitrary child emissions established. The failed marked cache with [start] remains non-consumable.|
|P03|Open for general payloads and suspended ancestors.|
|520, 534–536|Direct argument and body coordinates as above. 529–530 are bypassed.|
|546|Definition-site operator and z, including retained z offset 18, distinct from the call at 20.|
|508, 502|No optional body or fold in this family.|
|561, 462|First fold only. The prior 12a position theorem applies.|
|12b.1|Left body slot as mutable destination from the current private push history, under separation. No universal alias result.|
|12b.2|Two simultaneous initialized source ranges. Generated spellings remain open.|
|12b.3|Ordered raw and macro-body ancestry with empty initial hide, no previous merge.|
|12b.4|Conserved pointwise read loan with direct suspended frame only.|
|12b.5|Compatible execution, constructor, file, symbol and slot restrictions of the GD36 views. No full activation heap for arbitrary joins.|

No universal 12b component or original obligation closes. The [earlier 22 projections, 16 operations and 13 combinations](../gd36/report.md) remain conditional. No successor is inferred just from an expanded flag or a matching symbol.
