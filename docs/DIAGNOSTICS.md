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

`SC0233` reports an incomplete record used as a by-value field. Define the record before embedding it, or use a pointer for a recursive data structure.

`SC0234` reports excess elements in an initializer for a fixed-size array or scalar object.

`SC0235` reports a `break`, `continue`, `goto` or `return` that would run drop glue for an owned variable while an inner variable of the same name is in scope at the jump. Rename the inner variable, or move the jump out of its scope.

`SC0236` reports a `defer` or an owned variable placed directly in a `switch` case. Wrap the case body in a block so its cleanup has a scope to run at.

`SC0237` reports `_Take` on a place whose type is not `_Nullable`, outside `__unsafe`. `_Take` leaves `nullptr` in the slot, which a non-nullable type promises never to hold. Declare the slot `_Nullable`, or move the whole value that contains it.
