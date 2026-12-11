# Safe C23 Diagnostic Code Catalog (`SC0001`–`SC0999`)

Every compile-time rejection in `safec23` carries a stable diagnostic code, primary source span, optional secondary spans (e.g., borrow origin, move site, arena scope), and an actionable note/help message.

| Range | Pass / Subsystem | Description |
|---|---|---|
| `SC0001`–`SC0099` | CLI / Driver / Preprocessor | File I/O, `#include`, `#embed`, macro expansion, invalid flags |
| `SC0100`–`SC0199` | Lexer & Parser | Invalid tokens, lifetime syntax in expression position, syntax errors |
| `SC0200`–`SC0299` | Type Checker & Safe-Mode Rules | Type mismatches, banned unsafe ops outside `__unsafe`, `sc_bit_cast` violations |
| `SC0300`–`SC0399` | Move & Definite-Init (`moveck`) | Use of uninitialized place, use after move, leak of `_Owned`, partial move from tagged union |
| `SC0400`–`SC0499` | Polonius Borrow Checker (`borrowck`) | Aliasing XOR Mutability conflict, dangling borrow, lifetime escape, arena `'A` escape |
| `SC0500`–`SC0599` | Flow Safety (`flowck`) | Dereference of unnarrowed `_Nullable`, tagged-union variant mismatch, direct tag write, `counted_by` mutation |
| `SC0600`–`SC0699` | Spatial & Arithmetic Safety (`vrp`) | Statically provable OOB index, invalid index narrowing/sign conversion, div-by-zero / invalid shift |
| `SC0700`–`SC0799` | Concurrency (`threadck`) | Non-`Send` across thread, non-`Sync` shared ref or `const` global, missing `guarded_by` lock |
| `SC0800`–`SC0899` | Codegen & FFI (`sc-bindgen`) | Unannotated FFI contract, unsupported ABI lowering |
| `SC0900`–`SC0999` | Internal Compiler Error (ICE) | Unexpected compiler invariant failure |

`SC0011` reports that compiler recursion reached its depth or stack budget while processing a source construct. The default depth limit is 128. Set `--recursion-limit=N` with an integer from 1 to 256 to override it. The limit applies to compilation, including deeply nested expressions, types, and statements. On Linux, the compiler can report limited stack space at a shallower depth.

`SC0214` reports, outside `__unsafe`, a value that is not assignable to the slot it initializes, is assigned to or is passed to as a call argument: an integer into a pointer, `nullptr` or a `_Nullable` value into a non-nullable pointer, a pointer to `const` into a pointer to non-const, a borrow into an `_Owned` pointer or slice, or an `_Owned` pointer or slice into a borrow, which would leak it. Lend an owner with an explicit borrow, `&*p` or `s[0..s.len]`; a mismatched return value is reported as `SC0214` in that last case and as `SC0232` otherwise. A `_Nullable` value going into a non-nullable pointer is left to the flow checker (`SC0505`) only when it matches in every other way, pointee, `const` and ownership. Every item of a brace initializer is checked against its field or element, at any depth. An array argument passes as a borrowed pointer to its first element: its element type must match the parameter's pointee, a `const` array needs a pointer to `const`, and it never fills an `_Owned` parameter. It also reports a non-nullable pointer that an initializer would leave zeroed: an omitted field, an array element past the last one given, an empty `{}`, or a global or `static` with no initializer. Give the pointer a value, or declare it `_Nullable`.

`SC0233` reports an incomplete record used as a by-value field. Define the record before embedding it, or use a pointer for a recursive data structure.

`SC0234` reports excess elements in an initializer for a fixed-size array or scalar object.

`SC0235` reports a `break`, `continue`, `goto` or `return` that would run drop glue for an owned variable while an inner variable of the same name is in scope at the jump. Rename the inner variable, or move the jump out of its scope.

`SC0236` reports a `defer` or an owned variable placed directly in a `switch` case. Wrap the case body in a block so its cleanup has a scope to run at.

`SC0237` reports `_Take` on a place whose type is not `_Nullable`, outside `__unsafe`. `_Take` leaves `nullptr` in the slot, which a non-nullable type promises never to hold. Declare the slot `_Nullable`, or move the whole value that contains it.

