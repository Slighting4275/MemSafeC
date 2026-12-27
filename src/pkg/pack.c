#define _XOPEN_SOURCE 700

#include "pkg/pack.h"
#include "pkg/cache.h"
#include "pkg/fetch.h"
#include "pkg/lockfile.h"
#include "pkg/manifest.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

void sc_pkg_pack_result_destroy(ScPkgPackResult *res) {
    if (res == nullptr) return;
    free(res->index_json_line);
    *res = (ScPkgPackResult){};
}

static bool write_all_fd(int fd, const uint8_t *buf, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, buf + off, n - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        off += (size_t)w;
    }
    return true;
}

static void fill_ustar_header(uint8_t hdr[512], const char *name, const char *prefix,
                              uint8_t typeflag, unsigned mode, uint64_t size) {
    memset(hdr, 0, 512);
    size_t nlen = strlen(name);
    memcpy(hdr, name, nlen < 100 ? nlen : 100);
    snprintf((char *)(hdr + 100), 8, "%07o", mode);
    snprintf((char *)(hdr + 108), 8, "%07o", 0U); /* uid = 0 */
    snprintf((char *)(hdr + 116), 8, "%07o", 0U); /* gid = 0 */
    snprintf((char *)(hdr + 124), 12, "%011llo", (unsigned long long)size);
    snprintf((char *)(hdr + 136), 12, "%011o", 0U); /* mtime = @0 */
    memset(hdr + 148, ' ', 8);
    hdr[156] = typeflag;
    memcpy(hdr + 257, "ustar", 6);
    hdr[263] = '0';
    hdr[264] = '0';
    /* uname/gname left all-NUL (numeric owner 0/0). */
    if (prefix != nullptr && prefix[0] != '\0') {
        size_t plen = strlen(prefix);
        memcpy(hdr + 345, prefix, plen < 155 ? plen : 155);
    }
    unsigned sum = 0;
    for (size_t i = 0; i < 512; ++i) sum += hdr[i];
    snprintf((char *)(hdr + 148), 8, "%06o", sum);
    hdr[154] = '\0';
    hdr[155] = ' ';
}

/* Emits a canonical ustar header (splitting prefix/name if needed, or using a
 * strict byte-length PAX 'x' path record if >255 bytes — never GNU 'L'/'K'). */
static bool emit_tar_header(int fd, const char *entry_path, uint8_t typeflag,
                            unsigned mode, uint64_t size) {
    size_t len = strlen(entry_path);
    uint8_t hdr[512];
    if (len <= 100) {
        fill_ustar_header(hdr, entry_path, nullptr, typeflag, mode, size);
        return write_all_fd(fd, hdr, 512);
    }
    /* Try ustar prefix (<=155) + '/' + name (<=100). */
    const char *split = nullptr;
    for (size_t i = 1; i < len && i <= 155; ++i) {
        if (entry_path[i] == '/' && len - i - 1 <= 100 && len - i - 1 > 0) {
            split = entry_path + i;
        }
    }
    if (split != nullptr) {
        char prefix[156] = {};
        size_t plen = (size_t)(split - entry_path);
        memcpy(prefix, entry_path, plen);
        fill_ustar_header(hdr, split + 1, prefix, typeflag, mode, size);
        return write_all_fd(fd, hdr, 512);
    }
    /* Fallback for >255-char paths: strict byte-length PAX 'x' path record. */
    size_t body_len = 5 + len + 1; /* "path=" + path + "\n" */
    size_t rec_len = body_len + 2;
    for (;;) {
        char num[32];
        int d = snprintf(num, sizeof(num), "%zu", rec_len);
        size_t total = (size_t)d + 1 + body_len;
        if (total == rec_len) break;
        rec_len = total;
    }
    char *pax = malloc(rec_len + 1);
    if (pax == nullptr) abort();
    snprintf(pax, rec_len + 1, "%zu path=%s\n", rec_len, entry_path);

    fill_ustar_header(hdr, "PaxHeader/entry", nullptr, 'x', 0644, rec_len);
    bool ok = write_all_fd(fd, hdr, 512) && write_all_fd(fd, (const uint8_t *)pax, rec_len);
    free(pax);
    if (!ok) return false;
    size_t pad = (512 - (rec_len % 512)) % 512;
    if (pad > 0) {
        uint8_t zeros[512] = {};
        if (!write_all_fd(fd, zeros, pad)) return false;
    }
    fill_ustar_header(hdr, "entry", nullptr, typeflag, mode, size);
    return write_all_fd(fd, hdr, 512);
}

