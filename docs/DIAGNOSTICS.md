# Safe C23 Diagnostic Code Catalog (`SC0001`–`SC0999`)

Every compile-time rejection in `safec23` carries a stable diagnostic code, primary source span, optional secondary spans (e.g., borrow origin, move site, arena scope), and an actionable note/help message.

## Reviewing memory safety suggestions

In an interactive terminal, `build` and `verify-filc` offer a menu after a memory safety error. Choose a proposed edit with **Up**, **Down**, and **Enter** to save it. MemSafeC checks the proposed edit against the whole build before offering it and runs the safety checks on the saved sources again before trying the original backend. Choose **Reject suggestions** or press **Escape** to end the build. You can then edit the source by hand and rerun the command.

The first automatic edits cover removing a retired `__unsafe` token when the enclosed code passes checking and replacing a plain raw-pointer `p[0]` with `(*p)` when the dereference passes checking. The menu can edit a source file passed on the command line. Macro expansions, included files, and diagnostics without a verified edit need a manual change. Noninteractive runs, `--no-review`, `check`, and `emit-c` use the printed diagnostics.

## Diagnostic codes

| Range | Pass / Subsystem | Description |
|---|---|---|
| `SC0001`–`SC0099` | CLI / Driver / Preprocessor | File I/O, `#include`, `#embed`, macro expansion, invalid flags |
| `SC0100`–`SC0199` | Lexer & Parser | Invalid tokens, lifetime syntax in expression position, syntax errors |
| `SC0200`–`SC0299` | Type Checker & Safety Rules | Type mismatches, rejected unchecked operations, `sc_bit_cast` violations |
| `SC0300`–`SC0399` | Move & Definite-Init (`moveck`) | Use of uninitialized place, use after move, leak of `_Owned`, partial move from tagged union |
| `SC0400`–`SC0499` | Polonius Borrow Checker (`borrowck`) | Aliasing XOR Mutability conflict, dangling borrow, lifetime escape, arena `'A` escape |
| `SC0500`–`SC0599` | Flow Safety (`flowck`) | Dereference of unnarrowed `_Nullable`, tagged-union variant mismatch, direct tag write, `counted_by` mutation |
| `SC0600`–`SC0699` | Spatial & Arithmetic Safety (`vrp`) | Statically provable OOB index, invalid index narrowing/sign conversion, div-by-zero / invalid shift |
| `SC0700`–`SC0799` | Concurrency (`threadck`, `lockck`) | Non-`Send` across thread, non-`Sync` shared ref or `const` global, missing `guarded_by` lock |
| `SC0800`–`SC0899` | Codegen & FFI (`sc-bindgen`) | Unannotated FFI contract, unsupported ABI lowering |
| `SC0901`–`SC0949` | Package Manager (`safec23 pkg`) | Manifest/TOML, dependency graph, safety tiers, lockfile, cache/tar safety, backend policy |
| `SC0900`, `SC0950`–`SC0999` | Internal Compiler Error (ICE) | Unexpected compiler invariant failure |

### All codes

`src/common/diag_codes.c` has the same table, and `diag_codes_test` compares them. A code with **M** is a memory safety error, after which `build` can offer an edit.

