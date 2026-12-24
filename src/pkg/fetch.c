#define _XOPEN_SOURCE 700

#include "pkg/fetch.h"
#include "pkg/cache.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdckdint.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr size_t SC_PKG_MAX_TAR_ENTRIES = 16384;
static constexpr uint64_t SC_PKG_MAX_UNPACKED_BYTES = 256ULL * 1024ULL * 1024ULL;
static constexpr size_t SC_PKG_MAX_PAX_BYTES = 1024 * 1024;

static bool run_exec_argv(char *const argv[]) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    int status = 0;
    pid_t got;
    do got = waitpid(pid, &status, 0); while (got < 0 && errno == EINTR);
    return got == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool read_exact(int fd, uint8_t *buf, size_t n, bool *out_eof) {
    *out_eof = false;
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, buf + got, n - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) {
            if (got == 0) *out_eof = true;
            return false;
        }
        got += (size_t)r;
    }
    return true;
}

static bool skip_exact(int fd, uint64_t n) {
    uint8_t scratch[4096];
    while (n > 0) {
        size_t chunk = n > sizeof(scratch) ? sizeof(scratch) : (size_t)n;
        bool eof = false;
        if (!read_exact(fd, scratch, chunk, &eof)) return false;
        n -= chunk;
    }
    return true;
}

static bool block_is_zero(const uint8_t hdr[512]) {
    for (size_t i = 0; i < 512; ++i) {
        if (hdr[i] != 0) return false;
    }
    return true;
}

static bool parse_tar_octal(const uint8_t *field, size_t len, uint64_t *out) {
    size_t i = 0;
    while (i < len && (field[i] == ' ' || field[i] == '\0')) ++i;
    if (i == len) {
        *out = 0;
        return true;
    }
    /* GNU base-256 positive size extension (high bit set on first byte). */
    if ((field[0] & 0x80U) != 0) {
        if ((field[0] & 0x40U) != 0) return false; /* negative base-256 forbidden */
        uint64_t val = field[0] & 0x3FU;
        for (size_t k = 1; k < len; ++k) {
            if (val > (UINT64_MAX >> 8)) return false;
            val = (val << 8) | field[k];
        }
        *out = val;
        return true;
    }
    uint64_t val = 0;
    bool saw_digit = false;
    for (; i < len; ++i) {
        uint8_t c = field[i];
        if (c == '\0' || c == ' ') break;
        if (c < '0' || c > '7') return false;
        if (val > (UINT64_MAX >> 3)) return false;
        val = (val << 3) | (uint64_t)(c - '0');
        saw_digit = true;
    }
    *out = saw_digit ? val : 0;
    return true;
}

static bool verify_tar_checksum(const uint8_t hdr[512]) {
    uint64_t expected = 0;
    if (!parse_tar_octal(hdr + 148, 8, &expected)) return false;
    uint64_t unsigned_sum = 0;
    int64_t signed_sum = 0;
    for (size_t i = 0; i < 512; ++i) {
        uint8_t b = (i >= 148 && i < 156) ? (uint8_t)' ' : hdr[i];
        unsigned_sum += b;
        signed_sum += (int8_t)b;
    }
    return expected == unsigned_sum || (signed_sum >= 0 && expected == (uint64_t)signed_sum);
}

static bool validate_tar_entry_path(const char *path, bool is_dir,
                                    char *out_rel, size_t out_rel_cap,
                                    char *err, size_t err_cap) {
    if (path == nullptr || path[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains empty entry path");
        return false;
    }
    if (path[0] == '/') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden absolute path '%s'", path);
        return false;
    }
    if (strchr(path, '\\') != nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden backslash in path '%s'", path);
        return false;
    }
    /* Strip leading "./" prefixes (standard when archiving "."). */
    const char *p = path;
    while (p[0] == '.' && p[1] == '/') p += 2;
    if (p[0] == '\0' || (p[0] == '.' && p[1] == '\0')) {
        if (is_dir) {
            if (out_rel != nullptr && out_rel_cap > 0) out_rel[0] = '\0';
            return true;
        }
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains invalid non-directory path '%s'", path);
        return false;
    }
    const char *rel_start = p;
    size_t rel_len = strlen(rel_start);
    if (is_dir && rel_len > 0 && rel_start[rel_len - 1] == '/') rel_len--;
    if (rel_len == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains empty path segment in '%s'", path);
        return false;
    }
    while (*p != '\0') {
        const char *slash = strchr(p, '/');
        size_t seg_len = slash != nullptr ? (size_t)(slash - p) : strlen(p);
        if (seg_len == 0) {
            if (slash != nullptr && slash[1] == '\0' && is_dir) break;
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains empty path segment in '%s'", path);
            return false;
        }
        if (seg_len == 1 && p[0] == '.') {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden '.' segment in '%s'", path);
            return false;
        }
        if (seg_len == 2 && p[0] == '.' && p[1] == '.') {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden '..' traversal in '%s'", path);
            return false;
        }
        if (slash == nullptr) break;
        p = slash + 1;
    }
    if (out_rel != nullptr) {
        if (rel_len >= out_rel_cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar entry path too long");
            return false;
        }
        memcpy(out_rel, rel_start, rel_len);
        out_rel[rel_len] = '\0';
    }
    return true;
}

