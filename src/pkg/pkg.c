#define _XOPEN_SOURCE 700

#include "pkg/pkg.h"
#include "pkg/cache.h"
#include "pkg/graph.h"
#include "pkg/lockfile.h"
#include "backend/native.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *pkg_xstrdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    memcpy(p, s, n + 1);
    return p;
}

static bool write_new_file(const char *path, const char *content, FILE *err) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        fprintf(err, "error[SC0901]: cannot write '%s'\n", path);
        return false;
    }
    size_t len = strlen(content);
    bool ok = (fwrite(content, 1, len, fp) == len) && !ferror(fp);
    if (fclose(fp) != 0) ok = false;
    if (!ok) fprintf(err, "error[SC0901]: I/O error writing '%s'\n", path);
    return ok;
}

static void derive_default_name(const char *dir, char out[65]) {
    char canon[PATH_MAX];
    const char *base = dir;
    if (realpath(dir, canon) != nullptr) {
        const char *sl = strrchr(canon, '/');
        if (sl != nullptr && sl[1] != '\0') base = sl + 1;
    }
    size_t j = 0;
    for (size_t i = 0; base[i] != '\0' && j < 64; ++i) {
        char c = base[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (j > 0 && ((c >= '0' && c <= '9') || c == '_' || c == '-'))) {
            out[j++] = c;
        } else if (j > 0 && out[j - 1] != '_') {
            out[j++] = '_';
        }
    }
    out[j] = '\0';
    if (!sc_pkg_valid_name(out)) strcpy(out, "app");
}

static int cmd_init(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    char errbuf[512] = {};
    if (!sc_pkg_mkdir_p(dir, 0755, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0901]: %s\n", errbuf);
        return 1;
    }

    char name[65] = {};
    if (o->pkg_name != nullptr && o->pkg_name[0] != '\0') {
        if (!sc_pkg_valid_name(o->pkg_name)) {
            fprintf(err, "error[SC0902]: invalid package name '%s' (must match [a-z][a-z0-9_-]*)\n", o->pkg_name);
            return 2;
        }
        snprintf(name, sizeof(name), "%s", o->pkg_name);
    } else {
        derive_default_name(dir, name);
    }

    char manifest_path[PATH_MAX];
    snprintf(manifest_path, sizeof(manifest_path), "%s/safec23.toml", dir);
    struct stat st;
    if (lstat(manifest_path, &st) == 0) {
        fprintf(err, "error[SC0901]: '%s' already exists\n", manifest_path);
        return 1;
    }

    char inc_pkg_dir[PATH_MAX], src_dir[PATH_MAX];
    snprintf(inc_pkg_dir, sizeof(inc_pkg_dir), "%s/include/%s", dir, name);
    snprintf(src_dir, sizeof(src_dir), "%s/src", dir);
    if (!sc_pkg_mkdir_p(inc_pkg_dir, 0755, errbuf, sizeof(errbuf)) ||
        !sc_pkg_mkdir_p(src_dir, 0755, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0901]: %s\n", errbuf);
        return 1;
    }

    char c_ident[65] = {};
    for (size_t i = 0; name[i] != '\0'; ++i) c_ident[i] = (name[i] == '-') ? '_' : name[i];

    char manifest_buf[1024];
    if (o->pkg_init_lib) {
        char hdr_path[PATH_MAX], lib_path[PATH_MAX];
        snprintf(hdr_path, sizeof(hdr_path), "%s/%s.h", inc_pkg_dir, name);
        snprintf(lib_path, sizeof(lib_path), "%s/lib.sc", src_dir);

        char hdr_buf[512], lib_buf[512];
        snprintf(hdr_buf, sizeof(hdr_buf),
                 "#ifndef %s_H\n#define %s_H\n\nint %s_value(void);\n\n#endif\n",
                 c_ident, c_ident, c_ident);
        snprintf(lib_buf, sizeof(lib_buf),
                 "#include \"%s/%s.h\"\n\nint %s_value(void) {\n    return 1;\n}\n",
                 name, name, c_ident);
        snprintf(manifest_buf, sizeof(manifest_buf),
                 "schema = 1\n\n"
                 "[package]\n"
                 "name = \"%s\"\n"
                 "version = \"0.1.0\"\n"
                 "edition = \"2026\"\n"
                 "license = \"MIT\"\n"
                 "safety = \"pure\"\n\n"
                 "[lib]\n"
                 "include_dir = \"include\"\n"
                 "sources = [\"src/lib.sc\"]\n",
                 name);
        if (!write_new_file(hdr_path, hdr_buf, err) ||
            !write_new_file(lib_path, lib_buf, err) ||
            !write_new_file(manifest_path, manifest_buf, err)) {
            return 1;
        }
    } else {
        char main_path[PATH_MAX];
        snprintf(main_path, sizeof(main_path), "%s/main.sc", src_dir);
        static const char MAIN_SRC[] = "int main(void) {\n    return 0;\n}\n";
        snprintf(manifest_buf, sizeof(manifest_buf),
                 "schema = 1\n\n"
                 "[package]\n"
                 "name = \"%s\"\n"
                 "version = \"0.1.0\"\n"
                 "edition = \"2026\"\n"
                 "license = \"MIT\"\n"
                 "safety = \"pure\"\n\n"
                 "[[bin]]\n"
                 "name = \"%s\"\n"
                 "entry = \"src/main.sc\"\n\n"
                 "[build]\n"
                 "default_backend = \"filcc\"\n",
                 name, name);
        if (!write_new_file(main_path, MAIN_SRC, err) ||
            !write_new_file(manifest_path, manifest_buf, err)) {
            return 1;
        }
    }

    fprintf(out, "initialized %s package '%s' in %s\n", o->pkg_init_lib ? "library" : "binary", name, dir);
    return 0;
}

