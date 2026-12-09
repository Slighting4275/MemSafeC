/* Reads the release record that `make dist` writes next to the canonical archive.
 *
 *   release facts  RECORD          Print the commit, archive and digest as Markdown for the
 *                                  release notes and both wikis.
 *   release verify RECORD HOST...  Download the archive and its .sha256 from each host, given as
 *                                  a base URL serving both or as ARCHIVE_URL,CHECKSUM_URL. Check the
 *                                  digest and compare both files byte-for-byte with the local originals.
 */
#define _XOPEN_SOURCE 700

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "backend/sha256.h"

typedef struct {
    char commit[41], archive[64], checksum_file[72], sha256[65], bytes[24];
} Record;

typedef struct {
    uint8_t *data;
    size_t size;
} Bytes;

[[noreturn]] static void usage(void) {
    fputs("usage: release facts RECORD | release verify RECORD BASE_URL|ARCHIVE_URL,CHECKSUM_URL...\n", stderr);
    exit(2);
}

[[noreturn]] static void fail(const char *message, const char *detail) {
    fprintf(stderr, "release: %s: %s\n", message, detail);
    exit(2);
}

static bool all_of(const char *text, const char *set, size_t len) {
    return strlen(text) == len && strspn(text, set) == len;
}

static void field(char *out, size_t size, const char *value, const char *path) {
    size_t len = strlen(value);
    if (len == 0 || len >= size) fail("malformed record", path);
    memcpy(out, value, len + 1);
}

static Record read_record(const char *path) {
    FILE *file = fopen(path, "r");
    if (file == nullptr) fail("no record (run make dist first)", path);
    Record r = {};
    char line[256];
    while (fgets(line, sizeof line, file) != nullptr) {
        line[strcspn(line, "\n")] = '\0';
        char *value = strchr(line, '=');
        if (value == nullptr) continue;
        *value++ = '\0';
        if (strcmp(line, "SC_RELEASE_COMMIT") == 0) field(r.commit, sizeof r.commit, value, path);
        else if (strcmp(line, "SC_RELEASE_ARCHIVE") == 0) field(r.archive, sizeof r.archive, value, path);
        else if (strcmp(line, "SC_RELEASE_CHECKSUM_FILE") == 0)
            field(r.checksum_file, sizeof r.checksum_file, value, path);
        else if (strcmp(line, "SC_RELEASE_SHA256") == 0) field(r.sha256, sizeof r.sha256, value, path);
        else if (strcmp(line, "SC_RELEASE_BYTES") == 0) field(r.bytes, sizeof r.bytes, value, path);
    }
    if (ferror(file) || fclose(file) != 0) fail("cannot read record", path);
    const char *hex = "0123456789abcdef";
    char expected_archive[64], expected_checksum[72];
    snprintf(expected_archive, sizeof expected_archive, "safec23-%s.tar.gz", r.commit);
    snprintf(expected_checksum, sizeof expected_checksum, "%s.sha256", r.archive);
    if (!all_of(r.commit, hex, 40) || !all_of(r.sha256, hex, 64) || strcmp(r.archive, expected_archive) != 0 ||
        strcmp(r.checksum_file, expected_checksum) != 0 || r.bytes[0] == '\0' ||
        strspn(r.bytes, "0123456789") != strlen(r.bytes))
        fail("malformed record", path);
    return r;
}

static Bytes read_bytes(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) fail("cannot open", path);
    Bytes b = {};
    size_t capacity = 0;
    for (;;) {
        if (b.size == capacity) {
            capacity = capacity == 0 ? 1 << 16 : capacity * 2;
            uint8_t *grown = realloc(b.data, capacity);
            if (grown == nullptr) fail("out of memory reading", path);
            b.data = grown;
        }
        size_t got = fread(b.data + b.size, 1, capacity - b.size, file);
        b.size += got;
        if (got == 0) break;
    }
    if (ferror(file) || fclose(file) != 0) fail("cannot read", path);
    return b;
}

static void hex_digest(Bytes b, char out[65]) {
    uint8_t sum[32];
    sc_sha256(b.data, b.size, sum);
    for (size_t i = 0; i < sizeof sum; ++i) snprintf(out + 2 * i, 3, "%02x", sum[i]);
}

static bool same_bytes(Bytes a, Bytes b) {
    return a.size == b.size && (a.size == 0 || memcmp(a.data, b.data, a.size) == 0);
}

static void join(char out[PATH_MAX], const char *dir, const char *name) {
    int len = snprintf(out, PATH_MAX, "%s/%s", dir, name);
    if (len < 0 || len >= PATH_MAX) fail("path is too long", name);
}

/* The checksum file must name the archive and carry the recorded digest, and the archive
 * bytes must hash to that digest: the same verdict as `sha256sum -c`. */
