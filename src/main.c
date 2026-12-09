#define _POSIX_C_SOURCE 200809L

#include "backend/enc.h"
#include "backend/dwarf.h"
#include "backend/lir.h"
#include "check/check.h"
#include "codegen/emit_c23.h"
#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "common/target.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"
#include "mir/lower.h"
#include "sema/layout.h"
#include "sema/typeck.h"
#include "tools/bindgen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * M5c: locate the runtime headers (include/safec23.h, stdlib/) independently of
 * the current directory: $SAFEC23_HOME, else the directory holding the compiler
 * binary or its parent (build tree: <root>/build/safec23), else ./ as before.
 */
static bool sc_dir_has_runtime(const char *root) {
    char probe[4096];
    struct stat st;
    snprintf(probe, sizeof probe, "%s/include/safec23.h", root);
    return stat(probe, &st) == 0;
}

static void sc_find_runtime_root(char *out, size_t n) {
    const char *env = getenv("SAFEC23_HOME");
    if (env != nullptr && env[0] != '\0' && sc_dir_has_runtime(env)) {
        snprintf(out, n, "%s", env);
        return;
    }
    char exe[4096] = {};
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (len > 0) {
        exe[len] = '\0';
        for (int up = 0; up < 3; ++up) {
            char *slash = strrchr(exe, '/');
            if (slash == nullptr) break;
            *slash = '\0';
            if (exe[0] != '\0' && sc_dir_has_runtime(exe)) {
                snprintf(out, n, "%s", exe);
                return;
            }
            char share[4096];
            snprintf(share, sizeof share, "%s/share/safec23", exe);
            if (sc_dir_has_runtime(share)) {
                snprintf(out, n, "%s", share);
                return;
            }
        }
    }
    snprintf(out, n, ".");
}

/* M5c: run a program with an argv vector (no shell), returning its exit status. */
static int sc_run_argv(char *const argv[]) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "error[SC0801]: cannot execute '%s'\n", argv[0]);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

static constexpr char SC_VERSION[] = "17.0.0";

typedef enum ScCommand : uint8_t {
    SC_CMD_NONE = 0,
    SC_CMD_CHECK,
    SC_CMD_BUILD,
    SC_CMD_EMIT_C,
    SC_CMD_EMIT_LL,
    SC_CMD_BINDGEN,
    SC_CMD_VERIFY_FILC,
} ScCommand;

static void sc_print_usage(FILE *out) {
    fprintf(out,
            "safec23 %s — Memory-Safe C23 Compiler (built with Fil-C)\n"
            "\n"
            "Usage:\n"
            "  safec23 <command> [options] <input-file>\n"
            "\n"
            "Commands:\n"
            "  check        Type-check, move-check, Polonius borrow-check, and flow-check\n"
            "  build        Compile Safe C23 to a native executable\n"
            "  emit-c       Emit lowered optimizing C23 source\n"
            "  emit-ll      Emit direct LLVM IR (.ll) [M4]\n"
            "  bindgen      Generate draft FFI contracts from a C23 header [M3]\n"
            "  verify-filc  Emit C23 and compile/verify through filcc\n"
            "\n"
            "Options:\n"
            "  -o <path>            Output file path\n"
            "  -I <dir>             Add header include directory\n"
            "  --target=<triple>    Target ABI (%s)\n"
            "  --backend=<mode>     Backend: filcc (default), cc, or native (from-scratch cross-compiler)\n"
            "  --cpu-features=<isa> Native x86-64 only: sse2 (default) or avx2 (requires AVX2 at runtime)\n"
            "  --fp-reassociate    Permit reassociated FP sums and dot products (native build only)\n"
            "  --static-syscall     Emit minimal static Linux syscall CRT (for native ELF64)\n"
            "  --link-obj=<file>    Link a freestanding PIE object (native: ELF64/COFF .o; cc/filcc: .o or .c)\n"
            "  --trap-overflow      Trap on signed integer overflow\n"
            "  -g                   Build with debug info (native Linux ELF64, macOS, or C backend)\n"
            "  --recursion-limit=N  Limit compiler nesting (1-%u, default %u)\n"
            "  --dump-layouts       Print computed struct layouts (bit offsets for bitfields)\n"
            "  --Werror             Treat warnings as errors\n"
            "  -h, --help           Show this help message\n"
            "  -V, --version        Print compiler version\n",
            SC_VERSION, sc_target_list_help(), SC_MAX_RECURSION_LIMIT, SC_DEFAULT_RECURSION_LIMIT);
}

