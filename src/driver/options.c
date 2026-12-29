#include "driver/options.h"

#include "common/diag.h"
#include "driver/version.h"

#include <stdlib.h>
#include <string.h>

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
            "  pkg          Declarative package manager (init, fetch, verify, check, build, pack, tree, audit, add, update, registry-init, registry-add, registry-yank, registry-verify, registry-site)\n"
            "\n"
            "Options:\n"
            "  -o <path>            Output file path\n"
            "  --lib                With emit-c: emit a unit to link into a C program, without main\n"
            "  --lib-header=<path>  With emit-c --lib: also write a C header for its functions\n"
            "  --lib-root=DIR       With emit-c --lib: order and name modules relative to DIR\n"
            "  --lib-exports=FILE   With emit-c --lib: declare only listed functions (one name per line)\n"
            "  --lib-split=DIR      With emit-c --lib: write per-module C and headers instead of -o/--lib-header\n"
            "  -I <dir>             Add header include directory\n"
            "  --target=<triple>    Target ABI (%s)\n"
            "  --backend=<mode>     Backend: filcc (default) or native (from-scratch cross-compiler)\n"
            "  --cpu-features=<isa> Native x86-64 only: sse2 (default) or avx2 (requires AVX2 at runtime)\n"
            "  --fp-reassociate    Permit reassociated FP sums and dot products (native build only)\n"
            "  --retain-bounds-checks  Build a native reference executable with per-access bounds checks\n"
            "  --static-syscall     Emit minimal static Linux syscall CRT (for native ELF64)\n"
            "  --trap-overflow      Trap on signed integer overflow\n"
            "  -g                   Build with debug info (native Linux ELF64, macOS, or C backend)\n"
            "  --recursion-limit=N  Limit compiler nesting (1-%u, default %u)\n"
            "  --dump-layouts       Print computed struct layouts (bit offsets for bitfields)\n"
            "  --no-review          Disable the terminal menu for safety suggestions\n"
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
    if (strcmp(arg, "pkg") == 0)         return SC_CMD_PKG;
    return SC_CMD_NONE;
}

static ScPkgSubcmd sc_parse_pkg_subcmd(const char *arg) {
    if (strcmp(arg, "init") == 0)            return SC_PKG_INIT;
    if (strcmp(arg, "fetch") == 0)           return SC_PKG_FETCH;
    if (strcmp(arg, "verify") == 0)          return SC_PKG_VERIFY;
    if (strcmp(arg, "check") == 0)           return SC_PKG_CHECK;
    if (strcmp(arg, "build") == 0)           return SC_PKG_BUILD;
    if (strcmp(arg, "pack") == 0)            return SC_PKG_PACK;
    if (strcmp(arg, "tree") == 0)            return SC_PKG_TREE;
    if (strcmp(arg, "audit") == 0)           return SC_PKG_AUDIT;
    if (strcmp(arg, "add") == 0)             return SC_PKG_ADD;
    if (strcmp(arg, "update") == 0)          return SC_PKG_UPDATE;
    if (strcmp(arg, "registry-init") == 0)   return SC_PKG_REGISTRY_INIT;
    if (strcmp(arg, "registry-add") == 0)    return SC_PKG_REGISTRY_ADD;
    if (strcmp(arg, "registry-yank") == 0)   return SC_PKG_REGISTRY_YANK;
    if (strcmp(arg, "registry-verify") == 0) return SC_PKG_REGISTRY_VERIFY;
    if (strcmp(arg, "registry-site") == 0)   return SC_PKG_REGISTRY_SITE;
    return SC_PKG_NONE;
}

static void sc_set_backend(ScDriverOptions *o, const char *value) {
    o->c_compiler = value;
    if (strcmp(value, "native") == 0) o->backend = SC_BACKEND_NATIVE;
    else if (strcmp(value, "filcc") == 0) o->backend = SC_BACKEND_FILCC;
    else o->backend = SC_BACKEND_CC;
}

