# Safe C23

The vocabulary of Safe C23, a memory-safe dialect of C23, and of the safec23 compiler that checks and lowers it.

## Ownership and cleanup

**Owned value**:
A value of an `_Owned` pointer or slice type, or of a struct that holds one or has a **custom destructor**. It has exactly one owner, and leaving the owner's scope **drops** it.
_Avoid_: resource, managed value

**Drop**:
To release an **owned value** when its owner goes away: run its **custom destructor** or its **drop glue**, then free its memory if it lives on the heap.
_Avoid_: destroy, finalize, dispose

**Custom destructor**:
The function a struct names with `[[sc::drop(fn)]]` (a **value destructor**) or `[[sc::drop_ptr(fn)]]` (a **handle destructor**). When a struct has one, it alone is responsible for releasing everything the struct owns.
_Avoid_: finalizer, Drop impl

**Value destructor**:
A **custom destructor** that cleans up `*p`; when the value sits behind a `T *_Owned`, the compiler frees the pointer after the destructor returns.

**Handle destructor**:
A **custom destructor** that consumes the pointer itself, releasing the handle and its memory, so the compiler frees nothing afterwards.
_Avoid_: closer

**Drop glue**:
The compiler-generated **drop** of a struct without a **custom destructor**: it drops each owned field, last declared first, following pointers and slices into what they own.
_Avoid_: destructor, recursive drop

**Exit plan**:
The ordered list of `defer` blocks, **drops** and arena frees that run when control leaves one or more scopes, built once by the type checker for every block end and jump.
_Avoid_: cleanup list, drop edges

**Partial move**:
Moving one field out of a struct while leaving the rest in place. A temporary struct with **drop glue** can transfer the field and drop the rest at the end of the full expression. A nullable owned pointer field of a named struct is emptied with **`_Take`**.
_Avoid_: field move

**`_Take`**:
Moving an owned pointer out of a `_Nullable` place and leaving `nullptr` behind, so whatever **drops** that place later finds nothing to release.
_Avoid_: steal, swap-out

**Drop on overwrite**:
Assigning a new value over an **owned value** a place still holds: the old value is **dropped** once the new one has been computed and stored. A place that holds no value, because it was moved out or never set, is just filled.
_Avoid_: reassignment drop, implicit free

**Drop flag**:
A record, kept while the program runs, of whether a variable that holds an **owned value** on some paths only still holds one; its **drop**, at scope exit or on overwrite, runs only when it does.
_Avoid_: move flag, liveness bit

**Raw store**:
A store through a pointer, or to an owned slice's element, inside `__unsafe` that writes over the place without **dropping** what it held, for memory that holds no value yet. Code that overwrites a live value this way **`_Take`**s it first.
_Avoid_: unchecked write, placement store

## Preprocessing and symbol identity

**Token occurrence**

One particular use of a token in a sequence. Two occurrences can share a **spelling** and a **symbol ID** while having different origins.

**Spelling**

The sequence of bytes from which a token is read or constructed. A string token's spelling can include quotes and escapes that are absent from its decoded value.

**Interner**

A collection that assigns the same **symbol ID** to equal byte sequences within its lifetime. Different collections can assign different IDs to the same bytes.

**Symbol ID**

A number that identifies a byte sequence in one **interner**. The association survives growth of the collection. Its use requires that same live interner.

**Allocation generation**

The lifetime of one allocation, starting with a successful allocation or replacement. Reusing the same address does not extend the earlier generation.

**Generated spelling**:
A **spelling** synthesized during preprocessing — by token pasting (`##`), stringification (`#`), or a predefined numeric macro — rather than sliced from a source file. It remains valid for the entire preprocessing run and never aliases temporary scanner storage.
_Avoid_: synthetic text, pasted buffer

**Generated text**:
What all `#` and `##` of one preprocessing run take in memory: each **generated spelling** and the value of each string. It has a limit of its own, apart from the limit on one generated spelling.

**Hide set**:
The immutable set of macro names disabled on a **token occurrence** to prevent recursive self-expansion. Intersecting or extending it never mutates an earlier hide set.
_Avoid_: blue-paint list, recursion mask

**Argument expansion cache**:
The per-argument record of a function-like macro's pre-expanded tokens. It is published only after expansion completes without error; a failed expansion leaves it unpublished.
_Avoid_: partial cache, expansion slot

**Draft binding generator**:
The `safec23 bindgen` developer tool that translates a C header into unverified `__unsafe extern` draft declarations for human review. It sits outside the trusted computing base for compiled Safe C23 binaries.
_Avoid_: FFI compiler, trusted bindgen

## Calls

**Built-in**:
A function every program may call without declaring it, such as `sc_memcpy`. It is one row of the built-in table, which holds its name, types, safety contract and where its C23 definition is. A declaration of the same name in a program hides it.
_Avoid_: intrinsic, runtime function

**Order plan**:
What must be evaluated first in a call or a subscript, and what must be copied before a later part can change it. It is decided once, and both backends follow it.
_Avoid_: evaluation strategy, sequencing

**Lock step**:
What an expression does to a mutex, written beside the MIR statements by lowering: it needs the mutex held, takes it, releases it, or makes a reference to data that the mutex guards. Only the lock check reads it.
_Avoid_: lock statement, lock event

**Diagnostic code**:
The stable name of one kind of error or warning, such as `SC0401`. It is one row of the table in `src/common/diag_codes.c`, which holds its meaning, its default help and whether it is a memory safety error.
_Avoid_: error number
