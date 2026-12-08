#!/usr/bin/env python3
"""Test struct provenance, arena generation invalidation, and fresh reuse."""

from pathlib import Path
import os
import subprocess
import sys
import tempfile
import textwrap

from run_m12a_tests import verify_regressions


DECLARATIONS = """
    struct Pair { const int[_Slice] view; const int *ptr; };
    struct Nested { struct Pair pair; };
    struct Buffer { int data[4]; };
    static const int permanent[4] = {1, 2, 3, 4};
"""

FAIL = {
    "return_initialized_struct": ("SC0402", """
        struct Pair escape(void) {
            int data[4] = {};
            struct Pair result = {.view = data[0..4], .ptr = &permanent[0]};
            «return result;»
        }
    """),
    "return_compound_literal": ("SC0402", """
        struct Pair escape(void) {
            int value = 4;
            «return (struct Pair){permanent[0..4], &value};»
        }
    """),
    "return_nested_copy": ("SC0402", """
        struct Nested escape(void) {
            int value = 4;
            struct Nested first = {{permanent[0..4], &value}};
            struct Nested copy = first;
            «return copy;»
        }
    """),
    "nested_struct_assignment": ("SC0405", """
        void escape(void) {
            struct Nested outer = {{permanent[0..4], &permanent[0]}};
            {
                int data[4] = {};
                struct Nested local = {{data[0..4], &permanent[0]}};
                «outer = local»;
            }
        }
    """),
    "write_nested_field": ("SC0405", """
        void escape(void) {
            struct Nested outer = {{permanent[0..4], &permanent[0]}};
            {
                int value = 1;
                «outer.pair.ptr = &value»;
            }
        }
    """),
    "write_aggregate_out": ("SC0405", """
        void escape(struct Nested *out) {
            int data[4] = {};
            struct Nested local = {{data[0..4], &permanent[0]}};
            «*out = local»;
        }
    """),
    "write_projected_out": ("SC0405", """
        void escape(struct Nested *out) {
            int data[4] = {};
            «out->pair.view = data[0..4]»;
        }
    """),
    "return_through_projected_local_alias": ("SC0402", """
        struct Nested escape(void) {
            int value = 1;
            struct Nested outer = {{permanent[0..4], &permanent[0]}};
            struct Nested *alias = &outer;
            const int **slot = &alias->pair.ptr;
            *slot = &value;
            «return outer;»
        }
    """),
    "return_arena_in_struct": ("SC0403", """
        struct Pair escape(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                struct Pair result = {buffer->data[0..4], &permanent[0]};
                «return result;»
            }
        }
    """),
    "reset_pointer": ("SC0406", """
        int use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                arena reset A;
                return *«old»;
            }
        }
    """),
    "reset_pointer_alias": ("SC0406", """
        int use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                const int *alias = old;
                arena reset A;
                old = arena_alloc(A, int);
                return *«alias»;
            }
        }
    """),
    "reset_slice": ("SC0406", """
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                int[_Slice] old = buffer->data[0..4];
                arena reset A;
                return «old»[0];
            }
        }
    """),
    "reset_nested_field": ("SC0406", """
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                struct Nested local = {{buffer->data[0..4], &permanent[0]}};
                arena reset A;
                return «local.pair.view»[0];
            }
        }
    """),
    "reset_field_in_another_arena": ("SC0406", """
        int use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                arena B {
                    struct Nested *local = arena_alloc(B, struct Nested);
                    local->pair.ptr = old;
                    arena reset A;
                    return *«local->pair.ptr»;
                }
            }
        }
    """),
    "free_pointer": ("SC0406", """
        int use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                arena free A;
                return *«old»;
            }
        }
    """),
    "write_through_freed_pointer": ("SC0406", """
        void use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                arena free A;
                *«old» = 5;
            }
        }
    """),
    "free_slice_alias": ("SC0406", """
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                const int[_Slice] original = buffer->data[0..4];
                const int[_Slice] alias = original[1..3];
                arena free A;
                return «alias»[0];
            }
        }
    """),
    "free_nested_field": ("SC0406", """
        int use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                struct Nested local = {{permanent[0..4], old}};
                arena free A;
                return *«local.pair.ptr»;
            }
        }
    """),
    "reset_then_copy_invalid_field": ("SC0406", """
        void use(void) {
            arena A {
                int *old = arena_alloc(A, int);
                struct Nested local = {{permanent[0..4], old}};
                arena reset A;
                struct Nested destination = «local»;
            }
        }
    """),
    "conditional_reset": ("SC0406", """
        int use(bool condition) {
            arena A {
                int *old = arena_alloc(A, int);
                if (condition) arena reset A;
                return *«old»;
            }
        }
    """),
    "conditional_free": ("SC0406", """
        int use(bool condition) {
            arena A {
                int *old = arena_alloc(A, int);
                if (condition) arena free A;
                return *«old»;
            }
        }
    """),
    "reset_on_loop_back_edge": ("SC0406", """
        int use(unsigned count) {
            int total = 0;
            arena A {
                int *old = arena_alloc(A, int);
                while (count > 0) {
                    total += *«old»;
                    arena reset A;
                    count -= 1;
                }
            }
            return total;
        }
    """),
    "allocate_on_maybe_closed_arena": ("SC0407", """
        void use(bool condition) {
            arena A {
                if (condition) arena free A;
                int *fresh = «arena_alloc(A, int)»;
            }
        }
    """),
    "reset_closed_arena": ("SC0407", """
        void use(void) {
            arena A {
                arena free A;
                «arena reset A;»
            }
        }
    """),
    "free_closed_arena": ("SC0407", """
        void use(void) {
            arena A {
                arena free A;
                «arena free A;»
            }
        }
    """),
}

