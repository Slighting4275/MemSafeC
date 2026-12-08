#!/usr/bin/env python3
"""Check interprocedural escapes and run the same programs on every backend."""

from pathlib import Path
import os
import subprocess
import sys
import tempfile
import textwrap

from run_m12a_tests import verify_regressions
from run_m9c_tests import simd_configurations


COMMON = textwrap.dedent("""
    struct Pair { const int[_Slice] first; const int[_Slice] second; };
    struct Buffer { int data[4]; };
    static const int stable[4] = {1, 2, 3, 4};

    static const int[_Slice] identity(const int[_Slice] input) {
        return input[0..input.len];
    }

    static void store(const int[_Slice] *out, const int[_Slice] input) {
        *out = input;
    }
""")

FAIL = {
    "direct_return": ("SC0402", """
        const int[_Slice] escape(void) {
            int data[4] = {};
            «return identity(data[0..4]);»
        }
    """),
    "prototype_then_definition": ("SC0402", """
        const int[_Slice] later(const int[_Slice] input);
        const int[_Slice] escape(void) {
            int data[4] = {};
            «return later(data[0..4]);»
        }
        const int[_Slice] later(const int[_Slice] input) {
            return identity(input);
        }
    """),
    "pointer_return": ("SC0402", """
        static const int *pointer(const int *input) { return input; }
        const int *escape(void) {
            int data = 1;
            «return pointer(&data);»
        }
    """),
    "array_decay_return": ("SC0402", """
        static const int[_Slice] peek(const int input[4]) { return input[0..4]; }
        const int[_Slice] escape(void) {
            int data[4] = {};
            «return peek(data);»
        }
    """),
    "assign_call_result_to_outer": ("SC0405", """
        void escape(void) {
            const int[_Slice] result = stable[0..4];
            {
                int data[4] = {};
                «result = identity(data[0..4])»;
            }
        }
    """),
    "struct_return": ("SC0402", """
        static struct Pair package(const int[_Slice] first, const int[_Slice] second) {
            return (struct Pair){first, second};
        }
        struct Pair escape(void) {
            int data[4] = {};
            «return package(stable[0..4], data[0..4]);»
        }
    """),
    "returned_field": ("SC0402", """
        static struct Pair package(const int[_Slice] first, const int[_Slice] second) {
            return (struct Pair){first, second};
        }
        const int[_Slice] escape(void) {
            int data[4] = {};
            struct Pair pair = package(stable[0..4], data[0..4]);
            «return pair.second;»
        }
    """),
    "argument_field": ("SC0402", """
        static const int[_Slice] from_pair(struct Pair input) { return input.second; }
        const int[_Slice] escape(void) {
            int data[4] = {};
            struct Pair pair = {stable[0..4], data[0..4]};
            «return from_pair(pair);»
        }
    """),
    "pointee_field": ("SC0402", """
        static const int[_Slice] from_pair(const struct Pair *input) { return input->second; }
        const int[_Slice] escape(void) {
            int data[4] = {};
            struct Pair pair = {stable[0..4], data[0..4]};
            «return from_pair(&pair);»
        }
    """),
    "out_store_into_outer": ("SC0405", """
        void escape(void) {
            const int[_Slice] out = stable[0..4];
            {
                int data[4] = {};
                «store(&out, data[0..4])»;
            }
        }
    """),
    "out_store_into_callers_out": ("SC0405", """
        void escape(const int[_Slice] *out) {
            int data[4] = {};
            «store(out, data[0..4])»;
        }
    """),
    "transient_out_store": ("SC0405", """
        static void overwrite(const int[_Slice] *out, const int[_Slice] input) {
            *out = input;
            *out = stable[0..4];
        }
        void escape(void) {
            const int[_Slice] out = stable[0..4];
            {
                int data[4] = {};
                «overwrite(&out, data[0..4])»;
            }
        }
    """),
    "out_struct_store": ("SC0405", """
        static void write_pair(struct Pair *out, const int[_Slice] input) {
            *out = (struct Pair){stable[0..4], input};
        }
        void escape(struct Pair *out) {
            int data[4] = {};
            «write_pair(out, data[0..4])»;
        }
    """),
    "out_store_then_return": ("SC0402", """
        const int[_Slice] escape(void) {
            int data[4] = {};
            const int[_Slice] out = stable[0..4];
            store(&out, data[0..4]);
            «return out;»
        }
    """),
    "return_value_before_out_store": ("SC0402", """
        static const int[_Slice] replace(const int[_Slice] *out) {
            const int[_Slice] old = *out;
            *out = stable[0..4];
            return old;
        }
        const int[_Slice] escape(void) {
            int data[4] = {};
            const int[_Slice] previous = data[0..4];
            «return replace(&previous);»
        }
    """),
    "conditional_out_store_keeps_old_value": ("SC0402", """
        static void maybe_store(const int[_Slice] *out, bool choose) {
            if (choose) *out = stable[0..4];
        }
        const int[_Slice] escape(bool choose) {
            int data[4] = {};
            const int[_Slice] out = data[0..4];
            maybe_store(&out, choose);
            «return out;»
        }
    """),
    "transitive_returns": ("SC0402", """
        static const int[_Slice] two(const int[_Slice] x) { return identity(x); }
        static const int[_Slice] three(const int[_Slice] x) { return two(x); }
        const int[_Slice] escape(void) {
            int data[4] = {};
            «return three(data[0..4]);»
        }
    """),
    "transitive_out_store": ("SC0405", """
        static void relay(const int[_Slice] *out, const int[_Slice] input) {
            store(out, identity(input));
        }
        void escape(const int[_Slice] *out) {
            int data[4] = {};
            «relay(out, data[0..4])»;
        }
    """),
    "return_branch_join": ("SC0402", """
        static const int[_Slice] select(bool choose, const int[_Slice] a, const int[_Slice] b) {
            return choose ? a : b;
        }
        const int[_Slice] escape(bool choose) {
            int data[4] = {};
            «return select(choose, stable[0..4], data[0..4]);»
        }
    """),
    "mutually_recursive_base": ("SC0402", """
        static const int[_Slice] second(unsigned n, const int[_Slice] x);
        static const int[_Slice] first(unsigned n, const int[_Slice] x) {
            return n == 0 ? stable[0..4] : second(n - 1, x);
        }
        static const int[_Slice] second(unsigned n, const int[_Slice] x) {
            return n == 0 ? x : first(n - 1, x);
        }
        const int[_Slice] escape(unsigned n) {
            int data[4] = {};
            «return first(n, data[0..4]);»
        }
    """),
    "arena_reset_return_value": ("SC0406", """
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                const int[_Slice] result = identity(buffer->data[0..4]);
                arena reset A;
                return «result»[0];
            }
        }
    """),
    "arena_free_out_value": ("SC0406", """
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                const int[_Slice] result = stable[0..4];
                store(&result, buffer->data[0..4]);
                arena free A;
                return «result»[0];
            }
        }
    """),
    "arena_free_returned_field": ("SC0406", """
        static struct Pair package(const int[_Slice] value) {
            return (struct Pair){stable[0..4], value};
        }
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                struct Pair result = package(buffer->data[0..4]);
                arena free A;
                return «result.second»[0];
            }
        }
    """),
    "read_stale_field_through_call": ("SC0406", """
        static int read_second(const struct Pair *p) { return p->second[0]; }
        int use(void) {
            arena A {
                struct Buffer *buffer = arena_alloc(A, struct Buffer);
                struct Pair pair = {stable[0..4], buffer->data[0..4]};
                arena reset A;
                return «read_second(&pair)»;
            }
        }
    """),
    "opaque_prototype_may_return_input": ("SC0402", """
        [[sc::ffi_contract("reviewed: returned view can alias the input")]]
        extern const int[_Slice] opaque(const int[_Slice] input);
        const int[_Slice] escape(void) {
            int data[4] = {};
            «return opaque(data[0..4]);»
        }
    """),
    "opaque_prototype_may_write_input": ("SC0405", """
        [[sc::ffi_contract("reviewed: can write input to output")]]
        extern void opaque(const int[_Slice] *out, const int[_Slice] input);
        void escape(const int[_Slice] *out) {
            int data[4] = {};
            «opaque(out, data[0..4])»;
        }
    """),
    "slice_of_struct_out_store": ("SC0405", """
        static void put(struct Pair[_Slice] out, const int[_Slice] input) {
            out[0].second = input;
        }
        void escape(struct Pair[_Slice] out) {
            int data[4] = {};
            «put(out, data[0..4])»;
        }
    """),
    "multi_tu_return": ("SC0402", """
        struct Views { const int[_Slice] first; const int[_Slice] second; };
        struct Views combine(const int[_Slice] a, const int[_Slice] b);
        const int[_Slice] read_second(const struct Views *view);
        void deliver(struct Views *out, const int[_Slice] first, const int[_Slice] second, bool replace);
        void publish_static(void) {
            struct Views caller = {stable[0..4], stable[0..4]};
            deliver(&caller, stable[0..4], stable[0..4], true);
        }
        const int[_Slice] escape(void) {
            int data[4] = {};
            struct Views views = combine(stable[0..4], data[0..4]);
            «return read_second(&views);»
        }
    """),
}