static bool write_exact_fd(int fd, const uint8_t *buf, size_t n) {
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

static bool extract_file_payload(int src_fd, const char *extract_dir, const char *rel_path,
                                 uint64_t size, char *err, size_t err_cap) {
    char dst[PATH_MAX];
    int dn = snprintf(dst, sizeof(dst), "%s/%s", extract_dir, rel_path);
    if (dn <= 0 || (size_t)dn >= sizeof(dst)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted file path too long");
        return false;
    }
    const char *last_slash = strrchr(dst, '/');
    if (last_slash != nullptr && last_slash > dst) {
        char parent[PATH_MAX];
        size_t plen = (size_t)(last_slash - dst);
        if (plen >= sizeof(parent)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted parent path too long");
            return false;
        }
        memcpy(parent, dst, plen);
        parent[plen] = '\0';
        if (!sc_pkg_mkdir_p(parent, 0700, err, err_cap)) return false;
    }
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (out_fd < 0) {
        if (err != nullptr && err_cap > 0) {
            if (errno == EEXIST) {
                snprintf(err, err_cap, "tar archive contains duplicate file entry '%s'", rel_path);
            } else {
                snprintf(err, err_cap, "cannot create extracted file '%s'", rel_path);
            }
        }
        return false;
    }
    uint8_t buf[16384];
    uint64_t rem = size;
    while (rem > 0) {
        size_t chunk = rem > sizeof(buf) ? sizeof(buf) : (size_t)rem;
        bool eof = false;
        if (!read_exact(src_fd, buf, chunk, &eof)) {
            close(out_fd);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "truncated tar entry data");
            return false;
        }
        if (!write_exact_fd(out_fd, buf, chunk)) {
            close(out_fd);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error extracting '%s'", rel_path);
            return false;
        }
        rem -= chunk;
    }
    if (close(out_fd) != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error closing extracted file '%s'", rel_path);
        return false;
    }
    uint64_t pad = (512ULL - (size % 512ULL)) % 512ULL;
    if (pad > 0 && !skip_exact(src_fd, pad)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "truncated tar entry padding");
        return false;
    }
    return true;
}

static bool parse_pax_payload(const uint8_t *data, size_t len,
                              char **out_path,
                              char *err, size_t err_cap) {
    size_t pos = 0;
    while (pos < len) {
        size_t rstart = pos;
        if (data[pos] == '0') {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed PAX extended header record length");
            return false;
        }
        uint64_t rlen = 0;
        bool saw = false;
        while (pos < len && data[pos] >= '0' && data[pos] <= '9') {
            if (rlen > (UINT64_MAX - 9) / 10) return false;
            rlen = rlen * 10 + (uint64_t)(data[pos] - '0');
            saw = true;
            pos++;
        }
        if (!saw || pos >= len || data[pos] != ' ' || rlen < 3 || rlen > len - rstart) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed PAX extended header record");
            return false;
        }
        pos++; /* skip ' ' */
        size_t rend = rstart + (size_t)rlen;
        if (pos >= rend - 1 || data[rend - 1] != '\n') {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "PAX record missing trailing newline");
            return false;
        }
        const uint8_t *eq = memchr(data + pos, '=', rend - 1 - pos);
        if (eq == nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "PAX record missing '='");
            return false;
        }
        size_t klen = (size_t)(eq - (data + pos));
        const char *key = (const char *)(data + pos);
        const char *val = (const char *)(eq + 1);
        size_t vlen = (size_t)((data + rend - 1) - (eq + 1));

        if (klen == 0 || memchr(key, '\0', klen) != nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed PAX extended header key");
            return false;
        }
        if (klen == 8 && memcmp(key, "linkpath", 8) == 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden PAX linkpath");
            return false;
        }
        if (klen == 4 && memcmp(key, "size", 4) == 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden PAX size override");
            return false;
        }
        if (klen >= 11 && memcmp(key, "GNU.sparse.", 11) == 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains forbidden GNU sparse PAX attribute");
            return false;
        }
        if (klen == 4 && memcmp(key, "path", 4) == 0) {
            if (*out_path != nullptr) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains duplicate PAX path attribute");
                return false;
            }
            if (vlen == 0 || memchr(val, '\0', vlen) != nullptr) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "PAX path is empty or contains NUL byte");
                return false;
            }
            *out_path = malloc(vlen + 1);
            if (*out_path == nullptr) abort();
            memcpy(*out_path, val, vlen);
            (*out_path)[vlen] = '\0';
        }
        pos = rend;
    }
    return true;
}

