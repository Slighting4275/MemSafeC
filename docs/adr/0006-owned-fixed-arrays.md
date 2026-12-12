# Owned fixed arrays

**Status: accepted (2026-12-11).**

## Decision

An array of droppable elements can be an automatic local or a field of an aggregate with compiler-generated drop glue. A brace initializer initializes the whole array, including C zero-initialized omissions. If an omitted tagged element has an active tag-zero payload with a non-nullable pointer, `SC0214` rejects the omission. A custom destructor still owns the entire struct, and an owning array field in that struct is `SC0238`. A by-value element with only a handle destructor continues to need no cleanup.

Drop each dimension from the last index to the first. Struct fields keep reverse declaration order, and tagged unions drop their active variant. Backend A runs destructors and releases owned heap storage as in ADR 0001. Native runs destructors and elides a loop that would only free storage.

Fixed arrays retain C assignment and parameter rules. `SC0229` rejects whole-array and row assignment. An array parameter borrows the caller's storage. An enclosing struct moves or overwrites as a whole and uses ADR 0004's conditional drop flag when necessary.

`SC0306` rejects an indexed move out of a local owner, and `SC0307` rejects the same operation through a borrowed view. `_Take` accepts a live, modifiable `_Nullable _Owned` pointer slot, evaluates the checked address once, and leaves null without changing the enclosing owner's flag. Tagged payload restrictions still apply. For an owned element overwrite, evaluate the right-hand side first, verify the owner is live, compute the slot once, copy the old value, store the replacement, and drop the old value. A possibly uninitialized owner reports `SC0301`, and a moved owner reports `SC0302`.

| Disallowed form | Diagnostic |
| --- | --- |
| Static or global owning array, including an array held by a value field | `SC0207` |
| Automatic owning array with no initializer | `SC0301` |
| Non-brace owning array initializer or owning array compound literal | `SC0214` |
| Const by-value records that own an array or require drop as an array element | `SC0229` |
| Raw array return, or an owned pointer or slice directly owning fixed arrays of droppable elements | `SC0214` |
| Jump across an owning array declaration in a scope that survives the jump | `SC0221` |

The built-in inventory stays frozen. `SC0239` is retired when both backends lower fixed-array drops, and its code is reserved.

## Deferred

- Per-element initialization tracking and moves of array rows would require separate ownership state.
- Ownership tracking for unnamed temporaries remains part of the ADR 0001 follow-up for temporaries.
- A same-scope `goto` can bypass an existing non-array struct's drop-flag initializer. This delivery rejects jumps across owning array declarations and leaves the general struct case open.