| Code | | Meaning |
|---|---|---|
| `SC0001` | | Unknown command, or a command that this compiler does not have |
| `SC0002` | | Unknown option, or an option without a valid value |
| `SC0003` | | Too many input files or include directories |
| `SC0004` | | No input file |
| `SC0005` | | An input file cannot be opened |
| `SC0006` | | An output file cannot be written |
| `SC0007` | | Unknown target |
| `SC0008` | | A foreign object or library on the command line |
| `SC0010` | | A command that the native backend has replaced |
| `SC0011` | | The source is nested too deeply for the compiler |
| `SC0012` | | `--cpu-features` without a valid value, or where it has no effect |
| `SC0013` | | `-g` where debug information is not supported |
| `SC0014` | | `--fp-reassociate` where it has no effect, or with a value |
| `SC0015` | | `--retain-bounds-checks` without the native backend |
| `SC0016` | | Invalid library option, module identity, export or public type, or a library declaring main |
| `SC0020` | | `#include` nested too deeply |
| `SC0021` | | `#if` nested too deeply |
| `SC0022` | | `#elif` or `#else` without `#if`, or a second `#else` |
| `SC0023` | | `#endif` without `#if` |
| `SC0024` | | No header name after `#include` |
| `SC0025` | | An included file cannot be found |
| `SC0026` | | `#if` without `#endif` |
| `SC0027` | | No file name after `#embed` |
| `SC0028` | | An embedded file cannot be found |
| `SC0029` | | Invalid macro, macro call or directive |
| `SC0030` | | Invalid parameters of `#embed` |
| `SC0101` | | Unterminated comment |
| `SC0102` | | Unterminated character literal |
| `SC0103` | | Unterminated string literal |
| `SC0104` | | Unexpected character in the source |
| `SC0105` | | Invalid integer literal |
| `SC0106` | | Warning: a comment that goes on in the next line because of a `\` |
| `SC0110` | | Syntax error, or an attribute in the wrong place |
| `SC0111` | | No tag name after `struct`, `union` or `enum` |
| `SC0112` | | No type where one is needed, or a type or parameter list that is not supported |
| `SC0113` | | No field name after `.` in an initializer |
| `SC0114` | | No expression where one is needed |
| `SC0115` | | No field name after `.` or `->` |
| `SC0116` | | No name in a variable declaration |
| `SC0117` | | No label name after `goto` |
| `SC0118` | | No name in a record declaration, or layout attributes on a declaration without a body |
| `SC0119` | | No name in a field declaration |
| `SC0120` | | No name in a `typedef` |
| `SC0121` | | No name in a declaration at file scope |
| `SC0122` | | No arena name in `arena_alloc` |
| `SC0123` | | No arena name after `arena` |
| `SC0124` | | Invalid controlling expression, label or fallthrough in a `switch` |
| `SC0125` | | A statement in a `switch` before the first label |
| `SC0126` | | No name after `enum` |
| `SC0127` | | No name for an enumerator |
| `SC0128` | | Invalid value of an enumerator |
| `SC0129` | | Invalid width in `_BitInt(N)` |
| `SC0201` | **M** | A union without a tag |
| `SC0202` | **M** | Raw pointer arithmetic or indexing, or unchecked use of a slice's pointer or of `argv` |
| `SC0203` | **M** | A cast between pointer types |
| `SC0204` | **M** | A call of a function that is banned or reserved for the compiler |
| `SC0205` | **M** | A C variadic function |
| `SC0206` | | An invalid array bound, or an object that is too large |
| `SC0207` | | A mutable global or static variable without synchronization, or an owning array in static storage |
| `SC0208` | | An owned slice overwritten with a part of itself |
| `SC0209` | **M** | `sc_bit_cast` between types that do not allow it |
| `SC0211` | | Unknown type name |
| `SC0212` | | Undeclared identifier |
| `SC0213` | | `*` on a value that is not a pointer |
| `SC0214` | **M** | A value that does not fit the type it is assigned to, passed as or combined with |
| `SC0215` | | `.` on a value that is not a record, or `->` on one that is not a pointer |
| `SC0216` | | A field that the record does not have |
| `SC0217` | | A subscript on a value that is not an array or slice |
| `SC0218` | | `_Take` on a place that is not an owned pointer |
| `SC0219` | | An operand that `sizeof` or `alignof` does not accept |
| `SC0220` | | Two declarations of one name that disagree |
| `SC0221` | **M** | A jump into a scope, over an owned variable, or out of a `defer` |
| `SC0222` | | `goto` to a label that does not exist |
| `SC0223` | | An invalid bit-field |
| `SC0224` | | The address or size of a bit-field |
| `SC0225` | **M** | A call of a built-in that breaks its safety contract |
| `SC0226` | **M** | A call of foreign code, or a destructor that is not checked Safe C23 |
| `SC0227` | | Declarations of one tag or function that conflict |
| `SC0228` | | `auto` where no type can be inferred |
| `SC0229` | | The address of a value that has no place, or of an object that must not change |
| `SC0230` | | An assignment to the length or pointer of a slice |
| `SC0231` | | A call of a value that is not a function |
| `SC0232` | | A returned value that does not fit the function |
| `SC0233` | | An incomplete type where the size is needed |
| `SC0234` | | An invalid initializer |
| `SC0235` | | A cleanup that would run for a variable that an inner one hides |
| `SC0236` | **M** | A `defer` or an owned variable directly in a `switch` case |
| `SC0237` | **M** | `_Take` on a place that cannot be left empty |
| `SC0238` | **M** | An owned field that a custom destructor cannot release |
| `SC0240` | | A name that is reserved for the compiler |
| `SC0241` | **M** | `__unsafe` |
| `SC0242` | | Two associations of `_Generic` that match |
| `SC0243` | | No association of `_Generic` that matches |
| `SC0244` | | A type in `_Generic` that is incomplete or unknown |
| `SC0245` | | An invalid packed record |
| `SC0246` | | A borrow of a packed member that may not be aligned |
| `SC0301` | **M** | Use of a variable that may not be initialized |
| `SC0302` | **M** | Use of a value that was moved |
| `SC0303` | **M** | Use of a value that was dropped |
| `SC0305` | **M** | A move out of a variant of a tagged union |
| `SC0306` | **M** | A move of a part of a value that must stay whole |
| `SC0307` | **M** | A move out from behind a pointer |
| `SC0309` | **M** | An assignment that drops the old value, used as a value |
| `SC0401` | **M** | A use of a borrow after a conflicting access, or two borrows that conflict |
| `SC0402` | **M** | A returned reference to storage that ends with the function |
| `SC0403` | **M** | A reference that outlives its arena, or an arena that is not in scope |
| `SC0404` | **M** | A returned reference that does not live as long as the function promises |
| `SC0405` | **M** | A reference stored where it outlives what it refers to |
| `SC0406` | **M** | Use of a reference after its arena was reset or freed |
| `SC0407` | **M** | Use of an arena that may be freed |
| `SC0501` | **M** | A nullable pointer used without a null check |
| `SC0502` | **M** | A direct change of the tag of a tagged union, or a reference to it |
| `SC0503` | **M** | A direct change of a counted pointer or its count |
| `SC0504` | **M** | A variant of a tagged union used or set without its tag |
| `SC0505` | **M** | A nullable value stored where null is not allowed |
| `SC0601` | **M** | An index or range that is always out of bounds |
| `SC0602` | **M** | An index or bound that may be negative |
| `SC0701` | **M** | A type that cannot move to another thread |
| `SC0702` | **M** | A shared variable of a type that threads cannot share |
| `SC0703` | **M** | Protected data used without its lock, or invalid use of locks or thread scopes |
| `SC0704` | **M** | Invalid use of a `[[sc::cell]]` |
| `SC0801` | | A backend that is not available, or a failed C compiler |
| `SC0802` | | A construct that the native backend does not support |
| `SC0803` | | The linker failed |
| `SC0804` | | A foreign object file cannot be read or linked |
| `SC0805` | | A function or library that native code needs cannot be found |
| `SC0806` | | A type or built-in that the backend does not support |
| `SC0807` | | A native stack frame, call, arena or data section that is too large or needs too much alignment |
| `SC0901` | | A package file cannot be read or written |
| `SC0902` | | An invalid package, dependency or target name |
| `SC0903` | | An invalid manifest or dependency graph |
| `SC0904` | | A lockfile that is missing or does not match |
| `SC0905` | | No version of a dependency that fits, or an invalid registry |
| `SC0906` | | The native backend for a package that needs `filcc` |
| `SC0907` | | Not used any more |
| `SC0908` | | A registry command that failed |

`SC0011` reports that compiler recursion reached its depth or stack budget while processing a source construct. The default depth limit is 128. Set `--recursion-limit=N` with an integer from 1 to 256 to override it. The limit applies to compilation, including deeply nested expressions, types, and statements. On Linux, the compiler can report limited stack space at a shallower depth.

`SC0214` reports, outside `__unsafe`, a value that is not assignable to the slot it initializes, is assigned to or is passed to as a call argument: an integer into a pointer, `nullptr` or a `_Nullable` value into a non-nullable pointer, a pointer to `const` into a pointer to non-const, a borrow into an `_Owned` pointer or slice, or an `_Owned` pointer or slice into a borrow, which would leak it. Lend an owner with an explicit borrow, `&*p` or `s[0..s.len]`; a mismatched return value is reported as `SC0214` in that last case and as `SC0232` otherwise. A `_Nullable` value going into a non-nullable pointer is left to the flow checker (`SC0505`) only when it matches in every other way, pointee, `const` and ownership. Every item of a brace initializer is checked against its field or element, at any depth. An array argument passes as a borrowed pointer to its first element: its element type must match the parameter's pointee, a `const` array needs a pointer to `const`, and it never fills an `_Owned` parameter. It also reports a non-nullable pointer that an initializer would leave zeroed: an omitted field, an array element past the last one given, an empty `{}`, or a global or `static` with no initializer. Give the pointer a value, or declare it `_Nullable`. A string literal used as a byte slice is read-only: `SC0214` rejects it for a mutable or `_Owned` `uint8_t[_Slice]`, and when it has an escape without an exact byte value, such as an octal escape other than `\0` or a `\x` above `0xff`. Conditional arms that are slices need one element type, and the result is read-only if either arm is.

A pointer, slice or array parameter may add `const` or `volatile` to what it refers to, and nothing else. Below that first level the types must be the same: `int **` does not convert to `const int **` or `int *_Nullable *`, since the callee could store a read-only or null pointer that the caller then uses as an `int *`. Function pointers must match in every parameter and in the result, including `_Nullable`, `_Owned`, `_Static`, `_Noescape`, `const` behind a pointer, and `_BitInt` width and signedness. `const` on a parameter that is itself a copy does not count.

A cast converts between arithmetic types: integers, enums, `bool`, `_BitInt` and floating types. `(void)` discards any value. `SC0214` rejects a cast to or from a record, slice or array, even to the same type, since it would reinterpret bytes as a pointer or length. `SC0203` rejects a cast to or from a pointer, including `nullptr` and an array or function, which stand for their address.

The arms of `?:` must be both arithmetic, both pointers, both arrays, or two values of the same record or slice type, and `nullptr` goes only with a pointer. The result is `_Static` only if both arms are, so `k ? s : &x` is an ordinary pointer and `SC0405` rejects it for a `_Static` variable; `nullptr` leaves `_Static` alone. It is `_Nullable` or `_Noescape` if either arm is, and points to `const` or `volatile` if either arm does. Arrays of different lengths give the shorter length. A floating arm makes the result floating.

`==` and `!=` compare two arithmetic values or two pointers. Pointers may differ in the outermost `const` or `volatile` of what they point to, and `void *` compares with any object pointer. Records and slices do not compare. Write a null pointer as `nullptr`, not `0`: the null checks that `SC0501` asks for only recognize `nullptr`.

The other operators check their operands too. `+`, `-`, `*`, `/`, `<` and the like take arithmetic values, and `%`, `&`, `|`, `^`, `~`, `<<` and `>>` take integers. A condition, and an operand of `!`, `&&` or `||`, is a number or a pointer. An array or function there is always true, so `SC0214` reports it as well as a record or slice.

`const` on an array, directly or through a typedef, is `const` on its elements at every depth. A record with a `const` member cannot be assigned as a whole. An array parameter such as `int x[2]` is a mutable borrow of the caller's array and `const int x[2]` a shared one, so `SC0401` applies to them as to pointers.

A value that a call, assignment, `?:` or cast yields has no address: `&f().v`, `f().a[0..]` and `f().v = 1` report `SC0229`. Store it in a variable first. An array inside such a value may be passed only to a function that cannot keep a pointer to it.

An owned value that nothing takes over, as in `make();` or `make().size`, is dropped at the end of the full expression. `SC0401` reports a borrow of it that is used later, such as `const int *q = &make(p)->a; use(q);`. Store the owner in a variable first. `SC0401` also follows a borrow through references held in fields, elements and call results: `&h.k->a` ends when the storage `h.k` points to is moved, dropped or changed, even if `h` itself is not.

`SC0401` at a call can mean that two arguments reach the same storage and one permits writes. For example, `f(p, q)` still aliases after `q = p`. Pass one pointer and perform both operations through it, or use disjoint storage. Check references inside record arguments as well.

`SC0405` can also mean that a guard stored in an outer variable outlives a local mutex. Declare the guard inside the mutex's scope. For a reference stored behind a movable `_Owned` pointer, use a static referent or keep the reference separately where the checker can follow its lifetime.

`_Static` is checked against where a reference came from, not against how its variable was declared. `const int *q = &global; return q;` may be returned as `_Static`. `SC0405` reports a reference to a local, a `thread_local`, or a parameter without `_Static` stored in a `_Static` variable, field, element or argument, and `SC0404` or `SC0402` reports one that is returned. `SC0405` and `SC0402` likewise report a `_Noescape` parameter that is stored or returned.

`SC0227` also reports a function declared again with another type, in the same file or in another file of the program. The return type, the number of parameters and the type of each must match, including `_Nullable`, `_Owned`, `_Static`, `_Noescape`, `_BitInt` width and signedness, and `const` behind a pointer, in a slice or on array elements. `const` on a parameter that is itself a copy does not count, so `int f(int n);` matches `int f(const int n) { ... }`. Declarations that require different locks report `SC0703`.

`SC0214` also rejects any initializer for a slice with static storage, including a slice member of a static record: neither backend can build one at compile time. Keep the array static and return the slice from a function.

`SC0802` reports, with `--backend=native`, a static initializer whose value the native backend cannot evaluate. It never stores zero in its place. It evaluates integer, enum, `bool` and floating constant expressions, references to earlier `const` scalars with static storage, `nullptr`, string literals, and the address of an object with static storage, of its members, or of an element with a literal index in range. It rejects calls, reads of array elements, whole-record copies and copies of another static pointer, some of which `filcc` accepts as an extension. Pointers in static initializers are supported on Linux x86-64, Linux AArch64 and Windows x86-64; on macOS targets they report `SC0802`.

At file scope, `auto` reports `SC0214` unless its initializer is an arithmetic constant expression, which may refer to earlier `const` scalars with static storage, or a string literal, which gives `const char *`. Write the type out for anything else, such as `static const int *const p = &value;`. `SC0228` reports `auto` anywhere other than as the whole type of an initialized variable, such as a parameter, return, array element or pointer target type.

`SC0206` reports a fixed array bound that cannot be evaluated as a positive integer constant, or an array or record that exceeds the supported object layout. Use a positive bound known at compile time. For a runtime length, use a checked slice over storage whose extent is already known.

`SC0219` reports an invalid type operand to `alignof` or `_Alignof`. Use a complete object type, such as `int`, `int[4]`, or a pointer type. Expression operands are rejected with `SC0110`.

`SC0807` reports a native stack frame or static data layout that exceeds the signed offset range, or a failure to allocate space for native static data during compilation.

`SC0221` reports a `goto` that enters a nested block or arena, or crosses an owned variable's declaration in a scope that survives the jump. Put the owner in a block that the jump leaves, or move the label so both paths pass through the declaration.

`SC0225` includes calls with unproved buffer extents and attempts to use one of these built-ins as a function pointer: one with a call-site safety contract, `ckd_add`, `ckd_sub`, `ckd_mul`, and those for cells, locks and threads. Call the built-in directly with a proven byte extent or NUL-terminated string as appropriate. `sc_bytes` takes exactly one string literal or `argv[i]`. Every other built-in, such as `sc_getpid`, can be a function pointer with `filcc`. Native code has no function to point to and reports `SC0802`.

`SC0226` reports a foreign call or function address, including declarations with `[[sc::ffi_contract]]`. Automatic destructors require a checked function defined in the program.

`SC0241` reports a retired `__unsafe` block, declaration, or macro expansion. Express the operation with a checked slice, arena, or another verified operation.

`SC0242` reports duplicate compatible type associations, duplicate `default` entries, or an ambiguous match in `_Generic`. Keep one association for each compatible type and at most one `default`.

`SC0243` reports a `_Generic` selection whose controlling type has no matching association. Add a compatible type or a `default` expression.

`SC0244` reports a type that `_Generic` cannot use. An association must name a complete object type. A pointer to a function or incomplete object type can be used as an association.

`SC0245` reports an unsupported packed representation or an attribute placed outside a record definition. Keep pointer, slice, ownership and other excluded fields in an ordinary record. [Supported packed representations](PACKED_LAYOUT.md)

`SC0246` reports a borrow of a packed field whose type requires more than one byte of alignment. Read or update the field directly, or copy its value into a separately aligned object before borrowing it.

`SC0106` warns about a `//` comment that ends in `\`. C joins that line with the next one, so the next line is part of the comment and is not compiled. Remove the `\`, or put something after it, if the next line is code. There is no warning if the next line is blank or also starts with `//`. `--Werror` makes it an error.

