#define _XOPEN_SOURCE 700

#include "pkg/pkg.h"
#include "pkg/cache.h"
#include "pkg/graph.h"
#include "pkg/index.h"
#include "pkg/lockfile.h"
#include "pkg/pack.h"
#include "pkg/registry.h"
#include "pkg/resolve.h"
#include "pkg/semver.h"
#include "backend/native.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "driver/version.h"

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
        .refresh_index = !o->pkg_locked,
        .honor_lockfile = o->pkg_locked,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    if (o->pkg_locked) {
        if (!verify_lockfile_if_required(g.nodes[g.root_index].root_dir, &g, true, true, err)) {
            sc_pkg_graph_destroy(&g);
            return 1;
        }
        fprintf(out, "fetched %zu locked package(s), effective_safety=%s\n",
                g.count, sc_pkg_safety_str(g.effective_safety));
        sc_pkg_graph_destroy(&g);
        return 0;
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

static int cmd_update(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = true,
        .allow_file_urls = o->pkg_allow_file_url,
        .refresh_index = true,
        .honor_lockfile = false,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0905]: %s\n", errbuf);
        return 1;
    }
    char lock_path[PATH_MAX];
    snprintf(lock_path, sizeof(lock_path), "%s/safec23.lock", g.nodes[g.root_index].root_dir);
    if (!sc_pkg_lockfile_write(lock_path, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0904]: %s\n", errbuf);
        sc_pkg_graph_destroy(&g);
        return 1;
    }
    fprintf(out, "updated %zu package(s), effective_safety=%s, wrote %s\n",
            g.count, sc_pkg_safety_str(g.effective_safety), lock_path);
    sc_pkg_graph_destroy(&g);
    return 0;
}

