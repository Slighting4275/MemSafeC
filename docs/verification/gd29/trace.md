# Reading a selected argument trace

The [observer transcript](observe.tsv) uses the fields path, replacement form, return, raw count, committed count, capacity, successful allocations, checked elements and cache hits after the initial selection. [Fixture generation](../../../verification/gd29/observe.c) and [observations](../../../verification/gd29/events.h) have separate jobs. The expected value of captured item j comes from its index. Even positions are plus tokens. Odd positions are integer literals valued floor(j/2)+1. The observer checks each incoming item, each earlier token at the next call boundary, the cached length and all values before release. These observations concern kinds and integer values. They do not compare every span, source generation or hidden pointer. X01 accounts for transfer of the entire typed value when its entry premises hold.

## One successful growth

Take the ordinary, nonvariadic case with nine terms. The macro ID returns its argument. Each third term is wrapped in ID. The selected argument of PICK has 2·9 + 3·3 = 27 raw tokens. Reading a balanced ID call contributes the two inner tokens and skips its identifier and two parentheses. The surviving order is + 1 + 2 through + 9, giving exactly 18 ordinary pops. ID has its own activation. Its result affects the enclosing input via the private stack. The ID vector is never the selected destination of PICK.

|Boundary|Committed|Capacity|Backing|Justified values|
|---|---:|---:|---|---|
|First guard at 414|0|0|null|empty|
|After first plus|1|16|first|plus|
|After 8|16|16|first|first eight pairs|
|After ninth plus|17|32|second|first eight pairs and plus|
|After 9|18|32|second|all nine pairs|
|After marking|18|32|second|ready at second occurrence|
|Before release|18|32|second|same values on last cache inspection|

The second allocation transfers 16·88 bytes and reserves 32·88. The captured plus goes at byte 1408 in the new backing. The literal goes at byte 1496. The observed cumulative inspection count is 18·19/2 = 171. The second use hits once without repeating expansion. Ordinary success reaches the declaration of chosen and the caller attempts its draft. On the conditional path the same values make the two sides of the equality equal, allowing the chosen declaration. Both paths had one hit for direct substitution. With the optional form they had three hits because each nonempty optional body selects the variadic argument again. An empty expansion instead skips both optional interiors.

## Failure after exactly the same prefix

Attach ID(TWO(1)) to the nine terms. There are seven more raw tokens. TWO requires two arguments. Its false return propagates through ID and the marked selected argument before another ordinary pop. The outer raw count becomes 34. The same two allocations and 171 inspections precede the failure. There are zero hits, the selected prefix is released by its owner and the draft is empty. The active branch and the optional variant retain these counts too. At 17 terms the separate deep failure reaches 34 commits, capacity 64 and 595 inspections before the recursion diagnostic. None of these cases supplies a reusable failed cache.

In two allocator injections the first growth or the growth after sixteen elements was refused. Immediately before the substituted stop the count equalled capacity, all earlier elements still matched, the selected mark was false and no release or return had occurred. The child observer exits with 77 to distinguish this interception. Production calls abort. The non-instrumented terminal rule comes from the guard and allocation arms in the preprocessed function.

For arbitrary histories the [local append proof](rules.md) and [conditional recursive relation](obligations.tsv) take over from these examples. In particular a hit can be empty. A false child can retain any previously committed ordinary-pop sequence. No transition turns its marked state into a consumable result.