`SC0110` reports a token that is not what the grammar needs at that place. The message says what was expected, such as `expected ';' after static_assert`. The message of `static_assert`, `[[deprecated(...)]]` and `[[nodiscard(...)]]` must be a string, so `static_assert(1,)` and `[[deprecated()]]` are errors. Write the string, or remove the comma or the parentheses. `[[noreturn]]`, `[[maybe_unused]]`, `[[fallthrough]]`, `[[unsequenced]]` and `[[reproducible]]` take no arguments, so `[[noreturn()]]` is an error too. Remove the parentheses.

`SC0114` reports a place where an expression is missing or not allowed, such as `return ();`, `f(0,)` with a comma after the last argument, or a braced list in a `_Generic` association. Write the expression, or remove the comma.

`SC0112` reports a parameter list that ends in a comma, or an unsupported explicit alignment specifier when a declaration uses `alignas` or `_Alignas`. Remove the comma, or use the type's target-derived alignment, which can be queried with `alignof(type)`. [Native storage limits](NATIVE_ABI_CORRESPONDENCE.md)

`SC0008` reports an attempt to link an unchecked foreign object with `--link-obj`. Pass the checked Safe C23 source modules to `build` instead.

`SC0015` reports `--retain-bounds-checks` outside a native build. Use the option with `build --backend=native` to build a reference executable for bounds-check comparisons.