`SC0238` reports an owned field of a struct with a custom destructor (`[[sc::drop]]` or `[[sc::drop_ptr]]`) that is neither a `_Nullable` owned pointer nor an owned slice. The destructor receives a borrow and can release a field only with `_Take`, which needs a `_Nullable` place. That includes a field held by value whose type needs dropping. Make the field a `_Nullable` owned pointer, or remove the custom destructor so drop glue releases the field.

`SC0239` reports an array whose elements need dropping: owned pointers or slices, or structs that own something, at any depth. No backend drops array elements yet, so such an array would leak every element. A struct whose only cleanup is a handle destructor (`[[sc::drop_ptr]]`) is released only through an owned pointer, so an array of it held by value is accepted.

`SC0240` reports an identifier that starts with `_sc_`, in safe code and inside `__unsafe`: a variable, parameter, function, field, tag, typedef, enum constant or label, including one a macro expands to. The compiler reserves that prefix for the hidden names it declares beside the program's own, such as the temporaries of drop on overwrite, and a program's name there could be shadowed by one of them. Each name is reported once, where it first appears. Rename it.

`SC0301` reports reading a variable that may be uninitialized. It also reports writing an owned field (`s.a = v`, `s.inner.a = v`) of a struct that may be uninitialized, inside `__unsafe` too: the struct owns no value, so it is not dropped, and the value written would leak. Assign the whole struct instead. A scalar field may still be written piecewise.

`SC0302` reports using an owned value after it was moved. It also reports writing an owned field of a struct that was moved, on some path or on all of them, for the same reason as `SC0301`.

`SC0306` reports moving an owned field out of a struct that drops its fields, through drop glue or a custom destructor. Moves are tracked per variable, so the struct's drop would release that field a second time. Empty a `_Nullable` pointer field with `_Take`, or move the whole struct.

`SC0307` reports moving an owned value out from behind a pointer, outside `__unsafe`: `p->a`, `(*p).a` or `*pp` in a move position. The place belongs to a variable this function cannot see, whose drop would release the value a second time. Empty the place with `_Take`, which leaves `nullptr` behind for that drop to skip.

`SC0308` reports assigning over an owned variable, a parameter included, that holds a value on some paths to the assignment and none on others: moved on one branch, or set on one branch only. The assignment must drop the old value where there is one, and nothing records which path was taken (ADR 0002). A secondary label points at the move. Assign the variable on every path, or empty it with `_Take` first. A variable that is moved on every path, or moved by the right-hand side itself (`p = transform(p)`), is simply filled.

`SC0309` reports an assignment over an owned place whose result is used as a value: `eat(t = mk())`, `u = (t = mk())`, or a condition. The old value is dropped after the store, and the drop needs a statement of its own to run in (ADR 0002). Assign in its own statement, then use the variable. An assignment over a place that owns nothing at that point (a variable just moved from, or one never set) drops nothing and may still be used as a value.

`SC0502` reports a direct change to a tagged union's tag outside `__unsafe`: assigning it (`u.tag = K`, `p->tag = K`) or taking its address (`&u.tag`), since a pointer to the tag could write it later. Assign a whole value, whose initializer names the tag and its variant together.

`SC0504` reports a tagged-union variant used without proof that it is active, outside `__unsafe`. Reading, writing or taking the address of a variant (`u.f`, `p->f`, `&u.f`) needs an `if (u.tag == K)` or `switch (u.tag)` on the path, on a variable or a pointer variable; a variant of any other base, such as `w.v.f`, is never proven. A test of `u` lapses when `&u` is taken mutably; a test through a pointer to non-const lapses at any call and at any whole value stored through a pointer; a test through a pointer to const lasts. An initializer, a compound literal included, must give the tag as a constant (0 when omitted) and set at most the one variant that tag selects, and the selected variant may be left zeroed only if it can hold zero: it may hold no non-nullable pointer.

`SC0505` reports, outside `__unsafe`, a value that may be `nullptr` stored into a non-nullable pointer slot: a variable, a field or array element (in an initializer or an assignment, through a pointer included), a call argument or a return value, for borrowed and `_Owned` pointers alike. The value must be proven non-null on every path to the store, by `if (p != nullptr)`, by an early return when it is null, or by coming from a non-nullable source. A proof about a variable lapses when the variable is assigned or `&p` is taken mutably. A `while (p != nullptr)` condition does not narrow, as it does not for a dereference (`SC0501`). Test the value first, or declare the slot `_Nullable`.
