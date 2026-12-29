#define _POSIX_C_SOURCE 200809L
#include "driver/library.h"

#include "codegen/emit_c23.h"
#include "driver/output.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* SC_LIB_ and the header's file name, with every other character an underscore. */
static char *header_guard(const char *path) {
    static constexpr char prefix[] = "SC_LIB_";
    const char *slash = strrchr(path, '/');
    const char *name = slash != nullptr ? slash + 1 : path;
    size_t length = strlen(name);
    char *guard = malloc(sizeof prefix + length);
    if (guard == nullptr) abort();
    memcpy(guard, prefix, sizeof prefix - 1);
    char *out = guard + sizeof prefix - 1;
    for (size_t i = 0; i < length; ++i) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') out[i] = (char)(c - 'a' + 'A');
        else out[i] = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_';
    }
    out[length] = '\0';
    return guard;
}

static bool reject_main(ScFrontend *fe) {
    for (size_t i = 0; i < fe->tu.decl_count; ++i) {
        const ScDecl *d = fe->tu.decls[i];
        if ((d->kind == SC_DECL_FUNC || d->kind == SC_DECL_GLOBAL) &&
            strcmp(sc_intern_str(&fe->intern, d->name), "main") == 0) {
            sc_diag_error(&fe->diag, "SC0016", d->span, "emit-c --lib emits a library unit, which cannot declare main");
            return true;
        }
    }
    return false;
}

/* Resolve against source declarations only. In particular, a prototype's
 * resolved signature may say has_body because of a different declaration. */
static ScSymId export_definition(const ScFrontend *fe, const char *name, size_t length) {
    ScSymId found = SC_SYM_NONE;
    for (size_t i = 0; i < fe->tu.decl_count; ++i) {
        const ScDecl *d = fe->tu.decls[i];
        if (d->kind != SC_DECL_FUNC || sc_intern_len(&fe->intern, d->name) != length ||
            memcmp(sc_intern_str(&fe->intern, d->name), name, length) != 0) continue;
        const ScType *ft = d->func.resolved_signature;
        if (d->func.is_static || d->func.is_filc_extern || ft->func.is_foreign || ft->func.is_filc_extern)
            return SC_SYM_NONE;
        if (d->func.body == nullptr) continue;
        if (found != SC_SYM_NONE || !ft->func.has_body) return SC_SYM_NONE;
        found = d->name;
    }
    return found;
}

static bool export_identifier(const char *text, size_t length) {
    if (!length || isdigit((unsigned char)text[0])) return false;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] != '_' && !isalnum((unsigned char)text[i])) return false;
    }
    return true;
}

static bool read_exports(ScFrontend *fe, const char *path, bool *selected) {
    ScFileId id = sc_srcmgr_load_file(&fe->sources, path);
    const ScSourceFile *file = sc_srcmgr_get(&fe->sources, id);
    if (!file || !file->len) {
        sc_report_error(fe->diag.out, "SC0016", "unreadable or empty library export file '%s'", path);
        return false;
    }
    for (size_t start = 0, line = 1; start < file->len; ++line) {
        size_t end = start;
        while (end < file->len && file->content[end] != '\n') ++end;
        size_t length = end - start;
        if (end < file->len && length && file->content[end - 1] == '\r') --length;
        const char *name = file->content + start;
        if (!export_identifier(name, length)) {
            sc_report_error(fe->diag.out, "SC0016", "%s:%zu: expected one function identifier", path, line);
            return false;
        }
        ScSymId symbol = export_definition(fe, name, length);
        if (symbol == SC_SYM_NONE || selected[symbol]) {
            sc_report_error(fe->diag.out, "SC0016", "%s:%zu: %s", path, line,
                            symbol == SC_SYM_NONE ? "expected a unique non-static checked function definition"
                                                  : "duplicate library export");
            return false;
        }
        selected[symbol] = true;
        start = end + 1;
    }
    return true;
}