`SC0016` reports a library declaring `main`, an invalid library option, a duplicate or out-of-root module, a private name collision, or an invalid export. Use `--lib-header=PATH`, `--lib-root=DIR` and `--lib-exports=FILE` only with `emit-c --lib`. List one non-static checked function definition per line, with no duplicates. Define public tags in included API headers that declare a listed function. The compiler checks even types reached through pointers and nested members before writing either output.

`SC0029` reports a malformed macro definition or invocation, invalid token paste, invalid numeric literal after preprocessing, or invalid preprocessing expression. For a macro error, check the arguments and replacement tokens. A function-like macro is checked where it is defined, even if nothing calls it. Choose a different macro name if it is `defined`, `__VA_ARGS__` or `__VA_OPT__`. If the generated text limit is exceeded, the strings and tokens that `#` and `##` make take more than 64 MiB together, so use shorter or fewer ones. Arithmetic diagnostics identify the failing operator and explain how to correct its operands. When a macro supplies the operator or invalid operand, the diagnostic shows the invocation and the original token or `##` site. Use a `U` suffix for decimal literals above the signed 64-bit range when the value should be unsigned. When a `#embed` limit depends on whether a macro is defined, use a separate `#if` to choose the numeric limit.

`SC0030` reports an unsupported or repeated `#embed` parameter, a missing limit delimiter, or a negative limit. `#embed` accepts one `limit(...)` or `__limit__(...)` parameter with a nonnegative preprocessing integer expression. A limit of zero embeds no bytes.

