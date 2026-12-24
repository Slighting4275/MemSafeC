#define _XOPEN_SOURCE 700

#include "pkg/cache.h"
#include "backend/sha256.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

bool sc_pkg_cache_root(char *out, size_t cap, char *err, size_t err_cap) {
    const char *env = getenv("SAFEC23_CACHE_DIR");
    if (env != nullptr && env[0] != '\0') {
        int n = snprintf(out, cap, "%s", env);
        if (n <= 0 || (size_t)n >= cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "SAFEC23_CACHE_DIR path too long");
            return false;
        }
        return true;
    }
    const char *xdg = getenv("XDG_CACHE_HOME");
    if (xdg != nullptr && xdg[0] != '\0') {
        int n = snprintf(out, cap, "%s/safec23", xdg);
        if (n <= 0 || (size_t)n >= cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "XDG_CACHE_HOME path too long");
            return false;
        }
        return true;
    }
    const char *home = getenv("HOME");
    if (home != nullptr && home[0] != '\0') {
        int n = snprintf(out, cap, "%s/.cache/safec23", home);
        if (n <= 0 || (size_t)n >= cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "HOME cache path too long");
            return false;
        }
        return true;
    }
    if (err != nullptr && err_cap > 0) {
        snprintf(err, err_cap, "cannot determine cache directory (set SAFEC23_CACHE_DIR, XDG_CACHE_HOME, or HOME)");
    }
    return false;
}

bool sc_pkg_mkdir_p(const char *path, mode_t mode, char *err, size_t err_cap) {
    if (path == nullptr || path[0] == '\0') return false;
    char buf[PATH_MAX];
    int n = snprintf(buf, sizeof(buf), "%s", path);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "directory path too long");
        return false;
    }
    for (char *p = buf + 1; *p != '\0'; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, mode) != 0 && errno != EEXIST) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create directory '%s'", buf);
                return false;
            }
            *p = '/';
        }
    }
    if (mkdir(buf, mode) != 0 && errno != EEXIST) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create directory '%s'", buf);
        return false;
    }
    struct stat st;
    if (stat(buf, &st) != 0 || !S_ISDIR(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "'%s' exists and is not a directory", buf);
        return false;
    }
    return true;
}

void sc_pkg_rm_rf(const char *path) {
    if (path == nullptr || path[0] == '\0') return;
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        (void)unlink(path);
        return;
    }
    (void)chmod(path, 0700);
    DIR *d = opendir(path);
    if (d != nullptr) {
        struct dirent *ent;
        while ((ent = readdir(d)) != nullptr) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char child[PATH_MAX];
            int n = snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
            if (n > 0 && (size_t)n < sizeof(child)) sc_pkg_rm_rf(child);
        }
        closedir(d);
    }
    (void)rmdir(path);
}

void sc_pkg_sha256_hex(const uint8_t *data, size_t len, char out_hex[65]) {
    uint8_t digest[32];
    sc_sha256(data != nullptr ? data : (const uint8_t *)"", len, digest);
    static const char HEX[] = "0123456789abcdef";
    for (size_t i = 0; i < 32; ++i) {
        out_hex[2 * i] = HEX[(digest[i] >> 4) & 0xFU];
        out_hex[2 * i + 1] = HEX[digest[i] & 0xFU];
    }
    out_hex[64] = '\0';
}

bool sc_pkg_sha256_file(const char *path, char out_hex[65], char *err, size_t err_cap) {
    struct stat st;
    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot hash non-regular file '%s'", path);
        return false;
    }
    if (st.st_size < 0 || (uint64_t)st.st_size > SC_PKG_MAX_ARCHIVE_BYTES) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "file '%s' exceeds maximum supported size", path);
        return false;
    }
    size_t sz = (size_t)st.st_size;
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open '%s' for hashing", path);
        return false;
    }
    uint8_t *buf = sz > 0 ? malloc(sz) : nullptr;
    if (sz > 0 && buf == nullptr) abort();
    size_t got = sz > 0 ? fread(buf, 1, sz, fp) : 0;
    bool ok = (got == sz) && !ferror(fp);
    if (fclose(fp) != 0) ok = false;
    if (!ok) {
        free(buf);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error hashing '%s'", path);
        return false;
    }
    sc_pkg_sha256_hex(buf, sz, out_hex);
    free(buf);
    return true;
}

bool sc_pkg_cache_download_path(const char *cache_root, const char sha256[65], char *out, size_t cap) {
    int n = snprintf(out, cap, "%s/downloads/sha256/%.2s/%s.tar.gz", cache_root, sha256, sha256);
    return n > 0 && (size_t)n < cap;
}

bool sc_pkg_cache_src_path(const char *cache_root, const char sha256[65], char *out, size_t cap) {
    int n = snprintf(out, cap, "%s/src/sha256/%.2s/%s", cache_root, sha256, sha256);
    return n > 0 && (size_t)n < cap;
}

bool sc_pkg_cache_tmp_dir(const char *cache_root, char *out, size_t cap) {
    int n = snprintf(out, cap, "%s/tmp", cache_root);
    return n > 0 && (size_t)n < cap;
}

static bool seal_walk(const char *path, size_t depth, char *err, size_t err_cap) {
    if (depth > 64) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted archive nesting depth exceeded");
        return false;
    }
    struct stat st;
    if (lstat(path, &st) != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot stat extracted path '%s'", path);
        return false;
    }
    if (S_ISLNK(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted archive contains forbidden symlink '%s'", path);
        return false;
    }
    if ((st.st_mode & 07000) != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted archive contains forbidden setuid/setgid/sticky mode on '%s'", path);
        return false;
    }
    if (S_ISREG(st.st_mode)) {
        if (chmod(path, 0444) != 0) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot mark cached file read-only: '%s'", path);
            return false;
        }
        return true;
    }
    if (!S_ISDIR(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted archive contains forbidden special file '%s'", path);
        return false;
    }
    DIR *d = opendir(path);
    if (d == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open extracted directory '%s'", path);
        return false;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char child[PATH_MAX];
        int n = snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(child)) {
            closedir(d);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "extracted path too long");
            return false;
        }
        if (!seal_walk(child, depth + 1, err, err_cap)) {
            closedir(d);
            return false;
        }
    }
    closedir(d);
    if (chmod(path, 0555) != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot mark cached directory read-only: '%s'", path);
        return false;
    }
    return true;
}

bool sc_pkg_seal_tree_readonly(const char *root, char *err, size_t err_cap) {
    return seal_walk(root, 0, err, err_cap);
}