static int cmd_verify(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = false,
        .allow_file_urls = o->pkg_allow_file_url,
        .refresh_index = false,
        .honor_lockfile = true,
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

static int cmd_check_or_build_impl(const ScDriverOptions *o, bool do_build, bool allow_fetch_resolve,
                                   FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = allow_fetch_resolve,
        .allow_file_urls = o->pkg_allow_file_url,
        .refresh_index = allow_fetch_resolve,
        .honor_lockfile = !allow_fetch_resolve,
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

    /* Assemble per-package private [filc_c] bridge compilation units & allowlisted sys libs. */
    PkgIncludeSet *pkg_c_incs = calloc(g.count, sizeof(*pkg_c_incs));
    if (pkg_c_incs == nullptr) abort();
    size_t bridge_unit_count = 0;
    const char *sys_libs[SC_MAX_FILC_SYS_LIBS] = {};
    size_t sys_lib_count = 0;
    for (size_t t = 0; t < g.topo_count; ++t) {
        size_t ni = g.topo_order[t];
        const ScPkgNode *n = &g.nodes[ni];
        if (!n->manifest.has_filc_c) continue;
        for (size_t j = 0; j < n->manifest.filc_c_include_dir_count; ++j) {
            char cdir[PATH_MAX];
            snprintf(cdir, sizeof(cdir), "%s/%s", n->root_dir, n->manifest.filc_c_include_dirs[j]);
            add_unique_dir(&pkg_c_incs[ni], cdir);
        }
        bridge_unit_count += n->manifest.filc_c_source_count;
        for (size_t l = 0; l < n->manifest.filc_c_sys_lib_count; ++l) {
            const char *lib = n->manifest.filc_c_sys_libs[l];
            bool dup = false;
            for (size_t k = 0; k < sys_lib_count; ++k) {
                if (strcmp(sys_libs[k], lib) == 0) { dup = true; break; }
            }
            if (!dup) {
                if (sys_lib_count >= SC_MAX_FILC_SYS_LIBS) {
                    fprintf(err, "error[SC0801]: transitive [filc_c].filc_sys_libs count exceeds limit (%zu)\n",
                            SC_MAX_FILC_SYS_LIBS);
                    for (size_t i = 0; i < g.count; ++i) {
                        for (size_t j = 0; j < pkg_incs[i].count; ++j) free(pkg_incs[i].dirs[j]);
                        free(pkg_incs[i].dirs);
                        for (size_t j = 0; j < pkg_c_incs[i].count; ++j) free(pkg_c_incs[i].dirs[j]);
                        free(pkg_c_incs[i].dirs);
                    }
                    free(pkg_incs);
                    free(pkg_c_incs);
                    sc_pkg_graph_destroy(&g);
                    return 1;
                }
                sys_libs[sys_lib_count++] = lib;
            }
        }
    }
    if (bridge_unit_count > SC_MAX_FILC_BRIDGE_UNITS) {
        fprintf(err, "error[SC0801]: [filc_c] bridge C source count (%zu) exceeds limit (%zu)\n",
                bridge_unit_count, SC_MAX_FILC_BRIDGE_UNITS);
        for (size_t i = 0; i < g.count; ++i) {
            for (size_t j = 0; j < pkg_incs[i].count; ++j) free(pkg_incs[i].dirs[j]);
            free(pkg_incs[i].dirs);
            for (size_t j = 0; j < pkg_c_incs[i].count; ++j) free(pkg_c_incs[i].dirs[j]);
            free(pkg_c_incs[i].dirs);
        }
        free(pkg_incs);
        free(pkg_c_incs);
        sc_pkg_graph_destroy(&g);
        return 1;
    }

    ScFilcBridgeUnit *bridge_units = bridge_unit_count > 0 ? calloc(bridge_unit_count, sizeof(*bridge_units)) : nullptr;
    char **owned_bridge_paths = bridge_unit_count > 0 ? calloc(bridge_unit_count, sizeof(*owned_bridge_paths)) : nullptr;
    if (bridge_unit_count > 0 && (bridge_units == nullptr || owned_bridge_paths == nullptr)) abort();
    size_t b_idx = 0;
    for (size_t t = 0; t < g.topo_count; ++t) {
        size_t ni = g.topo_order[t];
        const ScPkgNode *n = &g.nodes[ni];
        if (!n->manifest.has_filc_c) continue;
        for (size_t j = 0; j < n->manifest.filc_c_source_count; ++j) {
            char cpath[PATH_MAX];
            snprintf(cpath, sizeof(cpath), "%s/%s", n->root_dir, n->manifest.filc_c_sources[j]);
            owned_bridge_paths[b_idx] = pkg_xstrdup(cpath);
            bridge_units[b_idx] = (ScFilcBridgeUnit){
                .c_source = owned_bridge_paths[b_idx],
                .c_include_dirs = (const char *const *)pkg_c_incs[ni].dirs,
                .c_include_dir_count = pkg_c_incs[ni].count,
                .package = (uint32_t)ni,
            };
            b_idx++;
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
        for (size_t i = 0; i < b_idx; ++i) free(owned_bridge_paths[i]);
        free(owned_bridge_paths);
        free(bridge_units);
        for (size_t i = 0; i < g.count; ++i) {
            for (size_t j = 0; j < pkg_incs[i].count; ++j) free(pkg_incs[i].dirs[j]);
            free(pkg_incs[i].dirs);
            for (size_t j = 0; j < pkg_c_incs[i].count; ++j) free(pkg_c_incs[i].dirs[j]);
            free(pkg_c_incs[i].dirs);
        }
        free(pkg_incs);
        free(pkg_c_incs);
        sc_pkg_graph_destroy(&g);
        return 1;
    }

    ScFrontendSource *sources = calloc(total_sources, sizeof(*sources));
    char **owned_paths = calloc(total_sources, sizeof(*owned_paths));
    uint32_t *tu_packages = calloc(total_sources, sizeof(*tu_packages));
    if (sources == nullptr || owned_paths == nullptr || tu_packages == nullptr) abort();

    size_t s_idx = 0;
    for (size_t t = 0; t < g.topo_count; ++t) {
        size_t ni = g.topo_order[t];
        const ScPkgNode *n = &g.nodes[ni];
        if (!n->manifest.has_lib) continue;
        const char *const *fc_syms =
            (n->manifest.safety == SC_PKG_SAFETY_FILC_C && n->manifest.has_filc_c)
                ? (const char *const *)n->manifest.filc_c_exported_symbols
                : nullptr;
        size_t fc_sym_count =
            (n->manifest.safety == SC_PKG_SAFETY_FILC_C && n->manifest.has_filc_c)
                ? n->manifest.filc_c_exported_symbol_count
                : 0;
        for (size_t j = 0; j < n->manifest.lib_source_count; ++j) {
            char fpath[PATH_MAX];
            snprintf(fpath, sizeof(fpath), "%s/%s", n->root_dir, n->manifest.lib_sources[j]);
            owned_paths[s_idx] = pkg_xstrdup(fpath);
            tu_packages[s_idx] = (uint32_t)ni;
            sources[s_idx] = (ScFrontendSource){
                .path = owned_paths[s_idx],
                .include_dirs = (const char *const *)pkg_incs[ni].dirs,
                .include_dir_count = pkg_incs[ni].count,
                .filc_extern_symbols = fc_syms,
                .filc_extern_symbol_count = fc_sym_count,
            };
            s_idx++;
        }
    }
    if (selected_bin != nullptr) {
        char bpath[PATH_MAX];
        snprintf(bpath, sizeof(bpath), "%s/%s", root->root_dir, selected_bin->entry);
        owned_paths[s_idx] = pkg_xstrdup(bpath);
        tu_packages[s_idx] = (uint32_t)g.root_index;
        const char *const *fc_syms =
            (root->manifest.safety == SC_PKG_SAFETY_FILC_C && root->manifest.has_filc_c)
                ? (const char *const *)root->manifest.filc_c_exported_symbols
                : nullptr;
        size_t fc_sym_count =
            (root->manifest.safety == SC_PKG_SAFETY_FILC_C && root->manifest.has_filc_c)
                ? root->manifest.filc_c_exported_symbol_count
                : 0;
        sources[s_idx] = (ScFrontendSource){
            .path = owned_paths[s_idx],
            .include_dirs = (const char *const *)pkg_incs[g.root_index].dirs,
            .include_dir_count = pkg_incs[g.root_index].count,
            .filc_extern_symbols = fc_syms,
            .filc_extern_symbol_count = fc_sym_count,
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
    /* Type checking merges tags repeated across packages, so keep the parsed
     * declarations that show which package saw each definition. */
    ScDecl **parsed_decls = nullptr;
    size_t parsed_decl_count = 0;
    if (b_idx > 0 && sc_frontend_run(&fe, SC_STAGE_PARSED) == SC_STAGE_PARSED && fe.tu.decl_count > 0) {
        parsed_decl_count = fe.tu.decl_count;
        parsed_decls = calloc(parsed_decl_count, sizeof(*parsed_decls));
        if (parsed_decls == nullptr) abort();
        memcpy(parsed_decls, fe.tu.decls, parsed_decl_count * sizeof(*parsed_decls));
    }
    bool ok = sc_frontend_complete(&fe);
    const ScFilcBridgeAbi bridge_abi = {
        .intern = &fe.intern,
        .sema = &fe.sema,
        .tu = &fe.tu,
        .tu_packages = tu_packages,
        .parsed_decls = parsed_decls,
        .parsed_decl_count = parsed_decl_count,
    };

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
                    .filc_bridge_abi = &bridge_abi,
                    .filc_bridge_units = bridge_units,
                    .filc_bridge_unit_count = b_idx,
                    .filc_sys_libs = sys_libs,
                    .filc_sys_lib_count = sys_lib_count,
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
        if (b_idx > 0 || sys_lib_count > 0) {
            ok = sc_cbackend_check_filc_bridges(&fe.diag, &bridge_abi, bridge_units, b_idx, sys_libs, sys_lib_count);
        }
        if (ok) {
            fprintf(out, "%s '%s' (%zu package(s), %zu TU(s), effective_safety=%s)\n",
                    do_build ? "built library" : "checked",
                    root->manifest.name, g.count, s_idx,
                    sc_pkg_safety_str(g.effective_safety));
        }
    }

    sc_frontend_destroy(&fe);
    free(parsed_decls);
    free(tu_packages);
    for (size_t i = 0; i < b_idx; ++i) free(owned_bridge_paths[i]);
    free(owned_bridge_paths);
    free(bridge_units);
    for (size_t i = 0; i < s_idx; ++i) free(owned_paths[i]);
    free(owned_paths);
    free(sources);
    for (size_t i = 0; i < g.count; ++i) {
        for (size_t j = 0; j < pkg_incs[i].count; ++j) free(pkg_incs[i].dirs[j]);
        free(pkg_incs[i].dirs);
        for (size_t j = 0; j < pkg_c_incs[i].count; ++j) free(pkg_c_incs[i].dirs[j]);
        free(pkg_c_incs[i].dirs);
    }
    free(pkg_incs);
    free(pkg_c_incs);
    sc_pkg_graph_destroy(&g);
    return ok ? 0 : 1;
}

static int cmd_check_or_build(const ScDriverOptions *o, bool do_build, FILE *out, FILE *err) {
    return cmd_check_or_build_impl(o, do_build, false, out, err);
}

static void print_tree_node(const ScPkgGraph *g, size_t idx, const char *prefix,
                            bool is_root, bool is_last, bool *expanded, FILE *out) {
    const ScPkgNode *n = &g->nodes[idx];
    bool already = expanded[idx];
    if (is_root) {
        fprintf(out, "%s v%s [%s]\n", n->manifest.name, n->manifest.version,
                sc_pkg_safety_str(n->manifest.safety));
    } else {
        fprintf(out, "%s%s%s v%s [%s]%s\n",
                prefix,
                is_last ? "└── " : "├── ",
                n->manifest.name,
                n->manifest.version,
                sc_pkg_safety_str(n->manifest.safety),
                already ? " (*)" : "");
    }
    if (already) return;
    expanded[idx] = true;

    char next_prefix[512];
    if (is_root) {
        next_prefix[0] = '\0';
    } else {
        snprintf(next_prefix, sizeof(next_prefix), "%s%s", prefix, is_last ? "    " : "│   ");
    }
    for (size_t d = 0; d < n->dep_count; ++d) {
        print_tree_node(g, n->dep_indices[d], next_prefix, false, d + 1 == n->dep_count, expanded, out);
    }
}

static int cmd_tree(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = false,
        .allow_file_urls = o->pkg_allow_file_url,
        .refresh_index = false,
        .honor_lockfile = true,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    if (!verify_lockfile_if_required(g.nodes[g.root_index].root_dir, &g, o->pkg_locked, false, err)) {
        sc_pkg_graph_destroy(&g);
        return 1;
    }
    bool expanded[SC_PKG_MAX_PACKAGES] = {};
    print_tree_node(&g, g.root_index, "", true, true, expanded, out);
    sc_pkg_graph_destroy(&g);
    return 0;
}

static int cmd_audit(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    ScPkgResolveOpts ropts = {
        .allow_fetch = false,
        .allow_file_urls = o->pkg_allow_file_url,
        .refresh_index = false,
        .honor_lockfile = true,
    };
    ScPkgGraph g = {};
    char errbuf[512] = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    if (!verify_lockfile_if_required(g.nodes[g.root_index].root_dir, &g, o->pkg_locked, false, err)) {
        sc_pkg_graph_destroy(&g);
        return 1;
    }

    fprintf(out, "effective_safety: %s\n", sc_pkg_safety_str(g.effective_safety));

    /* List every filc-c package in deterministic sorted order by name. */
    size_t fc_indices[SC_PKG_MAX_PACKAGES];
    size_t fc_count = 0;
    for (size_t i = 0; i < g.count; ++i) {
        if (g.nodes[i].manifest.safety == SC_PKG_SAFETY_FILC_C) fc_indices[fc_count++] = i;
    }
    for (size_t a = 0; a < fc_count; ++a) {
        for (size_t b = a + 1; b < fc_count; ++b) {
            if (strcmp(g.nodes[fc_indices[a]].manifest.name, g.nodes[fc_indices[b]].manifest.name) > 0) {
                size_t t = fc_indices[a]; fc_indices[a] = fc_indices[b]; fc_indices[b] = t;
            }
        }
    }
    if (fc_count == 0) {
        fprintf(out, "filc-c packages: none\n");
    } else {
        fprintf(out, "filc-c packages (%zu):\n", fc_count);
        for (size_t k = 0; k < fc_count; ++k) {
            const ScPkgNode *n = &g.nodes[fc_indices[k]];
            fprintf(out, "  - %s v%s (%s)\n", n->manifest.name, n->manifest.version, n->source);
            fprintf(out, "    c_sources: [");
            for (size_t s = 0; s < n->manifest.filc_c_source_count; ++s) {
                if (s > 0) fputs(", ", out);
                fputs(n->manifest.filc_c_sources[s], out);
            }
            fputs("]\n", out);
            fprintf(out, "    exported_symbols: [");
            for (size_t s = 0; s < n->manifest.filc_c_exported_symbol_count; ++s) {
                if (s > 0) fputs(", ", out);
                fputs(n->manifest.filc_c_exported_symbols[s], out);
            }
            fputs("]\n", out);
            if (n->manifest.filc_c_sys_lib_count > 0) {
                fprintf(out, "    filc_sys_libs: [");
                for (size_t s = 0; s < n->manifest.filc_c_sys_lib_count; ++s) {
                    if (s > 0) fputs(", ", out);
                    fputs(n->manifest.filc_c_sys_libs[s], out);
                }
                fputs("]\n", out);
            }
        }
    }

    /* Check safec23.lock for any pinned yanked versions against the sparse index. */
    size_t yanked_count = 0;
    char lock_path[PATH_MAX];
    snprintf(lock_path, sizeof(lock_path), "%s/safec23.lock", g.nodes[g.root_index].root_dir);
    struct stat st;
    if (lstat(lock_path, &st) == 0 && S_ISREG(st.st_mode)) {
        ScPkgLockfile lf = {};
        char lf_err[256] = {};
        char cache_root[PATH_MAX] = {};
        if (sc_pkg_lockfile_read(lock_path, &lf, lf_err, sizeof(lf_err)) &&
            sc_pkg_cache_root(cache_root, sizeof(cache_root), lf_err, sizeof(lf_err))) {
            for (size_t i = 0; i < lf.package_count; ++i) {
                const ScPkgLockEntry *le = &lf.packages[i];
                if (strncmp(le->source, "sparse+", 7) != 0) continue;
                char base_url[PATH_MAX];
                if (!sc_pkg_index_normalize_url(le->source, o->pkg_allow_file_url,
                                                base_url, sizeof(base_url), nullptr, 0,
                                                lf_err, sizeof(lf_err))) {
                    continue;
                }
                ScPkgIndexPkg ipkg = {};
                /* Refresh index metadata if reachable so newly yanked releases are detected;
                 * fall back to cached index if offline. */
                bool loaded = sc_pkg_index_load_pkg(cache_root, base_url, le->name,
                                                    o->pkg_allow_file_url, true, &ipkg,
                                                    lf_err, sizeof(lf_err));
                if (!loaded) {
                    loaded = sc_pkg_index_load_pkg(cache_root, base_url, le->name,
                                                   o->pkg_allow_file_url, false, &ipkg,
                                                   lf_err, sizeof(lf_err));
                }
                if (loaded) {
                    for (size_t e = 0; e < ipkg.count; ++e) {
                        if (strcmp(ipkg.entries[e].vers, le->version) == 0 && ipkg.entries[e].yanked) {
                            fprintf(out, "WARNING: yanked version pinned in safec23.lock: %s v%s (%s)\n",
                                    le->name, le->version, le->source);
                            yanked_count++;
                            break;
                        }
                    }
                    sc_pkg_index_pkg_destroy(&ipkg);
                }
            }
            sc_pkg_lockfile_destroy(&lf);
        }
    }
    if (yanked_count == 0) {
        fprintf(out, "yanked packages: none\n");
    }

    sc_pkg_graph_destroy(&g);
    return 0;
}

static int cmd_pack(const ScDriverOptions *o, FILE *out, FILE *err) {
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    char errbuf[512] = {};
    /* Before the check, which would ask for a registry that cannot help. It reports an invalid manifest. */
    ScPkgManifestOpts mopts = { .allow_file_urls = o->pkg_allow_file_url };
    ScPkgManifest m = {};
    if (sc_pkg_manifest_load(dir, &mopts, &m, errbuf, sizeof(errbuf))) {
        bool one_registry = sc_pkg_manifest_one_registry(&m, errbuf, sizeof(errbuf));
        sc_pkg_manifest_destroy(&m);
        if (!one_registry) {
            fprintf(err, "error[SC0903]: %s\n", errbuf);
            return 1;
        }
    }

    /* Run safec23 pkg check first so invalid manifests/code cannot be packed. */
    int chk = cmd_check_or_build(o, false, out, err);
    if (chk != 0) return chk;

    ScPkgPackResult res = {};
    if (!sc_pkg_pack(dir, o->output_path, o->pkg_allow_file_url, &res, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0901]: %s\n", errbuf);
        return 1;
    }
    fprintf(out, "packed archive: %s\n", res.tgz_path);
    fprintf(out, "sha256 file: %s\n", res.sha256_path);
    fprintf(out, "archive_sha256: %s\n", res.archive_sha256);
    fprintf(out, "tree_sha256: %s\n", res.tree_sha256);
    fprintf(out, "index_json: %s\n", res.index_json_line);
    sc_pkg_pack_result_destroy(&res);
    return 0;
}

static bool write_atomic_manifest(const char *path, const char *data, size_t len, FILE *err) {
    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.XXXXXX", path);
    if (n <= 0 || (size_t)n >= sizeof(tmp)) return false;
    int fd = mkstemp(tmp);
    if (fd < 0) {
        fprintf(err, "error[SC0901]: cannot create temp manifest '%s'\n", tmp);
        return false;
    }
    size_t off = 0;
    bool ok = true;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        off += (size_t)w;
    }
    if (close(fd) != 0) ok = false;
    if (!ok || rename(tmp, path) != 0) {
        unlink(tmp);
        fprintf(err, "error[SC0901]: cannot atomically update '%s'\n", path);
        return false;
    }
    return true;
}

static int cmd_add(const ScDriverOptions *o, FILE *out, FILE *err) {
    if (o->input_count != 1) {
        fprintf(err, "error[SC0902]: 'pkg add' expects a single dependency spec (<name>[@<req>])\n");
        return 2;
    }
    const char *dir = (o->pkg_dir != nullptr && o->pkg_dir[0] != '\0') ? o->pkg_dir : ".";
    const char *spec = o->inputs[0];
    char dep_name[128] = {};
    const char *req_str = o->pkg_version;
    const char *at = strchr(spec, '@');
    if (at != nullptr) {
        size_t nlen = (size_t)(at - spec);
        if (nlen == 0 || nlen >= sizeof(dep_name)) {
            fprintf(err, "error[SC0902]: invalid dependency spec '%s'\n", spec);
            return 2;
        }
        memcpy(dep_name, spec, nlen);
        dep_name[nlen] = '\0';
        if (req_str == nullptr && at[1] != '\0') req_str = at + 1;
    } else {
        if (strlen(spec) >= sizeof(dep_name)) {
            fprintf(err, "error[SC0902]: invalid dependency name '%s'\n", spec);
            return 2;
        }
        strcpy(dep_name, spec);
    }
    if (!sc_pkg_valid_name(dep_name)) {
        fprintf(err, "error[SC0902]: invalid dependency name '%s'\n", dep_name);
        return 2;
    }

    char errbuf[512] = {};
    ScPkgManifestOpts mopts = { .allow_file_urls = o->pkg_allow_file_url };
    ScPkgManifest m = {};
    if (!sc_pkg_manifest_load(dir, &mopts, &m, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0903]: %s\n", errbuf);
        return 1;
    }
    for (size_t i = 0; i < m.dep_count; ++i) {
        if (strcmp(m.deps[i].name, dep_name) == 0) {
            fprintf(err, "error[SC0902]: dependency '%s' is already declared in safec23.toml\n", dep_name);
            sc_pkg_manifest_destroy(&m);
            return 1;
        }
    }

    char auto_req[128] = {};
    char dep_line[512] = {};
    if (o->pkg_dep_path != nullptr) {
        snprintf(dep_line, sizeof(dep_line), "%s = { path = \"%s\" }\n", dep_name, o->pkg_dep_path);
    } else {
        if (req_str == nullptr) {
            char cache_root[PATH_MAX], base_url[PATH_MAX];
            if (!sc_pkg_cache_root(cache_root, sizeof(cache_root), errbuf, sizeof(errbuf)) ||
                !sc_pkg_manifest_resolve_registry(&m, o->pkg_registry, o->pkg_allow_file_url,
                                                  base_url, sizeof(base_url), nullptr, 0,
                                                  errbuf, sizeof(errbuf))) {
                fprintf(err, "error[SC0905]: %s\n", errbuf);
                sc_pkg_manifest_destroy(&m);
                return 1;
            }
            ScPkgIndexPkg ipkg = {};
            if (!sc_pkg_index_load_pkg(cache_root, base_url, dep_name, o->pkg_allow_file_url,
                                       true, &ipkg, errbuf, sizeof(errbuf))) {
                fprintf(err, "error[SC0905]: %s\n", errbuf);
                sc_pkg_manifest_destroy(&m);
                return 1;
            }
            ScSemver best_v = {};
            bool have_best = false;
            char best_str[96] = {};
            ScPkgRejects rejects = {};
            const ScPkgIndexEntry *prerelease = nullptr;
            bool require_pure = m.safety == SC_PKG_SAFETY_PURE;
            for (size_t i = 0; i < ipkg.count; ++i) {
                const ScPkgIndexEntry *e = &ipkg.entries[i];
                ScSemver cand = {};
                if (!sc_semver_parse(e->vers, &cand, nullptr, 0)) continue;
                if (cand.prerelease_count > 0) {
                    if (!e->yanked) prerelease = e;
                    sc_semver_destroy(&cand);
                    continue;
                }
                if (sc_pkg_reject_note(&rejects, e, require_pure, false)) {
                    sc_semver_destroy(&cand);
                    continue;
                }
                if (!have_best || sc_semver_cmp(&cand, &best_v) > 0) {
                    if (have_best) sc_semver_destroy(&best_v);
                    best_v = cand;
                    have_best = true;
                    snprintf(best_str, sizeof(best_str), "%s", e->vers);
                } else {
                    sc_semver_destroy(&cand);
                }
            }
            if (have_best) sc_semver_destroy(&best_v);
            if (!have_best) {
                /* Rejected from index metadata alone: no tarball has been requested. */
                if (sc_pkg_reject_format(&rejects, dep_name, m.name, true, errbuf, sizeof(errbuf))) {
                    fprintf(err, "error[SC0905]: %s\n", errbuf);
                } else if (prerelease != nullptr) {
                    fprintf(err, "error[SC0905]: package '%s' has only pre-release versions; request one explicitly (e.g. '%s@=%s')\n",
                            dep_name, dep_name, prerelease->vers);
                } else {
                    fprintf(err, "error[SC0905]: no version of package '%s' found in registry\n", dep_name);
                }
                sc_pkg_index_pkg_destroy(&ipkg);
                sc_pkg_manifest_destroy(&m);
                return 1;
            }
            sc_pkg_index_pkg_destroy(&ipkg);
            snprintf(auto_req, sizeof(auto_req), "^%s", best_str);
            req_str = auto_req;
        } else {
            ScSemverReq chk = {};
            if (!sc_semver_req_parse(req_str, &chk, errbuf, sizeof(errbuf))) {
                fprintf(err, "error[SC0905]: %s\n", errbuf);
                sc_pkg_manifest_destroy(&m);
                return 2;
            }
            sc_semver_req_destroy(&chk);
        }
        if (o->pkg_registry != nullptr) {
            snprintf(dep_line, sizeof(dep_line), "%s = { version = \"%s\", registry = \"%s\" }\n",
                     dep_name, req_str, o->pkg_registry);
        } else {
            snprintf(dep_line, sizeof(dep_line), "%s = \"%s\"\n", dep_name, req_str);
        }
    }
    sc_pkg_manifest_destroy(&m);

    char manifest_path[PATH_MAX];
    snprintf(manifest_path, sizeof(manifest_path), "%s/safec23.toml", dir);
    FILE *fp = fopen(manifest_path, "rb");
    if (fp == nullptr) {
        fprintf(err, "error[SC0901]: cannot open '%s'\n", manifest_path);
        return 1;
    }
    fseek(fp, 0, SEEK_END);
    long flen = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (flen < 0 || flen > 1024 * 1024) { fclose(fp); return 1; }
    size_t orig_len = (size_t)flen;
    char *orig = malloc(orig_len + 1);
    if (orig == nullptr) abort();
    if (orig_len > 0 && fread(orig, 1, orig_len, fp) != orig_len) {
        fclose(fp); free(orig); return 1;
    }
    fclose(fp);
    orig[orig_len] = '\0';

    /* Insert under existing [dependencies] section or append a new [dependencies] section. */
    const char *sec = nullptr;
    const char *scan = orig;
    while (*scan != '\0') {
        if (strncmp(scan, "[dependencies]", 14) == 0 &&
            (scan == orig || scan[-1] == '\n') &&
            (scan[14] == '\n' || scan[14] == '\r' || scan[14] == ' ' || scan[14] == '\t' || scan[14] == '\0')) {
            sec = scan;
            break;
        }
        scan++;
    }

    size_t add_len = strlen(dep_line);
    char *updated = malloc(orig_len + add_len + 32);
    if (updated == nullptr) abort();
    size_t ulen = 0;
    if (sec != nullptr) {
        const char *nl = strchr(sec, '\n');
        size_t insert_at = nl != nullptr ? (size_t)(nl - orig) + 1 : orig_len;
        memcpy(updated, orig, insert_at);
        ulen = insert_at;
        if (nl == nullptr && ulen > 0 && updated[ulen - 1] != '\n') updated[ulen++] = '\n';
        memcpy(updated + ulen, dep_line, add_len);
        ulen += add_len;
        memcpy(updated + ulen, orig + insert_at, orig_len - insert_at);
        ulen += orig_len - insert_at;
    } else {
        memcpy(updated, orig, orig_len);
        ulen = orig_len;
        if (ulen > 0 && updated[ulen - 1] != '\n') updated[ulen++] = '\n';
        static const char HDR[] = "\n[dependencies]\n";
        memcpy(updated + ulen, HDR, sizeof(HDR) - 1);
        ulen += sizeof(HDR) - 1;
        memcpy(updated + ulen, dep_line, add_len);
        ulen += add_len;
    }
    updated[ulen] = '\0';

    if (!write_atomic_manifest(manifest_path, updated, ulen, err)) {
        free(updated);
        free(orig);
        return 1;
    }
    free(updated);

    /* Resolve, fetch, and write safec23.lock; rollback manifest on failure. */
    ScPkgResolveOpts ropts = {
        .allow_fetch = true,
        .allow_file_urls = o->pkg_allow_file_url,
        .refresh_index = true,
        .honor_lockfile = false,
    };
    ScPkgGraph g = {};
    if (!sc_pkg_graph_resolve(dir, &ropts, &g, errbuf, sizeof(errbuf))) {
        (void)write_atomic_manifest(manifest_path, orig, orig_len, err);
        free(orig);
        fprintf(err, "error[SC0905]: %s\n", errbuf);
        return 1;
    }
    char lock_path[PATH_MAX];
    snprintf(lock_path, sizeof(lock_path), "%s/safec23.lock", g.nodes[g.root_index].root_dir);
    if (!sc_pkg_lockfile_write(lock_path, &g, errbuf, sizeof(errbuf))) {
        (void)write_atomic_manifest(manifest_path, orig, orig_len, err);
        free(orig);
        sc_pkg_graph_destroy(&g);
        fprintf(err, "error[SC0904]: %s\n", errbuf);
        return 1;
    }
    free(orig);
    fprintf(out, "added '%s' (%s), effective_safety=%s, updated %s\n",
            dep_name, o->pkg_dep_path ? o->pkg_dep_path : req_str,
            sc_pkg_safety_str(g.effective_safety), lock_path);
    sc_pkg_graph_destroy(&g);
    return 0;
}

typedef struct RegCheckCtx {
    const ScDriverOptions *opts;
    FILE *out;
    FILE *err;
} RegCheckCtx;

static bool registry_add_check_cb(const char *pkg_dir, bool allow_file_urls, void *ctx,
                                  char *err, size_t err_cap) {
    const RegCheckCtx *rc = (const RegCheckCtx *)ctx;
    ScDriverOptions sub = *rc->opts;
    sub.pkg_dir = pkg_dir;
    sub.pkg_locked = false;
    sub.pkg_allow_file_url = allow_file_urls;
    sub.output_path = nullptr;
    int status = cmd_check_or_build_impl(&sub, false, true, rc->out, rc->err);
    if (status != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "package check failed for extracted archive");
        return false;
    }
    return true;
}

static int cmd_registry_init(const ScDriverOptions *o, FILE *out, FILE *err) {
    if (o->input_count != 1 || o->pkg_dl_template == nullptr || o->pkg_dl_template[0] == '\0') {
        fprintf(err, "error[SC0908]: usage: safec23 pkg registry-init <dir> --dl <https-template>\n");
        return 2;
    }
    char errbuf[512] = {};
    if (!sc_pkg_registry_init(o->inputs[0], o->pkg_dl_template, o->pkg_allow_file_url, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0908]: %s\n", errbuf);
        return 1;
    }
    fprintf(out, "initialized sparse registry in %s (dl=%s)\n", o->inputs[0], o->pkg_dl_template);
    return 0;
}

static int cmd_registry_add(const ScDriverOptions *o, FILE *out, FILE *err) {
    if (o->input_count != 2) {
        fprintf(err, "error[SC0908]: usage: safec23 pkg registry-add <index-dir> <pkg-tar.gz>\n");
        return 2;
    }
    RegCheckCtx rctx = { .opts = o, .out = out, .err = err };
    char name[96] = {}, ver[128] = {}, bucket[PATH_MAX] = {}, errbuf[512] = {};
    if (!sc_pkg_registry_add(o->inputs[0], o->inputs[1], o->pkg_allow_file_url,
                             registry_add_check_cb, &rctx,
                             name, sizeof(name), ver, sizeof(ver), bucket, sizeof(bucket),
                             errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0908]: %s\n", errbuf);
        return 1;
    }
    fprintf(out, "published %s v%s -> %s\n", name, ver, bucket);
    return 0;
}

static int cmd_registry_yank(const ScDriverOptions *o, FILE *out, FILE *err) {
    if (o->input_count != 3) {
        fprintf(err, "error[SC0908]: usage: safec23 pkg registry-yank <index-dir> <name> <version> [--undo]\n");
        return 2;
    }
    char errbuf[512] = {};
    if (!sc_pkg_registry_yank(o->inputs[0], o->inputs[1], o->inputs[2],
                              o->pkg_yank_undo, o->pkg_allow_file_url, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0908]: %s\n", errbuf);
        return 1;
    }
    fprintf(out, "%s %s v%s in %s\n",
            o->pkg_yank_undo ? "unyanked" : "yanked", o->inputs[1], o->inputs[2], o->inputs[0]);
    return 0;
}

static int cmd_registry_verify(const ScDriverOptions *o, FILE *out, FILE *err) {
    if (o->input_count != 1) {
        fprintf(err, "error[SC0908]: usage: safec23 pkg registry-verify <index-dir> [--tarballs <dl-dir>]\n");
        return 2;
    }
    ScPkgRegistryVerifyStats stats = {};
    char errbuf[512] = {};
    if (!sc_pkg_registry_verify(o->inputs[0], o->pkg_tarballs_dir, o->pkg_allow_file_url,
                                &stats, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0908]: %s\n", errbuf);
        return 1;
    }
    fprintf(out, "verified registry '%s': %zu package(s), %zu version(s), %zu tarball(s)\n",
            o->inputs[0], stats.package_count, stats.version_count, stats.tarball_count);
    return 0;
}

static int cmd_registry_site(const ScDriverOptions *o, FILE *out, FILE *err) {
    if (o->input_count != 1 || o->output_path == nullptr || o->output_path[0] == '\0') {
        fprintf(err, "error[SC0908]: usage: safec23 pkg registry-site <index-dir> -o <site-dir>\n");
        return 2;
    }
    ScPkgRegistrySiteStats stats = {};
    char errbuf[512] = {};
    if (!sc_pkg_registry_site(o->inputs[0], o->output_path, o->pkg_allow_file_url,
                              &stats, errbuf, sizeof(errbuf))) {
        fprintf(err, "error[SC0908]: %s\n", errbuf);
        return 1;
    }
    fprintf(out, "generated registry catalog in %s: %zu package(s), %zu version(s) (%zu pure, %zu filc-c)\n",
            o->output_path, stats.package_count, stats.version_count,
            stats.pure_packages, stats.filc_c_packages);
    return 0;
}

int sc_pkg_run(const ScDriverOptions *o, FILE *out, FILE *err) {
    switch (o->pkg_subcmd) {
    case SC_PKG_INIT:            return cmd_init(o, out, err);
    case SC_PKG_FETCH:           return cmd_fetch(o, out, err);
    case SC_PKG_VERIFY:          return cmd_verify(o, out, err);
    case SC_PKG_CHECK:           return cmd_check_or_build(o, false, out, err);
    case SC_PKG_BUILD:           return cmd_check_or_build(o, true, out, err);
    case SC_PKG_PACK:            return cmd_pack(o, out, err);
    case SC_PKG_TREE:            return cmd_tree(o, out, err);
    case SC_PKG_AUDIT:           return cmd_audit(o, out, err);
    case SC_PKG_ADD:             return cmd_add(o, out, err);
    case SC_PKG_UPDATE:          return cmd_update(o, out, err);
    case SC_PKG_REGISTRY_INIT:   return cmd_registry_init(o, out, err);
    case SC_PKG_REGISTRY_ADD:    return cmd_registry_add(o, out, err);
    case SC_PKG_REGISTRY_YANK:   return cmd_registry_yank(o, out, err);
    case SC_PKG_REGISTRY_VERIFY: return cmd_registry_verify(o, out, err);
    case SC_PKG_REGISTRY_SITE:   return cmd_registry_site(o, out, err);
    case SC_PKG_NONE:            break;
    }
    fprintf(err, "error[SC0001]: missing or unknown 'pkg' subcommand\n");
    return 2;
}