`SC0124` reports an invalid or duplicate `switch` label, an unsupported controlling type, or unmarked fallthrough. A `case` value must be an integer constant expression. Mark intentional fallthrough from a nonempty case with `[[fallthrough]];`.

`SC0233` reports an operation that requires a complete record. Define the record before using its layout, or pass a borrowed pointer to an opaque record.

`SC0234` reports excess elements in an initializer for a fixed-size array or scalar object.

`SC0235` reports a `break`, `continue`, `goto` or `return` that would run drop glue for an owned variable while an inner variable of the same name is in scope at the jump. Rename the inner variable, or move the jump out of its scope.

`SC0236` reports a `defer` or an owned variable placed directly in a `switch` case. Wrap the case body in a block so its cleanup has a scope to run at.

`SC0237` reports `_Take` on a place whose type is not `_Nullable`, outside `__unsafe`. `_Take` leaves `nullptr` in the slot, which a non-nullable type promises never to hold. Declare the slot `_Nullable`, or move the whole value that contains it.

`SC0238` reports an owned field of a struct with a custom destructor (`[[sc::drop]]` or `[[sc::drop_ptr]]`) that is neither a `_Nullable` owned pointer nor an owned slice. The destructor receives a borrow and can release a field only with `_Take`, which needs a `_Nullable` place. That includes a field held by value whose type needs dropping. Make the field a `_Nullable` owned pointer, or remove the custom destructor so drop glue releases the field.