static bool validate_pack_file(const char *canon_dir, const char *rel,
                               char *err, size_t err_cap) {
    if (!sc_pkg_valid_rel_path(rel)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "pack path '%s' is invalid or escapes package root", rel ? rel : "");
        return false;
    }
    /* Reject any VCS or build-output directory segment and verify every path
     * component from canon_dir down to the file is free of symlinks. */
    const char *p = rel;
    char walk[PATH_MAX];
    int wn = snprintf(walk, sizeof(walk), "%s", canon_dir);
    if (wn <= 0 || (size_t)wn >= sizeof(walk)) return false;
    size_t wlen = (size_t)wn;
    while (*p != '\0') {
        const char *slash = strchr(p, '/');
        size_t slen = slash != nullptr ? (size_t)(slash - p) : strlen(p);
        if ((slen == 4 && memcmp(p, ".git", 4) == 0) ||
            (slen == 5 && memcmp(p, "build", 5) == 0) ||
            (slen == 6 && memcmp(p, "target", 6) == 0)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "pack forbids VCS or build path '%s'", rel);
            return false;
        }
        if (wlen + 1 + slen >= sizeof(walk)) return false;
        walk[wlen++] = '/';
        memcpy(walk + wlen, p, slen);
        wlen += slen;
        walk[wlen] = '\0';
        struct stat st;
        if (lstat(walk, &st) != 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot stat pack path '%s'", rel);
            return false;
        }
        if (S_ISLNK(st.st_mode)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "pack forbids symlink in path '%s'", rel);
            return false;
        }
        if (slash != nullptr) {
            if (!S_ISDIR(st.st_mode)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid directory component in pack path '%s'", rel);
                return false;
            }
            p = slash + 1;
        } else {
            if (!S_ISREG(st.st_mode)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot pack non-regular file '%s'", rel);
                return false;
            }
            break;
        }
    }
    return sc_pkg_confine_path(canon_dir, rel, true, nullptr, 0, err, err_cap);
}

static bool emit_tar_file(int fd, const char *disk_path, const char *tar_path,
                          char *err, size_t err_cap) {
    struct stat st;
    if (lstat(disk_path, &st) != 0 || !S_ISREG(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot pack non-regular file '%s'", disk_path);
        return false;
    }
    if (st.st_size < 0 || (uint64_t)st.st_size > SC_PKG_MAX_ARCHIVE_BYTES) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "file '%s' too large to pack", disk_path);
        return false;
    }
    uint64_t sz = (uint64_t)st.st_size;
    if (!emit_tar_header(fd, tar_path, '0', 0644, sz)) return false;

    FILE *fp = fopen(disk_path, "rb");
    if (fp == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open '%s' for packing", disk_path);
        return false;
    }
    uint8_t buf[16384];
    uint64_t rem = sz;
    bool ok = true;
    while (rem > 0) {
        size_t chunk = rem > sizeof(buf) ? sizeof(buf) : (size_t)rem;
        size_t got = fread(buf, 1, chunk, fp);
        if (got != chunk || !write_all_fd(fd, buf, got)) { ok = false; break; }
        rem -= got;
    }
    if (fclose(fp) != 0) ok = false;
    if (!ok) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error packing '%s'", disk_path);
        return false;
    }
    size_t pad = (size_t)((512ULL - (sz % 512ULL)) % 512ULL);
    if (pad > 0) {
        uint8_t zeros[512] = {};
        if (!write_all_fd(fd, zeros, pad)) return false;
    }
    return true;
}