PASS = {
    "opaque_static_result": """
        [[sc::ffi_contract("reviewed: returns a static address")]]
        extern const int *_Static opaque(const int *input);
        const int *keep(void) {
            int data = 1;
            return opaque(&data);
        }
    """,
    "opaque_noescape_input": """
        [[sc::ffi_contract("reviewed: does not return or retain the input")]]
        extern const int *opaque(const int *_Noescape input);
        const int *keep(void) {
            int data = 1;
            return opaque(&data);
        }
    """,
    "read_static_through_pointer_to_local": """
        static const int *read(const int **slot) { return *slot; }
        const int *keep(void) {
            const int *saved = &stable[0];
            return read(&saved);
        }
    """,
    "update_only_the_returned_field_address": """
        static const int[_Slice] *select_field(struct Pair *p) { return &p->second; }
        const int[_Slice] keep(void) {
            int short_lived[4] = {};
            struct Pair pair = {short_lived[0..4], short_lived[0..4]};
            store(select_field(&pair), stable[0..4]);
            return pair.second;
        }
    """,
}


def verify_runtime(compiler):
    expected = {
        "local": (['tests/m12c/local.sc'], b"recursive 43\nfield 23\narena 42\n"),
        "multi": (['tests/m12c/multi-main.sc', 'tests/m12c/multi-helper.sc'],
                  b"kept 34\nstored 8\nreturned 36\n"),
    }
    configs = simd_configurations()
    required = {"backend-a", "native-x64", "native-avx2", "native-a64", "native-win64", "filc"}
    if set(configs) != required:
        raise SystemExit(f"M12c requires all six configurations, missing {required - set(configs)}")
    env = {**os.environ, "SC_BACKEND_WERROR": "1"}
    with tempfile.TemporaryDirectory(prefix="m12c-runtime-", dir="build/tests") as tmp:
        for name, (target_flags, runner, _, _) in configs.items():
            for case, (files, stdout) in expected.items():
                image = Path(tmp) / f"{name}-{case}.exe"
                if name == "backend-a":
                    c_source = image.with_suffix(".c")
                    subprocess.run([compiler, "emit-c", "-o", c_source, *files], check=True, env=env, timeout=60)
                    subprocess.run(["gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror",
                                    "-Iinclude", "-Istdlib", "-o", image, c_source], check=True, env=env, timeout=60)
                elif name == "filc":
                    subprocess.run([compiler, "verify-filc", "-o", image, *files], check=True, env=env, timeout=60)
                else:
                    subprocess.run([compiler, "build", "--backend=native", *target_flags,
                                    "-o", image, *files], check=True, env=env, timeout=60)
                result = subprocess.run([*runner, image], capture_output=True, timeout=90, env=env)
                if (result.returncode, result.stdout, result.stderr) != (0, stdout, b""):
                    raise SystemExit(f"FAIL M12c {name} {case}: {result.returncode}, "
                                     f"stdout={result.stdout!r}, stderr={result.stderr!r}")
            print(f"PASS [M12c runtime] {name}: both outputs and exit status match")
    print(f"M12c runtime: {len(expected) * len(configs)}/{len(expected) * len(configs)} executions")


if __name__ == "__main__":
    compiler = sys.argv[1]
    verify_regressions(compiler, "M12c", {name: (code, COMMON + textwrap.dedent(case))
                                         for name, (code, case) in FAIL.items()},
                       {name: COMMON + textwrap.dedent(case) for name, case in PASS.items()},
                       {"multi_tu_return": ["tests/m12c/multi-helper.sc"]})
    verify_runtime(compiler)