SC0239 is retired (ADR 0006) and is not reused.

`SC0240` reports an identifier that starts with `_sc_`, in safe code and inside `__unsafe`: a variable, parameter, function, field, tag, typedef, enum constant or label, including one a macro expands to. The compiler reserves that prefix for the hidden names it declares beside the program's own, such as the temporaries of drop on overwrite, and a program's name there could be shadowed by one of them. Each name is reported once, where it first appears. Rename it.

`SC0301` reports reading a variable that may be uninitialized. It also reports writing an owned field (`s.a = v`, `s.inner.a = v`) of a struct that may be uninitialized, inside `__unsafe` too: the struct owns no value, so it is not dropped, and the value written would leak. Assign the whole struct instead. A scalar field may still be written piecewise.

`SC0302` reports using an owned value after it was moved. It also reports writing an owned field of a struct that was moved, on some path or on all of them, for the same reason as `SC0301`.

`SC0306` reports moving an owned field out of a named struct that drops its fields. It also reports a temporary field move governed by a custom destructor, a projection through a conditional that can select a named struct, or `_Take` on a temporary field. Empty a named `_Nullable` pointer field with `_Take`, or move the whole struct. A temporary struct with compiler-generated drop glue can transfer one owned field and drop its remaining fields at the end of the full expression.