static bool public_types(ScFrontend *fe, const bool *selected) {
    ScSymId hidden = sc_library_private_type(&fe->sema, &fe->tu, selected);
    if (hidden != SC_SYM_NONE) {
        sc_report_error(fe->diag.out, "SC0016", "exported signature exposes private type '%s'",
                        sc_intern_str(&fe->intern, hidden));
        return false;
    }
    return true;
}

typedef struct SplitFile {
    const char *name;
    char *data;
    size_t size;
    FILE *stream;
    char temporary[64];
    bool staged;
} SplitFile;

/* Pin each directory as we descend. Neither a substituted parent nor a
 * symlink at the leaf can redirect comparison or publication. */
static int split_directory(char *path) {
    const int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    int dir = open(*path == '/' ? "/" : ".", flags);
    char *next = nullptr;
    for (char *part = strtok_r(path, "/", &next); dir >= 0 && part; part = strtok_r(nullptr, "/", &next)) {
        int child = openat(dir, part, flags);
        if (child < 0 && errno == ENOENT && mkdirat(dir, part, 0777) == 0) child = openat(dir, part, flags);
        close(dir);
        dir = child;
    }
    return dir;
}

static bool compare_destination(int dir, const SplitFile *file, bool *same) {
    *same = false;
    struct stat st;
    if (fstatat(dir, file->name, &st, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT;
    if (!S_ISREG(st.st_mode)) return false;
    int fd = openat(dir, file->name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
    *same = ok && (uintmax_t)st.st_size == file->size;
    for (size_t offset = 0; *same && offset < file->size;) {
        char block[8192];
        size_t left = file->size - offset;
        ssize_t n = read(fd, block, left < sizeof block ? left : sizeof block);
        if (n <= 0) {
            ok = false;
            break;
        }
        *same = memcmp(block, file->data + offset, (size_t)n) == 0;
        offset += (size_t)n;
    }
    return close(fd) == 0 && ok;
}

static bool stage_file(int dir, SplitFile *file, size_t index) {
    bool same;
    if (!compare_destination(dir, file, &same)) return false;
    if (same) return true;
    snprintf(file->temporary, sizeof file->temporary, ".sc-split-%ld-%zu", (long)getpid(), index);
    int fd = openat(dir, file->temporary, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0666);
    if (fd < 0) return false;
    file->staged = true;
    size_t offset = 0;
    while (offset < file->size) {
        ssize_t n = write(fd, file->data + offset, file->size - offset);
        if (n <= 0) break;
        offset += (size_t)n;
    }
    return close(fd) == 0 && offset == file->size;
}

static bool publish_split(char *path, SplitFile *files, size_t count) {
    int dir = split_directory(path);
    if (dir < 0) return false;
    bool ok = true;
    for (size_t i = 0; ok && i < count; ++i) ok = stage_file(dir, &files[i], i);
    /* All checks and writes precede the first atomic replacement. */
    for (size_t i = 0; i < count; ++i) {
        SplitFile *file = &files[i];
        if (!file->staged) continue;
        if (ok) ok = renameat(dir, file->temporary, dir, file->name) == 0;
        if (!ok) unlinkat(dir, file->temporary, 0);
    }
    close(dir);
    return ok;
}

static bool split_names(ScFrontend *fe, SplitFile *files) {
    files[0].name = "selfhost_types.h";
    files[1].name = "selfhost_internal.h";
    for (size_t i = 0; i < fe->tu.tu_count; ++i) {
        const char *id = fe->tu.module_ids[i], *slash = strrchr(id, '/');
        const char *base = slash ? slash + 1 : id;
        const char *dot = strrchr(base, '.');
        size_t n = dot ? (size_t)(dot - base) : strlen(base);
        if (!n || strcspn(base, "\"\\\r\n") < n) {
            sc_report_error(fe->diag.out, "SC0016", "invalid split module basename: %s", id);
            return false;
        }
        char *header = sc_arena_alloc_array(&fe->arena, char, n + sizeof "_sc.h");
        memcpy(header, base, n);
        strcpy(header + n, "_sc.h");
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(files[2 + j * 2].name, header) == 0) {
                sc_report_error(fe->diag.out, "SC0016", "duplicate split output basename: %s", header);
                return false;
            }
        }
        char *source = sc_arena_strdup(&fe->arena, header);
        source[n + sizeof "_sc." - 1] = 'c';
        files[2 + i * 2].name = header;
        files[3 + i * 2].name = source;
    }
    return true;
}

static bool split_library(ScFrontend *fe, const char *path, const ScEmitOptions *emit, const bool *selected) {
    size_t n = fe->tu.tu_count, count = 2 + 2 * n;
    if (!fe->tu.module_ids || fe->mir.is_complete) {
        sc_report_error(fe->diag.out, "SC0016", "split emission requires a checked library with canonical module IDs");
        return false;
    }
    SplitFile *files = sc_arena_alloc_array(&fe->arena, SplitFile, count);
    ScLibraryPartition *modules = sc_arena_alloc_array(&fe->arena, ScLibraryPartition, n);
    if (!split_names(fe, files)) return false;
    bool ok = true;
    for (size_t i = 0; ok && i < count; ++i) {
        files[i].stream = open_memstream(&files[i].data, &files[i].size);
        ok = files[i].stream != nullptr;
    }
    for (size_t i = 0; i < n; ++i) {
        SplitFile *header = &files[2 + 2 * i];
        modules[i] = (ScLibraryPartition){ header->name, header->stream, header[1].stream };
    }
    if (ok) ok = sc_emit_library_split(&fe->sema, &fe->tu, emit, selected, files[0].stream, files[1].stream, modules);
    for (size_t i = 0; i < count; ++i) {
        FILE *out = files[i].stream;
        if (!out) continue;
        if (ferror(out) || fflush(out) != 0) ok = false;
        if (fclose(out) != 0) ok = false;
    }
    if (ok) ok = publish_split(sc_arena_strdup(&fe->arena, path), files, count);
    for (size_t i = 0; i < count; ++i) free(files[i].data);
    if (!ok) sc_report_error(fe->diag.out, "SC0006", "cannot write split library in '%s'", path);
    return ok;
}

bool sc_library_emit(ScFrontend *fe, const ScDriverOptions *options) {
    if (fe->stage != SC_STAGE_CHECKED || fe->failed || !fe->mir.is_library) {
        sc_diag_error(&fe->diag, "SC0016", sc_span_make(SC_FILE_NONE, 0, 0), "library emission requires a checked library");
        return false;
    }
    if (reject_main(fe)) return false;
    bool *selected = nullptr;
    if (options->library_exports_path || options->library_split_dir) {
        selected = sc_arena_alloc_array(&fe->arena, bool, (size_t)fe->intern.count + 1);
        if (options->library_exports_path) {
            if (!read_exports(fe, options->library_exports_path, selected)) return false;
        } else {
            for (size_t i = 0; i < fe->tu.decl_count; ++i) {
                const ScDecl *d = fe->tu.decls[i];
                if (d->kind == SC_DECL_FUNC && d->func.body && !d->func.is_static) selected[d->name] = true;
            }
        }
        if (!public_types(fe, selected)) return false;
    }

    const ScEmitOptions emit = { .trap_overflow = options->trap_overflow, .library = true };
    if (options->library_split_dir) return split_library(fe, options->library_split_dir, &emit, selected);
    FILE *out = sc_output_open(&fe->diag, options->output_path);
    if (out == nullptr) return false;
    if (!sc_output_close(&fe->diag, out, sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, out))) return false;

    if (options->library_header_path == nullptr) return true;
    out = sc_output_open(&fe->diag, options->library_header_path);
    if (out == nullptr) return false;
    char *guard = header_guard(options->library_header_path);
    bool written = sc_emit_library_header(&fe->intern, &fe->sema, &fe->tu, selected, guard, out);
    free(guard);
    return sc_output_close(&fe->diag, out, written);
}