typedef struct StrBuf {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_append_n(StrBuf *sb, const char *s, size_t n) {
    if (sb->len + n + 1 > sb->cap) {
        size_t nc = sb->cap == 0 ? 256 : sb->cap * 2;
        while (nc < sb->len + n + 1) nc *= 2;
        char *nd = realloc(sb->data, nc);
        if (nd == nullptr) abort();
        sb->data = nd;
        sb->cap = nc;
    }
    if (n > 0) memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static void sb_append(StrBuf *sb, const char *s) {
    sb_append_n(sb, s, strlen(s));
}

static void sb_append_json_str(StrBuf *sb, const char *s) {
    sb_append_n(sb, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            sb_append_n(sb, esc, 2);
        } else if (*p == '\n') sb_append(sb, "\\n");
        else if (*p == '\r') sb_append(sb, "\\r");
        else if (*p == '\t') sb_append(sb, "\\t");
        else if (*p < 0x20) {
            char u[7];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            sb_append(sb, u);
        } else {
            char c = (char)*p;
            sb_append_n(sb, &c, 1);
        }
    }
    sb_append_n(sb, "\"", 1);
}

static int cmp_str_ptr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void add_unique_dir_str(char ***dirs, size_t *count, size_t *cap, const char *d) {
    for (size_t i = 0; i < *count; ++i) {
        if (strcmp((*dirs)[i], d) == 0) return;
    }
    if (*count >= *cap) {
        *cap = *cap == 0 ? 16 : *cap * 2;
        char **nd = realloc(*dirs, (*cap) * sizeof(*nd));
        if (nd == nullptr) abort();
        *dirs = nd;
    }
    size_t n = strlen(d);
    char *copy = malloc(n + 1);
    if (copy == nullptr) abort();
    memcpy(copy, d, n + 1);
    (*dirs)[(*count)++] = copy;
}

static char *build_index_json_line(const ScPkgManifest *m,
                                   const char archive_sha256[65],
                                   const char tree_sha256[65]) {
    /* Sort dependencies by name for deterministic JSON output. */
    size_t *order = m->dep_count > 0 ? malloc(m->dep_count * sizeof(*order)) : nullptr;
    if (m->dep_count > 0 && order == nullptr) abort();
    for (size_t i = 0; i < m->dep_count; ++i) order[i] = i;
    for (size_t a = 0; a < m->dep_count; ++a) {
        for (size_t b = a + 1; b < m->dep_count; ++b) {
            if (strcmp(m->deps[order[a]].name, m->deps[order[b]].name) > 0) {
                size_t t = order[a]; order[a] = order[b]; order[b] = t;
            }
        }
    }

    StrBuf sb = {};
    sb_append(&sb, "{\"name\":");
    sb_append_json_str(&sb, m->name);
    sb_append(&sb, ",\"vers\":");
    sb_append_json_str(&sb, m->version);
    sb_append(&sb, ",\"deps\":[");
    bool first_dep = true;
    for (size_t i = 0; i < m->dep_count; ++i) {
        const ScPkgDep *d = &m->deps[order[i]];
        if (d->kind != SC_PKG_DEP_REGISTRY) continue;
        if (!first_dep) sb_append(&sb, ",");
        first_dep = false;
        sb_append(&sb, "{\"name\":");
        sb_append_json_str(&sb, d->name);
        sb_append(&sb, ",\"req\":");
        sb_append_json_str(&sb, d->version_req);
        sb_append(&sb, ",\"kind\":\"normal\"}");
    }
    free(order);
    sb_append(&sb, "],\"cksum\":");
    sb_append_json_str(&sb, archive_sha256);
    sb_append(&sb, ",\"tree_cksum\":");
    sb_append_json_str(&sb, tree_sha256);
    sb_append(&sb, ",\"safety_tier\":");
    sb_append_json_str(&sb, sc_pkg_safety_str(m->safety));
    sb_append(&sb, ",\"min_compiler\":");
    if (m->min_compiler != nullptr) sb_append_json_str(&sb, m->min_compiler);
    else sb_append(&sb, "null");
    sb_append(&sb, ",\"yanked\":false}");
    return sb.data;
}

static bool write_text_file(const char *path, const char *text, char *err, size_t err_cap) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot write '%s'", path);
        return false;
    }
    size_t n = strlen(text);
    bool ok = (fwrite(text, 1, n, fp) == n) && !ferror(fp);
    if (fclose(fp) != 0) ok = false;
    if (!ok && err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error writing '%s'", path);
    return ok;
}