static bool stream_tar_gz(const char *archive_path, const char *extract_dir,
                          char *err, size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create pipe for tar validation");
        return false;
    }
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot fork gzip for tar validation");
        return false;
    }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        char *const argv[] = { (char *)"gzip", (char *)"-dc", (char *)archive_path, nullptr };
        execvp("gzip", argv);
        _exit(127);
    }
    close(pipefd[1]);

    bool ok = true;
    size_t entries = 0;
    uint64_t total_unpacked = 0;
    char *pax_path = nullptr;
    bool saw_pax = false;
    unsigned zero_blocks = 0;

    for (;;) {
        uint8_t hdr[512];
        bool eof = false;
        if (!read_exact(pipefd[0], hdr, sizeof(hdr), &eof)) {
            if (eof && entries > 0 && !saw_pax) break;
            if (err != nullptr && err_cap > 0 && err[0] == '\0') {
                snprintf(err, err_cap, saw_pax
                         ? "dangling PAX extended header at end of tar archive"
                         : "truncated or invalid gzip/tar stream");
            }
            ok = false;
            break;
        }
        if (block_is_zero(hdr)) {
            if (saw_pax) {
                if (err != nullptr && err_cap > 0) {
                    snprintf(err, err_cap, "dangling PAX extended header before end of tar archive");
                }
                ok = false;
                break;
            }
            zero_blocks++;
            if (zero_blocks >= 2) {
                /* Drain remaining padding to let gzip exit cleanly. */
                uint8_t drain[4096];
                while (read(pipefd[0], drain, sizeof(drain)) > 0) {}
                break;
            }
            continue;
        }
        zero_blocks = 0;

        if (!verify_tar_checksum(hdr)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid tar header checksum");
            ok = false;
            break;
        }

        uint64_t mode = 0, size = 0;
        if (!parse_tar_octal(hdr + 100, 8, &mode) || !parse_tar_octal(hdr + 124, 12, &size)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed tar mode or size field");
            ok = false;
            break;
        }
        uint8_t tf = hdr[156];

        /* Reject Global PAX ('g') and GNU extended headers ('L', 'K') unconditionally. */
        if (tf == 'g') {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "tar archive contains forbidden Global PAX header (typeflag 'g')");
            }
            ok = false;
            break;
        }
        if (tf == 'L' || tf == 'K') {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "tar archive contains forbidden GNU extended header (typeflag '%c')", (char)tf);
            }
            ok = false;
            break;
        }

        /* Per-file PAX extended header ('x') parsed strictly by byte length. */
        if (tf == 'x') {
            if (saw_pax) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive contains consecutive PAX extended headers");
                ok = false;
                break;
            }
            if (size > SC_PKG_MAX_PAX_BYTES) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "PAX header exceeds size limit");
                ok = false;
                break;
            }
            uint64_t padded = ((size + 511ULL) / 512ULL) * 512ULL;
            uint8_t *pbuf = padded > 0 ? malloc((size_t)padded) : nullptr;
            if (padded > 0 && pbuf == nullptr) abort();
            bool peof = false;
            if (padded > 0 && !read_exact(pipefd[0], pbuf, (size_t)padded, &peof)) {
                free(pbuf);
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "truncated PAX header payload");
                ok = false;
                break;
            }
            if (!parse_pax_payload(pbuf, (size_t)size, &pax_path, err, err_cap)) {
                free(pbuf);
                ok = false;
                break;
            }
            free(pbuf);
            saw_pax = true;
            continue;
        }

        /* Reject all non-regular, non-directory entry types (symlinks, hardlinks, FIFOs, devices, etc.). */
        bool is_file = (tf == '0' || tf == '\0');
        bool is_dir = (tf == '5');
        if (!is_file && !is_dir) {
            if (err != nullptr && err_cap > 0) {
                const char *kind = tf == '1' ? "hardlink" :
                                   tf == '2' ? "symlink" :
                                   (tf == '3' || tf == '4') ? "device node" :
                                   tf == '6' ? "FIFO" : "unsupported entry";
                snprintf(err, err_cap, "tar archive contains forbidden %s (typeflag '%c')",
                         kind, (tf >= 32 && tf < 127) ? (char)tf : '?');
            }
            ok = false;
            break;
        }

        if (is_dir && size != 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive directory entry has non-zero size");
            ok = false;
            break;
        }

        /* Reject setuid (04000), setgid (02000), sticky (01000) bits. */
        if ((mode & 07000ULL) != 0) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "tar archive contains forbidden setuid/setgid/sticky mode 0%llo",
                         (unsigned long long)mode);
            }
            ok = false;
            break;
        }

        if (entries >= SC_PKG_MAX_TAR_ENTRIES) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive exceeds maximum entry count (%zu)", SC_PKG_MAX_TAR_ENTRIES);
            ok = false;
            break;
        }
        entries++;
        uint64_t next_total = 0;
        if (ckd_add(&next_total, total_unpacked, size) || next_total > SC_PKG_MAX_UNPACKED_BYTES) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive exceeds maximum unpacked size");
            ok = false;
            break;
        }
        total_unpacked = next_total;

        /* Assemble entry path (PAX 'x' path overrides ustar prefix+name). */
        char combined[512];
        const char *entry_path = nullptr;
        if (pax_path != nullptr) {
            entry_path = pax_path;
        } else {
            char name_buf[101] = {}, pref_buf[156] = {};
            memcpy(name_buf, hdr, 100);
            memcpy(pref_buf, hdr + 345, 155);
            if (pref_buf[0] != '\0') snprintf(combined, sizeof(combined), "%s/%s", pref_buf, name_buf);
            else snprintf(combined, sizeof(combined), "%s", name_buf);
            entry_path = combined;
        }

        char rel_path[PATH_MAX];
        if (!validate_tar_entry_path(entry_path, is_dir, rel_path, sizeof(rel_path), err, err_cap)) {
            ok = false;
            break;
        }

        free(pax_path);
        pax_path = nullptr;
        saw_pax = false;

        if (extract_dir != nullptr) {
            if (is_dir) {
                if (rel_path[0] != '\0') {
                    char dir_dst[PATH_MAX];
                    int dn = snprintf(dir_dst, sizeof(dir_dst), "%s/%s", extract_dir, rel_path);
                    if (dn <= 0 || (size_t)dn >= sizeof(dir_dst) ||
                        !sc_pkg_mkdir_p(dir_dst, 0700, err, err_cap)) {
                        if (err != nullptr && err_cap > 0 && err[0] == '\0') {
                            snprintf(err, err_cap, "extracted directory path too long");
                        }
                        ok = false;
                        break;
                    }
                }
            } else {
                if (!extract_file_payload(pipefd[0], extract_dir, rel_path, size, err, err_cap)) {
                    ok = false;
                    break;
                }
            }
        } else if (size > 0) {
            uint64_t padded = ((size + 511ULL) / 512ULL) * 512ULL;
            if (!skip_exact(pipefd[0], padded)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "truncated tar entry data");
                ok = false;
                break;
            }
        }
    }

    free(pax_path);
    close(pipefd[0]);

    int status = 0;
    pid_t got;
    do got = waitpid(pid, &status, 0); while (got < 0 && errno == EINTR);
    if (ok && !(got == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "gzip decompression failed for '%s'", archive_path);
        return false;
    }
    if (ok && entries == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "tar archive '%s' is empty", archive_path);
        return false;
    }
    return ok;
}