static ScCommand sc_parse_command(const char *arg) {
    if (strcmp(arg, "check") == 0)       return SC_CMD_CHECK;
    if (strcmp(arg, "build") == 0)       return SC_CMD_BUILD;
    if (strcmp(arg, "emit-c") == 0)      return SC_CMD_EMIT_C;
    if (strcmp(arg, "emit-ll") == 0)     return SC_CMD_EMIT_LL;
    if (strcmp(arg, "bindgen") == 0)     return SC_CMD_BINDGEN;
    if (strcmp(arg, "verify-filc") == 0) return SC_CMD_VERIFY_FILC;
    return SC_CMD_NONE;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        sc_print_usage(stderr);
        return 2;
    }

    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        sc_print_usage(stdout);
        return 0;
    }
    if (strcmp(argv[1], "-V") == 0 || strcmp(argv[1], "--version") == 0) {
        printf("safec23 %s (C%ld", SC_VERSION, (long)__STDC_VERSION__);
#ifdef __FILC__
        fputs(", host=filcc", stdout);
#endif
        fputs(")\n", stdout);
        return 0;
    }

    ScCommand cmd = sc_parse_command(argv[1]);
    if (cmd == SC_CMD_NONE) {
        fprintf(stderr, "error[SC0001]: unknown command '%s'\n", argv[1]);
        sc_print_usage(stderr);
        return 2;
    }

    const char *input_paths[64] = {};
    size_t input_count = 0;
    const char *output_path = nullptr;
    const char *backend = "filcc";
    const char *cpu_features = nullptr;
    ScTargetInfo target = sc_target_default();
    const char *inc_dirs[32] = {};
    size_t inc_count = 0;
    bool trap_overflow = false;
    bool fp_reassociate = false;
    bool debug_info = false;
    bool werror = false;
    bool dump_layouts = false;
    uint32_t recursion_limit = SC_DEFAULT_RECURSION_LIMIT;
    const char *link_objs[16] = {};
    size_t link_obj_count = 0;

    for (int i = 2; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "-o") == 0 && i + 1 < argc) {
            output_path = argv[++i];
        } else if (strcmp(arg, "-I") == 0 && i + 1 < argc && inc_count < 32) {
            inc_dirs[inc_count++] = argv[++i];
        } else if (strncmp(arg, "--target=", 9) == 0) {
            if (!sc_target_parse(arg + 9, &target)) {
                fprintf(stderr, "error[SC0007]: unsupported target triple '%s' (supported: %s)\n",
                        arg + 9, sc_target_list_help());
                return 2;
            }
        } else if (strncmp(arg, "--backend=", 10) == 0) {
            backend = arg + 10;
        } else if (strncmp(arg, "--cpu-features=", sizeof "--cpu-features=" - 1) == 0) {
            if (cpu_features != nullptr) {
                fputs("error[SC0012]: --cpu-features can only be specified once\n", stderr);
                return 2;
            }
            cpu_features = arg + sizeof "--cpu-features=" - 1;
            if (strcmp(cpu_features, "sse2") != 0 && strcmp(cpu_features, "avx2") != 0) {
                fprintf(stderr, "error[SC0012]: unsupported CPU feature set '%s' (expected sse2 or avx2)\n", cpu_features);
                return 2;
            }
        } else if (strcmp(arg, "--cpu-features") == 0) {
            fputs("error[SC0012]: use --cpu-features=sse2 or --cpu-features=avx2\n", stderr);
            return 2;
        } else if (strcmp(arg, "--fp-reassociate") == 0) {
            if (fp_reassociate) {
                fputs("error[SC0014]: --fp-reassociate can only be specified once\n", stderr);
                return 2;
            }
            fp_reassociate = true;
        } else if (strncmp(arg, "--fp-reassociate=", sizeof "--fp-reassociate=" - 1) == 0) {
            fputs("error[SC0014]: --fp-reassociate does not take a value\n", stderr);
            return 2;
        } else if (strcmp(arg, "--static-syscall") == 0) {
            /* Default for native Linux ELF64 */
        } else if (strncmp(arg, "--link-obj=", 11) == 0) {
            if (link_obj_count >= 16) {
                fprintf(stderr, "error[SC0008]: too many --link-obj inputs (max 16)\n");
                return 2;
            }
            link_objs[link_obj_count++] = arg + 11;
        } else if (strcmp(arg, "-g") == 0) {
            debug_info = true;
        } else if (strcmp(arg, "--trap-overflow") == 0) {
            trap_overflow = true;
        } else if (strcmp(arg, "--dump-layouts") == 0) {
            dump_layouts = true;
        } else if (strncmp(arg, "--recursion-limit=", sizeof "--recursion-limit=" - 1) == 0) {
            const char *value = arg + sizeof "--recursion-limit=" - 1;
            char *end = nullptr;
            unsigned long limit = strtoul(value, &end, 10);
            if (value[0] < '0' || value[0] > '9' || *end != '\0' ||
                limit == 0 || limit > SC_MAX_RECURSION_LIMIT) {
                fprintf(stderr, "error[SC0002]: --recursion-limit must be an integer from 1 to %u\n",
                        SC_MAX_RECURSION_LIMIT);
                return 2;
            }
            recursion_limit = (uint32_t)limit;
        } else if (strcmp(arg, "--Werror") == 0) {
            werror = true;
        } else if (arg[0] == '-') {
            fprintf(stderr, "error[SC0002]: unknown option '%s'\n", arg);
            return 2;
        } else if (input_count < 64) {
            input_paths[input_count++] = arg;
        } else {
            fprintf(stderr, "error[SC0003]: too many input files (max 64)\n");
            return 2;
        }
    }

    if (cpu_features != nullptr) {
        if (cmd != SC_CMD_BUILD || strcmp(backend, "native") != 0 || target.arch != SC_ARCH_X86_64) {
            fputs("error[SC0012]: --cpu-features requires build --backend=native and an x86-64 target\n", stderr);
            return 2;
        }
        target.x86_avx2 = strcmp(cpu_features, "avx2") == 0;
    }

    if (debug_info && (cmd != SC_CMD_BUILD ||
        (strcmp(backend, "native") == 0 && target.obj_fmt == SC_OBJ_PE32PLUS))) {
        fputs("error[SC0013]: -g requires build with the C backend or native Linux ELF64 or macOS\n", stderr);
        return 2;
    }

    if (fp_reassociate && (cmd != SC_CMD_BUILD || strcmp(backend, "native") != 0)) {
        fputs("error[SC0014]: --fp-reassociate requires build --backend=native\n", stderr);
        return 2;
    }

    if (input_count == 0) {
        fprintf(stderr, "error[SC0004]: missing input file for '%s'\n", argv[1]);
        return 2;
    }

    if (cmd == SC_CMD_EMIT_LL) {
        fprintf(stderr, "error[SC0010]: '%s' has been superseded by native M4 backend\n", argv[1]);
        return 1;
    }

    if (cmd == SC_CMD_BINDGEN) {
        FILE *out = stdout;
        if (output_path != nullptr) {
            out = fopen(output_path, "wb");
            if (out == nullptr) {
                fprintf(stderr, "error[SC0006]: failed to open output file '%s'\n", output_path);
                return 1;
            }
        }
        bool ok = sc_run_bindgen(input_paths[0], out);
        if (output_path != nullptr) fclose(out);
        return ok ? 0 : 1;
    }

    ScArena arena = {};
    sc_arena_init(&arena, 64 * 1024);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 256);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, stderr);
    diag.warnings_as_errors = werror;
    diag.recursion_limit = recursion_limit;

    int rc = 1;
    ScTokenVec tokens = {};
    sc_tokvec_init(&tokens);
    ScSemaContext sema = {};
    ScMirProgram mir = {};

    /* Parse all input translation units and merge into one whole-program TU (Q19) */
    ScPpOptions pp_opts = { .include_dirs = inc_dirs, .include_dir_count = inc_count };
    ScDecl **all_decls = nullptr;
    size_t all_decl_count = 0;
    size_t all_decl_cap = 0;

    for (size_t fi = 0; fi < input_count; ++fi) {
        ScFileId fid = sc_srcmgr_load_file(&srcmgr, input_paths[fi]);
        if (fid == SC_FILE_NONE) {
            sc_diag_error(&diag, "SC0005", sc_span_make(SC_FILE_NONE, 0, 0),
                          "failed to open input source file");
            free(all_decls);
            goto cleanup;
        }
        tokens.len = 0;
        if (!sc_preprocess_file(&arena, &srcmgr, &intern, &diag, fid, &pp_opts, &tokens)) {
            free(all_decls);
            goto cleanup;
        }
        ScTranslationUnit sub_tu = {};
        if (!sc_parse(&arena, &intern, &diag, &tokens, &sub_tu)) {
            free(all_decls);
            goto cleanup;
        }
        for (size_t di = 0; di < sub_tu.decl_count; ++di) {
            if (all_decl_count >= all_decl_cap) {
                all_decl_cap = all_decl_cap == 0 ? 32 : all_decl_cap * 2;
                ScDecl **nd = realloc(all_decls, all_decl_cap * sizeof(ScDecl *));
                if (nd == nullptr) abort();
                all_decls = nd;
            }
            all_decls[all_decl_count++] = sub_tu.decls[di];
        }
    }

    ScTranslationUnit tu = {
        .decl_count = all_decl_count,
        .decls = all_decl_count > 0 ? sc_arena_alloc_array(&arena, ScDecl *, all_decl_count) : nullptr,
    };
    if (all_decl_count > 0) {
        memcpy(tu.decls, all_decls, all_decl_count * sizeof(ScDecl *));
    }
    free(all_decls);

    if (!sc_typecheck(&arena, &intern, &diag, &target, &tu, &sema)) {
        goto cleanup;
    }

    if (dump_layouts) {
        /* M5b: record layouts for differential checks against clang -fdump-record-layouts */
        for (size_t si_i = 0; si_i < sema.struct_count; ++si_i) {
            ScStructInfo *si = sema.structs[si_i];
            sc_layout_compute_struct(&target, si);
            printf("struct %s size=%llu align=%u\n", sc_intern_str(&intern, si->name),
                   (unsigned long long)si->byte_size, si->byte_align);
            for (size_t f = 0; f < si->field_count; ++f) {
                const ScStructField *sf = &si->fields[f];
                const char *fname = sf->name == SC_SYM_NONE ? "<anon>" : sc_intern_str(&intern, sf->name);
                if (sf->is_bitfield) {
                    printf("  field %s bit=%u width=%u\n", fname, sf->bit_offset, sf->bit_width);
                } else {
                    printf("  field %s byte=%llu\n", fname, (unsigned long long)sf->byte_offset);
                }
            }
        }
    }

    bool ok_vrp = sc_run_vrp(&sema, &tu);
    bool ok_thr = sc_check_threads(&diag, &sema, &tu);
    if (!ok_vrp || !ok_thr) {
        goto cleanup;
    }

    if (!sc_lower_to_mir(&arena, &intern, &diag, &sema, &tu, &mir)) {
        goto cleanup;
    }

    bool ok_mv = sc_check_moves(&diag, &mir);
    bool ok_br = sc_check_borrows(&arena, &diag, &mir);
    bool ok_fl = sc_check_flow(&diag, &mir);
    if (!ok_mv || !ok_br || !ok_fl) {
        goto cleanup;
    }

    if (cmd == SC_CMD_CHECK) {
        rc = 0;
        goto cleanup;
    }

    ScEmitOptions emit_opts = { .trap_overflow = trap_overflow };
    if (cmd == SC_CMD_EMIT_C) {
        FILE *out = stdout;
        if (output_path != nullptr) {
            out = fopen(output_path, "wb");
            if (out == nullptr) {
                sc_diag_error(&diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0),
                              "failed to open output C file");
                goto cleanup;
            }
        }
        (void)sc_emit_c23(&intern, &sema, &tu, &emit_opts, out);
        if (output_path != nullptr) {
            fclose(out);
        }
        rc = 0;
        goto cleanup;
    }

    if (cmd == SC_CMD_BUILD && strcmp(backend, "native") == 0) {
        const char *out_bin = output_path != nullptr ? output_path : "build/a.out";
        ScLirProgram lir = { .trap_overflow = trap_overflow, .debug_info = debug_info,
                             .fp_reassociate = fp_reassociate };
        ScCodeObj obj = {};
        sc_codeobj_init(&obj);

        if (!sc_lir_lower(&arena, &intern, &diag, &target, &sema, &tu, &lir)) {
            goto native_fail;
        }
        sc_lir_optimize(&arena, &lir, &target);
        sc_lir_regalloc(&arena, &target, &lir);

        bool enc_ok = (target.arch == SC_ARCH_AARCH64)
                          ? sc_encode_aarch64(&intern, &target, &lir, &obj)
                          : sc_encode_x86_64(&intern, &target, &lir, &obj);
        if (!enc_ok) {
            sc_diag_error(&diag, "SC0802", sc_span_make(SC_FILE_NONE, 0, 0),
                          "native machine-code encoder failed");
            goto native_fail;
        }

        {
            char lerr[512] = {};
            for (size_t li = 0; li < link_obj_count; ++li) {
                if (!sc_link_foreign_object(&obj, &intern, &target, link_objs[li], lerr, sizeof lerr)) {
                    sc_diag_error(&diag, "SC0804", sc_span_make(SC_FILE_NONE, 0, 0), lerr);
                    goto native_fail;
                }
            }
            if (!sc_codeobj_resolve_calls(&obj, &intern, lerr, sizeof lerr)) {
                sc_diag_error(&diag, "SC0805", sc_span_make(SC_FILE_NONE, 0, 0), lerr);
                goto native_fail;
            }
        }

        bool link_ok = false;
        char source_root[4096];
        const char *debug_root = nullptr;
        if (debug_info && target.obj_fmt == SC_OBJ_MACHO64 && getcwd(source_root, sizeof source_root) != nullptr)
            debug_root = source_root;
        const ScDwarfInput dwarf = { .program = &lir, .intern = &intern, .sources = &srcmgr,
                                     .source_root = debug_root };
        const ScDwarfInput *debug = debug_info ? &dwarf : nullptr;
        if (target.obj_fmt == SC_OBJ_ELF64) {
            link_ok = sc_link_elf64(&target, &obj, debug, out_bin);
        } else if (target.obj_fmt == SC_OBJ_PE32PLUS) {
            link_ok = sc_link_pe32plus(&target, &obj, out_bin);
        } else if (target.obj_fmt == SC_OBJ_MACHO64) {
            link_ok = sc_link_macho64(&target, &obj, debug, out_bin);
        }
        if (!link_ok) {
            sc_diag_error(&diag, "SC0803", sc_span_make(SC_FILE_NONE, 0, 0),
                          "native cross-linker failed to write executable");
            goto native_fail;
        }
        rc = 0;

    native_fail:
        sc_codeobj_destroy(&obj);
        sc_lir_destroy(&lir);
        goto cleanup;
    }

    if (cmd == SC_CMD_BUILD || cmd == SC_CMD_VERIFY_FILC) {
        bool filc = cmd == SC_CMD_VERIFY_FILC || strcmp(backend, "filcc") == 0;
        const char *cc = filc ? "/opt/fil/bin/filcc" : backend;
        const char *out_bin = output_path != nullptr ? output_path : "build/a.out";
        char c_path[512] = {};
        snprintf(c_path, sizeof(c_path), "%s.c", out_bin);

        FILE *cfp = fopen(c_path, "wb");
        if (cfp == nullptr) {
            sc_diag_error(&diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0),
                          "failed to write intermediate C23 file");
            goto cleanup;
        }
        (void)sc_emit_c23(&intern, &sema, &tu, &emit_opts, cfp);
        fclose(cfp);

        /* M5c: --trap-overflow checks are explicit SC_OVF_* calls in the emitted C
         * (GCC's -ftrapv misses some multiplications), so wrap semantics are
         * always requested for everything else. */
        const char *ovf_flag = "-fwrapv";
        char root[4096] = {};
        sc_find_runtime_root(root, sizeof root);
        char inc_rt[4200], inc_std[4200];
        snprintf(inc_rt, sizeof inc_rt, "-I%s/include", root);
        snprintf(inc_std, sizeof inc_std, "-I%s/stdlib", root);
        char inc_user[32][4200];
        char *cc_argv[96] = {};
        size_t ca = 0;
        cc_argv[ca++] = (char *)cc;
        cc_argv[ca++] = (char *)"-std=c23";
        cc_argv[ca++] = (char *)"-O2";
        cc_argv[ca++] = (char *)ovf_flag;
        if (debug_info) cc_argv[ca++] = (char *)"-g";
        const char *strict_backend = getenv("SC_BACKEND_WERROR");
        if (filc || (strict_backend != nullptr && strcmp(strict_backend, "1") == 0)) {
            cc_argv[ca++] = (char *)"-Wall";
            cc_argv[ca++] = (char *)"-Wextra";
            cc_argv[ca++] = (char *)"-Werror";
        }
        cc_argv[ca++] = inc_rt;
        cc_argv[ca++] = inc_std;
        for (size_t ii = 0; ii < inc_count; ++ii) {
            snprintf(inc_user[ii], sizeof inc_user[ii], "-I%s", inc_dirs[ii]);
            cc_argv[ca++] = inc_user[ii];
        }
        cc_argv[ca++] = (char *)"-o";
        cc_argv[ca++] = (char *)out_bin;
        cc_argv[ca++] = c_path;
        for (size_t li = 0; li < link_obj_count; ++li) {
            cc_argv[ca++] = (char *)link_objs[li];
        }
        cc_argv[ca] = nullptr;
        int sys_rc = sc_run_argv(cc_argv);
        if (sys_rc != 0) {
            sc_diag_error(&diag, "SC0801", sc_span_make(SC_FILE_NONE, 0, 0),
                          "backend C23 compiler failed");
            goto cleanup;
        }
        rc = 0;
    }

cleanup:
    sc_mir_program_destroy(&mir);
    free(sema.structs);
    free(sema.enums);
    sc_tokvec_destroy(&tokens);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return rc;
}