PASS = {
    "static_struct_copy": """
        struct Nested keep(void) {
            struct Nested first = {{permanent[0..4], &permanent[0]}};
            struct Nested second = first;
            return second;
        }
    """,
    "parameter_slice_struct": """
        struct Pair keep(const int[_Slice] input) {
            return (struct Pair){.ptr = &permanent[0], .view = input[0..1]};
        }
    """,
    "extract_only_long_lived_field": """
        const int[_Slice] keep(const int[_Slice] input) {
            int value = 42;
            struct Nested local = {{input, &value}};
            struct Nested copy = local;
            return copy.pair.view;
        }
    """,
    "select_compound_literal_field": """
        const int[_Slice] keep(void) {
            int value = 42;
            return ((struct Pair){permanent[0..4], &value}).view;
        }
    """,
    "replace_only_short_lived_field": """
        struct Nested keep(void) {
            int value = 1;
            struct Nested local = {{permanent[0..4], &value}};
            local.pair.ptr = &permanent[0];
            return local;
        }
    """,
    "write_static_aggregate_to_out": """
        void keep(struct Nested *out) {
            struct Nested local = {{permanent[0..4], &permanent[0]}};
            *out = local;
        }
    """,
    "fresh_after_reset": """
        int keep(void) {
            arena A {
                int *old = arena_alloc(A, int);
                *old = 14;
                arena reset A;
                int *fresh = arena_alloc(A, int);
                return *fresh;
            }
        }
    """,
    "replace_stale_slice": """
        int keep(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                int[_Slice] view = buffer->data[0..4];
                arena reset A;
                buffer = arena_alloc(A, struct Buffer);
                view = buffer->data[0..4];
                return view[0];
            }
        }
    """,
    "replace_stale_nested_field": """
        int keep(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                struct Nested local = {{buffer->data[0..4], &permanent[0]}};
                arena reset A;
                buffer = arena_alloc(A, struct Buffer);
                local.pair.view = buffer->data[0..4];
                return local.pair.view[0];
            }
        }
    """,
    "replace_field_in_another_arena": """
        int keep(void) {
            arena A {
                int *old = arena_alloc(A, int);
                arena B {
                    struct Nested *local = arena_alloc(B, struct Nested);
                    local->pair.ptr = old;
                    arena reset A;
                    local->pair.ptr = arena_alloc(A, int);
                    return *local->pair.ptr;
                }
            }
        }
    """,
    "replace_stale_pointer_through_local_alias": """
        int keep(void) {
            arena A {
                int *old = arena_alloc(A, int);
                struct Nested local = {{permanent[0..4], old}};
                const int **slot = &local.pair.ptr;
                arena reset A;
                *slot = arena_alloc(A, int);
                return *local.pair.ptr;
            }
        }
    """,
    "extract_static_field_after_free": """
        int keep(void) {
            arena A {
                int *old = arena_alloc(A, int);
                struct Nested local = {{permanent[0..4], old}};
                arena free A;
                return local.pair.view[0];
            }
        }
    """,
    "refresh_on_reset_branch": """
        int keep(bool condition) {
            arena A {
                int *pointer = arena_alloc(A, int);
                if (condition) {
                    arena reset A;
                    pointer = arena_alloc(A, int);
                }
                return *pointer;
            }
        }
    """,
    "reset_loop_reallocate": """
        int keep(unsigned count) {
            int sum = 0;
            arena A {
                int *pointer = arena_alloc(A, int);
                while (count > 0) {
                    sum += *pointer;
                    arena reset A;
                    pointer = arena_alloc(A, int);
                    count -= 1;
                }
            }
            return sum;
        }
    """,
    "shadowed_binding": """
        int keep(void) {
            arena A {
                int *outer = arena_alloc(A, int);
                arena A { arena reset A; }
                return *outer;
            }
        }
    """,
    "unrelated_arena_survives_free": """
        int keep(void) {
            arena A {
                arena B {
                    int *live = arena_alloc(B, int);
                    arena free A;
                    return *live;
                }
            }
        }
    """,
    "lexical_arena_reenters_loop": """
        int keep(unsigned count) {
            while (count > 0) {
                arena A {
                    int *fresh = arena_alloc(A, int);
                    *fresh = 1;
                    arena free A;
                }
                count -= 1;
            }
            return 0;
        }
    """,
}