`SC0307` reports moving an owned value out from behind a pointer, outside `__unsafe`: `p->a`, `(*p).a` or `*pp` in a move position. The place belongs to a variable this function cannot see, whose drop would release the value a second time. Empty the place with `_Take`, which leaves `nullptr` behind for that drop to skip.

For fixed arrays that own their elements, `SC0306` also rejects partial moves out of the array, and `SC0307` rejects moves through a borrowed array parameter or slice. `SC0301` rejects a declaration without an initializer or an owned element write into an uninitialized owner. `SC0302` rejects a write into an owner that may have moved, including during the right-hand side. [Storage and initializer diagnostics](adr/0006-owned-fixed-arrays.md)

SC0308 is retired (ADR 0004) and is not reused.

`SC0309` reports an assignment over an owned place whose result is used as a value: `eat(t = mk())`, `u = (t = mk())`, or a condition. The old value is dropped after the store, and the drop needs a statement of its own to run in (ADR 0002). Assign in its own statement, then use the variable. An assignment over a place that owns nothing at that point (a variable just moved from, or one never set) drops nothing and may still be used as a value.

`SC0502` reports a direct change to a tagged union's tag outside `__unsafe`: assigning it (`u.tag = K`, `p->tag = K`) or taking its address (`&u.tag`), since a pointer to the tag could write it later. Assign a whole value, whose initializer names the tag and its variant together.

`SC0504` reports a tagged-union variant used without proof that it is active, outside `__unsafe`. Reading, writing or taking the address of a variant (`u.f`, `p->f`, `&u.f`) needs an `if (u.tag == K)` or `switch (u.tag)` on the path, on a variable or a pointer variable; a variant of any other base, such as `w.v.f`, is never proven. A test of `u` lapses when `&u` is taken mutably; a test through a pointer to non-const, or through a pointer to `const` whose pointee is interior-mutable (`[[sc::cell]]` or an opaque forward record), lapses at any call and at any whole value stored through a pointer; a test through a pointer to `const` with no interior mutability lasts. An initializer, a compound literal included, must give the tag as a constant (0 when omitted) and set at most the one variant that tag selects, and the selected variant may be left zeroed only if it can hold zero: it may hold no non-nullable pointer.

`SC0505` reports, outside `__unsafe`, a value that may be `nullptr` stored into a non-nullable pointer slot: a variable, a field or array element (in an initializer or an assignment, through a pointer included), a call argument or a return value, for borrowed and `_Owned` pointers alike. The value must be proven non-null on every path to the store, by `if (p != nullptr)`, by an early return when it is null, or by coming from a non-nullable source. A proof about a variable lapses when the variable is assigned or `&p` is taken mutably. A `while (p != nullptr)` condition does not narrow, as it does not for a dereference (`SC0501`). Test the value first, or declare the slot `_Nullable`.

`SC0701` reports a non-`Send` type placed in a cross-thread or mutex-guarded boundary (such as a `[[sc::guarded_by(mtx)]]` global, or the argument passed to `sc_thread_spawn` / `sc_thread_scope_spawn`). Shared borrows (`const T *`, `const T[_Slice]`) are `Send` only when `T` is `Sync`; `void *`, `const void *`, opaque incomplete structs, `ScLockGuard`, and `ScThreadScope` are never `Send`; `ScJoinHandle` is `Send` and `!Sync`; `[[sc::cell]]` structs are `Send` when all fields are `Send` while remaining `!Sync`.

`SC0702` reports a non-`Sync` type in a global `const` or function-local `static const` variable, or an unsupported `_Atomic` type or address-of `_Atomic` operation.

A pointer to a mutex can be shared. The `Send` and `Sync` checks still apply to the rest of the record. If a scoped worker has mutable access, wait until its scope ends before reading or writing that storage through another pointer. Conflicting borrows produce `SC0401`.

`SC0703` also reports a copied, moved, overwritten or thread-local mutex, a nonempty mutex initializer and a manual lock or unlock through an arbitrary pointer. Initialize the mutex in place with `{}`. Use `sc_mutex_lock(&m)` and `sc_mutex_unlock(&m)` together, or acquire a guard with `sc_lock_acquire(p)` and keep the mutex alive until the guard drops.