/* Rules that involve more than one option, checked after all are read. */
static int sc_validate(ScDriverOptions *o, const char *cpu_features, FILE *err) {
    bool is_pkg_build = o->command == SC_CMD_PKG && o->pkg_subcmd == SC_PKG_BUILD;
    bool native_build = (o->command == SC_CMD_BUILD || is_pkg_build) && o->backend == SC_BACKEND_NATIVE;
    if (cpu_features != nullptr) {
        if (!native_build || o->target.arch != SC_ARCH_X86_64) {
            sc_report_error(err, "SC0012", "--cpu-features requires build --backend=native and an x86-64 target");
            return 2;
        }
        o->target.x86_avx2 = strcmp(cpu_features, "avx2") == 0;
    }
    if (o->debug_info && ((o->command != SC_CMD_BUILD && !is_pkg_build) ||
        (o->backend == SC_BACKEND_NATIVE && o->target.obj_fmt == SC_OBJ_PE32PLUS))) {
        sc_report_error(err, "SC0013", "-g requires build with the C backend or native Linux ELF64 or macOS");
        return 2;
    }
    if (o->fp_reassociate && !native_build) {
        sc_report_error(err, "SC0014", "--fp-reassociate requires build --backend=native");
        return 2;
    }
    if (o->retain_bounds_checks && !native_build) {
        sc_report_error(err, "SC0015", "--retain-bounds-checks requires build --backend=native");
        return 2;
    }
    if (o->library_header_path != nullptr && (!o->emit_library || o->library_header_path[0] == '\0')) {
        sc_report_error(err, "SC0016", "--lib-header needs a path and requires emit-c --lib");
        return 2;
    }
    if (o->library_split_dir && (!o->emit_library || o->output_path || o->library_header_path)) {
        sc_report_error(err, "SC0016", "--lib-split requires emit-c --lib without -o or --lib-header");
        return 2;
    }
    if ((o->library_root_dir || o->library_exports_path) && !o->emit_library) {
        sc_report_error(err, "SC0016", "--lib-root and --lib-exports require emit-c --lib");
        return 2;
    }
    if (o->command != SC_CMD_PKG && o->input_count == 0) {
        sc_report_error(err, "SC0004", "missing input file for '%s'", o->command_name);
        return 2;
    }
    if (o->command == SC_CMD_EMIT_LL) {
        sc_report_error(err, "SC0010", "'%s' has been superseded by native M4 backend", o->command_name);
        return 1;
    }
    return -1;
}

void sc_driver_options_destroy(ScDriverOptions *options) {
    if (options == nullptr) return;
    free(options->inputs);
    free(options->include_dirs);
    options->inputs = nullptr;
    options->input_count = 0;
    options->input_cap = 0;
    options->include_dirs = nullptr;
    options->include_dir_count = 0;
    options->include_dir_cap = 0;
}

static bool sc_driver_push_str(const char ***items, size_t *count, size_t *cap, size_t max_count, const char *val) {
    if (*count >= max_count) return false;
    if (*count >= *cap) {
        size_t nc = *cap == 0 ? 16 : *cap * 2;
        if (nc > max_count) nc = max_count;
        const char **grown = realloc(*items, nc * sizeof(*grown));
        if (grown == nullptr) abort();
        *items = grown;
        *cap = nc;
    }
    (*items)[(*count)++] = val;
    return true;
}