static bool check_pair(const Record *r, Bytes archive, Bytes checksum, const char *where) {
    char line[160], actual[65];
    snprintf(line, sizeof line, "%s  %s\n", r->sha256, r->archive);
    hex_digest(archive, actual);
    bool listed = checksum.size == strlen(line) && memcmp(checksum.data, line, checksum.size) == 0;
    bool hashed = strcmp(actual, r->sha256) == 0;
    if (!listed) fprintf(stderr, "FAIL %s: %s does not list %s for %s\n", where, r->checksum_file, r->sha256, r->archive);
    if (!hashed) fprintf(stderr, "FAIL %s: %s hashes to %s\n", where, r->archive, actual);
    return listed && hashed;
}

static bool download(const char *url, const char *path) {
    pid_t pid = fork();
    if (pid < 0) fail("cannot start curl", url);
    if (pid == 0) {
        execlp("curl", "curl", "-fsSL", "--retry", "3", "-o", path, "--", url, (char *)nullptr);
        _exit(127);
    }
    int status;
    pid_t got;
    do got = waitpid(pid, &status, 0); while (got < 0 && errno == EINTR);
    return got == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool verify_host(const Record *r, const char *dir, Bytes archive, Bytes checksum, const char *base) {
    char work[PATH_MAX], url[PATH_MAX * 2], got_archive[PATH_MAX], got_checksum[PATH_MAX];
    join(work, dir, "verify-release.XXXXXX");
    if (mkdtemp(work) == nullptr) fail("cannot create download directory", work);
    join(got_archive, work, r->archive);
    join(got_checksum, work, r->checksum_file);
    /* BASE serves both assets; ARCHIVE_URL,CHECKSUM_URL names each one (GitLab uploads). */
    const char *comma = strchr(base, ',');
    size_t base_len = comma != nullptr ? (size_t)(comma - base) : strlen(base);
    while (comma == nullptr && base_len > 0 && base[base_len - 1] == '/') --base_len;
    bool ok = true;
    const char *names[] = { r->archive, r->checksum_file };
    const char *paths[] = { got_archive, got_checksum };
    for (size_t i = 0; i < 2 && ok; ++i) {
        if (comma == nullptr) snprintf(url, sizeof url, "%.*s/%s", (int)base_len, base, names[i]);
        else if (i == 0) snprintf(url, sizeof url, "%.*s", (int)base_len, base);
        else snprintf(url, sizeof url, "%s", comma + 1);
        if (!download(url, paths[i])) {
            fprintf(stderr, "FAIL %s: download failed\n", url);
            ok = false;
        }
    }
    if (ok) {
        Bytes remote_archive = read_bytes(got_archive), remote_checksum = read_bytes(got_checksum);
        ok = check_pair(r, remote_archive, remote_checksum, base);
        if (!same_bytes(remote_archive, archive)) {
            fprintf(stderr, "FAIL %s: archive differs from the local original\n", base);
            ok = false;
        }
        if (!same_bytes(remote_checksum, checksum)) {
            fprintf(stderr, "FAIL %s: checksum file differs from the local original\n", base);
            ok = false;
        }
        free(remote_archive.data);
        free(remote_checksum.data);
    }
    if (ok) {
        (void)unlink(got_archive);
        (void)unlink(got_checksum);
        (void)rmdir(work);
        printf("PASS %.*s archive and checksum match the originals byte-for-byte\n", (int)base_len, base);
    } else {
        fprintf(stderr, "Downloads kept in %s\n", work);
    }
    return ok;
}

int main(int argc, char **argv) {
    if (argc < 3) usage();
    const char *command = argv[1], *record_path = argv[2];
    bool facts = strcmp(command, "facts") == 0, verify = strcmp(command, "verify") == 0;
    if ((!facts && !verify) || (facts && argc != 3) || (verify && argc < 4)) usage();
    Record r = read_record(record_path);

    char dir[PATH_MAX], local_archive[PATH_MAX], local_checksum[PATH_MAX];
    const char *slash = strrchr(record_path, '/');
    if (slash == nullptr) snprintf(dir, sizeof dir, ".");
    else snprintf(dir, sizeof dir, "%.*s", (int)(slash - record_path), record_path);
    join(local_archive, dir, r.archive);
    join(local_checksum, dir, r.checksum_file);
    Bytes archive = read_bytes(local_archive), checksum = read_bytes(local_checksum);
    char size_text[24];
    snprintf(size_text, sizeof size_text, "%zu", archive.size);
    if (!check_pair(&r, archive, checksum, "local") || strcmp(size_text, r.bytes) != 0)
        fail("local archive does not match its record", record_path);

    int status = 0;
    if (facts) {
        printf("- **Release commit:** `%s`\n- **Canonical archive:** `%s` (%s bytes)\n- **SHA-256:** `%s`\n",
               r.commit, r.archive, r.bytes, r.sha256);
    } else {
        for (int i = 3; i < argc; ++i)
            if (!verify_host(&r, dir, archive, checksum, argv[i])) status = 1;
    }
    free(archive.data);
    free(checksum.data);
    if (fflush(stdout) != 0) return 3;
    return status;
}
