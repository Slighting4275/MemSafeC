# C and D · Reference construction and discrimination

At [pp.c 351–392](../../../src/front/pp.c#L351) stringification builds a string-literal preprocessing item. It scans nonmarkers for a bound before allocating either temporary. It defers a leading-space request across skipped markers and inserts a single space only after some bytes. It fills value with the original bytes including those spaces. It escapes quotes and backslashes and supplies the two enclosing quotes in spelling. Neither query reads a temporary terminator. At 388 marker.sym gets the value ID. At 389 the aggregate keeps that token, including the marker's other fields, and obtains the spelling ID in generated_spelling. Its own spelling span, hide and paste flag are zero. The two IDs are **integers**, each interpreted through the current shared interner. A hit uses the original canonical allocation, including when an older string's quotation becomes another string's decoded value. A miss copies into the live arena, with its own terminator. The two results of this one constructor have different lengths. Neither retained byte interval belongs to the two temporary buffers. The object has no direct scanner owner.

The [two release proofs](transfer.md) distinguish release authority after the assignment from the [query proof](history.md) starting just before 388. At 390 release spelling and at 391 release value. A failure before either allocation, failure with partial allocation, aborted insertion and later service failure have distinct prefixes. There is no promised cleanup after abort. The separate scan at 332 can make a different generated ID at 340. On the regular scan route that token can also have a decoded symbol. Preserve these separately. The fallback preprocessing number, marker choice and lexical routes cannot all be interpreted as stringification. See [selection](selection.md) for the precise routes to 579,590,425 and both consumers.

## Evidence from actual runs

The [observer](../../../verification/gd44/observe.c), [patch](../../../verification/gd44/observe.patch) and [physical checks](../../../verification/gd44/trace.h) use one fresh state per input. The [421 ordered records](../../../verification/gd44/expected.tsv) are a separate comparison. They check symbol IDs against current entries, the actual source pointer or offset in the live arena chunk and its initialized terminator, selected birth order, output count, kind and value. Offsets are local to a single example. The one-chunk assumption belongs to these small observations alone. Observer hooks can change execution. There is no inference of instrumented equivalence for all inputs.

|Case|Actual discrimination|
|---|---|
|A and B|Both emit u u u uz. For A the last left argument at 313 is file 1 offset 40 length 1 with no hide. It is the remaining lexical u. For B it is file 1 offset 18 length 1 with hide, the final replacement u in the definition. Both use the exact file content address despite symbol 9 in both runs.|
|C|PASS(K(wid)) first uses file offset 72. The second left is generated key 15 in the arena at 760, length 4. Output widzq.|
|F|F(K(wid)) invokes K twice, first lexical offset 73 then definition offset 61. The last left uses key 17 at 1080, length 4. The chosen hide is the third of four births. The other is the fourth, with the same name and tail.|
|G|DUP(K(wid)) invokes K once at lexical offset 78 and its output is copied. Two collected generated positions have distinct heads. The last left uses key 17 at 936, length 4 with the fourth head, distinct from the third. F and G both emit widz widzq.|
|empty|S(x) defined as #x and called as S() reaches 389. Value ID 9 has length zero at 296. Spelling ID 10 has length two at 297. Both are real entries.|
|rescan|The first quotation ID 11 at 528 becomes the next value ID. The outer spelling is ID 12 at 584 with length seven.|
|child|Value 8 at 177 and quotation 10 at 520 survive the frees. The 8/10 item reaches 546,579,425,445,520,590,600,536 and another 579.|
|optional and skip|Optional uses inner quotation 9 at 504 again as value for outer ID 10 at 508. Bypass makes the zero-length value and two-byte quote at 504 and 505 with no inner result.|
|marker and suspend|Selection against an empty right preserves the quoted item. The suspended case retains both keys through a sibling service and emits the decoded x then u.|

These twelve cases supplement the eleven GD43 cases and 1,387 rows. The generator and acceptance rules use none of these outputs, sizes or fixture identities as a universal premise.