static bool verify_lockfile_if_required(const char *root_dir,
                                        const ScPkgGraph *g,
                                        bool require_lockfile,
                                        bool verify_if_present,
                                        FILE *err) {
    char lock_path[PATH_MAX];
    snprintf(lock_path, sizeof(lock_path), "%s/safec23.lock", root_dir);
    struct stat st;
    if (lstat(lock_path, &st) != 0) {
        if (require_lockfile) {
            fprintf(err, "error[SC0904]: '%s' is missing (--locked requires an up-to-date lockfile; run 'safec23 pkg fetch')\n",
                    lock_path);
            return false;
        }
        return true;
    }
    if (!verify_if_present && !require_lockfile) return true;

    ScPkgLockfile lf = {};
    char errbuf[512] = {};
    if (!sc_pkg_lockfile_read(lock_path, &lf, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0904]: %s\n", errbuf);
        return false;
    }
    bool ok = sc_pkg_lockfile_verify(g, &lf, errbuf, sizeof(errbuf));
    sc_pkg_lockfile_destroy(&lf);
    if (!ok) {
        fprintf(err, "error[SC0904]: %s\n", errbuf);
        return false;
    }
    return true;
}

static int cmd_fetch(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = true,
        .allow_file_urls = o->pkg_allow_file_url,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    char lock_path[PATH_MAX];
    snprintf(lock_path, sizeof(lock_path), "%s/safec23.lock", g.nodes[g.root_index].root_dir);
    if (!sc_pkg_lockfile_write(lock_path, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0904]: %s\n", errbuf);
        sc_pkg_graph_destroy(&g);
        return 1;
    }
    fprintf(out, "fetched %zu package(s), effective_safety=%s, wrote %s\n",
            g.count, sc_pkg_safety_str(g.effective_safety), lock_path);
    sc_pkg_graph_destroy(&g);
    return 0;
}

static int cmd_verify(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = false,
        .allow_file_urls = o->pkg_allow_file_url,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    if (!verify_lockfile_if_required(g.nodes[g.root_index].root_dir, &g, o->pkg_locked, true, err)) {
        sc_pkg_graph_destroy(&g);
        return 1;
    }
    fprintf(out, "verified %zu package(s), effective_safety=%s\n",
            g.count, sc_pkg_safety_str(g.effective_safety));
    sc_pkg_graph_destroy(&g);
    return 0;
}