`SC0703` reports a lock-contract or thread-scope contract violation: accessing `[[sc::guarded_by(mtx)]]` data or calling a `[[sc::requires_lock(mtx)]]` function without holding `mtx` on every incoming CFG path, spawning a `[[sc::requires_lock(mtx)]]` function or passing a `[[sc::guarded_by]]` pointer into `sc_thread_spawn`/`sc_thread_scope_spawn`, releasing or self-relocking a mutex inconsistently, leaking an imperatively locked mutex on return, letting a reference/subslice to guarded storage outlive the protecting lock guard, escaping a strictly lexical `ScThreadScope` outside its declaring block, declaring a destructor that requires a lock, or forging `ScLockGuard`/`ScJoinHandle`/`ScThreadScope` with a brace initializer.

`SC0704` reports a `[[sc::cell]]` encapsulation or payload violation: placing `_Owned` fields, custom `[[sc::drop]]`/`[[sc::drop_ptr]]`, tagged unions, references, or synchronization primitives inside `[[sc::cell]]`, forming a direct reference, pointer decay, or subslice into a `[[sc::cell]]`'s inner storage (`&c.field`, `&c->field`, `c.arr[lo..hi]`), or calling `sc_cell_get`/`sc_cell_set`/`sc_cell_replace` on a non-cell type.

`SC0901` reports a package-manager filesystem or I/O failure during `safec23 pkg` (for example, failing to create a scaffold or output directory, refusing to overwrite an existing `safec23.toml`, or encountering an I/O error writing generated files).

`SC0902` reports an invalid package name (must match `[a-z][a-z0-9_-]*`) or an unknown or ambiguous `[[bin]]` target selection in `safec23 pkg`. Pass `--bin <name>` when a manifest declares multiple binary targets.

`SC0903` reports a package manifest, dependency resolution, archive-fetch, tar safety, or transitive safety-tier violation during `safec23 pkg fetch`, `check`, `build`, `tree`, `audit`, `verify`, or `pack` (such as unknown or duplicate TOML keys, forbidden `http://` URLs, path escapes or symlinks, dependency cycles, archive SHA-256 or tar-validation rejections, or a `pure` package depending transitively on a `filc-c` package). It includes the registry and SemVer errors described under `SC0905`, and these about where a dependency comes from:

- `package 'M' requires 'D' 'REQ' from registry 'R', but ...`: the package that was selected for `D` is from another registry or of a version that does not fit, or none was selected. The dependencies of a `url` package are not solved, so the app or another package must depend on what they need.
- `path 'P' of dependency 'D' leads outside the downloaded archive that holds package 'M'`: a package from a `url` or a registry may use `path` only for packages in its own archive.
- `a published package cannot target another registry`: `pack` refuses `registry = "..."` on a dependency, and `[registries].default`. The dependencies of a published package come from the registry that holds it.

`SC0904` reports a `safec23.lock` error: a missing lockfile under `--locked`, a malformed lockfile, a package-graph or `tree_sha256` drift mismatch against the recorded lockfile, or a failure writing `safec23.lock`. Run `safec23 pkg fetch` to refresh the lockfile or revert unexpected source edits.

`SC0905` reports a dependency resolution error during `safec23 pkg update` or `add` (such as an unsatisfiable version conflict between two dependents, one package name wanted from two registries, or an unconfigured registry). The commands listed under `SC0903` report the same errors with that code. When every matching version is unusable, the message names the blocker before any tarball is downloaded: `safety = "filc-c"` under a `pure` dependent, a `min_compiler` newer than the current `safec23`, or all matching versions being yanked.

`SC0906` reports an attempt to build or check a package whose transitive `effective_safety` is `"filc-c"` with `--backend=native`. Build `filc-c` packages with `--backend=filcc`.

`SC0907` is a legacy diagnostic code reserved from pre-Wave-1C builds before `[filc_c]` C-bridge compilation landed. Wave 1C compiles `[filc_c]` C sources independently via `/opt/fil/bin/filcc` under `--backend=filcc` with package-scoped `[[sc::filc_extern]]` allowlisting (while keeping `SC0008`, `SC0205`, `SC0226`, `SC0241`, `SC0802`, and `SC0906` enforced).

`SC0908` reports a static sparse registry publishing, yank, verification, or catalog generation error (`safec23 pkg registry-init`, `registry-add`, `registry-yank`, `registry-verify`, `registry-site`), such as an invalid `dl` template, duplicate immutable `(name, version)` release, misplaced bucket file, archive/tree SHA-256 mismatch, a package that names a registry for its dependencies, or package check failure. With `--tarballs`, `registry-verify` also reports `dependency mismatch` if the dependencies in the index are not those in the archive's `safec23.toml`.
