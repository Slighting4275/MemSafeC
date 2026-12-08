#!/usr/bin/env python3
"""Check lexical escape diagnostics and their primary source spans."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile
import textwrap


# Each negative case marks the complete source span expected in the diagnostic.
FAIL = {
    "return_slice": ("SC0402", """
        const int[_Slice] escape(void) {
            const int data[2] = {1, 2};
            «return data[0..2];»
        }
    """),
    "return_pointer": ("SC0402", """
        const int *escape(void) {
            const int value = 1;
            «return &value;»
        }
    """),
    "return_parameter_address": ("SC0402", """
        const int *escape(int value) {
            «return &value;»
        }
    """),
    "return_nested_subslice": ("SC0402", """
        const int[_Slice] escape(void) {
            const int data[3] = {1, 2, 3};
            const int[_Slice] first = data[0..3];
            const int[_Slice] second = first[1..3];
            «return second[0..1];»
        }
    """),
    "return_ternary_slice": ("SC0402", """
        const int[_Slice] escape(bool choose, const int[_Slice] input) {
            const int data[2] = {1, 2};
            «return (choose ? data[0..2] : input)[0..1];»
        }
    """),
    "return_ternary_pointer": ("SC0402", """
        const int *escape(bool choose, const int *input) {
            const int value = 1;
            «return choose ? input : &value;»
        }
    """),
    "return_ternary_array_slice": ("SC0402", """
        static const int values[2] = {1, 2};
        const int[_Slice] escape(bool choose) {
            const int local[2] = {3, 4};
            «return (choose ? values : local)[0..1];»
        }
    """),
    "if_else_join": ("SC0402", """
        const int *escape(bool choose, const int *input) {
            const int value = 1;
            const int *result = input;
            if (choose) {
                result = &value;
            } else {
                result = input;
            }
            «return result;»
        }
    """),
    "loop_back_edge": ("SC0402", """
        const int *escape(unsigned count, const int *input) {
            const int value = 1;
            const int *previous = input;
            const int *current = input;
            while (count > 0) {
                previous = current;
                current = &value;
                count -= 1;
            }
            «return previous;»
        }
    """),
    "short_circuit_join": ("SC0402", """
        const int *escape(bool choose, const int *input) {
            const int value = 1;
            const int *result = &value;
            (void)(choose && (result = input) != nullptr);
            «return result;»
        }
    """),
    "defer_after_return_value": ("SC0402", """
        const int *escape(const int *input) {
            const int value = 1;
            const int *result = &value;
            defer { result = input; }
            «return result;»
        }
    """),
    "deferred_store": ("SC0405", """
        static const int global = 1;
        void escape(const int **out) {
            const int value = 2;
            const int *result = &global;
            defer { «*out = result»; }
            result = &value;
        }
    """),
    "block_store": ("SC0405", """
        void escape(const int[_Slice] input) {
            const int[_Slice] outer = input;
            {
                const int data[2] = {1, 2};
                «outer = data[0..2]»;
            }
            outer = input;
        }
    """),
    "loop_body_store": ("SC0405", """
        void escape(unsigned count, const int *input) {
            const int *outer = input;
            while (count > 0) {
                const int value = 1;
                «outer = &value»;
                count -= 1;
            }
        }
    """),
    "switch_scope_store": ("SC0405", """
        void escape(int choose, const int *input) {
            const int *outer = input;
            switch (choose) {
                case 0:
                    const int value = 1;
                    «outer = &value»;
                    break;
                default:
                    break;
            }
        }
    """),
    "pointer_out_parameter": ("SC0405", """
        void escape(const int **out) {
            const int value = 1;
            «*out = &value»;
        }
    """),
    "unrelated_parameter_store": ("SC0405", """
        void escape(const int **out, const int *input) {
            «*out = input»;
        }
    """),
    "slice_out_parameter": ("SC0405", """
        void escape(int[_Slice] *out) {
            int data[2] = {1, 2};
            «*out = data[0..2]»;
        }
    """),
    "joined_out_parameter": ("SC0405", """
        void escape(bool choose, const int **out, const int *input) {
            const int value = 1;
            const int *local = input;
            const int **slot = choose ? out : &local;
            «*slot = &value»;
        }
    """),
    "outer_variable_through_alias": ("SC0405", """
        void escape(const int *input) {
            const int *outer = input;
            const int **slot = &outer;
            {
                const int value = 1;
                «*slot = &value»;
            }
        }
    """),
    "return_slice_element_address": ("SC0402", """
        const int *escape(void) {
            const int data[2] = {1, 2};
            const int[_Slice] view = data[0..2];
            «return &view[1];»
        }
    """),
    "arena_out_parameter": ("SC0403", """
        void escape(int **out) {
            arena A {
                int *value = arena_alloc(A, int);
                «*out = value»;
            }
        }
    """),
    "arena_return": ("SC0403", """
        int *escape(void) {
            arena A {
                int *value = arena_alloc(A, int);
                «return value;»
            }
        }
    """),
}

PASS = {
    "static_slice": """
        static const int data[2] = {1, 2};
        const int[_Slice] keep(void) {
            return data[0..2];
        }
    """,
    "local_static_slice": """
        const int[_Slice] keep(void) {
            static const int data[2] = {1, 2};
            return data[0..2];
        }
    """,
    "parameter_slice": """
        const int[_Slice] keep(const int[_Slice] input) {
            const int[_Slice] view = input[0..input.len];
            return view[0..view.len];
        }
    """,
    "parameter_pointer": """
        const int *keep(const int *input) {
            return &*input;
        }
    """,
    "array_parameter": """
        const int[_Slice] keep(const int input[2]) {
            return input[0..2];
        }
    """,
    "unreachable_return_arm": """
        const int *keep(const int *input) {
            const int value = 1;
            return true ? input : &value;
        }
    """,
    "overwrite": """
        const int *keep(const int *input) {
            const int value = 1;
            const int *result = &value;
            {
                result = input;
            }
            return result;
        }
    """,
    "overwrite_both_branches": """
        const int *keep(bool choose, const int *first, const int *second) {
            const int value = 1;
            const int *result = &value;
            if (choose) {
                result = first;
            } else {
                result = second;
            }
            return result;
        }
    """,
    "overwrite_after_loop": """
        const int *keep(unsigned count, const int *input) {
            const int value = 1;
            const int *result = input;
            while (count > 0) {
                result = &value;
                count -= 1;
            }
            result = input;
            return result;
        }
    """,
    "overwrite_at_inner_scope_exit": """
        const int *keep(const int *input) {
            const int value = 1;
            const int *result = &value;
            {
                defer { result = input; }
            }
            return result;
        }
    """,
    "overwrite_through_local_alias": """
        const int *keep(const int *input) {
            const int value = 1;
            const int *result = &value;
            const int **slot = &result;
            *slot = input;
            return *slot;
        }
    """,
    "static_through_out_parameter": """
        static const int data[2] = {1, 2};
        void keep(const int **out) {
            *out = &data[0];
        }
    """,
    "matching_lifetime_out_parameter": """
        void keep(const int *'a *out, const int *'a input) {
            *out = input;
        }
    """,
    "pass_local_slice_downward": """
        static int read_first(const int[_Slice] view) {
            return view[0];
        }
        int keep(void) {
            const int data[2] = {1, 2};
            const int[_Slice] view = data[0..2];
            return read_first(view[0..1]);
        }
    """,
    "nested_arena": """
        void keep(void) {
            arena Outer {
                int *first = arena_alloc(Outer, int);
                arena Inner {
                    int *slot = first;
                    *slot = 7;
                }
            }
        }
    """,
    "enclosing_local_through_arena_slot": """
        void keep(void) {
            const int value = 7;
            arena A {
                const int **slot = arena_alloc(A, const int *);
                *slot = &value;
            }
        }
    """,
}


def check(compiler, path, source, other_sources=()):
    path.write_text(source, encoding="utf-8")
    return subprocess.run([compiler, "check", path, *other_sources], capture_output=True, text=True, timeout=20)


def verify_regressions(compiler, milestone, rejected, accepted, other_sources=None):
    output_dir = Path("build/tests")
    output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=f"{milestone.lower()}-", dir=output_dir) as tmp:
        for name, (code, fixture) in rejected.items():
            before, rest = textwrap.dedent(fixture).lstrip("\n").split("«")
            marked, after = rest.split("»")
            line = before.count("\n") + 1
            column = len(before.rsplit("\n", 1)[-1]) + 1
            path = Path(tmp) / f"{name}.sc"
            inputs = other_sources.get(name, ()) if other_sources is not None else ()
            result = check(compiler, path, before + marked + after, inputs)
            diagnostic = re.search(
                r"^error\[(SC\d{4})\]:[^\n]+\n  --> (.+):(\d+):(\d+)\n"
                r"   \|\n *\d+ \| [^\n]*\n   \| +([\^]+)$",
                result.stderr, re.MULTILINE,
            )
            expected = (code, str(path), str(line), str(column), "^" * len(marked))
            errors = re.findall(r"^error\[(SC\d{4})\]", result.stderr, re.MULTILINE)
            if (result.returncode != 1 or diagnostic is None or diagnostic.groups() != expected
                    or errors != [code]):
                raise SystemExit(f"FAIL {name}: expected {expected}, exit {result.returncode}\n{result.stderr}")
        for name, fixture in accepted.items():
            result = check(compiler, Path(tmp) / f"{name}.sc", textwrap.dedent(fixture))
            if result.returncode != 0 or result.stderr:
                raise SystemExit(f"FAIL {name}: exit {result.returncode}\n{result.stderr}")
    print(f"{milestone}: {len(rejected)}/{len(rejected)} compile-fail cases "
          f"and {len(accepted)}/{len(accepted)} compile-pass cases")


if __name__ == "__main__":
    verify_regressions(sys.argv[1], "M12a", FAIL, PASS)