bool sc_pkg_validate_tar_gz(const char *archive_path, char *err, size_t err_cap) {
    return stream_tar_gz(archive_path, nullptr, err, err_cap);
}

static bool copy_local_file(const char *src_path, const char *dst_path, char *err, size_t err_cap) {
    FILE *in = fopen(src_path, "rb");
    if (in == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open file:// source '%s'", src_path);
        return false;
    }
    FILE *out = fopen(dst_path, "wb");
    if (out == nullptr) {
        fclose(in);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot write temp download '%s'", dst_path);
        return false;
    }
    uint8_t buf[16384];
    size_t total = 0;
    bool ok = true;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), in);
        if (n > 0) {
            if (total + n > SC_PKG_MAX_ARCHIVE_BYTES || fwrite(buf, 1, n, out) != n) {
                ok = false;
                break;
            }
            total += n;
        }
        if (n < sizeof(buf)) {
            if (ferror(in)) ok = false;
            break;
        }
    }
    if (fclose(out) != 0) ok = false;
    if (fclose(in) != 0) ok = false;
    if (!ok && err != nullptr && err_cap > 0) {
        snprintf(err, err_cap, "I/O error copying '%s'", src_path);
    }
    return ok;
}

static bool find_extracted_pkg_root(const char *stage_dir, char *out_root, size_t cap, char *err, size_t err_cap) {
    char direct[PATH_MAX];
    int dn = snprintf(direct, sizeof(direct), "%s/safec23.toml", stage_dir);
    struct stat st;
    if (dn > 0 && (size_t)dn < sizeof(direct) && lstat(direct, &st) == 0 && S_ISREG(st.st_mode)) {
        if (strlen(stage_dir) >= cap) return false;
        strcpy(out_root, stage_dir);
        return true;
    }
    /* Support single top-level wrapper directory (e.g. pkg-1.0.0/safec23.toml). */
    DIR *d = opendir(stage_dir);
    if (d == nullptr) return false;
    char only_child[PATH_MAX] = {};
    size_t child_count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        child_count++;
        if (child_count == 1) {
            snprintf(only_child, sizeof(only_child), "%s/%s", stage_dir, ent->d_name);
        }
    }
    closedir(d);
    if (child_count == 1 && lstat(only_child, &st) == 0 && S_ISDIR(st.st_mode)) {
        int mn = snprintf(direct, sizeof(direct), "%s/safec23.toml", only_child);
        if (mn > 0 && (size_t)mn < sizeof(direct) && lstat(direct, &st) == 0 && S_ISREG(st.st_mode)) {
            if (strlen(only_child) >= cap) return false;
            strcpy(out_root, only_child);
            return true;
        }
    }
    if (err != nullptr && err_cap > 0) {
        snprintf(err, err_cap, "extracted archive does not contain a root safec23.toml");
    }
    return false;
}