REUSE = """
    struct Buffer { int data[4]; };
    struct View { const int[_Slice] values; };
    struct Holder { struct View inner; };

    int main(void) {
        int result = 1;
        arena A {
            struct Buffer *buffer = arena_alloc(A, struct Buffer);
            buffer->data[0] = 55;
            struct Holder holder = {{buffer->data[0..4]}};
            arena reset A;
            buffer = arena_alloc(A, struct Buffer);
            if (buffer->data[0] != 0) return 2;
            buffer->data[0] = 42;
            holder.inner.values = buffer->data[0..4];
            result = holder.inner.values[0] - 42;
            arena free A;
        }
        return result;
    }
"""


def verify_runtime(compiler):
    with tempfile.TemporaryDirectory(prefix="m12b-runtime-", dir="build/tests") as tmp:
        fixture = Path(tmp) / "arena_reuse.sc"
        fixture.write_text(textwrap.dedent(REUSE), encoding="utf-8")
        configurations = (
            ("Backend A", ["build"], []),
            ("native SSE2", ["build", "--backend=native", "--cpu-features=sse2"], []),
            ("QEMU AArch64", ["build", "--backend=native", "--target=aarch64-linux-gnu",
                              "--static-syscall"], ["qemu-aarch64"]),
            ("Wine Win64", ["build", "--backend=native", "--target=x86_64-windows-msvc"], ["wine"]),
            ("Fil-C", ["verify-filc"], []),
        )
        for i, (name, flags, runner) in enumerate(configurations):
            image = Path(tmp) / f"reuse-{i}.exe"
            env = {**os.environ, "SC_BACKEND_WERROR": "1", "WINEDEBUG": "-all"}
            subprocess.run([compiler, *flags, "-o", image, fixture], env=env, check=True, timeout=60)
            subprocess.run([*runner, image], env=env, check=True, timeout=60)
            print(f"PASS [M12b arena reuse] {name}")


if __name__ == "__main__":
    compiler = sys.argv[1]
    prefix = textwrap.dedent(DECLARATIONS)
    verify_regressions(compiler, "M12b", {name: (code, prefix + textwrap.dedent(case))
                                        for name, (code, case) in FAIL.items()},
                       {name: prefix + textwrap.dedent(case) for name, case in PASS.items()})
    verify_runtime(compiler)