bool sc_pkg_pack(const char *pkg_dir,
                 const char *out_dir,
                 bool allow_file_urls,
                 ScPkgPackResult *out,
                 char *err, size_t err_cap) {
    *out = (ScPkgPackResult){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char canon_dir[PATH_MAX];
    if (realpath(pkg_dir, canon_dir) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve package directory '%s'", pkg_dir);
        return false;
    }

    ScPkgManifestOpts mopts = { .allow_file_urls = allow_file_urls };
    ScPkgManifest m = {};
    if (!sc_pkg_manifest_load(canon_dir, &mopts, &m, err, err_cap)) return false;

    for (size_t i = 0; i < m.dep_count; ++i) {
        if (m.deps[i].kind == SC_PKG_DEP_PATH) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "cannot pack package '%s' with local path dependency '%s'",
                         m.name, m.deps[i].name);
            }
            sc_pkg_manifest_destroy(&m);
            return false;
        }
    }
    if (!sc_pkg_manifest_one_registry(&m, err, err_cap)) {
        sc_pkg_manifest_destroy(&m);
        return false;
    }

    char resolved_out_dir[PATH_MAX];
    if (out_dir != nullptr && out_dir[0] != '\0') {
        int n = snprintf(resolved_out_dir, sizeof(resolved_out_dir), "%s", out_dir);
        if (n <= 0 || (size_t)n >= sizeof(resolved_out_dir)) {
            sc_pkg_manifest_destroy(&m);
            return false;
        }
    } else {
        int n = snprintf(resolved_out_dir, sizeof(resolved_out_dir), "%s/target/package", canon_dir);
        if (n <= 0 || (size_t)n >= sizeof(resolved_out_dir)) {
            sc_pkg_manifest_destroy(&m);
            return false;
        }
    }
    if (!sc_pkg_mkdir_p(resolved_out_dir, 0755, err, err_cap)) {
        sc_pkg_manifest_destroy(&m);
        return false;
    }

    char **files = nullptr;
    size_t file_count = 0;
    if (!sc_pkg_collect_tree_files(canon_dir, &m, &files, &file_count, err, err_cap) ||
        !sc_pkg_compute_tree_sha256(canon_dir, &m, out->tree_sha256, err, err_cap)) {
        sc_pkg_free_file_list(files, file_count);
        sc_pkg_manifest_destroy(&m);
        return false;
    }
    for (size_t i = 0; i < file_count; ++i) {
        if (!validate_pack_file(canon_dir, files[i], err, err_cap)) {
            sc_pkg_free_file_list(files, file_count);
            sc_pkg_manifest_destroy(&m);
            return false;
        }
    }

    /* Collect unique sorted directory prefixes under <name>-<version>/ */
    char top_prefix[160];
    snprintf(top_prefix, sizeof(top_prefix), "%s-%s", m.name, m.version);

    char **dirs = nullptr;
    size_t dir_count = 0, dir_cap = 0;
    char top_dir_entry[164];
    snprintf(top_dir_entry, sizeof(top_dir_entry), "%s/", top_prefix);
    add_unique_dir_str(&dirs, &dir_count, &dir_cap, top_dir_entry);

    for (size_t i = 0; i < file_count; ++i) {
        const char *rel = files[i];
        const char *p = rel;
        while ((p = strchr(p, '/')) != nullptr) {
            char dentry[PATH_MAX];
            size_t sub_len = (size_t)(p - rel);
            int dn = snprintf(dentry, sizeof(dentry), "%s/%.*s/", top_prefix, (int)sub_len, rel);
            if (dn > 0 && (size_t)dn < sizeof(dentry)) {
                add_unique_dir_str(&dirs, &dir_count, &dir_cap, dentry);
            }
            p++;
        }
    }
    qsort(dirs, dir_count, sizeof(*dirs), cmp_str_ptr);

    int tn = snprintf(out->tgz_path, sizeof(out->tgz_path), "%s/%s-%s.tar.gz", resolved_out_dir, m.name, m.version);
    int sn = snprintf(out->sha256_path, sizeof(out->sha256_path), "%s/%s-%s.tar.gz.sha256", resolved_out_dir, m.name, m.version);
    int jn = snprintf(out->index_json_path, sizeof(out->index_json_path), "%s/%s-%s.index.json", resolved_out_dir, m.name, m.version);
    if (tn <= 0 || (size_t)tn >= sizeof(out->tgz_path) ||
        sn <= 0 || (size_t)sn >= sizeof(out->sha256_path) ||
        jn <= 0 || (size_t)jn >= sizeof(out->index_json_path)) {
        sc_pkg_free_file_list(dirs, dir_count);
        sc_pkg_free_file_list(files, file_count);
        sc_pkg_manifest_destroy(&m);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "pack output path too long");
        return false;
    }

    char tmp_tgz[PATH_MAX];
    int tmpn = snprintf(tmp_tgz, sizeof(tmp_tgz), "%s/.pack.XXXXXX", resolved_out_dir);
    if (tmpn <= 0 || (size_t)tmpn >= sizeof(tmp_tgz)) {
        sc_pkg_free_file_list(dirs, dir_count);
        sc_pkg_free_file_list(files, file_count);
        sc_pkg_manifest_destroy(&m);
        return false;
    }
    int outfd = mkstemp(tmp_tgz);
    if (outfd < 0) {
        sc_pkg_free_file_list(dirs, dir_count);
        sc_pkg_free_file_list(files, file_count);
        sc_pkg_manifest_destroy(&m);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp archive in '%s'", resolved_out_dir);
        return false;
    }

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        close(outfd);
        unlink(tmp_tgz);
        sc_pkg_free_file_list(dirs, dir_count);
        sc_pkg_free_file_list(files, file_count);
        sc_pkg_manifest_destroy(&m);
        return false;
    }

    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        close(outfd);
        unlink(tmp_tgz);
        sc_pkg_free_file_list(dirs, dir_count);
        sc_pkg_free_file_list(files, file_count);
        sc_pkg_manifest_destroy(&m);
        return false;
    }
    if (pid == 0) {
        close(pipefd[1]);
        dup2(pipefd[0], STDIN_FILENO);
        dup2(outfd, STDOUT_FILENO);
        close(pipefd[0]);
        close(outfd);
        char *const argv[] = { (char *)"gzip", (char *)"-n", (char *)"-9", (char *)"-c", nullptr };
        execvp("gzip", argv);
        _exit(127);
    }
    close(pipefd[0]);
    close(outfd);

    bool stream_ok = true;
    for (size_t i = 0; i < dir_count && stream_ok; ++i) {
        stream_ok = emit_tar_header(pipefd[1], dirs[i], '5', 0755, 0);
    }
    for (size_t i = 0; i < file_count && stream_ok; ++i) {
        char disk_path[PATH_MAX], tar_path[PATH_MAX];
        int dp = snprintf(disk_path, sizeof(disk_path), "%s/%s", canon_dir, files[i]);
        int tp = snprintf(tar_path, sizeof(tar_path), "%s/%s", top_prefix, files[i]);
        if (dp <= 0 || (size_t)dp >= sizeof(disk_path) || tp <= 0 || (size_t)tp >= sizeof(tar_path)) {
            stream_ok = false;
            break;
        }
        stream_ok = emit_tar_file(pipefd[1], disk_path, tar_path, err, err_cap);
    }
    if (stream_ok) {
        uint8_t eof_zeros[1024] = {};
        stream_ok = write_all_fd(pipefd[1], eof_zeros, sizeof(eof_zeros));
    }
    close(pipefd[1]);

    int status = 0;
    pid_t wp;
    do wp = waitpid(pid, &status, 0); while (wp < 0 && errno == EINTR);
    bool gzip_ok = (wp == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);

    sc_pkg_free_file_list(dirs, dir_count);
    sc_pkg_free_file_list(files, file_count);

    if (!stream_ok || !gzip_ok) {
        unlink(tmp_tgz);
        sc_pkg_manifest_destroy(&m);
        if (err != nullptr && err_cap > 0 && err[0] == '\0') {
            snprintf(err, err_cap, "gzip compression failed while packing '%s'", m.name);
        }
        return false;
    }

    /* Self-verify emitted archive through fetch.c's strict tar validator! */
    if (!sc_pkg_validate_tar_gz(tmp_tgz, err, err_cap) ||
        !sc_pkg_sha256_file(tmp_tgz, out->archive_sha256, err, err_cap)) {
        unlink(tmp_tgz);
        sc_pkg_manifest_destroy(&m);
        return false;
    }
    (void)chmod(tmp_tgz, 0644);
    if (rename(tmp_tgz, out->tgz_path) != 0) {
        unlink(tmp_tgz);
        sc_pkg_manifest_destroy(&m);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot publish packed archive '%s'", out->tgz_path);
        return false;
    }

    char sha_line[256];
    snprintf(sha_line, sizeof(sha_line), "%s  %s-%s.tar.gz\n", out->archive_sha256, m.name, m.version);
    if (!write_text_file(out->sha256_path, sha_line, err, err_cap)) {
        sc_pkg_manifest_destroy(&m);
        return false;
    }

    out->index_json_line = build_index_json_line(&m, out->archive_sha256, out->tree_sha256);
    size_t jlen = strlen(out->index_json_line);
    char *jline_nl = malloc(jlen + 2);
    if (jline_nl == nullptr) abort();
    memcpy(jline_nl, out->index_json_line, jlen);
    jline_nl[jlen] = '\n';
    jline_nl[jlen + 1] = '\0';
    bool wrote_json = write_text_file(out->index_json_path, jline_nl, err, err_cap);
    free(jline_nl);
    sc_pkg_manifest_destroy(&m);
    if (!wrote_json) {
        sc_pkg_pack_result_destroy(out);
        return false;
    }
    return true;
}