bool sc_pkg_extract_tar_gz_validated(const char *archive_path,
                                     const char *staging_dir,
                                     char *out_pkg_root,
                                     size_t out_cap,
                                     char *err,
                                     size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (!stream_tar_gz(archive_path, staging_dir, err, err_cap)) return false;
    return find_extracted_pkg_root(staging_dir, out_pkg_root, out_cap, err, err_cap);
}

bool sc_pkg_ensure_cached(const char *cache_root,
                          const char *url,
                          const char expected_sha256[65],
                          bool allow_file_urls,
                          bool allow_fetch,
                          char *out_src_dir,
                          size_t out_cap,
                          char *err,
                          size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char dl_path[PATH_MAX], src_dir[PATH_MAX], tmp_dir[PATH_MAX];
    if (!sc_pkg_cache_download_path(cache_root, expected_sha256, dl_path, sizeof(dl_path)) ||
        !sc_pkg_cache_src_path(cache_root, expected_sha256, src_dir, sizeof(src_dir)) ||
        !sc_pkg_cache_tmp_dir(cache_root, tmp_dir, sizeof(tmp_dir))) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cache path too long");
        return false;
    }

    /* 1. Ensure archive exists in downloads/sha256/<2>/<64>.tar.gz and verify SHA-256. */
    struct stat st;
    if (lstat(dl_path, &st) == 0) {
        char actual[65] = {};
        if (!sc_pkg_sha256_file(dl_path, actual, err, err_cap)) return false;
        if (strcmp(actual, expected_sha256) != 0) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "cached archive_sha256 mismatch for '%s': expected %s, got %s",
                         url, expected_sha256, actual);
            }
            return false;
        }
    } else {
        if (!allow_fetch) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "cached archive missing for '%s' (%s); run 'safec23 pkg fetch'",
                         url, expected_sha256);
            }
            return false;
        }
        char dl_parent[PATH_MAX];
        snprintf(dl_parent, sizeof(dl_parent), "%s/downloads/sha256/%.2s", cache_root, expected_sha256);
        if (!sc_pkg_mkdir_p(dl_parent, 0755, err, err_cap) ||
            !sc_pkg_mkdir_p(tmp_dir, 0755, err, err_cap)) {
            return false;
        }

        char tmp_dl[PATH_MAX];
        int tn = snprintf(tmp_dl, sizeof(tmp_dl), "%s/dl.XXXXXX", tmp_dir);
        if (tn <= 0 || (size_t)tn >= sizeof(tmp_dl)) return false;
        int fd = mkstemp(tmp_dl);
        if (fd < 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp download file in '%s'", tmp_dir);
            return false;
        }
        close(fd);

        bool dl_ok = false;
        if (strncmp(url, "file://", 7) == 0) {
            if (!allow_file_urls) {
                unlink(tmp_dl);
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "file:// URLs are forbidden outside test mode");
                return false;
            }
            dl_ok = copy_local_file(url + 7, tmp_dl, err, err_cap);
        } else if (strncmp(url, "https://", 8) == 0) {
            char *const argv[] = {
                (char *)"curl", (char *)"-fsSL", (char *)"--proto", (char *)"=https",
                (char *)"--retry", (char *)"3", (char *)"-o", tmp_dl, (char *)"--", (char *)url, nullptr
            };
            dl_ok = run_exec_argv(argv);
            if (!dl_ok && err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "curl failed downloading '%s'", url);
            }
        } else {
            unlink(tmp_dl);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unsupported URL scheme '%s'", url);
            return false;
        }
        if (!dl_ok) {
            unlink(tmp_dl);
            return false;
        }

        /* Verify archive_sha256 byte-for-byte BEFORE inspection or extraction! */
        char actual[65] = {};
        if (!sc_pkg_sha256_file(tmp_dl, actual, err, err_cap)) {
            unlink(tmp_dl);
            return false;
        }
        if (strcmp(actual, expected_sha256) != 0) {
            unlink(tmp_dl);
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "archive_sha256 mismatch for '%s': expected %s, got %s",
                         url, expected_sha256, actual);
            }
            return false;
        }
        (void)chmod(tmp_dl, 0444);
        if (rename(tmp_dl, dl_path) != 0) {
            unlink(tmp_dl);
            if (lstat(dl_path, &st) != 0) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot publish download into cache");
                return false;
            }
        }
    }

    /* 2. Ensure extracted source tree exists in src/sha256/<2>/<64>/. */
    if (lstat(src_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        if (!allow_fetch) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "extracted cache tree missing for '%s' (%s); run 'safec23 pkg fetch'",
                         url, expected_sha256);
            }
            return false;
        }
        /* Pre-extraction tar safety gate! */
        if (!sc_pkg_validate_tar_gz(dl_path, err, err_cap)) return false;

        char src_parent[PATH_MAX];
        snprintf(src_parent, sizeof(src_parent), "%s/src/sha256/%.2s", cache_root, expected_sha256);
        if (!sc_pkg_mkdir_p(src_parent, 0755, err, err_cap) ||
            !sc_pkg_mkdir_p(tmp_dir, 0755, err, err_cap)) {
            return false;
        }

        char stage[PATH_MAX];
        int sn = snprintf(stage, sizeof(stage), "%s/extract.XXXXXX", tmp_dir);
        if (sn <= 0 || (size_t)sn >= sizeof(stage) || mkdtemp(stage) == nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create staging dir in '%s'", tmp_dir);
            return false;
        }

        /* Validate and extract validated regular files/directories directly in-process
         * (zero scan-vs-extract parser differential). */
        if (!stream_tar_gz(dl_path, stage, err, err_cap)) {
            sc_pkg_rm_rf(stage);
            return false;
        }

        char pkg_root[PATH_MAX];
        if (!find_extracted_pkg_root(stage, pkg_root, sizeof(pkg_root), err, err_cap) ||
            !sc_pkg_seal_tree_readonly(pkg_root, err, err_cap)) {
            sc_pkg_rm_rf(stage);
            return false;
        }

        /* Temporarily restore 0700 on pkg_root itself so POSIX cross-directory
         * rename can update '..', then immediately seal src_dir back to 0555. */
        (void)chmod(pkg_root, 0700);
        if (rename(pkg_root, src_dir) != 0) {
            sc_pkg_rm_rf(stage);
            if (lstat(src_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot atomically publish extracted tree into cache");
                return false;
            }
        } else {
            (void)chmod(src_dir, 0555);
            if (strcmp(pkg_root, stage) != 0) {
                sc_pkg_rm_rf(stage);
            }
        }
    }

    if (strlen(src_dir) >= out_cap) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "source cache path too long");
        return false;
    }
    strcpy(out_src_dir, src_dir);
    return true;
}