int sc_driver_parse(int argc, char *const argv[], ScDriverOptions *o, FILE *out, FILE *err) {
    *o = (ScDriverOptions){};
    if (argc < 2) {
        sc_print_usage(err);
        return 2;
    }
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        sc_print_usage(out);
        return 0;
    }
    if (strcmp(argv[1], "-V") == 0 || strcmp(argv[1], "--version") == 0) {
        fprintf(out, "safec23 %s (C%ld", SC_VERSION, (long)__STDC_VERSION__);
#ifdef __FILC__
        fputs(", host=filcc", out);
#endif
        fputs(")\n", out);
        return 0;
    }

    *o = (ScDriverOptions){ .command = sc_parse_command(argv[1]), .command_name = argv[1],
                            .target = sc_target_default(), .recursion_limit = SC_DEFAULT_RECURSION_LIMIT };
    sc_set_backend(o, "filcc");
    if (o->command == SC_CMD_NONE) {
        sc_report_error(err, "SC0001", "unknown command '%s'", argv[1]);
        sc_print_usage(err);
        return 2;
    }

    const char *cpu_features = nullptr;
    int start_idx = 2;
    if (o->command == SC_CMD_PKG) {
        if (argc < 3) {
            sc_report_error(err, "SC0001", "missing 'pkg' subcommand (expected init, fetch, verify, check, build, pack, tree, audit, add, update, registry-init, registry-add, registry-yank, registry-verify, registry-site)");
            return 2;
        }
        o->pkg_subcmd = sc_parse_pkg_subcmd(argv[2]);
        if (o->pkg_subcmd == SC_PKG_NONE) {
            sc_report_error(err, "SC0001", "unknown 'pkg' subcommand '%s' (expected init, fetch, verify, check, build, pack, tree, audit, add, update, registry-init, registry-add, registry-yank, registry-verify, registry-site)",
                    argv[2]);
            return 2;
        }
        start_idx = 3;
    }
    for (int i = start_idx; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "-o") == 0 && i + 1 < argc) {
            o->output_path = argv[++i];
        } else if (o->command == SC_CMD_EMIT_C && strcmp(arg, "--lib") == 0) {
            o->emit_library = true;
        } else if (o->command == SC_CMD_EMIT_C && strncmp(arg, "--lib-header=", sizeof "--lib-header=" - 1) == 0) {
            o->library_header_path = arg + sizeof "--lib-header=" - 1;
        } else if (strncmp(arg, "--lib-root=", sizeof "--lib-root=" - 1) == 0 ||
                   strncmp(arg, "--lib-split=", sizeof "--lib-split=" - 1) == 0 ||
                   strncmp(arg, "--lib-exports=", sizeof "--lib-exports=" - 1) == 0) {
            const char *value = strchr(arg, '=') + 1;
            const char **slot = &o->library_exports_path;
            if (strncmp(arg, "--lib-root=", sizeof "--lib-root=" - 1) == 0) slot = &o->library_root_dir;
            if (strncmp(arg, "--lib-split=", sizeof "--lib-split=" - 1) == 0) slot = &o->library_split_dir;
            if (*slot || !*value || *value == '=' || strpbrk(value, "\r\n") || strncmp(value, "--", 2) == 0) {
                sc_report_error(err, "SC0016", "expected one path per library option: '%s'", arg);
                sc_driver_options_destroy(o);
                return 2;
            }
            *slot = value;
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--lib") == 0) {
            o->pkg_init_lib = true;
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--bin") == 0) {
            if (o->pkg_subcmd == SC_PKG_INIT) {
                o->pkg_init_lib = false;
            } else if (i + 1 < argc) {
                o->pkg_bin = argv[++i];
            } else {
                sc_report_error(err, "SC0002", "--bin requires a target name");
                sc_driver_options_destroy(o);
                return 2;
            }
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--name") == 0 && i + 1 < argc) {
            o->pkg_name = argv[++i];
        } else if (o->command == SC_CMD_PKG && (strcmp(arg, "--dir") == 0 || strcmp(arg, "--manifest-dir") == 0) &&
                   i + 1 < argc) {
            o->pkg_dir = argv[++i];
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--locked") == 0) {
            o->pkg_locked = true;
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--allow-file-url") == 0) {
            o->pkg_allow_file_url = true;
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--registry") == 0 && i + 1 < argc) {
            o->pkg_registry = argv[++i];
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--version") == 0 && i + 1 < argc) {
            o->pkg_version = argv[++i];
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--path") == 0 && i + 1 < argc) {
            o->pkg_dep_path = argv[++i];
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--dl") == 0 && i + 1 < argc) {
            o->pkg_dl_template = argv[++i];
        } else if (o->command == SC_CMD_PKG && strncmp(arg, "--dl=", 5) == 0) {
            o->pkg_dl_template = arg + 5;
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--undo") == 0) {
            o->pkg_yank_undo = true;
        } else if (o->command == SC_CMD_PKG && strcmp(arg, "--tarballs") == 0 && i + 1 < argc) {
            o->pkg_tarballs_dir = argv[++i];
        } else if (o->command == SC_CMD_PKG && strncmp(arg, "--tarballs=", 11) == 0) {
            o->pkg_tarballs_dir = arg + 11;
        } else if (strcmp(arg, "-I") == 0 && i + 1 < argc) {
            if (!sc_driver_push_str(&o->include_dirs, &o->include_dir_count, &o->include_dir_cap,
                                    SC_MAX_INCLUDE_DIRS, argv[++i])) {
                sc_report_error(err, "SC0003", "too many -I include directories (max %zu)", SC_MAX_INCLUDE_DIRS);
                sc_driver_options_destroy(o);
                return 2;
            }
        } else if (strncmp(arg, "--target=", 9) == 0) {
            if (!sc_target_parse(arg + 9, &o->target)) {
                sc_report_error(err, "SC0007", "unsupported target triple '%s' (supported: %s)",
                        arg + 9, sc_target_list_help());
                sc_driver_options_destroy(o);
                return 2;
            }
        } else if (strncmp(arg, "--backend=", 10) == 0) {
            sc_set_backend(o, arg + 10);
            o->backend_explicit = true;
        } else if (strncmp(arg, "--cpu-features=", sizeof "--cpu-features=" - 1) == 0) {
            if (cpu_features != nullptr) {
                sc_report_error(err, "SC0012", "--cpu-features can only be specified once");
                sc_driver_options_destroy(o);
                return 2;
            }
            cpu_features = arg + sizeof "--cpu-features=" - 1;
            if (strcmp(cpu_features, "sse2") != 0 && strcmp(cpu_features, "avx2") != 0) {
                sc_report_error(err, "SC0012", "unsupported CPU feature set '%s' (expected sse2 or avx2)", cpu_features);
                sc_driver_options_destroy(o);
                return 2;
            }
        } else if (strcmp(arg, "--cpu-features") == 0) {
            sc_report_error(err, "SC0012", "use --cpu-features=sse2 or --cpu-features=avx2");
            sc_driver_options_destroy(o);
            return 2;
        } else if (strcmp(arg, "--fp-reassociate") == 0) {
            if (o->fp_reassociate) {
                sc_report_error(err, "SC0014", "--fp-reassociate can only be specified once");
                sc_driver_options_destroy(o);
                return 2;
            }
            o->fp_reassociate = true;
        } else if (strncmp(arg, "--fp-reassociate=", sizeof "--fp-reassociate=" - 1) == 0) {
            sc_report_error(err, "SC0014", "--fp-reassociate does not take a value");
            sc_driver_options_destroy(o);
            return 2;
        } else if (strcmp(arg, "--retain-bounds-checks") == 0) {
            o->retain_bounds_checks = true;
        } else if (strcmp(arg, "--static-syscall") == 0) {
            /* Default for native Linux ELF64 */
        } else if (strncmp(arg, "--link-obj=", 11) == 0 || strcmp(arg, "--link-obj") == 0) {
            sc_report_error(err, "SC0008", "linking unchecked foreign objects is disabled; pass checked source files");
            sc_driver_options_destroy(o);
            return 2;
        } else if (strcmp(arg, "-g") == 0) {
            o->debug_info = true;
        } else if (strcmp(arg, "--trap-overflow") == 0) {
            o->trap_overflow = true;
            o->trap_overflow_explicit = true;
        } else if (strcmp(arg, "--dump-layouts") == 0) {
            o->dump_layouts = true;
        } else if (strcmp(arg, "--no-review") == 0) {
            o->no_review = true;
        } else if (strncmp(arg, "--recursion-limit=", sizeof "--recursion-limit=" - 1) == 0) {
            const char *value = arg + sizeof "--recursion-limit=" - 1;
            char *end = nullptr;
            unsigned long limit = strtoul(value, &end, 10);
            if (value[0] < '0' || value[0] > '9' || *end != '\0' ||
                limit == 0 || limit > SC_MAX_RECURSION_LIMIT) {
                sc_report_error(err, "SC0002", "--recursion-limit must be an integer from 1 to %u",
                        SC_MAX_RECURSION_LIMIT);
                sc_driver_options_destroy(o);
                return 2;
            }
            o->recursion_limit = (uint32_t)limit;
        } else if (strcmp(arg, "--Werror") == 0) {
            o->werror = true;
            o->werror_explicit = true;
        } else if (arg[0] == '-') {
            sc_report_error(err, "SC0002", "unknown option '%s'", arg);
            sc_driver_options_destroy(o);
            return 2;
        } else if (!sc_driver_push_str(&o->inputs, &o->input_count, &o->input_cap, SC_MAX_INPUTS, arg)) {
            sc_report_error(err, "SC0003", "too many input files (max %zu)", SC_MAX_INPUTS);
            sc_driver_options_destroy(o);
            return 2;
        }
    }
    int status = sc_validate(o, cpu_features, err);
    if (status >= 0) sc_driver_options_destroy(o);
    return status;
}