static void collect_reachable_deps(const ScPkgGraph *g, size_t idx, bool *reachable) {
    for (size_t d = 0; d < g->nodes[idx].dep_count; ++d) {
        size_t next = g->nodes[idx].dep_indices[d];
        if (!reachable[next]) {
            reachable[next] = true;
            collect_reachable_deps(g, next, reachable);
        }
    }
}

typedef struct PkgIncludeSet {
    char **dirs;
    size_t count;
} PkgIncludeSet;

static void add_unique_dir(PkgIncludeSet *set, const char *dir) {
    for (size_t i = 0; i < set->count; ++i) {
        if (strcmp(set->dirs[i], dir) == 0) return;
    }
    char **grown = realloc(set->dirs, (set->count + 1) * sizeof(*grown));
    if (grown == nullptr) abort();
    set->dirs = grown;
    set->dirs[set->count++] = pkg_xstrdup(dir);
}

static int cmd_check_or_build(const ScDriverOptions *o, bool do_build, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = false,
        .allow_file_urls = o->pkg_allow_file_url,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    const ScPkgNode *root = &g.nodes[g.root_index];
    if (!verify_lockfile_if_required(root->root_dir, &g, o->pkg_locked, false, err)) {
        sc_pkg_graph_destroy(&g);
        return 1;
    }

    /* Effective build options: CLI overrides manifest [build] defaults. */
    ScBackend backend = o->backend_explicit ? o->backend
                      : root->manifest.has_default_backend ? root->manifest.default_backend
                      : SC_BACKEND_FILCC;
    bool trap_overflow = o->trap_overflow_explicit ? o->trap_overflow
                       : root->manifest.has_trap_overflow ? root->manifest.trap_overflow
                       : false;
    bool werror = o->werror_explicit ? o->werror
                : root->manifest.has_werror ? root->manifest.werror
                : false;

    /* Enforce transitive safety-tier backend rule BEFORE compilation. */
    if (g.effective_safety == SC_PKG_SAFETY_FILC_C && backend == SC_BACKEND_NATIVE) {
        fprintf(err, "error[SC0906]: --backend=native is forbidden when effective_safety is \"filc-c\"; use --backend=filcc\n");
        sc_pkg_graph_destroy(&g);
        return 1;
    }
    if (g.has_filc_c_bridge) {
        fprintf(err, "error[SC0907]: [filc_c] C-bridge compilation requires Wave 1C (manifest and safety-tier checks passed)\n");
        sc_pkg_graph_destroy(&g);
        return 1;
    }

    /* Select binary target if present. */
    const ScPkgBin *selected_bin = nullptr;
    if (o->pkg_bin != nullptr) {
        for (size_t i = 0; i < root->manifest.bin_count; ++i) {
            if (strcmp(root->manifest.bins[i].name, o->pkg_bin) == 0) {
                selected_bin = &root->manifest.bins[i];
                break;
            }
        }
        if (selected_bin == nullptr) {
            fprintf(err, "error[SC0902]: unknown [[bin]] target '%s'\n", o->pkg_bin);
            sc_pkg_graph_destroy(&g);
            return 2;
        }
    } else if (root->manifest.bin_count == 1) {
        selected_bin = &root->manifest.bins[0];
    } else if (root->manifest.bin_count > 1) {
        if (do_build) {
            fprintf(err, "error[SC0902]: multiple [[bin]] targets declared; specify --bin <name>\n");
            sc_pkg_graph_destroy(&g);
            return 2;
        }
        selected_bin = &root->manifest.bins[0];
    }

    /* Build per-package include search sets (private src/ + own include/ + deps' public include/). */
    PkgIncludeSet *pkg_incs = calloc(g.count, sizeof(*pkg_incs));
    if (pkg_incs == nullptr) abort();
    for (size_t i = 0; i < g.count; ++i) {
        const ScPkgNode *n = &g.nodes[i];
        char pbuf[PATH_MAX];
        snprintf(pbuf, sizeof(pbuf), "%s/src", n->root_dir);
        add_unique_dir(&pkg_incs[i], pbuf);
        if (n->manifest.has_lib && n->manifest.lib_include_dir != nullptr) {
            snprintf(pbuf, sizeof(pbuf), "%s/%s", n->root_dir, n->manifest.lib_include_dir);
            add_unique_dir(&pkg_incs[i], pbuf);
        }
        bool reachable[SC_PKG_MAX_PACKAGES] = {};
        collect_reachable_deps(&g, i, reachable);
        for (size_t t = 0; t < g.topo_count; ++t) {
            size_t di = g.topo_order[t];
            if (!reachable[di]) continue;
            const ScPkgNode *dn = &g.nodes[di];
            if (dn->manifest.has_lib && dn->manifest.lib_include_dir != nullptr) {
                snprintf(pbuf, sizeof(pbuf), "%s/%s", dn->root_dir, dn->manifest.lib_include_dir);
                add_unique_dir(&pkg_incs[i], pbuf);
            }
        }
    }

    /* Assemble ordered ScFrontendSource[] across packages in topological order. */
    size_t total_sources = 0;
    for (size_t t = 0; t < g.topo_count; ++t) {
        const ScPkgNode *n = &g.nodes[g.topo_order[t]];
        if (n->manifest.has_lib) total_sources += n->manifest.lib_source_count;
    }
    if (selected_bin != nullptr) total_sources += 1;

    if (total_sources == 0 || total_sources > SC_MAX_INPUTS) {
        fprintf(err, "error[SC0003]: invalid package source count (%zu, max %zu)\n", total_sources, SC_MAX_INPUTS);
        for (size_t i = 0; i < g.count; ++i) {
            for (size_t j = 0; j < pkg_incs[i].count; ++j) free(pkg_incs[i].dirs[j]);
            free(pkg_incs[i].dirs);
        }
        free(pkg_incs);
        sc_pkg_graph_destroy(&g);
        return 1;
    }

    ScFrontendSource *sources = calloc(total_sources, sizeof(*sources));
    char **owned_paths = calloc(total_sources, sizeof(*owned_paths));
    if (sources == nullptr || owned_paths == nullptr) abort();

    size_t s_idx = 0;
    for (size_t t = 0; t < g.topo_count; ++t) {
        size_t ni = g.topo_order[t];
        const ScPkgNode *n = &g.nodes[ni];
        if (!n->manifest.has_lib) continue;
        for (size_t j = 0; j < n->manifest.lib_source_count; ++j) {
            char fpath[PATH_MAX];
            snprintf(fpath, sizeof(fpath), "%s/%s", n->root_dir, n->manifest.lib_sources[j]);
            owned_paths[s_idx] = pkg_xstrdup(fpath);
            sources[s_idx] = (ScFrontendSource){
                .path = owned_paths[s_idx],
                .include_dirs = (const char *const *)pkg_incs[ni].dirs,
                .include_dir_count = pkg_incs[ni].count,
            };
            s_idx++;
        }
    }
    if (selected_bin != nullptr) {
        char bpath[PATH_MAX];
        snprintf(bpath, sizeof(bpath), "%s/%s", root->root_dir, selected_bin->entry);
        owned_paths[s_idx] = pkg_xstrdup(bpath);
        sources[s_idx] = (ScFrontendSource){
            .path = owned_paths[s_idx],
            .include_dirs = (const char *const *)pkg_incs[g.root_index].dirs,
            .include_dir_count = pkg_incs[g.root_index].count,
        };
        s_idx++;
    }

    const ScFrontendOptions fopts = {
        .sources = sources,
        .source_count = s_idx,
        .include_dirs = o->include_dirs,
        .include_dir_count = o->include_dir_count,
        .target = &o->target,
        .diagnostics = err,
        .werror = werror,
        .recursion_limit = o->recursion_limit,
    };

    ScFrontend fe = {};
    sc_frontend_init(&fe, &fopts);
    bool ok = sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED;

    if (ok && do_build && selected_bin != nullptr) {
        char default_out[PATH_MAX];
        const char *out_path = o->output_path;
        if (out_path == nullptr) {
            char target_dir[PATH_MAX];
            snprintf(target_dir, sizeof(target_dir), "%s/target", root->root_dir);
            if (!sc_pkg_mkdir_p(target_dir, 0755, errbuf, sizeof(errbuf))) {
                fprintf(err, "error[SC0901]: %s\n", errbuf);
                ok = false;
            } else {
                snprintf(default_out, sizeof(default_out), "%s/%s", target_dir, selected_bin->name);
                out_path = default_out;
            }
        }
        if (ok) {
            if (backend == SC_BACKEND_NATIVE) {
                const ScNativeOptions native = {
                    .trap_overflow = trap_overflow,
                    .debug_info = o->debug_info,
                    .fp_reassociate = o->fp_reassociate,
                    .retain_bounds_checks = o->retain_bounds_checks,
                };
                ScNativeImage image = {};
                char lerr[512] = {};
                const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
                ok = false;
                switch (sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                                          &native, &image, lerr, sizeof(lerr))) {
                case SC_NATIVE_OK:
                    ok = sc_native_write_executable(&image, &o->target, &fe.intern, &fe.sources,
                                                    o->debug_info, out_path);
                    if (!ok) sc_diag_error(&fe.diag, "SC0803", nowhere, "native cross-linker failed to write executable");
                    break;
                case SC_NATIVE_LOWERING_FAILED: break;
                case SC_NATIVE_ENCODING_FAILED:
                    sc_diag_error(&fe.diag, "SC0802", nowhere, "native machine-code encoder failed");
                    break;
                case SC_NATIVE_FOREIGN_OBJECT_FAILED: sc_diag_error(&fe.diag, "SC0804", nowhere, lerr); break;
                case SC_NATIVE_RESOLUTION_FAILED: sc_diag_error(&fe.diag, "SC0805", nowhere, lerr); break;
                }
                sc_native_image_destroy(&image);
            } else {
                const char *strict = getenv("SC_BACKEND_WERROR");
                const ScCBackendOptions cb = {
                    .compiler = "/opt/fil/bin/filcc",
                    .filc = true,
                    .warnings_as_errors = strict != nullptr && strcmp(strict, "1") == 0,
                    .trap_overflow = trap_overflow,
                    .debug_info = o->debug_info,
                    .output_path = out_path,
                };
                ok = sc_cbackend_build(&fe, &cb);
            }
        }
        if (ok) {
            fprintf(out, "built '%s' (%s, effective_safety=%s) -> %s\n",
                    selected_bin->name,
                    backend == SC_BACKEND_NATIVE ? "native" : "filcc",
                    sc_pkg_safety_str(g.effective_safety),
                    out_path);
        }
    } else if (ok) {
        fprintf(out, "%s '%s' (%zu package(s), %zu TU(s), effective_safety=%s)\n",
                do_build ? "built library" : "checked",
                root->manifest.name, g.count, s_idx,
                sc_pkg_safety_str(g.effective_safety));
    }

    sc_frontend_destroy(&fe);
    for (size_t i = 0; i < s_idx; ++i) free(owned_paths[i]);
    free(owned_paths);
    free(sources);
    for (size_t i = 0; i < g.count; ++i) {
        for (size_t j = 0; j < pkg_incs[i].count; ++j) free(pkg_incs[i].dirs[j]);
        free(pkg_incs[i].dirs);
    }
    free(pkg_incs);
    sc_pkg_graph_destroy(&g);
    return ok ? 0 : 1;
}

int sc_pkg_run(const ScDriverOptions *o, FILE *out, FILE *err) {
    switch (o->pkg_subcmd) {
    case SC_PKG_INIT:   return cmd_init(o, out, err);
    case SC_PKG_FETCH:  return cmd_fetch(o, out, err);
    case SC_PKG_VERIFY: return cmd_verify(o, out, err);
    case SC_PKG_CHECK:  return cmd_check_or_build(o, false, out, err);
    case SC_PKG_BUILD:  return cmd_check_or_build(o, true, out, err);
    case SC_PKG_NONE:   break;
    }
    fprintf(err, "error[SC0001]: missing or unknown 'pkg' subcommand (expected init, fetch, verify, check, build)\n");
    return 2;
}
