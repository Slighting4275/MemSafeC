#define _XOPEN_SOURCE 700

/*
 * Offline Package Manager Verification Gate (`pkg-wf-test`)
 *
 * 100% offline & deterministic (isolated SAFEC23_CACHE_DIR under /tmp,
 * executable outputs under build/ so noexec /tmp never interferes).
 *
 * Group 1: `pkg init` scaffolding, multi-package `pkg fetch`/`verify --locked`/
 *          `check`/`build` on BOTH `--backend=filcc` and `--backend=native`
 *          with colliding `static int helper(void)` and private `"priv.h"`
 *          headers across packages.
 * Group 2: Pinned `.tar.gz` content-addressed cache (`file://` via explicit
 *          test flag), `verify --locked`, read-only cache sealing,
 *          `archive_sha256` tamper rejection, and `tree_sha256` drift rejection
 *          under `--locked`.
 * Group 3: Negative security/safety matrix (unknown TOML key, duplicate key,
 *          NUL characters in manifest and lockfile strings and keys,
 *          `http://` URL, `[filc_c]` in pure package, `..` / absolute / symlink
 *          path escapes, dependency cycles, transitive `pure -> mid -> filc-c`
 *          chain rejection, `filc-c` + `--backend=native` rejection, and
 *          `[filc_c]` Wave 1C diagnostic).
 * Group 4: Pre-extraction tar safety gate rejecting absolute paths, `..`
 *          traversal, symlinks, hardlinks, FIFOs, and setuid/setgid modes.
 */

#include "backend/native.h"
#include "codegen/emit_c23.h"
#include "common/target.h"
#include "driver/frontend.h"
#include "driver/version.h"
#include "pkg/cache.h"
#include "pkg/fetch.h"
#include "pkg/graph.h"
#include "pkg/index.h"
#include "pkg/lockfile.h"
#include "pkg/manifest.h"
#include "pkg/pack.h"
#include "pkg/registry.h"
#include "pkg/semver.h"
#include "pkg/toml.h"
#include "test_process.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void write_file_bytes(const char *path, const char *text, size_t len) {
    FILE *fp = fopen(path, "wb");
    REQUIRE(fp != nullptr);
    REQUIRE(fwrite(text, 1, len, fp) == len);
    REQUIRE(fclose(fp) == 0);
}

static void write_file_str(const char *path, const char *text) {
    write_file_bytes(path, text, strlen(text));
}

static size_t count_dir_entries(const char *dir_path) {
    DIR *d = opendir(dir_path);
    REQUIRE(d != nullptr);
    size_t n = 0;
    for (struct dirent *e = readdir(d); e != nullptr; e = readdir(d)) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        ++n;
    }
    closedir(d);
    return n;
}

/* Backend A's intermediate C must not appear beside a program. */
static void expect_no_c_file(const char *label, const char *dir_path) {
    DIR *d = opendir(dir_path);
    REQUIRE(d != nullptr);
    for (struct dirent *e = readdir(d); e != nullptr; e = readdir(d)) {
        size_t n = strlen(e->d_name);
        if (n < 2 || strcmp(e->d_name + n - 2, ".c") != 0) continue;
        fprintf(stderr, "FAIL [pkg_wf_test] %s left %s/%s\n", label, dir_path, e->d_name);
        exit(1);
    }
    closedir(d);
}

static void mkdir_req(const char *path) {
    char err[256] = {};
    REQUIRE(sc_pkg_mkdir_p(path, 0755, err, sizeof(err)));
}

static Result run_cli(const char *const argv[]) {
    return run_command_timeout(argv, 120);
}

static void expect_cli_ok(const char *label, const char *const argv[]) {
    Result r = run_cli(argv);
    if (r.status != 0) {
        fprintf(stderr, "FAIL [pkg_wf_test] expected OK for %s (status %d):\nstdout:\n%s\nstderr:\n%s\n",
                label, r.status, r.out.data, r.err.data);
        free_result(r);
        exit(1);
    }
    free_result(r);
}

static void expect_cli_fail(const char *label, const char *const argv[], const char *needle) {
    Result r = run_cli(argv);
    bool matched = (needle == nullptr) ||
                   (strstr(r.err.data, needle) != nullptr) ||
                   (strstr(r.out.data, needle) != nullptr);
    if (r.status == 0 || !matched) {
        fprintf(stderr, "FAIL [pkg_wf_test] expected failure containing '%s' for %s (status %d):\nstdout:\n%s\nstderr:\n%s\n",
                needle ? needle : "", label, r.status, r.out.data, r.err.data);
        free_result(r);
        exit(1);
    }
    free_result(r);
}

/* Writes one POSIX ustar header + padded payload into dst (returns bytes written). */
static size_t write_tar_entry(uint8_t *dst,
                              const char *entry_name,
                              uint8_t typeflag,
                              unsigned mode,
                              const char *linkname,
                              const uint8_t *payload,
                              size_t pay_len) {
    size_t nlen = strlen(entry_name);
    REQUIRE(nlen < 100);
    memcpy(dst, entry_name, nlen);
    snprintf((char *)(dst + 100), 8, "%07o", mode);
    snprintf((char *)(dst + 108), 8, "%07o", 0U);
    snprintf((char *)(dst + 116), 8, "%07o", 0U);
    snprintf((char *)(dst + 124), 12, "%011lo", (unsigned long)pay_len);
    snprintf((char *)(dst + 136), 12, "%011o", 0U);
    memset(dst + 148, ' ', 8);
    dst[156] = typeflag;
    if (linkname != nullptr) {
        size_t llen = strlen(linkname);
        REQUIRE(llen < 100);
        memcpy(dst + 157, linkname, llen);
    }
    memcpy(dst + 257, "ustar", 6);
    dst[263] = '0';
    dst[264] = '0';
    unsigned sum = 0;
    for (size_t i = 0; i < 512; ++i) sum += dst[i];
    snprintf((char *)(dst + 148), 8, "%06o", sum);
    dst[154] = '\0';
    dst[155] = ' ';
    if (pay_len > 0) memcpy(dst + 512, payload, pay_len);
    size_t pay_blocks = (pay_len + 511) / 512;
    return (1 + pay_blocks) * 512;
}

static void gzip_bytes_to_file(const char *out_tgz, const uint8_t *tar, size_t total_tar) {
    int pipefd[2];
    REQUIRE(pipe(pipefd) == 0);
    int outfd = open(out_tgz, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    REQUIRE(outfd >= 0);

    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        close(pipefd[1]);
        dup2(pipefd[0], STDIN_FILENO);
        dup2(outfd, STDOUT_FILENO);
        close(pipefd[0]);
        close(outfd);
        char *const argv[] = { (char *)"gzip", (char *)"-n", (char *)"-c", nullptr };
        execvp("gzip", argv);
        _exit(127);
    }
    close(pipefd[0]);
    close(outfd);
    size_t written = 0;
    while (written < total_tar) {
        ssize_t w = write(pipefd[1], tar + written, total_tar - written);
        if (w < 0 && errno == EINTR) continue;
        REQUIRE(w > 0);
        written += (size_t)w;
    }
    close(pipefd[1]);
    int st = 0;
    REQUIRE(waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

/* Creates a gzipped POSIX ustar tarball with one crafted header + payload (no shell). */
static void make_crafted_tar_gz(const char *out_tgz,
                                const char *entry_name,
                                uint8_t typeflag,
                                unsigned mode,
                                const char *linkname,
                                const char *payload) {
    size_t pay_len = payload != nullptr ? strlen(payload) : 0;
    size_t pay_blocks = (pay_len + 511) / 512;
    size_t total_tar = (1 + pay_blocks + 2) * 512;
    uint8_t *tar = calloc(1, total_tar);
    REQUIRE(tar != nullptr);
    (void)write_tar_entry(tar, entry_name, typeflag, mode, linkname,
                          (const uint8_t *)payload, pay_len);
    gzip_bytes_to_file(out_tgz, tar, total_tar);
    free(tar);
}

/* Creates a gzipped tarball with an extended header followed by a regular file entry. */
static void make_crafted_ext_tar_gz(const char *out_tgz,
                                    uint8_t ext_typeflag,
                                    const char *ext_payload,
                                    const char *file_name,
                                    const char *file_payload) {
    size_t ext_len = strlen(ext_payload);
    size_t file_len = strlen(file_payload);
    size_t ext_blocks = (ext_len + 511) / 512;
    size_t file_blocks = (file_len + 511) / 512;
    size_t total_tar = (1 + ext_blocks + 1 + file_blocks + 2) * 512;
    uint8_t *tar = calloc(1, total_tar);
    REQUIRE(tar != nullptr);
    size_t off = write_tar_entry(tar, "PaxHeader/item", ext_typeflag, 0644, nullptr,
                                 (const uint8_t *)ext_payload, ext_len);
    (void)write_tar_entry(tar + off, file_name, '0', 0644, nullptr,
                          (const uint8_t *)file_payload, file_len);
    gzip_bytes_to_file(out_tgz, tar, total_tar);
    free(tar);
}

/* Group 1: `pkg init`, multi-package `pkg check` & `pkg build` on BOTH backends. */
static void test_group1_init_and_multi_pkg(const char *compiler, const char *work) {
    char sc_lib[PATH_MAX], sc_bin[PATH_MAX], sc_out[PATH_MAX];
    snprintf(sc_lib, sizeof(sc_lib), "%s/init_lib", work);
    snprintf(sc_bin, sizeof(sc_bin), "%s/init_bin", work);
    snprintf(sc_out, sizeof(sc_out), "%s/init_bin_exe", work);

    expect_cli_ok("pkg init --lib", (const char *const[]){
        compiler, "pkg", "init", "--lib", "--name", "mylib", "--dir", sc_lib, nullptr
    });
    expect_cli_ok("pkg check scaffolded lib", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", sc_lib, nullptr
    });

    expect_cli_ok("pkg init --bin", (const char *const[]){
        compiler, "pkg", "init", "--bin", "--name", "myapp", "--dir", sc_bin, nullptr
    });
    expect_cli_ok("pkg build scaffolded bin", (const char *const[]){
        compiler, "pkg", "build", "--backend=native", "--manifest-dir", sc_bin, "-o", sc_out, nullptr
    });
    expect_cli_ok("exec scaffolded bin", (const char *const[]){ sc_out, nullptr });

    /* Multi-package workspace with colliding static helper() and private "priv.h" headers. */
    char dir_a[PATH_MAX], dir_b[PATH_MAX], dir_app[PATH_MAX], p[PATH_MAX];
    snprintf(dir_a, sizeof(dir_a), "%s/pkg_a", work);
    snprintf(dir_b, sizeof(dir_b), "%s/pkg_b", work);
    snprintf(dir_app, sizeof(dir_app), "%s/app", work);

    snprintf(p, sizeof(p), "%s/include/pkg_a", dir_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", dir_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir_a);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"pkg_a\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[lib]\n"
        "include_dir = \"include\"\n"
        "sources = [\"src/a.sc\"]\n");
    snprintf(p, sizeof(p), "%s/include/pkg_a/a.h", dir_a);
    write_file_str(p, "int pkg_a_val(void);\n");
    snprintf(p, sizeof(p), "%s/src/priv.h", dir_a);
    write_file_str(p, "#define PRIV_NUM 11\n");
    snprintf(p, sizeof(p), "%s/src/a.sc", dir_a);
    write_file_str(p,
        "#include \"priv.h\"\n"
        "#include \"pkg_a/a.h\"\n"
        "static const int k = 2;\n"
        "static int helper(void) { return PRIV_NUM + k; }\n"
        "int pkg_a_val(void) { return helper(); }\n");

    snprintf(p, sizeof(p), "%s/include/pkg_b", dir_b); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", dir_b); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir_b);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"pkg_b\"\n"
        "version = \"0.2.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[lib]\n"
        "include_dir = \"include\"\n"
        "sources = [\"src/b.sc\"]\n");
    snprintf(p, sizeof(p), "%s/include/pkg_b/b.h", dir_b);
    write_file_str(p, "int pkg_b_val(void);\n");
    snprintf(p, sizeof(p), "%s/src/priv.h", dir_b);
    write_file_str(p, "#define PRIV_NUM 40\n");
    snprintf(p, sizeof(p), "%s/src/b.sc", dir_b);
    write_file_str(p,
        "#include \"priv.h\"\n"
        "#include \"pkg_b/b.h\"\n"
        "static const int k = 7;\n"
        "static int helper(void) { return PRIV_NUM + k; }\n"
        "int pkg_b_val(void) { return helper(); }\n");

    snprintf(p, sizeof(p), "%s/src", dir_app); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir_app);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"app\"\n"
        "version = \"1.0.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"app\"\n"
        "entry = \"src/main.sc\"\n"
        "[build]\n"
        "default_backend = \"filcc\"\n"
        "trap_overflow = true\n"
        "[dependencies]\n"
        "pkg_a = { path = \"../pkg_a\" }\n"
        "pkg_b = { path = \"../pkg_b\" }\n");
    snprintf(p, sizeof(p), "%s/src/main.sc", dir_app);
    write_file_str(p,
        "#include \"pkg_a/a.h\"\n"
        "#include \"pkg_b/b.h\"\n"
        "static const int k = 5;\n"
        "static int helper(void) { return k; }\n"
        "int main(void) {\n"
        "    int total = pkg_a_val() + pkg_b_val() + helper();\n"
        "    return total == 65 ? 0 : 1;\n"
        "}\n");

    expect_cli_ok("pkg fetch path workspace", (const char *const[]){
        compiler, "pkg", "fetch", "--manifest-dir", dir_app, nullptr
    });
    expect_cli_ok("pkg verify --locked path workspace", (const char *const[]){
        compiler, "pkg", "verify", "--locked", "--manifest-dir", dir_app, nullptr
    });
    expect_cli_ok("pkg check --locked path workspace", (const char *const[]){
        compiler, "pkg", "check", "--locked", "--manifest-dir", dir_app, nullptr
    });

    char out_filc[PATH_MAX], out_native[PATH_MAX];
    snprintf(out_filc, sizeof(out_filc), "%s/app_filc", work);
    snprintf(out_native, sizeof(out_native), "%s/app_native", work);

    expect_cli_ok("pkg build --backend=filcc", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--backend=filcc", "--manifest-dir", dir_app, "-o", out_filc, nullptr
    });
    expect_cli_ok("exec app_filc", (const char *const[]){ out_filc, nullptr });
    expect_no_c_file("pkg build --backend=filcc", work);
    /* The default output goes to target/, which must hold the program alone. */
    expect_cli_ok("pkg build --backend=filcc in target/", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--backend=filcc", "--manifest-dir", dir_app, nullptr
    });
    char target_dir[PATH_MAX];
    snprintf(target_dir, sizeof(target_dir), "%s/target", dir_app);
    expect_no_c_file("pkg build --backend=filcc in target/", target_dir);

    expect_cli_ok("pkg build --backend=native", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--backend=native", "--manifest-dir", dir_app, "-o", out_native, nullptr
    });
    expect_cli_ok("exec app_native", (const char *const[]){ out_native, nullptr });
}

/* Group 2: Pinned `.tar.gz` fetch, cache sealing, verify --locked, tamper & drift rejection. */
static void test_group2_tar_cache_and_lockfile(const char *compiler, const char *work, const char *cache_dir) {
    char src_pkg[PATH_MAX], p[PATH_MAX], tgz_path[PATH_MAX];
    snprintf(src_pkg, sizeof(src_pkg), "%s/tar_src/url_lib", work);
    snprintf(p, sizeof(p), "%s/include/url_lib", src_pkg); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", src_pkg); mkdir_req(p);

    snprintf(p, sizeof(p), "%s/safec23.toml", src_pkg);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"url_lib\"\n"
        "version = \"1.2.3\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[lib]\n"
        "include_dir = \"include\"\n"
        "sources = [\"src/lib.sc\"]\n");
    snprintf(p, sizeof(p), "%s/include/url_lib/url_lib.h", src_pkg);
    write_file_str(p, "int url_lib_answer(void);\n");
    snprintf(p, sizeof(p), "%s/src/lib.sc", src_pkg);
    write_file_str(p,
        "#include \"url_lib/url_lib.h\"\n"
        "static int helper(void) { return 42; }\n"
        "int url_lib_answer(void) { return helper(); }\n");

    char tar_parent[PATH_MAX];
    snprintf(tar_parent, sizeof(tar_parent), "%s/tar_src", work);
    snprintf(tgz_path, sizeof(tgz_path), "%s/url_lib-1.2.3.tar.gz", work);
    expect_cli_ok("create url_lib tarball", (const char *const[]){
        "tar", "-czf", tgz_path, "-C", tar_parent, "url_lib", nullptr
    });

    char canon_tgz[PATH_MAX];
    REQUIRE(realpath(tgz_path, canon_tgz) != nullptr);
    char archive_sha[65] = {}, errbuf[256] = {};
    REQUIRE(sc_pkg_sha256_file(canon_tgz, archive_sha, errbuf, sizeof(errbuf)));

    /* App depending on pinned file:// tarball. */
    char app_dir[PATH_MAX];
    snprintf(app_dir, sizeof(app_dir), "%s/url_app", work);
    snprintf(p, sizeof(p), "%s/src", app_dir); mkdir_req(p);
    char manifest_txt[PATH_MAX + 512];
    snprintf(manifest_txt, sizeof(manifest_txt),
        "schema = 1\n"
        "[package]\n"
        "name = \"url_app\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"url_app\"\n"
        "entry = \"src/main.sc\"\n"
        "[dependencies]\n"
        "url_lib = { url = \"file://%s\", sha256 = \"%s\" }\n",
        canon_tgz, archive_sha);
    snprintf(p, sizeof(p), "%s/safec23.toml", app_dir);
    write_file_str(p, manifest_txt);
    snprintf(p, sizeof(p), "%s/src/main.sc", app_dir);
    write_file_str(p,
        "#include \"url_lib/url_lib.h\"\n"
        "static int helper(void) { return 8; }\n"
        "int main(void) { return (url_lib_answer() + helper()) == 50 ? 0 : 1; }\n");

    /* Without --allow-file-url, file:// must be rejected! */
    expect_cli_fail("file:// rejected without --allow-file-url", (const char *const[]){
        compiler, "pkg", "fetch", "--manifest-dir", app_dir, nullptr
    }, "file://");

    /* With --allow-file-url, fetch + verify --locked + build on BOTH backends must pass. */
    expect_cli_ok("pkg fetch pinned tarball", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", app_dir, nullptr
    });

    /* Confirm cache layout and read-only sealing (both files 0444 and directories 0555). */
    char dl_path[PATH_MAX], cached_manifest[PATH_MAX], cached_sub[PATH_MAX];
    REQUIRE(sc_pkg_cache_download_path(cache_dir, archive_sha, dl_path, sizeof(dl_path)));
    struct stat st;
    REQUIRE(lstat(dl_path, &st) == 0 && S_ISREG(st.st_mode));
    char src_cache[PATH_MAX];
    REQUIRE(sc_pkg_cache_src_path(cache_dir, archive_sha, src_cache, sizeof(src_cache)));
    REQUIRE(lstat(src_cache, &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 0222) == 0);
    snprintf(cached_sub, sizeof(cached_sub), "%s/src", src_cache);
    REQUIRE(lstat(cached_sub, &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 0222) == 0);
    snprintf(cached_manifest, sizeof(cached_manifest), "%s/safec23.toml", src_cache);
    REQUIRE(lstat(cached_manifest, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0222) == 0);

    expect_cli_ok("pkg verify --locked offline", (const char *const[]){
        compiler, "pkg", "verify", "--locked", "--allow-file-url", "--manifest-dir", app_dir, nullptr
    });

    char out_filc[PATH_MAX], out_native[PATH_MAX];
    snprintf(out_filc, sizeof(out_filc), "%s/url_app_filc", work);
    snprintf(out_native, sizeof(out_native), "%s/url_app_native", work);
    expect_cli_ok("pkg build url_app filcc", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--allow-file-url", "--backend=filcc",
        "--manifest-dir", app_dir, "-o", out_filc, nullptr
    });
    expect_cli_ok("exec url_app_filc", (const char *const[]){ out_filc, nullptr });
    expect_cli_ok("pkg build url_app native", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--allow-file-url", "--backend=native",
        "--manifest-dir", app_dir, "-o", out_native, nullptr
    });
    expect_cli_ok("exec url_app_native", (const char *const[]){ out_native, nullptr });

    /* Negative: archive_sha256 tamper rejection. */
    char bad_sha[65];
    memcpy(bad_sha, archive_sha, 65);
    bad_sha[0] = (bad_sha[0] == 'a') ? 'b' : 'a';
    char bad_app[PATH_MAX];
    snprintf(bad_app, sizeof(bad_app), "%s/bad_sha_app", work);
    snprintf(p, sizeof(p), "%s/src", bad_app); mkdir_req(p);
    snprintf(manifest_txt, sizeof(manifest_txt),
        "schema = 1\n"
        "[package]\n"
        "name = \"bad_sha_app\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"bad_sha_app\"\n"
        "entry = \"src/main.sc\"\n"
        "[dependencies]\n"
        "url_lib = { url = \"file://%s\", sha256 = \"%s\" }\n",
        canon_tgz, bad_sha);
    snprintf(p, sizeof(p), "%s/safec23.toml", bad_app);
    write_file_str(p, manifest_txt);
    snprintf(p, sizeof(p), "%s/src/main.sc", bad_app);
    write_file_str(p, "int main(void) { return 0; }\n");
    expect_cli_fail("archive_sha256 tamper rejected", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", bad_app, nullptr
    }, "archive_sha256 mismatch");

    /* Negative: tree_sha256 drift rejection under --locked. */
    snprintf(p, sizeof(p), "%s/src/main.sc", app_dir);
    write_file_str(p,
        "/* tampered after lock */\n"
        "#include \"url_lib/url_lib.h\"\n"
        "static int helper(void) { return 8; }\n"
        "int main(void) { return (url_lib_answer() + helper()) == 50 ? 0 : 1; }\n");
    expect_cli_fail("tree_sha256 drift rejected under verify --locked", (const char *const[]){
        compiler, "pkg", "verify", "--locked", "--allow-file-url", "--manifest-dir", app_dir, nullptr
    }, "tree_sha256 drift");
    expect_cli_fail("tree_sha256 drift rejected under check --locked", (const char *const[]){
        compiler, "pkg", "check", "--locked", "--allow-file-url", "--manifest-dir", app_dir, nullptr
    }, "tree_sha256 drift");
}

/* Group 3: Negative security/safety matrix. */
static void test_group3_negative_matrix(const char *compiler, const char *work) {
    char dir[PATH_MAX], p[PATH_MAX], err[512];

    /* 1. Unknown TOML key */
    snprintf(dir, sizeof(dir), "%s/neg_unknown", work);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", dir); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", dir);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"neg\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "bogus_key = true\n"
        "[[bin]]\n"
        "name = \"neg\"\n"
        "entry = \"src/main.sc\"\n");
    ScPkgManifest m = {};
    REQUIRE(!sc_pkg_manifest_load(dir, nullptr, &m, err, sizeof(err)));
    REQUIRE(strstr(err, "unknown key 'bogus_key'") != nullptr);

    /* 2. Duplicate TOML key */
    ScTomlValue *tv = nullptr;
    REQUIRE(!sc_toml_parse("a = 1\na = 2\n", 12, &tv, err, sizeof(err)));
    REQUIRE(strstr(err, "duplicate key") != nullptr);

    /* 2b. A NUL in a key or string ended the C string early, so that a manifest or
     * lockfile could hold "name\u0000x" beside `name`, or a value that reads as another. */
    snprintf(dir, sizeof(dir), "%s/neg_nul", work);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", dir); write_file_str(p, "int main(void) { return 0; }\n");
    static const char NUL_ESCAPE[] = "NUL escape is not permitted in strings or keys";
    static const char NUL_BYTE[] = "TOML input contains NUL byte";
    /* `@` stands for a raw NUL byte. */
    static const struct { const char *name, *extra, *expected; } NUL_MANIFESTS[] = {
        { "\"neg_nul\"", "", nullptr },
        { "\"neg_nul\"", "\"name\\u0000x\" = \"other\"\n", NUL_ESCAPE },
        { "\"neg_nul\"", "\"license\\U00000000\" = \"MIT\"\n", NUL_ESCAPE },
        { "\"neg_nul\\u0000evil\"", "", NUL_ESCAPE },
        { "\"neg_nul\"", "\"name@x\" = \"other\"\n", NUL_BYTE },
        { "\"neg_nul@evil\"", "", NUL_BYTE },
        { "'neg_nul@evil'", "", NUL_BYTE },
        { "\"neg_nul\"", "\"name\\u0001x\" = \"other\"\n", "unknown key 'name\x01x'" },
    };
    for (size_t i = 0; i < sizeof(NUL_MANIFESTS) / sizeof(NUL_MANIFESTS[0]); ++i) {
        char text[512];
        int n = snprintf(text, sizeof(text),
                         "schema = 1\n[package]\nname = %s\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\n"
                         "safety = \"pure\"\n%s[[bin]]\nname = \"neg_nul\"\nentry = \"src/main.sc\"\n",
                         NUL_MANIFESTS[i].name, NUL_MANIFESTS[i].extra);
        REQUIRE(n > 0 && (size_t)n < sizeof(text));
        for (int k = 0; k < n; ++k) {
            if (text[k] == '@') text[k] = '\0';
        }
        snprintf(p, sizeof(p), "%s/safec23.toml", dir);
        write_file_bytes(p, text, (size_t)n);
        const char *expected = NUL_MANIFESTS[i].expected;
        m = (ScPkgManifest){};
        bool loaded = sc_pkg_manifest_load(dir, nullptr, &m, err, sizeof(err));
        if (expected == nullptr) {
            REQUIRE(loaded && strcmp(m.name, "neg_nul") == 0);
            sc_pkg_manifest_destroy(&m);
            continue;
        }
        REQUIRE(!loaded && strstr(err, expected) != nullptr);
        for (int b = 0; b < 2; ++b) {
            char out[PATH_MAX];
            snprintf(out, sizeof(out), "%s/neg_nul.out", dir);
            expect_cli_fail("NUL in safec23.toml", (const char *const[]){
                compiler, "pkg", "build", b == 0 ? "--backend=filcc" : "--backend=native", "--manifest-dir", dir, "-o", out, nullptr
            }, expected);
            REQUIRE(access(out, F_OK) != 0);
        }
    }
    static const struct { const char *text, *expected; } NUL_LOCKS[] = {
        { "schema = 1\nroot = \"app\"\n\"root\\u0000x\" = \"evil\"\neffective_safety = \"pure\"\n", NUL_ESCAPE },
        { "schema = 1\nroot = \"app\\u0000evil\"\neffective_safety = \"pure\"\n", NUL_ESCAPE },
        { "schema = 1\nroot = \"app@evil\"\neffective_safety = \"pure\"\n", NUL_BYTE },
    };
    for (size_t i = 0; i < sizeof(NUL_LOCKS) / sizeof(NUL_LOCKS[0]); ++i) {
        char text[256];
        size_t n = strlen(NUL_LOCKS[i].text);
        REQUIRE(n < sizeof(text));
        for (size_t k = 0; k < n; ++k) text[k] = NUL_LOCKS[i].text[k] == '@' ? '\0' : NUL_LOCKS[i].text[k];
        snprintf(p, sizeof(p), "%s/safec23.lock", dir);
        write_file_bytes(p, text, n);
        ScPkgLockfile lock = {};
        REQUIRE(!sc_pkg_lockfile_read(p, &lock, err, sizeof(err)) && strstr(err, NUL_LOCKS[i].expected) != nullptr);
    }

    /* 3. Plain http:// URL forbidden */
    snprintf(dir, sizeof(dir), "%s/neg_http", work);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", dir); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", dir);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"neg_http\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"neg_http\"\n"
        "entry = \"src/main.sc\"\n"
        "[dependencies]\n"
        "x = { url = \"http://example.com/x.tar.gz\", sha256 = \"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\" }\n");
    REQUIRE(!sc_pkg_manifest_load(dir, nullptr, &m, err, sizeof(err)));
    REQUIRE(strstr(err, "http://") != nullptr);

    /* 4. [filc_c] forbidden when safety = "pure" */
    snprintf(dir, sizeof(dir), "%s/neg_pure_filcc", work);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", dir); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", dir);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"neg_pf\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"neg_pf\"\n"
        "entry = \"src/main.sc\"\n"
        "[filc_c]\n"
        "sources = []\n");
    REQUIRE(!sc_pkg_manifest_load(dir, nullptr, &m, err, sizeof(err)));
    REQUIRE(strstr(err, "[filc_c]") != nullptr);

    /* 5. `..` path escape in manifest */
    snprintf(dir, sizeof(dir), "%s/neg_dotdot", work);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"neg_dd\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"neg_dd\"\n"
        "entry = \"../outside.sc\"\n");
    REQUIRE(!sc_pkg_manifest_load(dir, nullptr, &m, err, sizeof(err)));
    REQUIRE(strstr(err, "escapes") != nullptr);

    /* 6. Symlink escaping package root */
    char outside_file[PATH_MAX];
    snprintf(outside_file, sizeof(outside_file), "%s/outside.sc", work);
    write_file_str(outside_file, "int main(void) { return 0; }\n");
    snprintf(dir, sizeof(dir), "%s/neg_symlink", work);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    char sym_target[PATH_MAX], canon_out[PATH_MAX];
    REQUIRE(realpath(outside_file, canon_out) != nullptr);
    snprintf(sym_target, sizeof(sym_target), "%s/src/link.sc", dir);
    REQUIRE(symlink(canon_out, sym_target) == 0);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"neg_sym\"\n"
        "version = \"0.1.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"neg_sym\"\n"
        "entry = \"src/link.sc\"\n");
    REQUIRE(!sc_pkg_manifest_load(dir, nullptr, &m, err, sizeof(err)));
    REQUIRE(strstr(err, "symlink") != nullptr);

    /* 7. Dependency cycle rejection (cyc_a -> cyc_b -> cyc_a) */
    char cyc_a[PATH_MAX], cyc_b[PATH_MAX];
    snprintf(cyc_a, sizeof(cyc_a), "%s/cyc_a", work);
    snprintf(cyc_b, sizeof(cyc_b), "%s/cyc_b", work);
    snprintf(p, sizeof(p), "%s/src", cyc_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", cyc_b); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/a.sc", cyc_a); write_file_str(p, "int ca(void) { return 1; }\n");
    snprintf(p, sizeof(p), "%s/src/b.sc", cyc_b); write_file_str(p, "int cb(void) { return 2; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", cyc_a);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"cyc_a\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\nsources = [\"src/a.sc\"]\n[dependencies]\ncyc_b = { path = \"../cyc_b\" }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", cyc_b);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"cyc_b\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\nsources = [\"src/b.sc\"]\n[dependencies]\ncyc_a = { path = \"../cyc_a\" }\n");
    expect_cli_fail("dependency cycle rejected", (const char *const[]){
        compiler, "pkg", "verify", "--manifest-dir", cyc_a, nullptr
    }, "dependency cycle detected");

    /* 8. Transitive safety-tier rejection: app (pure) -> mid (pure) -> dep (filc-c) */
    char tier_app[PATH_MAX], tier_mid[PATH_MAX], tier_dep[PATH_MAX];
    snprintf(tier_app, sizeof(tier_app), "%s/tier_app", work);
    snprintf(tier_mid, sizeof(tier_mid), "%s/tier_mid", work);
    snprintf(tier_dep, sizeof(tier_dep), "%s/tier_dep", work);
    snprintf(p, sizeof(p), "%s/src", tier_app); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", tier_mid); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", tier_dep); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", tier_app); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/src/mid.sc", tier_mid); write_file_str(p, "int mid_f(void) { return 1; }\n");
    snprintf(p, sizeof(p), "%s/src/dep.sc", tier_dep); write_file_str(p, "int dep_f(void) { return 2; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", tier_dep);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"dep\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[lib]\nsources = [\"src/dep.sc\"]\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", tier_mid);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"mid\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\nsources = [\"src/mid.sc\"]\n[dependencies]\ndep = { path = \"../tier_dep\" }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", tier_app);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"app\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"app\"\nentry = \"src/main.sc\"\n[dependencies]\nmid = { path = \"../tier_mid\" }\n");
    expect_cli_fail("pure -> mid -> filc-c rejected with exact chain", (const char *const[]){
        compiler, "pkg", "verify", "--manifest-dir", tier_app, nullptr
    }, "app (pure) -> mid (pure) -> dep (filc-c)");

    /* 9. filc-c package rejects --backend=native before compilation (SC0906). */
    char fc_app[PATH_MAX], fc_out[PATH_MAX];
    snprintf(fc_app, sizeof(fc_app), "%s/fc_app", work);
    snprintf(fc_out, sizeof(fc_out), "%s/fc_out", work);
    snprintf(p, sizeof(p), "%s/src", fc_app); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", fc_app); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", fc_app);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"fc_app\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"fc_app\"\nentry = \"src/main.sc\"\n[dependencies]\ndep = { path = \"../tier_dep\" }\n");
    expect_cli_fail("filc-c rejects --backend=native", (const char *const[]){
        compiler, "pkg", "build", "--backend=native", "--manifest-dir", fc_app, "-o", fc_out, nullptr
    }, "SC0906");
    /* Same filc-c package (no [filc_c] C sources) builds & runs cleanly under --backend=filcc. */
    expect_cli_ok("filc-c builds under --backend=filcc", (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", fc_app, "-o", fc_out, nullptr
    });
    expect_cli_ok("exec fc_out", (const char *const[]){ fc_out, nullptr });

    /* 10. filc-c package with [filc_c] C sources passes verify, check, and builds cleanly under --backend=filcc (Wave 1C). */
    char fc_bridge[PATH_MAX];
    snprintf(fc_bridge, sizeof(fc_bridge), "%s/fc_bridge", work);
    snprintf(p, sizeof(p), "%s/src", fc_bridge); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", fc_bridge); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", fc_bridge);
    write_file_str(p, "[[sc::filc_extern]] int shim(void);\nint main(void) { return shim() == 1 ? 0 : 1; }\n");
    snprintf(p, sizeof(p), "%s/csrc/shim.c", fc_bridge); write_file_str(p, "int shim(void) { return 1; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", fc_bridge);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"fc_bridge\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"fc_bridge\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/shim.c\"]\nexported_symbols = [\"shim\"]\n");
    expect_cli_ok("filc-c with [filc_c] passes pkg verify", (const char *const[]){
        compiler, "pkg", "verify", "--manifest-dir", fc_bridge, nullptr
    });
    expect_cli_ok("filc-c with [filc_c] passes pkg check", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", fc_bridge, nullptr
    });
    expect_cli_ok("filc-c with [filc_c] builds under --backend=filcc", (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", fc_bridge, "-o", fc_out, nullptr
    });
    expect_cli_ok("exec fc_bridge output", (const char *const[]){ fc_out, nullptr });
    expect_cli_fail("filc-c with [filc_c] rejects --backend=native", (const char *const[]){
        compiler, "pkg", "build", "--backend=native", "--manifest-dir", fc_bridge, "-o", fc_out, nullptr
    }, "SC0906");
}

/* Group 4: Malicious tar pre-extraction rejections. */
static void test_group4_malicious_tars(const char *work, const char *cache_dir) {
    char tgz[PATH_MAX], err[512];

    /* 1. Absolute path */
    snprintf(tgz, sizeof(tgz), "%s/mal_abs.tar.gz", work);
    make_crafted_tar_gz(tgz, "/tmp/evil.txt", '0', 0644, nullptr, "evil");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "absolute path") != nullptr);

    /* 2. .. traversal */
    snprintf(tgz, sizeof(tgz), "%s/mal_dotdot.tar.gz", work);
    make_crafted_tar_gz(tgz, "pkg/../../evil.txt", '0', 0644, nullptr, "evil");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "..") != nullptr);

    /* 3. Symlink entry */
    snprintf(tgz, sizeof(tgz), "%s/mal_symlink.tar.gz", work);
    make_crafted_tar_gz(tgz, "pkg/link", '2', 0777, "/etc/passwd", nullptr);
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "symlink") != nullptr);

    /* 4. Hardlink entry */
    snprintf(tgz, sizeof(tgz), "%s/mal_hardlink.tar.gz", work);
    make_crafted_tar_gz(tgz, "pkg/hlink", '1', 0644, "pkg/target", nullptr);
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "hardlink") != nullptr);

    /* 5. Setuid bit */
    snprintf(tgz, sizeof(tgz), "%s/mal_suid.tar.gz", work);
    make_crafted_tar_gz(tgz, "pkg/suid", '0', 04755, nullptr, "data");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "setuid") != nullptr);

    /* 6. FIFO special node */
    snprintf(tgz, sizeof(tgz), "%s/mal_fifo.tar.gz", work);
    make_crafted_tar_gz(tgz, "pkg/pipe", '6', 0644, nullptr, nullptr);
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "FIFO") != nullptr);

    /* 7. Global PAX ('g') header rejected unconditionally */
    snprintf(tgz, sizeof(tgz), "%s/mal_pax_global.tar.gz", work);
    make_crafted_ext_tar_gz(tgz, 'g', "19 path=pkg/evil.c\n", "pkg/ok.c", "int x = 1;\n");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "Global PAX") != nullptr);

    /* 8. PAX ('x') linkpath override rejected, including after a record with embedded newline */
    snprintf(tgz, sizeof(tgz), "%s/mal_pax_linkpath.tar.gz", work);
    /* Record 1: "17 comment=a\nb\nc\n" (17 bytes, contains embedded newlines);
     * Record 2: "24 linkpath=/etc/passwd\n" (24 bytes). */
    make_crafted_ext_tar_gz(tgz, 'x', "17 comment=a\nb\nc\n24 linkpath=/etc/passwd\n", "pkg/ok.c", "int x = 1;\n");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "PAX linkpath") != nullptr);

    /* 9. PAX ('x') size override rejected */
    snprintf(tgz, sizeof(tgz), "%s/mal_pax_size.tar.gz", work);
    make_crafted_ext_tar_gz(tgz, 'x', "12 size=123\n", "pkg/ok.c", "int x = 1;\n");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "PAX size") != nullptr);

    /* 10. GNU LongName ('L') and GNU LongLink ('K') headers rejected */
    snprintf(tgz, sizeof(tgz), "%s/mal_gnu_l.tar.gz", work);
    make_crafted_ext_tar_gz(tgz, 'L', "pkg/very_long_name.c", "pkg/ok.c", "int x = 1;\n");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "GNU extended header") != nullptr);

    snprintf(tgz, sizeof(tgz), "%s/mal_gnu_k.tar.gz", work);
    make_crafted_ext_tar_gz(tgz, 'K', "/etc/passwd", "pkg/ok.c", "int x = 1;\n");
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)));
    REQUIRE(strstr(err, "GNU extended header") != nullptr);

    /* Verify sc_pkg_ensure_cached rejects malicious tar BEFORE creating src/sha256/<2>/<64>/ */
    char canon_mal[PATH_MAX], sha[65] = {}, url[PATH_MAX + 16], out_src[PATH_MAX];
    snprintf(tgz, sizeof(tgz), "%s/mal_symlink.tar.gz", work);
    REQUIRE(realpath(tgz, canon_mal) != nullptr);
    REQUIRE(sc_pkg_sha256_file(canon_mal, sha, err, sizeof(err)));
    snprintf(url, sizeof(url), "file://%s", canon_mal);
    REQUIRE(!sc_pkg_ensure_cached(cache_dir, url, sha, true, true, out_src, sizeof(out_src), err, sizeof(err)));
    REQUIRE(strstr(err, "symlink") != nullptr);
    char expected_src[PATH_MAX];
    REQUIRE(sc_pkg_cache_src_path(cache_dir, sha, expected_src, sizeof(expected_src)));
    struct stat st;
    REQUIRE(lstat(expected_src, &st) != 0);

    /* Verify sc_pkg_rm_rf cleanly tears down a sealed 0555/0444 directory tree. */
    char sealed_root[PATH_MAX], sealed_sub[PATH_MAX], sealed_file[PATH_MAX];
    snprintf(sealed_root, sizeof(sealed_root), "%s/sealed_teardown", work);
    snprintf(sealed_sub, sizeof(sealed_sub), "%s/nested", sealed_root);
    snprintf(sealed_file, sizeof(sealed_file), "%s/ro.txt", sealed_sub);
    mkdir_req(sealed_sub);
    write_file_str(sealed_file, "readonly\n");
    REQUIRE(sc_pkg_seal_tree_readonly(sealed_root, err, sizeof(err)));
    REQUIRE(lstat(sealed_root, &st) == 0 && (st.st_mode & 0222) == 0);
    REQUIRE(lstat(sealed_sub, &st) == 0 && (st.st_mode & 0222) == 0);
    REQUIRE(lstat(sealed_file, &st) == 0 && (st.st_mode & 0222) == 0);
    sc_pkg_rm_rf(sealed_root);
    REQUIRE(lstat(sealed_root, &st) != 0);
}

static void expect_cli_ok_contains(const char *label, const char *const argv[], const char *needle) {
    Result r = run_cli(argv);
    bool matched = (needle == nullptr) ||
                   (strstr(r.out.data, needle) != nullptr) ||
                   (strstr(r.err.data, needle) != nullptr);
    if (r.status != 0 || !matched) {
        fprintf(stderr, "FAIL [pkg_wf_test] expected OK containing '%s' for %s (status %d):\nstdout:\n%s\nstderr:\n%s\n",
                needle ? needle : "", label, r.status, r.out.data, r.err.data);
        free_result(r);
        exit(1);
    }
    free_result(r);
}

static void append_file_str(const char *path, const char *text) {
    FILE *fp = fopen(path, "ab");
    REQUIRE(fp != nullptr);
    size_t len = strlen(text);
    REQUIRE(fwrite(text, 1, len, fp) == len);
    REQUIRE(fclose(fp) == 0);
}

static char *read_file_all(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    REQUIRE(fp != nullptr);
    REQUIRE(fseek(fp, 0, SEEK_END) == 0);
    long sz = ftell(fp);
    REQUIRE(sz >= 0);
    REQUIRE(fseek(fp, 0, SEEK_SET) == 0);
    char *buf = malloc((size_t)sz + 1);
    REQUIRE(buf != nullptr);
    if (sz > 0) REQUIRE(fread(buf, 1, (size_t)sz, fp) == (size_t)sz);
    buf[sz] = '\0';
    REQUIRE(fclose(fp) == 0);
    if (out_len != nullptr) *out_len = (size_t)sz;
    return buf;
}

static void publish_index_line(const char *index_dir, const char *pkg_name, const char *json_line) {
    char rel[128], err[256] = {};
    REQUIRE(sc_pkg_index_bucket_path(pkg_name, rel, sizeof(rel), err, sizeof(err)));
    char full[PATH_MAX];
    snprintf(full, sizeof(full), "%s/%s", index_dir, rel);
    char *sl = strrchr(full, '/');
    REQUIRE(sl != nullptr);
    *sl = '\0';
    mkdir_req(full);
    *sl = '/';
    append_file_str(full, json_line);
    append_file_str(full, "\n");
}

static void make_core_version(const char *compiler, const char *work, const char *dl_dir,
                              const char *index_dir, const char *vers, int ret_val, bool yanked) {
    char dir[PATH_MAX], p[PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/reg_src/core_%s", work, vers);
    snprintf(p, sizeof(p), "%s/include/core", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    char toml[512];
    snprintf(toml, sizeof(toml),
        "schema = 1\n"
        "[package]\n"
        "name = \"core\"\n"
        "version = \"%s\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[lib]\n"
        "include_dir = \"include\"\n"
        "sources = [\"src/core.sc\"]\n", vers);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir); write_file_str(p, toml);
    snprintf(p, sizeof(p), "%s/include/core/core.h", dir); write_file_str(p, "int core_ver_val(void);\n");
    char sc_code[256];
    snprintf(sc_code, sizeof(sc_code),
        "#include \"core/core.h\"\n"
        "static int helper(void) { return %d; }\n"
        "int core_ver_val(void) { return helper(); }\n", ret_val);
    snprintf(p, sizeof(p), "%s/src/core.sc", dir); write_file_str(p, sc_code);

    expect_cli_ok("pkg pack core", (const char *const[]){
        compiler, "pkg", "pack", "--manifest-dir", dir, "-o", dl_dir, nullptr
    });

    char idx_file[PATH_MAX];
    snprintf(idx_file, sizeof(idx_file), "%s/core-%s.index.json", dl_dir, vers);
    char *line = read_file_all(idx_file, nullptr);
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
    if (yanked) {
        char *yk = strstr(line, "\"yanked\":false");
        REQUIRE(yk != nullptr);
        char patched[2048];
        size_t pre = (size_t)(yk - line);
        snprintf(patched, sizeof(patched), "%.*s\"yanked\":true%s", (int)pre, line, yk + 14);
        publish_index_line(index_dir, "core", patched);
    } else {
        publish_index_line(index_dir, "core", line);
    }
    free(line);
}

/* A library that adds `offset` to core's value, or without a `core_req` returns it alone. */
static void make_mid_lib(const char *work, const char *dl_dir, const char *index_dir,
                         const char *pkg_name, const char *vers, const char *core_req, int offset) {
    char dir[PATH_MAX], p[PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/reg_src/%s_%s", work, pkg_name, vers);
    snprintf(p, sizeof(p), "%s/include/%s", dir, pkg_name); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    char needs[128] = "";
    if (core_req != nullptr) snprintf(needs, sizeof(needs), "[dependencies]\ncore = \"%s\"\n", core_req);
    char toml[1024];
    snprintf(toml, sizeof(toml),
        "schema = 1\n"
        "[package]\n"
        "name = \"%s\"\n"
        "version = \"%s\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[lib]\n"
        "include_dir = \"include\"\n"
        "sources = [\"src/lib.sc\"]\n"
        "%s", pkg_name, vers, needs);
    snprintf(p, sizeof(p), "%s/safec23.toml", dir); write_file_str(p, toml);
    char hdr[256], sc[512];
    snprintf(hdr, sizeof(hdr), "int %s_val(void);\n", pkg_name);
    snprintf(p, sizeof(p), "%s/include/%s/%s.h", dir, pkg_name, pkg_name); write_file_str(p, hdr);
    snprintf(sc, sizeof(sc),
        "%s"
        "#include \"%s/%s.h\"\n"
        "static int helper(void) { return %d; }\n"
        "int %s_val(void) { return %shelper(); }\n",
        core_req != nullptr ? "#include \"core/core.h\"\n" : "", pkg_name, pkg_name, offset, pkg_name,
        core_req != nullptr ? "core_ver_val() + " : "");
    snprintf(p, sizeof(p), "%s/src/lib.sc", dir); write_file_str(p, sc);

    /* Pack directly via sc_pkg_pack (validates tar + emits index JSON). */
    ScPkgPackResult pr = {};
    char err[512] = {};
    REQUIRE(sc_pkg_pack(dir, dl_dir, true, &pr, err, sizeof(err)));
    REQUIRE(sc_pkg_validate_tar_gz(pr.tgz_path, err, sizeof(err)));
    publish_index_line(index_dir, pkg_name, pr.index_json_line);
    sc_pkg_pack_result_destroy(&pr);
}

/* `prefix` with "/." repeated until it is `length` bytes, which names the same place. */
static void pad_path(char *out, size_t cap, const char *prefix, size_t length) {
    size_t n = strlen(prefix);
    REQUIRE(n <= length && length < cap);
    memcpy(out, prefix, n);
    if ((length - n) % 2 != 0) out[n++] = '/';
    for (; n < length; n += 2) memcpy(out + n, "/.", 2);
    out[length] = '\0';
}

static void require_load_error(const char *cache_root, const char *base_url, const char *message) {
    char err[2 * PATH_MAX];
    memset(err, 'x', sizeof(err) - 1);
    err[sizeof(err) - 1] = '\0';
    ScPkgIndexPkg pkg = {};
    bool ok = sc_pkg_index_load_pkg(cache_root, base_url, "core", true, true, &pkg, err, sizeof(err));
    if (ok || strcmp(err, message) != 0) fprintf(stderr, "expected \"%s\", got \"%s\"\n", message, err);
    REQUIRE(!ok && strcmp(err, message) == 0);
    REQUIRE(!sc_pkg_index_load_pkg(cache_root, base_url, "core", true, true, &pkg, nullptr, 0));
}

/* Fetching an index entry fails with a message wherever it stops. No case gets as far
 * as running curl. */
static void test_index_transport_errors(const char *cache_dir, const char *file_url) {
    static const char HTTPS[] = "https://registry.invalid";
    static const char ENTRY[] = "/index/0123456789abcdef/entries/co/re/core";
    char long_root[PATH_MAX], long_url[2 * PATH_MAX];

    /* The entry's own path fits, but not with the suffix of a temporary file. */
    pad_path(long_root, sizeof(long_root), cache_dir, PATH_MAX - 1 - strlen(ENTRY));
    require_load_error(long_root, file_url, "index cache path too long");
    require_load_error(long_root, HTTPS, "index cache path too long");
    pad_path(long_url, sizeof(long_url), file_url, PATH_MAX + 7);
    require_load_error(cache_dir, long_url, "index file path too long");
    pad_path(long_url, sizeof(long_url), HTTPS, PATH_MAX + 256);
    require_load_error(cache_dir, long_url, "index file URL too long");

    /* With no file descriptor left there is no temporary file, and with one there is no pipe. */
    char root[PATH_MAX];
    snprintf(root, sizeof(root), "%s/no_fds", cache_dir);
    mkdir_req(root);
    struct rlimit old = {};
    REQUIRE(getrlimit(RLIMIT_NOFILE, &old) == 0);
    int lowest = open("/dev/null", O_RDONLY);
    REQUIRE(lowest >= 0 && close(lowest) == 0);
    REQUIRE(setrlimit(RLIMIT_NOFILE, &(struct rlimit){ (rlim_t)lowest, old.rlim_max }) == 0);
    char err[2 * PATH_MAX] = {};
    ScPkgIndexPkg pkg = {};
    bool no_file = !sc_pkg_index_load_pkg(root, HTTPS, "core", true, true, &pkg, err, sizeof(err)) &&
                   strncmp(err, "cannot create temp cache file for '", 35) == 0;
    REQUIRE(setrlimit(RLIMIT_NOFILE, &(struct rlimit){ (rlim_t)lowest + 1, old.rlim_max }) == 0);
    bool no_pipe = !sc_pkg_index_load_pkg(root, HTTPS, "core", true, true, &pkg, err, sizeof(err)) &&
                   strcmp(err, "cannot start curl for index URL 'https://registry.invalid/co/re/core'") == 0;
    REQUIRE(setrlimit(RLIMIT_NOFILE, &old) == 0);
    if (!no_file || !no_pipe) fprintf(stderr, "with no descriptors: \"%s\"\n", err);
    REQUIRE(no_file && no_pipe);
}

/* Group 5: Phase 2 — sparse index, SemVer 2.0.0 solver, reproducible pkg pack,
 * diamond resolution, yanked/--locked/audit/update/add, pre-download filters. */
/* Writes an app whose [registries] and [dependencies] are given; main returns 0 if
 * `value` is `expected`. */
static void make_registry_app(const char *dir, const char *registries, const char *deps,
                              const char *includes, const char *value, int expected) {
    char p[PATH_MAX], text[4 * PATH_MAX];
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    int n = snprintf(text, sizeof(text),
        "schema = 1\n[package]\nname = \"two_app\"\nversion = \"1.0.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"two_app\"\nentry = \"src/main.sc\"\n[registries]\n%s[dependencies]\n%s", registries, deps);
    REQUIRE(n > 0 && (size_t)n < sizeof(text));
    snprintf(p, sizeof(p), "%s/safec23.toml", dir); write_file_str(p, text);
    snprintf(text, sizeof(text), "%sint main(void) { return %s == %d ? 0 : 1; }\n", includes, value, expected);
    snprintf(p, sizeof(p), "%s/src/main.sc", dir); write_file_str(p, text);
}

static size_t count_text(const char *text, const char *part) {
    size_t n = 0;
    for (; (text = strstr(text, part)) != nullptr; text += strlen(part)) ++n;
    return n;
}

/* One name in two registries. `index` has core up to 1.4.0 (1.3.1 yanked), reg_a and
 * reg_b. The mirror has a higher core and a `tool` whose newest version needs it. */
static void test_two_registries(const char *compiler, const char *work, const char *index) {
    char p[PATH_MAX], mirror[PATH_MAX], mirror_dl[PATH_MAX], text[PATH_MAX + 128];
    snprintf(p, sizeof(p), "%s/mirror_index", work); mkdir_req(p);
    REQUIRE(realpath(p, mirror) != nullptr);
    snprintf(p, sizeof(p), "%s/mirror_dl", work); mkdir_req(p);
    REQUIRE(realpath(p, mirror_dl) != nullptr);
    snprintf(text, sizeof(text), "{\"dl\":\"file://%s/{crate}-{version}.tar.gz\",\"api\":null,\"index_version\":1}\n", mirror_dl);
    snprintf(p, sizeof(p), "%s/config.json", mirror); write_file_str(p, text);
    make_core_version(compiler, work, mirror_dl, mirror, "1.9.0", 90, false);
    make_mid_lib(work, mirror_dl, mirror, "tool", "1.0.0", nullptr, 100);
    make_mid_lib(work, mirror_dl, mirror, "tool", "2.0.0", "^1.0", 200);

    char both[2 * PATH_MAX + 128], main_first[2 * PATH_MAX + 128], mirror_first[2 * PATH_MAX + 128], dir[PATH_MAX], lock[PATH_MAX];
    snprintf(both, sizeof(both), "default = \"sparse+file://%s\"\nmirror = \"sparse+file://%s\"\n", index, mirror);
    snprintf(main_first, sizeof(main_first),
             "package 'core' requested from conflicting registries ('sparse+file://%s' vs 'sparse+file://%s')\n", index, mirror);
    snprintf(mirror_first, sizeof(mirror_first),
             "package 'core' requested from conflicting registries ('sparse+file://%s' vs 'sparse+file://%s')\n", mirror, index);

    /* No version avoids the second registry: an error, and nothing locked or fetched. */
    const struct { const char *name, *deps, *message; } CONFLICTS[] = {
        { "root_then_tool", "core = \"^1.0\"\ntool = { version = \"^2.0\", registry = \"mirror\" }\n", main_first },
        { "mirror_then_default", "core = { version = \"^1.0\", registry = \"mirror\" }\nreg_a = \"^1.0\"\n", mirror_first },
        { "both_transitive", "reg_a = \"^1.0\"\ntool = { version = \"^2.0\", registry = \"mirror\" }\n", main_first },
    };
    for (size_t i = 0; i < sizeof(CONFLICTS) / sizeof(CONFLICTS[0]); ++i) {
        snprintf(dir, sizeof(dir), "%s/two_%s", work, CONFLICTS[i].name);
        make_registry_app(dir, both, CONFLICTS[i].deps, "", "0", 0);
        expect_cli_fail(CONFLICTS[i].name, (const char *const[]){
            compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", dir, nullptr
        }, CONFLICTS[i].message);
        snprintf(lock, sizeof(lock), "%s/safec23.lock", dir);
        REQUIRE(access(lock, F_OK) != 0);
    }

    /* The first app builds where an older tool, which does not need core, will do. The
     * second names the default registry in two more ways, which is still one registry. */
    char same[2 * PATH_MAX + 128];
    snprintf(same, sizeof(same), "main = \"sparse+file://%s/\"\nplain = \"file://%s\"\n", index, index);
    char env[PATH_MAX + 16];
    snprintf(env, sizeof(env), "sparse+file://%s", index);
    REQUIRE(setenv("SAFEC23_REGISTRY_URL", env, 1) == 0);
    const struct { const char *name, *registries, *deps, *includes, *value; int expected; const char *locked; size_t mirrored; } BUILDS[] = {
        { "older_tool", both, "core = \"=1.3.0\"\ntool = { version = \">=1.0\", registry = \"mirror\" }\n",
          "#include \"core/core.h\"\n#include \"tool/tool.h\"\n", "core_ver_val() + tool_val()", 130, "name = \"tool\"\nversion = \"1.0.0\"", 1 },
        { "same_registry", same, "reg_a = \"^1.0\"\nreg_b = { version = \"^1.0\", registry = \"main\" }\ncore = { version = \"^1.0\", registry = \"plain\" }\n",
          "#include \"core/core.h\"\n#include \"reg_a/reg_a.h\"\n#include \"reg_b/reg_b.h\"\n", "core_ver_val() + reg_a_val() + reg_b_val()", 102,
          "name = \"core\"\nversion = \"1.3.0\"", 0 },
    };
    for (size_t i = 0; i < sizeof(BUILDS) / sizeof(BUILDS[0]); ++i) {
        snprintf(dir, sizeof(dir), "%s/two_%s", work, BUILDS[i].name);
        make_registry_app(dir, BUILDS[i].registries, BUILDS[i].deps, BUILDS[i].includes, BUILDS[i].value, BUILDS[i].expected);
        expect_cli_ok(BUILDS[i].name, (const char *const[]){
            compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", dir, nullptr
        });
        snprintf(lock, sizeof(lock), "%s/safec23.lock", dir);
        char *locked = read_file_all(lock, nullptr);
        if (strstr(locked, BUILDS[i].locked) == nullptr) fprintf(stderr, "%s", locked);
        REQUIRE(strstr(locked, BUILDS[i].locked) != nullptr);
        REQUIRE(count_text(locked, "name = \"core\"") == 1);
        REQUIRE(count_text(locked, mirror) == BUILDS[i].mirrored);
        free(locked);
        static const char *const BACKENDS[] = { "--backend=filcc", "--backend=native" };
        for (size_t b = 0; b < sizeof(BACKENDS) / sizeof(BACKENDS[0]); ++b) {
            char exe[PATH_MAX];
            snprintf(exe, sizeof(exe), "%s/app.%zu", dir, b);
            expect_cli_ok(BUILDS[i].name, (const char *const[]){
                compiler, "pkg", "build", "--locked", "--allow-file-url", BACKENDS[b], "--manifest-dir", dir, "-o", exe, nullptr
            });
            expect_cli_ok(BUILDS[i].name, (const char *const[]){ exe, nullptr });
        }
    }
    unsetenv("SAFEC23_REGISTRY_URL");
}

/* A library 1.0.0 with `tables` after its [lib]. NAME_val() is 1 and what the packages
 * core, part and util give, for each of them that `tables` names. */
static void write_value_lib(const char *dir, const char *name, const char *tables) {
    static const struct { const char *name, *include, *value; } USED[] = {
        { "\ncore = ", "#include \"core/core.h\"\n", " + core_ver_val()" },
        { "\npart = ", "#include \"part/part.h\"\n", " + part_val()" },
        { "\nutil = ", "#include \"util/util.h\"\n", " + util_val()" },
    };
    char p[PATH_MAX], text[4 * PATH_MAX], includes[256] = "", value[256] = "1";
    for (size_t i = 0; i < sizeof(USED) / sizeof(USED[0]); ++i) {
        if (strstr(tables, USED[i].name) == nullptr) continue;
        strcat(includes, USED[i].include);
        strcat(value, USED[i].value);
    }
    snprintf(p, sizeof(p), "%s/include/%s", dir, name); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    int n = snprintf(text, sizeof(text),
        "schema = 1\n[package]\nname = \"%s\"\nversion = \"1.0.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\ninclude_dir = \"include\"\nsources = [\"src/lib.sc\"]\n%s", name, tables);
    REQUIRE(n > 0 && (size_t)n < sizeof(text));
    snprintf(p, sizeof(p), "%s/safec23.toml", dir); write_file_str(p, text);
    snprintf(text, sizeof(text), "int %s_val(void);\n", name);
    snprintf(p, sizeof(p), "%s/include/%s/%s.h", dir, name, name); write_file_str(p, text);
    snprintf(text, sizeof(text), "%s#include \"%s/%s.h\"\nint %s_val(void) { return %s; }\n", includes, name, name, name, value);
    snprintf(p, sizeof(p), "%s/src/lib.sc", dir); write_file_str(p, text);
}

/* Archives the library in PARENT/NAME, which need not be one that `pkg pack` would accept. */
static void archive_lib(const char *parent, const char *name, const char *tgz, char sha[65]) {
    char err[256] = {};
    expect_cli_ok("archive a library", (const char *const[]){ "tar", "-czf", tgz, "-C", parent, name, nullptr });
    REQUIRE(sc_pkg_sha256_file(tgz, sha, err, sizeof(err)));
}

/* Archives a library `util`, with a library `part` in its sub/ if `part` is not null, and
 * writes the line for an app's [dependencies]. */
static void make_url_util(const char *work, const char *label, const char *tables, const char *part, char *line, size_t cap) {
    char parent[PATH_MAX], dir[PATH_MAX], tgz[PATH_MAX], canon[PATH_MAX], sha[65] = {};
    snprintf(parent, sizeof(parent), "%s/origin_src/%s", work, label);
    snprintf(dir, sizeof(dir), "%s/util", parent);
    write_value_lib(dir, "util", tables);
    if (part != nullptr) {
        snprintf(dir, sizeof(dir), "%s/util/sub", parent);
        write_value_lib(dir, "part", part);
    }
    snprintf(tgz, sizeof(tgz), "%s/util.tar.gz", parent);
    archive_lib(parent, "util", tgz, sha);
    REQUIRE(realpath(tgz, canon) != nullptr);
    int n = snprintf(line, cap, "util = { url = \"file://%s\", sha256 = \"%s\" }\n", canon, sha);
    REQUIRE(n > 0 && (size_t)n < cap);
}

/* Publishes a library as a careless or hostile registry could, with any `deps` in its entry. */
static void publish_raw(const char *work, const char *index, const char *dl, const char *name, const char *tables, const char *deps) {
    char parent[PATH_MAX], dir[PATH_MAX], tgz[PATH_MAX], sha[65] = {}, line[1024];
    snprintf(parent, sizeof(parent), "%s/origin_src/registry", work);
    snprintf(dir, sizeof(dir), "%s/%s", parent, name);
    write_value_lib(dir, name, tables);
    snprintf(tgz, sizeof(tgz), "%s/%s-1.0.0.tar.gz", dl, name);
    archive_lib(parent, name, tgz, sha);
    int n = snprintf(line, sizeof(line), "{\"name\":\"%s\",\"vers\":\"1.0.0\",\"deps\":[%s],\"cksum\":\"%s\",\"safety_tier\":\"pure\"}",
                     name, deps, sha);
    REQUIRE(n > 0 && (size_t)n < sizeof(line));
    publish_index_line(index, name, line);
}

/* Replaces the only `from` in a file. */
static void replace_in_file(const char *path, const char *from, const char *to) {
    char *text = read_file_all(path, nullptr);
    char *at = strstr(text, from);
    REQUIRE(at != nullptr && count_text(text, from) == 1);
    size_t size = strlen(text) + strlen(to) + 1;
    char *changed = malloc(size);
    REQUIRE(changed != nullptr);
    snprintf(changed, size, "%.*s%s%s", (int)(at - text), text, to, at + strlen(from));
    write_file_str(path, changed);
    free(changed);
    free(text);
}

/* The value of a string field in the [[package]] of core in a lockfile, or in an index line. */
static void copy_field(const char *text, const char *before, char *out, size_t cap) {
    const char *at = strstr(text, before);
    REQUIRE(at != nullptr);
    at += strlen(before);
    size_t n = strcspn(at, "\"");
    REQUIRE(n < cap);
    memcpy(out, at, n);
    out[n] = '\0';
}

static void fetch_and_run(const char *compiler, const char *label, const char *dir) {
    expect_cli_ok(label, (const char *const[]){ compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", dir, nullptr });
    expect_cli_ok(label, (const char *const[]){ compiler, "pkg", "verify", "--locked", "--allow-file-url", "--manifest-dir", dir, nullptr });
    static const char *const BACKENDS[] = { "--backend=filcc", "--backend=native" };
    for (size_t b = 0; b < sizeof(BACKENDS) / sizeof(BACKENDS[0]); ++b) {
        char exe[PATH_MAX];
        snprintf(exe, sizeof(exe), "%s/app.%zu", dir, b);
        expect_cli_ok(label, (const char *const[]){
            compiler, "pkg", "build", "--locked", "--allow-file-url", BACKENDS[b], "--manifest-dir", dir, "-o", exe, nullptr
        });
        expect_cli_ok(label, (const char *const[]){ exe, nullptr });
    }
}

/* What the solver does not see: packages from a `url`, the manifests of registry packages,
 * and `path` dependencies in either. `index` has core up to 1.4.0 and the mirror of
 * test_two_registries has core 1.9.0 and tool 2.0.0, which needs it. */
static void test_archive_dependencies(const char *compiler, const char *work, const char *cache_dir,
                                      const char *index, const char *dl) {
    char p[PATH_MAX], mirror[PATH_MAX], mirror_dl[PATH_MAX], dir[PATH_MAX], lock[PATH_MAX], util[2 * PATH_MAX], deps[4 * PATH_MAX];
    snprintf(p, sizeof(p), "%s/mirror_index", work); REQUIRE(realpath(p, mirror) != nullptr);
    snprintf(p, sizeof(p), "%s/mirror_dl", work); REQUIRE(realpath(p, mirror_dl) != nullptr);

    char app[PATH_MAX + 64], both[2 * PATH_MAX + 128], of_mirror[PATH_MAX + 64];
    snprintf(app, sizeof(app), "default = \"sparse+file://%s\"\n", index);
    snprintf(both, sizeof(both), "%smirror = \"sparse+file://%s\"\n", app, mirror);
    snprintf(of_mirror, sizeof(of_mirror), "default = \"sparse+file://%s\"\n", mirror);

    /* Tables of the libraries. A table with a registry of its own names the mirror. */
    char named[2 * PATH_MAX], own_default[2 * PATH_MAX];
    snprintf(named, sizeof(named), "[registries]\nelsewhere = \"sparse+file://%s\"\n[dependencies]\n"
                                   "core = { version = \"^1.0\", registry = \"elsewhere\" }\n", mirror);
    snprintf(own_default, sizeof(own_default), "[registries]\n%s[dependencies]\ncore = \"^1.0\"\n", of_mirror);
    static const char PLAIN[] = "[dependencies]\ncore = \"^1.0\"\n";
    static const char TOO_NEW[] = "[dependencies]\ncore = \"^5.0\"\n";
    static const char UNDEFINED[] = "[dependencies]\ncore = { version = \"^1.0\", registry = \"nowhere\" }\n";
    static const char WITH_PART[] = "[dependencies]\npart = { path = \"sub\" }\n";

    /* The packages of a registry whose entries do not say what their manifests do. */
    static const char CORE_1[] = "{\"name\":\"core\",\"req\":\"^1.0\",\"registry\":null}";
    make_url_util(work, "carried", TOO_NEW, nullptr, util, sizeof(util));
    snprintf(deps, sizeof(deps), "[dependencies]\n%s", util);
    publish_raw(work, index, dl, "carrier", deps, "");
    publish_raw(work, index, dl, "liar", TOO_NEW, CORE_1);
    publish_raw(work, index, dl, "silent", PLAIN, "");
    publish_raw(work, index, dl, "strayed", named, CORE_1);
    publish_raw(work, index, dl, "strayed_default", own_default, CORE_1);
    publish_raw(work, index, dl, "nameless", UNDEFINED, CORE_1);
    publish_raw(work, index, dl, "climber", "[dependencies]\npart = { path = \"../../../../outside\" }\n", "");

    char from_mirror[2 * PATH_MAX], part_from_mirror[2 * PATH_MAX], liar[PATH_MAX], strayed[2 * PATH_MAX], twice[2 * PATH_MAX];
    snprintf(from_mirror, sizeof(from_mirror), "package 'util' requires 'core' '^1.0' from registry 'sparse+file://%s', "
             "but 'core' 1.0.0 was selected from registry 'sparse+file://%s'\n", mirror, index);
    snprintf(part_from_mirror, sizeof(part_from_mirror), "package 'part' requires 'core' '^1.0' from registry 'sparse+file://%s', "
             "but 'core' 1.0.0 was selected from registry 'sparse+file://%s'\n", mirror, index);
    snprintf(strayed, sizeof(strayed), "' requires 'core' '^1.0' from registry 'sparse+file://%s', "
             "but 'core' 1.4.0 was selected from registry 'sparse+file://%s'\n", mirror, index);
    snprintf(liar, sizeof(liar), "package 'liar' requires 'core' '^5.0' from registry 'sparse+file://%s', but version 1.4.0 was selected\n", index);
    snprintf(twice, sizeof(twice), "package 'tool' requires 'core' '^1.0' from registry 'sparse+file://%s', "
             "but 'core' 1.9.0 was selected from registry 'sparse+file://%s'\n", index, mirror);
    char util_new[PATH_MAX], part_new[PATH_MAX], unseen[2 * PATH_MAX], silent[PATH_MAX];
    snprintf(util_new, sizeof(util_new), "package 'util' requires 'core' '^5.0' from registry 'sparse+file://%s', but version 1.0.0 was selected\n", index);
    snprintf(part_new, sizeof(part_new), "package 'part' requires 'core' '^5.0' from registry 'sparse+file://%s', but version 1.0.0 was selected\n", index);
    snprintf(unseen, sizeof(unseen), "package 'util' requires 'core' '^1.0' from registry 'sparse+file://%s', but no version was selected, "
             "because the dependencies of a 'url' package are not solved; add it to the app's [dependencies]\n", index);
    snprintf(silent, sizeof(silent), "package 'silent' requires 'core' '^1.0' from registry 'sparse+file://%s', "
             "but its registry entry does not list that dependency\n", index);

    /* `util` null: the app has no such dependency. A library reads its names before the app's. */
    static const char CORE[] = "core = \"=1.0.0\"\n";
    static const char OUTSIDE[] = "' of dependency 'part' leads outside the downloaded archive that holds package '";
    const struct { const char *label, *registries, *deps, *util, *part, *message; } REFUSED[] = {
        { "url_registry", app, CORE, named, nullptr, from_mirror },
        { "url_default", app, CORE, own_default, nullptr, from_mirror },
        { "url_version", app, CORE, TOO_NEW, nullptr, util_new },
        { "url_undefined", app, CORE, UNDEFINED, nullptr,
          "package 'util' requires 'core' '^1.0': registry 'nowhere' is not configured" },
        { "url_unseen", app, "", PLAIN, nullptr, unseen },
        { "part_registry", app, CORE, WITH_PART, named, part_from_mirror },
        { "part_default", app, CORE, WITH_PART, own_default, part_from_mirror },
        { "part_version", app, CORE, WITH_PART, TOO_NEW, part_new },
        { "part_undefined", app, CORE, WITH_PART, UNDEFINED, "package 'part' requires 'core' '^1.0': registry 'nowhere' is not configured" },
        { "carried", app, "core = \"=1.0.0\"\ncarrier = \"^1.0\"\n", nullptr, nullptr, util_new },
        { "liar", app, "liar = \"^1.0\"\n", nullptr, nullptr, liar },
        { "silent", app, "silent = \"^1.0\"\n", nullptr, nullptr, silent },
        { "strayed", app, "strayed = \"^1.0\"\n", nullptr, nullptr, strayed },
        { "strayed_default", app, "strayed_default = \"^1.0\"\n", nullptr, nullptr, strayed },
        /* The app's name for a registry is not one that a published package can use. */
        { "nameless", "nowhere = \"https://registry.invalid\"\n", "nameless = \"^1.0\"\n", nullptr, nullptr,
          "package 'nameless' requires 'core' '^1.0': registry 'nowhere' is not configured" },
        { "climb_4", app, "", "[dependencies]\npart = { path = \"../../../../outside\" }\n", nullptr, OUTSIDE },
        { "climb_5", app, "", "[dependencies]\npart = { path = \"../../../../../outside\" }\n", nullptr, OUTSIDE },
        { "climb_1", app, "", "[dependencies]\npart = { path = \"..\" }\n", nullptr, OUTSIDE },
        { "climb_late", app, "", "[dependencies]\npart = { path = \"src/.././/../../../../outside\" }\n", nullptr, OUTSIDE },
        { "climb_part", app, "", WITH_PART, "[dependencies]\npart = { path = \"../../../../../outside\" }\n", OUTSIDE },
        { "climb_absolute", app, "", "[dependencies]\npart = { path = \"/outside\" }\n", nullptr, "path must be a non-empty relative path" },
        { "climb_registry", app, "climber = \"^1.0\"\n", nullptr, nullptr, OUTSIDE },
    };
    /* A package that "../../../../outside" leads to from an unpacked archive. */
    char outside[PATH_MAX];
    snprintf(outside, sizeof(outside), "%s/outside", cache_dir);
    write_value_lib(outside, "part", "");

    char env[PATH_MAX + 64];
    snprintf(env, sizeof(env), "sparse+file://%s", index);
    REQUIRE(setenv("SAFEC23_REGISTRY_URL", env, 1) == 0);
    for (size_t i = 0; i < sizeof(REFUSED) / sizeof(REFUSED[0]); ++i) {
        util[0] = '\0';
        if (REFUSED[i].util != nullptr) make_url_util(work, REFUSED[i].label, REFUSED[i].util, REFUSED[i].part, util, sizeof(util));
        snprintf(deps, sizeof(deps), "%s%s", REFUSED[i].deps, util);
        snprintf(dir, sizeof(dir), "%s/origin_%s", work, REFUSED[i].label);
        make_registry_app(dir, REFUSED[i].registries, deps, "", "0", 0);
        expect_cli_fail(REFUSED[i].label, (const char *const[]){
            compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", dir, nullptr
        }, REFUSED[i].message);
        snprintf(lock, sizeof(lock), "%s/safec23.lock", dir);
        REQUIRE(access(lock, F_OK) != 0);
    }
    unsetenv("SAFEC23_REGISTRY_URL");

    /* The same shapes where everything fits. Here `part` is reached in more than one way. */
    static const char ROUNDABOUT[] = "[dependencies]\npart = { path = \"src/../sub/.\" }\ncore = \">=1.0, <1.4\"\n";
    const struct { const char *label, *registries, *deps, *util, *part, *includes, *value; int expected; } ACCEPTED[] = {
        { "plain", app, "core = \"=1.0.0\"\n", PLAIN, nullptr, "#include \"util/util.h\"\n", "util_val()", 11 },
        { "part", app, "core = \">=1.0, <1.3\"\n", ROUNDABOUT, PLAIN, "#include \"util/util.h\"\n", "util_val()", 42 },
        /* A name that only the app defines is the app's to give, as for a library on disk. */
        { "app_name", both, "core = { version = \"^1.0\", registry = \"mirror\" }\n",
          "[dependencies]\ncore = { version = \"^1.0\", registry = \"mirror\" }\n", nullptr, "#include \"util/util.h\"\n", "util_val()", 91 },
    };
    for (size_t i = 0; i < sizeof(ACCEPTED) / sizeof(ACCEPTED[0]); ++i) {
        make_url_util(work, ACCEPTED[i].label, ACCEPTED[i].util, ACCEPTED[i].part, util, sizeof(util));
        snprintf(deps, sizeof(deps), "%s%s", ACCEPTED[i].deps, util);
        snprintf(dir, sizeof(dir), "%s/origin_%s", work, ACCEPTED[i].label);
        make_registry_app(dir, ACCEPTED[i].registries, deps, ACCEPTED[i].includes, ACCEPTED[i].value, ACCEPTED[i].expected);
        fetch_and_run(compiler, ACCEPTED[i].label, dir);
    }

    /* `tool` both from the mirror and as the same archive by `url`. By `url` its core has to
     * come from the app's default registry, so the two agree only if that is the mirror. */
    char tool[2 * PATH_MAX], tgz[PATH_MAX], sha[65] = {}, err[256] = {};
    snprintf(tgz, sizeof(tgz), "%s/tool-2.0.0.tar.gz", mirror_dl);
    REQUIRE(sc_pkg_sha256_file(tgz, sha, err, sizeof(err)));
    snprintf(tool, sizeof(tool), "[dependencies]\ntool = { url = \"file://%s\", sha256 = \"%s\" }\n", tgz, sha);
    make_url_util(work, "twice", tool, nullptr, util, sizeof(util));
    snprintf(deps, sizeof(deps), "tool = { version = \"^2.0\", registry = \"mirror\" }\n%s", util);
    snprintf(dir, sizeof(dir), "%s/origin_twice", work);
    make_registry_app(dir, both, deps, "", "0", 0);
    expect_cli_fail("one archive with two registries", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", dir, nullptr
    }, twice);
    snprintf(deps, sizeof(deps), "tool = \"^2.0\"\n%s", util);
    make_registry_app(dir, of_mirror, deps, "#include \"tool/tool.h\"\n", "tool_val()", 290);
    fetch_and_run(compiler, "one archive with one registry", dir);

    /* An archive cannot hold a symbolic link, so only a changed cache can. */
    char cached[PATH_MAX], sub[PATH_MAX + 8];
    make_url_util(work, "linked", WITH_PART, "", util, sizeof(util));
    snprintf(dir, sizeof(dir), "%s/origin_linked", work);
    make_registry_app(dir, app, util, "#include \"util/util.h\"\n", "util_val()", 2);
    fetch_and_run(compiler, "a package inside an archive", dir);
    copy_field(util, "sha256 = \"", sha, sizeof(sha));
    REQUIRE(sc_pkg_cache_src_path(cache_dir, sha, cached, sizeof(cached)));
    snprintf(sub, sizeof(sub), "%s/sub", cached);
    snprintf(p, sizeof(p), "%s/moved", cached);
    REQUIRE(chmod(cached, 0755) == 0 && chmod(sub, 0755) == 0 && rename(sub, p) == 0 && symlink(outside, sub) == 0);
    expect_cli_fail("a link out of the unpacked archive", (const char *const[]){
        compiler, "pkg", "check", "--allow-file-url", "--manifest-dir", dir, nullptr
    }, "path 'sub' of dependency 'part' leads outside the downloaded archive that holds package 'util'");
    REQUIRE(unlink(sub) == 0 && symlink("/", sub) == 0);
    expect_cli_fail("a link to the root directory", (const char *const[]){
        compiler, "pkg", "check", "--allow-file-url", "--manifest-dir", dir, nullptr
    }, "leads outside the downloaded archive");
    REQUIRE(unlink(sub) == 0 && snprintf(p, sizeof(p), "%s/moved", cached) > 0 && rename(p, sub) == 0);
    snprintf(p, sizeof(p), "%s/origin_src/linked/util/loose", work);
    REQUIRE(symlink(outside, p) == 0);
    snprintf(p, sizeof(p), "%s/origin_src/linked", work);
    snprintf(tgz, sizeof(tgz), "%s/origin_src/link.tar.gz", work);
    archive_lib(p, "util", tgz, sha);
    REQUIRE(!sc_pkg_validate_tar_gz(tgz, err, sizeof(err)) && strstr(err, "forbidden symlink") != nullptr);

    /* A lockfile that pins core to a version that only `util` refuses, or to another registry. */
    make_url_util(work, "locked", "[dependencies]\ncore = \"^1.3\"\n", nullptr, util, sizeof(util));
    snprintf(deps, sizeof(deps), "core = \"^1.0\"\n%s", util);
    snprintf(dir, sizeof(dir), "%s/origin_locked", work);
    make_registry_app(dir, app, deps, "#include \"util/util.h\"\n", "util_val()", 41);
    fetch_and_run(compiler, "a locked version that fits", dir);
    snprintf(lock, sizeof(lock), "%s/safec23.lock", dir);
    char *good = read_file_all(lock, nullptr), from[128], to[2 * PATH_MAX];
    const char *core = strstr(good, "name = \"core\"");
    REQUIRE(core != nullptr);
    snprintf(p, sizeof(p), "%s/core-1.2.0.index.json", dl);
    char *entry = read_file_all(p, nullptr);
    static const struct { const char *locked, *indexed; } DIGESTS[] = {
        { "archive_sha256 = \"", "\"cksum\":\"" }, { "tree_sha256 = \"", "\"tree_cksum\":\"" },
    };
    for (size_t i = 0; i < sizeof(DIGESTS) / sizeof(DIGESTS[0]); ++i) {
        copy_field(core, DIGESTS[i].locked, from, sizeof(from));
        copy_field(entry, DIGESTS[i].indexed, to, sizeof(to));
        replace_in_file(lock, from, to);
    }
    free(entry);
    replace_in_file(lock, "version = \"1.4.0\"", "version = \"1.2.0\"");
    snprintf(to, sizeof(to), "error[SC0903]: package 'util' requires 'core' '^1.3' from registry 'sparse+file://%s', but version 1.2.0 was selected\n", index);
    static const char *const COMMANDS[] = { "verify", "check", "fetch" };
    for (size_t i = 0; i < sizeof(COMMANDS) / sizeof(COMMANDS[0]); ++i) {
        expect_cli_fail("a locked version that does not fit", (const char *const[]){
            compiler, "pkg", COMMANDS[i], "--locked", "--allow-file-url", "--manifest-dir", dir, nullptr
        }, to);
    }
    write_file_str(lock, good);
    snprintf(p, sizeof(p), "source = \"sparse+file://%s\"", index);
    snprintf(to, sizeof(to), "source = \"sparse+file://%s\"", mirror);
    replace_in_file(lock, p, to);
    expect_cli_fail("a locked package from another registry", (const char *const[]){
        compiler, "pkg", "verify", "--locked", "--allow-file-url", "--manifest-dir", dir, nullptr
    }, "source mismatch for 'core'");
    free(good);
}

/* `pack` and `registry-add` refuse a package that names a registry for its dependencies. */
static void test_published_registries(const char *compiler, const char *work, const char *index) {
    char dir[PATH_MAX], tgz[PATH_MAX], out[PATH_MAX], own[PATH_MAX + 64], own_named[PATH_MAX + 128], err[512], sha[65];
    snprintf(own, sizeof(own), "[registries]\ndefault = \"sparse+file://%s\"\n", index);
    snprintf(own_named, sizeof(own_named), "[registries]\nhome = \"sparse+file://%s\"\n[dependencies]\n"
                                           "p3_base = { version = \"^1.0\", registry = \"home\" }\n", index);
    static const char WHY[] = "a published package cannot target another registry";
    const struct { const char *name, *tables, *message; } REFUSED[] = {
        { "own_default", own, "package 'own_default' sets [registries].default: " },
        { "own_named", own_named, "dependency 'p3_base' of package 'own_named' names registry 'home': " },
        { "own_undefined", "[dependencies]\np3_base = { version = \"^1.0\", registry = \"nowhere\" }\n",
          "dependency 'p3_base' of package 'own_undefined' names registry 'nowhere': " },
        { "own_spelled", "[dependencies]\np3_base = { version = \"^1.0\", registry = \"default\" }\n",
          "dependency 'p3_base' of package 'own_spelled' names registry 'default': " },
    };
    snprintf(out, sizeof(out), "%s/own_out", work);
    for (size_t i = 0; i < sizeof(REFUSED) / sizeof(REFUSED[0]); ++i) {
        char message[512], bucket[PATH_MAX], rel[128];
        snprintf(message, sizeof(message), "%s%s", REFUSED[i].message, WHY);
        snprintf(dir, sizeof(dir), "%s/own_src/%s", work, REFUSED[i].name);
        write_value_lib(dir, REFUSED[i].name, REFUSED[i].tables);
        char pack_message[600], add_message[600];
        snprintf(pack_message, sizeof(pack_message), "error[SC0903]: %s", message);
        snprintf(add_message, sizeof(add_message), "error[SC0908]: %s", message);
        expect_cli_fail(REFUSED[i].name, (const char *const[]){
            compiler, "pkg", "pack", "--allow-file-url", "--manifest-dir", dir, "-o", out, nullptr
        }, pack_message);
        ScPkgPackResult packed = {};
        REQUIRE(!sc_pkg_pack(dir, out, true, &packed, err, sizeof(err)) && strstr(err, message) == err);
        REQUIRE(access(out, F_OK) != 0);

        snprintf(dir, sizeof(dir), "%s/own_src", work);
        snprintf(tgz, sizeof(tgz), "%s/own_src/%s.tar.gz", work, REFUSED[i].name);
        archive_lib(dir, REFUSED[i].name, tgz, sha);
        expect_cli_fail(REFUSED[i].name, (const char *const[]){
            compiler, "pkg", "registry-add", "--allow-file-url", index, tgz, nullptr
        }, add_message);
        REQUIRE(sc_pkg_index_bucket_path(REFUSED[i].name, rel, sizeof(rel), err, sizeof(err)));
        snprintf(bucket, sizeof(bucket), "%s/%s", index, rel);
        REQUIRE(access(bucket, F_OK) != 0);
    }

    /* A registry that nothing uses does no harm. */
    snprintf(dir, sizeof(dir), "%s/own_src/p3_spare", work);
    write_value_lib(dir, "p3_spare", "[registries]\nspare = \"https://registry.invalid\"\n");
    expect_cli_ok("pack with an unused registry", (const char *const[]){
        compiler, "pkg", "pack", "--manifest-dir", dir, "-o", out, nullptr
    });
}

/* `registry-verify --tarballs` compares the dependencies in the index with the packed manifests. */
static void test_verify_dependencies(const char *compiler, const char *work, const char *index, const char *dl) {
    char bucket[PATH_MAX], path[PATH_MAX], message[512];
    static const char DEP[] = "{\"name\":\"p3_base\",\"req\":\">=1.0, <2.0\",\"kind\":\"normal\"}";
    static const char PREFIX[] = "error[SC0908]: dependency mismatch for 'p3_ext 1.0.0': ";
    static const struct { const char *deps, *message; } CHANGES[] = {
        { "", "the index omits 'p3_base', which the manifest requires as '>=1.0, <2.0'" },
        { "{\"name\":\"p3_base\",\"req\":\">=1.0\",\"kind\":\"normal\"}", "the index requires 'p3_base' as '>=1.0', but the manifest as '>=1.0, <2.0'" },
        { "{\"name\":\"p3_base\",\"req\":\">=1.0, <2.0\",\"kind\":\"dev\"}", "the index lists 'p3_base' with kind 'dev', but the package needs it" },
        { "{\"name\":\"p3_base\",\"req\":\">=1.0, <2.0\"},{\"name\":\"p3_more\",\"req\":\"^1.0\"}",
          "the index adds 'p3_more', which the manifest does not require from a registry" },
        { "{\"name\":\"p3_base\",\"req\":\">=1.0, <2.0\"},{\"name\":\"p3_base\",\"req\":\"^9.0\"}", "the index lists a dependency more than once" },
        { "{\"name\":\"p3_base\",\"req\":\">=1.0, <2.0\",\"registry\":null}", nullptr },
        { DEP, nullptr },
    };
    snprintf(bucket, sizeof(bucket), "%s/p3/_e/p3_ext", index);
    char *good = read_file_all(bucket, nullptr);
    for (size_t i = 0; i < sizeof(CHANGES) / sizeof(CHANGES[0]); ++i) {
        write_file_str(bucket, good);
        replace_in_file(bucket, DEP, CHANGES[i].deps);
        const char *const argv[] = { compiler, "pkg", "registry-verify", "--allow-file-url", "--tarballs", dl, index, nullptr };
        snprintf(message, sizeof(message), "%s%s\n", PREFIX, CHANGES[i].message != nullptr ? CHANGES[i].message : "");
        if (CHANGES[i].message == nullptr) expect_cli_ok("the index and the manifest agree", argv);
        else expect_cli_fail("the index and the manifest differ", argv, message);
    }
    write_file_str(bucket, good);
    free(good);

    /* Packages that `registry-add` would not have let in, whose entries are otherwise right,
     * and one with a `url`, which has no place in an entry. */
    static const char BASE[] = "{\"name\":\"p3_base\",\"req\":\"^1.0\"}";
    char own[PATH_MAX + 128];
    snprintf(own, sizeof(own), "[registries]\ndefault = \"sparse+file://%s\"\n[dependencies]\np3_base = \"^1.0\"\n", index);
    const struct { const char *name, *tables, *deps, *message; } PACKED[] = {
        { "own_named", "[dependencies]\np3_base = { version = \"^1.0\", registry = \"nowhere\" }\n", BASE,
          "dependency 'p3_base' of package 'own_named' names registry 'nowhere': a published package cannot" },
        { "own_default", own, BASE, "package 'own_default' sets [registries].default: a published package cannot" },
        { "own_path", "[dependencies]\npart = { path = \"sub\" }\n", "",
          "dependency mismatch for 'own_path 1.0.0': the manifest declares local path dependency 'part'" },
        { "own_url", "[dependencies]\np3_base = \"^1.0\"\nutil = { url = \"https://registry.invalid/util.tar.gz\", sha256 = \""
          "1111111111111111111111111111111111111111111111111111111111111111\" }\n", BASE, nullptr },
    };
    for (size_t i = 0; i < sizeof(PACKED) / sizeof(PACKED[0]); ++i) {
        publish_raw(work, index, dl, PACKED[i].name, PACKED[i].tables, PACKED[i].deps);
        const char *const argv[] = { compiler, "pkg", "registry-verify", "--allow-file-url", "--tarballs", dl, index, nullptr };
        if (PACKED[i].message == nullptr) expect_cli_ok(PACKED[i].name, argv);
        else expect_cli_fail(PACKED[i].name, argv, PACKED[i].message);
        char rel[128], err[256] = {};
        REQUIRE(sc_pkg_index_bucket_path(PACKED[i].name, rel, sizeof(rel), err, sizeof(err)));
        snprintf(path, sizeof(path), "%s/%s", index, rel);
        REQUIRE(unlink(path) == 0);
    }
}

static void test_group5_phase2_sparse_registry(const char *compiler, const char *work, const char *cache_dir) {
    char err[512] = {};

    /* 1. Unit checks: RFC 2789 bucket path mapping & SemVer 2.0.0 precedence/matching. */
    char bucket[64];
    REQUIRE(sc_pkg_index_bucket_path("a", bucket, sizeof(bucket), err, sizeof(err)) && strcmp(bucket, "1/a") == 0);
    REQUIRE(sc_pkg_index_bucket_path("ab", bucket, sizeof(bucket), err, sizeof(err)) && strcmp(bucket, "2/ab") == 0);
    REQUIRE(sc_pkg_index_bucket_path("abc", bucket, sizeof(bucket), err, sizeof(err)) && strcmp(bucket, "3/a/abc") == 0);
    REQUIRE(sc_pkg_index_bucket_path("core", bucket, sizeof(bucket), err, sizeof(err)) && strcmp(bucket, "co/re/core") == 0);

    static const char *const ORDERED_VERS[] = {
        "1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta",
        "1.0.0-beta.2", "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0", "1.0.1", "1.2.0", "2.0.0"
    };
    for (size_t i = 0; i + 1 < sizeof(ORDERED_VERS) / sizeof(ORDERED_VERS[0]); ++i) {
        ScSemver a = {}, b = {};
        REQUIRE(sc_semver_parse(ORDERED_VERS[i], &a, err, sizeof(err)));
        REQUIRE(sc_semver_parse(ORDERED_VERS[i + 1], &b, err, sizeof(err)));
        REQUIRE(sc_semver_cmp(&a, &b) < 0);
        sc_semver_destroy(&a);
        sc_semver_destroy(&b);
    }
    ScSemver bm1 = {}, bm2 = {};
    REQUIRE(sc_semver_parse("1.0.0+build.1", &bm1, err, sizeof(err)));
    REQUIRE(sc_semver_parse("1.0.0+build.2", &bm2, err, sizeof(err)));
    REQUIRE(sc_semver_cmp(&bm1, &bm2) == 0);
    sc_semver_destroy(&bm1);
    sc_semver_destroy(&bm2);

    ScSemverReq rq = {};
    ScSemver v130 = {}, v140 = {}, v130_pre = {}, v032 = {}, v040 = {};
    REQUIRE(sc_semver_parse("1.3.0", &v130, err, sizeof(err)));
    REQUIRE(sc_semver_parse("1.4.0", &v140, err, sizeof(err)));
    REQUIRE(sc_semver_parse("1.3.0-alpha.1", &v130_pre, err, sizeof(err)));
    REQUIRE(sc_semver_parse("0.3.2", &v032, err, sizeof(err)));
    REQUIRE(sc_semver_parse("0.4.0", &v040, err, sizeof(err)));
    REQUIRE(sc_semver_req_parse(">=1.0, <1.4", &rq, err, sizeof(err)));
    REQUIRE(sc_semver_req_matches(&rq, &v130));
    REQUIRE(!sc_semver_req_matches(&rq, &v140));
    REQUIRE(!sc_semver_req_matches(&rq, &v130_pre));
    sc_semver_req_destroy(&rq);
    REQUIRE(sc_semver_req_parse("^0.3.1", &rq, err, sizeof(err)));
    REQUIRE(sc_semver_req_matches(&rq, &v032));
    REQUIRE(!sc_semver_req_matches(&rq, &v040));
    sc_semver_req_destroy(&rq);
    sc_semver_destroy(&v130); sc_semver_destroy(&v140); sc_semver_destroy(&v130_pre);
    sc_semver_destroy(&v032); sc_semver_destroy(&v040);

    /* 2. Build local static sparse index fixture + byte-for-byte reproducible pkg pack test. */
    char index_dir[PATH_MAX], dl_dir[PATH_MAX], canon_index[PATH_MAX], canon_dl[PATH_MAX], p[PATH_MAX];
    snprintf(index_dir, sizeof(index_dir), "%s/sparse_index", work);
    snprintf(dl_dir, sizeof(dl_dir), "%s/sparse_dl", work);
    mkdir_req(index_dir);
    mkdir_req(dl_dir);
    REQUIRE(realpath(index_dir, canon_index) != nullptr);
    REQUIRE(realpath(dl_dir, canon_dl) != nullptr);

    char cfg_json[PATH_MAX + 128];
    snprintf(cfg_json, sizeof(cfg_json),
             "{\"dl\":\"file://%s/{crate}-{version}.tar.gz\",\"api\":null,\"index_version\":1}\n",
             canon_dl);
    snprintf(p, sizeof(p), "%s/config.json", canon_index);
    write_file_str(p, cfg_json);

    /* Verify non-HTTPS config.json dl is rejected without --allow-file-url. */
    ScPkgIndexConfig bad_cfg = {};
    char base_idx_url[PATH_MAX + 16];
    snprintf(base_idx_url, sizeof(base_idx_url), "file://%s", canon_index);
    REQUIRE(!sc_pkg_index_load_config(cache_dir, base_idx_url, false, true, &bad_cfg, err, sizeof(err)));

    /* Publish core 1.0.0, 1.2.0, 1.3.0, 1.3.1 (yanked), 1.4.0 */
    make_core_version(compiler, work, canon_dl, canon_index, "1.0.0", 10, false);
    make_core_version(compiler, work, canon_dl, canon_index, "1.2.0", 20, false);
    make_core_version(compiler, work, canon_dl, canon_index, "1.3.0", 30, false);
    make_core_version(compiler, work, canon_dl, canon_index, "1.3.1", 31, true);
    make_core_version(compiler, work, canon_dl, canon_index, "1.4.0", 40, false);

    /* Reproducibility check: pack core 1.3.0 twice into distinct dirs -> byte-identical .tar.gz */
    char core130_dir[PATH_MAX], rep1[PATH_MAX], rep2[PATH_MAX];
    snprintf(core130_dir, sizeof(core130_dir), "%s/reg_src/core_1.3.0", work);
    snprintf(rep1, sizeof(rep1), "%s/repro_pack_1", work);
    snprintf(rep2, sizeof(rep2), "%s/repro_pack_2", work);
    expect_cli_ok("pkg pack repro run 1", (const char *const[]){
        compiler, "pkg", "pack", "--manifest-dir", core130_dir, "-o", rep1, nullptr
    });
    expect_cli_ok("pkg pack repro run 2", (const char *const[]){
        compiler, "pkg", "pack", "--manifest-dir", core130_dir, "-o", rep2, nullptr
    });
    char tgz1[PATH_MAX], tgz2[PATH_MAX];
    snprintf(tgz1, sizeof(tgz1), "%s/core-1.3.0.tar.gz", rep1);
    snprintf(tgz2, sizeof(tgz2), "%s/core-1.3.0.tar.gz", rep2);
    REQUIRE(sc_pkg_validate_tar_gz(tgz1, err, sizeof(err)));
    size_t sz1 = 0, sz2 = 0;
    char *b1 = read_file_all(tgz1, &sz1);
    char *b2 = read_file_all(tgz2, &sz2);
    REQUIRE(sz1 > 0 && sz1 == sz2 && memcmp(b1, b2, sz1) == 0);
    free(b1);
    free(b2);

    /* Publish pkg_a 1.0.0 (core ^1.2), pkg_b 1.0.0 (core >=1.0, <1.4), old_b 1.0.0 (core >=1.0, <1.2) */
    make_mid_lib(work, canon_dl, canon_index, "reg_a", "1.0.0", "^1.2", 5);
    make_mid_lib(work, canon_dl, canon_index, "reg_b", "1.0.0", ">=1.0, <1.4", 7);
    make_mid_lib(work, canon_dl, canon_index, "old_b", "1.0.0", ">=1.0, <1.2", 1);

    test_two_registries(compiler, work, canon_index);
    test_archive_dependencies(compiler, work, cache_dir, canon_index, canon_dl);

    /* 3. Diamond resolution: app -> reg_a ^1.0, reg_b ^1.0 => resolves core 1.3.0 (skipping 1.4.0 & yanked 1.3.1). */
    char dapp[PATH_MAX];
    snprintf(dapp, sizeof(dapp), "%s/diamond_app", work);
    snprintf(p, sizeof(p), "%s/src", dapp); mkdir_req(p);
    char dapp_toml[PATH_MAX + 512];
    snprintf(dapp_toml, sizeof(dapp_toml),
        "schema = 1\n"
        "[package]\n"
        "name = \"diamond_app\"\n"
        "version = \"1.0.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"pure\"\n"
        "[[bin]]\n"
        "name = \"diamond_app\"\n"
        "entry = \"src/main.sc\"\n"
        "[registries]\n"
        "default = \"sparse+file://%s\"\n"
        "[dependencies]\n"
        "reg_a = \"^1.0\"\n"
        "reg_b = { version = \"^1.0\", registry = \"default\" }\n",
        canon_index);
    snprintf(p, sizeof(p), "%s/safec23.toml", dapp); write_file_str(p, dapp_toml);
    snprintf(p, sizeof(p), "%s/src/main.sc", dapp);
    write_file_str(p,
        "#include \"reg_a/reg_a.h\"\n"
        "#include \"reg_b/reg_b.h\"\n"
        "int main(void) {\n"
        "    int total = reg_a_val() + reg_b_val();\n"
        "    /* core 1.3.0 -> 30: (30+5) + (30+7) = 72 */\n"
        "    return total == 72 ? 0 : 1;\n"
        "}\n");

    expect_cli_ok("pkg fetch diamond registry app", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", dapp, nullptr
    });

    /* Confirm safec23.lock records source = "sparse+..." and core 1.3.0 */
    snprintf(p, sizeof(p), "%s/safec23.lock", dapp);
    char *lock_txt = read_file_all(p, nullptr);
    REQUIRE(strstr(lock_txt, "source = \"sparse+file://") != nullptr);
    REQUIRE(strstr(lock_txt, "version = \"1.3.0\"") != nullptr);
    REQUIRE(strstr(lock_txt, "version = \"1.3.1\"") == nullptr);
    REQUIRE(strstr(lock_txt, "version = \"1.4.0\"") == nullptr);
    free(lock_txt);

    expect_cli_ok("pkg verify --locked diamond app", (const char *const[]){
        compiler, "pkg", "verify", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    });

    char out_filc[PATH_MAX], out_native[PATH_MAX];
    snprintf(out_filc, sizeof(out_filc), "%s/diamond_filc", work);
    snprintf(out_native, sizeof(out_native), "%s/diamond_native", work);
    expect_cli_ok("pkg build diamond app filcc", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--allow-file-url", "--backend=filcc",
        "--manifest-dir", dapp, "-o", out_filc, nullptr
    });
    expect_cli_ok("exec diamond_filc", (const char *const[]){ out_filc, nullptr });
    expect_cli_ok("pkg build diamond app native", (const char *const[]){
        compiler, "pkg", "build", "--locked", "--allow-file-url", "--backend=native",
        "--manifest-dir", dapp, "-o", out_native, nullptr
    });
    expect_cli_ok("exec diamond_native", (const char *const[]){ out_native, nullptr });

    /* Verify pkg tree output (badges, versions, diamond marker) */
    Result tr = run_cli((const char *const[]){
        compiler, "pkg", "tree", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    });
    REQUIRE(tr.status == 0);
    REQUIRE(strstr(tr.out.data, "diamond_app v1.0.0 [pure]") != nullptr);
    REQUIRE(strstr(tr.out.data, "reg_a v1.0.0 [pure]") != nullptr);
    REQUIRE(strstr(tr.out.data, "reg_b v1.0.0 [pure]") != nullptr);
    REQUIRE(strstr(tr.out.data, "core v1.3.0 [pure]") != nullptr);
    REQUIRE(strstr(tr.out.data, "(*)") != nullptr);
    free_result(tr);

    /* Clean pkg audit before yanking */
    expect_cli_ok_contains("pkg audit clean diamond app", (const char *const[]){
        compiler, "pkg", "audit", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    }, "yanked packages: none");

    /* 4. Yank pinned core 1.3.0 and publish non-yanked core 1.3.2 ->
     *    verify --locked preserves 1.3.0, pkg audit flags it, pkg update upgrades to 1.3.2! */
    char idx130[PATH_MAX];
    snprintf(idx130, sizeof(idx130), "%s/core-1.3.0.index.json", canon_dl);
    char *l130 = read_file_all(idx130, nullptr);
    size_t l130_len = strlen(l130);
    while (l130_len > 0 && (l130[l130_len - 1] == '\n' || l130[l130_len - 1] == '\r')) l130[--l130_len] = '\0';
    char *yk_pos = strstr(l130, "\"yanked\":false");
    REQUIRE(yk_pos != nullptr);
    char yanked_130[2048];
    snprintf(yanked_130, sizeof(yanked_130), "%.*s\"yanked\":true%s", (int)(yk_pos - l130), l130, yk_pos + 14);
    free(l130);
    publish_index_line(canon_index, "core", yanked_130);
    make_core_version(compiler, work, canon_dl, canon_index, "1.3.2", 32, false);

    /* pkg audit refreshes index and flags pinned yanked core 1.3.0 */
    expect_cli_ok_contains("pkg audit flags pinned yanked core 1.3.0", (const char *const[]){
        compiler, "pkg", "audit", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    }, "yanked version pinned in safec23.lock: core v1.3.0");

    /* verify --locked & check --locked STILL SUCCEED using pinned yanked 1.3.0 */
    expect_cli_ok("verify --locked preserves pinned yanked 1.3.0", (const char *const[]){
        compiler, "pkg", "verify", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    });
    expect_cli_ok("check --locked preserves pinned yanked 1.3.0", (const char *const[]){
        compiler, "pkg", "check", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    });

    /* pkg update skips yanked 1.3.0 and upgrades safec23.lock to 1.3.2 */
    expect_cli_ok("pkg update upgrades to 1.3.2", (const char *const[]){
        compiler, "pkg", "update", "--allow-file-url", "--manifest-dir", dapp, nullptr
    });
    snprintf(p, sizeof(p), "%s/safec23.lock", dapp);
    lock_txt = read_file_all(p, nullptr);
    REQUIRE(strstr(lock_txt, "version = \"1.3.2\"") != nullptr);
    REQUIRE(strstr(lock_txt, "version = \"1.3.0\"") == nullptr);
    free(lock_txt);
    expect_cli_ok_contains("pkg audit clean after update", (const char *const[]){
        compiler, "pkg", "audit", "--locked", "--allow-file-url", "--manifest-dir", dapp, nullptr
    }, "yanked packages: none");

    /* 5. pkg add via SAFEC23_REGISTRY_URL override */
    char reg_env[PATH_MAX + 24];
    snprintf(reg_env, sizeof(reg_env), "sparse+file://%s", canon_index);
    REQUIRE(setenv("SAFEC23_REGISTRY_URL", reg_env, 1) == 0);
    char add_app[PATH_MAX];
    snprintf(add_app, sizeof(add_app), "%s/add_app", work);
    expect_cli_ok("pkg init for pkg add", (const char *const[]){
        compiler, "pkg", "init", "--bin", "--name", "add_app", "--dir", add_app, nullptr
    });
    expect_cli_ok("pkg add core", (const char *const[]){
        compiler, "pkg", "add", "core", "--allow-file-url", "--manifest-dir", add_app, nullptr
    });
    expect_cli_ok("pkg check --locked after pkg add", (const char *const[]){
        compiler, "pkg", "check", "--locked", "--allow-file-url", "--manifest-dir", add_app, nullptr
    });

    /* 6. Pre-download rejection: safety_tier == "filc-c" for pure root (NO tarball exists!) */
    static const char FAKE_SHA_A[] = "1111111111111111111111111111111111111111111111111111111111111111";
    static const char FAKE_SHA_B[] = "2222222222222222222222222222222222222222222222222222222222222222";
    char bad_line[512];
    snprintf(bad_line, sizeof(bad_line),
             "{\"name\":\"filc_only\",\"vers\":\"1.0.0\",\"deps\":[],\"cksum\":\"%s\","
             "\"tree_cksum\":null,\"safety_tier\":\"filc-c\",\"min_compiler\":null,\"yanked\":false}",
             FAKE_SHA_A);
    publish_index_line(canon_index, "filc_only", bad_line);

    char pure_fail[PATH_MAX];
    snprintf(pure_fail, sizeof(pure_fail), "%s/pure_rejects_filcc_reg", work);
    snprintf(p, sizeof(p), "%s/src", pure_fail); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", pure_fail); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", pure_fail);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"pure_fail\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"pure_fail\"\nentry = \"src/main.sc\"\n"
        "[dependencies]\nfilc_only = \"^1.0\"\n");
    expect_cli_fail("pure root rejects filc-c registry dep before download", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", pure_fail, nullptr
    }, "has safety = \"filc-c\", which is forbidden by 'pure' package 'pure_fail'");
    char fake_dl[PATH_MAX];
    REQUIRE(sc_pkg_cache_download_path(cache_dir, FAKE_SHA_A, fake_dl, sizeof(fake_dl)));
    struct stat st;
    REQUIRE(lstat(fake_dl, &st) != 0);

    /* 7. Pre-download rejection: min_compiler > current compiler */
    snprintf(bad_line, sizeof(bad_line),
             "{\"name\":\"future_lib\",\"vers\":\"1.0.0\",\"deps\":[],\"cksum\":\"%s\","
             "\"tree_cksum\":null,\"safety_tier\":\"pure\",\"min_compiler\":\"99.0.0\",\"yanked\":false}",
             FAKE_SHA_B);
    publish_index_line(canon_index, "future_lib", bad_line);

    char fut_fail[PATH_MAX];
    snprintf(fut_fail, sizeof(fut_fail), "%s/future_min_compiler", work);
    snprintf(p, sizeof(p), "%s/src", fut_fail); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", fut_fail); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", fut_fail);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"fut_fail\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"fut_fail\"\nentry = \"src/main.sc\"\n"
        "[dependencies]\nfuture_lib = \"^1.0\"\n");
    expect_cli_fail("min_compiler > current rejected before download", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", fut_fail, nullptr
    }, "min_compiler 99.0.0");

    /* 7b. `pkg add` and the solver name the same specific blocker, before any download,
     *     leaving safec23.toml untouched. SAFEC23_REGISTRY_URL is still set from step 5. */
    static const struct {
        const char *name, *vers, *tier, *min_compiler, *yanked;
    } BLOCKED[] = {
        /* Two compiler-blocked versions: the smaller min_compiler is reported. */
        { "future_two", "1.0.0", "pure", "\"98.0.0\"", "false" },
        { "future_two", "1.1.0", "pure", "\"99.0.0\"", "false" },
        { "gone_lib", "1.0.0", "pure", "null", "true" },
        /* Yanked AND filc-c: opting in to filc-c would not help, so report the yank. */
        { "gone_filc", "1.0.0", "filc-c", "null", "true" },
        { "both_lib", "1.0.0", "filc-c", "\"99.0.0\"", "false" },
        { "pre_lib", "1.0.0-rc.1", "pure", "null", "false" },
    };
    for (size_t i = 0; i < sizeof(BLOCKED) / sizeof(BLOCKED[0]); ++i) {
        snprintf(bad_line, sizeof(bad_line),
                 "{\"name\":\"%s\",\"vers\":\"%s\",\"deps\":[],\"cksum\":\"%s\","
                 "\"tree_cksum\":null,\"safety_tier\":\"%s\",\"min_compiler\":%s,\"yanked\":%s}",
                 BLOCKED[i].name, BLOCKED[i].vers, FAKE_SHA_A, BLOCKED[i].tier,
                 BLOCKED[i].min_compiler, BLOCKED[i].yanked);
        publish_index_line(canon_index, BLOCKED[i].name, bad_line);
    }
    char future_msg[256], both_msg[256];
    snprintf(future_msg, sizeof(future_msg),
             "package 'future_two' (e.g. v1.0.0) requires min_compiler 98.0.0, but current safec23 is %s", SC_VERSION);
    snprintf(both_msg, sizeof(both_msg),
             "requires min_compiler 99.0.0, but current safec23 is %s; it also has safety = \"filc-c\", "
             "which is forbidden by 'pure' package 'add_app'", SC_VERSION);
    const struct {
        const char *spec, *needle;
    } ADD_REJECTS[] = {
        { "filc_only", "package 'filc_only' (e.g. v1.0.0) has safety = \"filc-c\", which is forbidden by 'pure' package "
                       "'add_app' (set safety = \"filc-c\" in safec23.toml to opt in)" },
        { "filc_only@^1.0", "package 'filc_only' (e.g. v1.0.0) has safety = \"filc-c\", which is forbidden by 'pure' package "
                            "'add_app' (set safety = \"filc-c\" in safec23.toml to opt in)" },
        { "future_two", future_msg },
        { "future_two@^1.0", future_msg },
        { "gone_lib", "matching versions of package 'gone_lib' exist (e.g. v1.0.0), but all of them are yanked" },
        { "gone_lib@^1.0", "matching versions of package 'gone_lib' exist (e.g. v1.0.0), but all of them are yanked" },
        { "gone_filc", "matching versions of package 'gone_filc' exist (e.g. v1.0.0), but all of them are yanked" },
        { "gone_filc@^1.0", "matching versions of package 'gone_filc' exist (e.g. v1.0.0), but all of them are yanked" },
        { "both_lib", both_msg },
        { "both_lib@^1.0", both_msg },
        { "pre_lib", "package 'pre_lib' has only pre-release versions; request one explicitly (e.g. 'pre_lib@=1.0.0-rc.1')" },
    };
    snprintf(p, sizeof(p), "%s/safec23.toml", add_app);
    char *add_toml = read_file_all(p, nullptr);
    for (size_t i = 0; i < sizeof(ADD_REJECTS) / sizeof(ADD_REJECTS[0]); ++i) {
        expect_cli_fail(ADD_REJECTS[i].spec, (const char *const[]){
            compiler, "pkg", "add", ADD_REJECTS[i].spec, "--allow-file-url", "--manifest-dir", add_app, nullptr
        }, ADD_REJECTS[i].needle);
        char *after = read_file_all(p, nullptr);
        REQUIRE(strcmp(after, add_toml) == 0);
        free(after);
        REQUIRE(lstat(fake_dl, &st) != 0);
    }
    free(add_toml);

    /* A 'pure' registry package that needs filc-c is named without the opt-in hint:
     * the user cannot edit its manifest. */
    snprintf(bad_line, sizeof(bad_line),
             "{\"name\":\"pure_mid\",\"vers\":\"1.0.0\",\"deps\":[{\"name\":\"filc_only\",\"req\":\"^1.0\",\"kind\":\"normal\"}],"
             "\"cksum\":\"%s\",\"tree_cksum\":null,\"safety_tier\":\"pure\",\"min_compiler\":null,\"yanked\":false}",
             FAKE_SHA_A);
    publish_index_line(canon_index, "pure_mid", bad_line);
    Result mr = run_cli((const char *const[]){
        compiler, "pkg", "add", "pure_mid", "--allow-file-url", "--manifest-dir", add_app, nullptr
    });
    REQUIRE(mr.status != 0);
    REQUIRE(strstr(mr.err.data, "forbidden by 'pure' package 'pure_mid'") != nullptr);
    REQUIRE(strstr(mr.err.data, "to opt in") == nullptr);
    free_result(mr);
    REQUIRE(lstat(fake_dl, &st) != 0);

    /* 8. Unsatisfiable SemVer conflict reports both conflicting packages */
    char conf_app[PATH_MAX];
    snprintf(conf_app, sizeof(conf_app), "%s/conflict_app", work);
    snprintf(p, sizeof(p), "%s/src", conf_app); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", conf_app); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", conf_app);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"conf_app\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"conf_app\"\nentry = \"src/main.sc\"\n"
        "[dependencies]\nreg_a = \"^1.0\"\nold_b = \"^1.0\"\n");
    Result cr = run_cli((const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", conf_app, nullptr
    });
    REQUIRE(cr.status != 0);
    REQUIRE(strstr(cr.err.data, "unsatisfiable version conflict for package 'core'") != nullptr);
    REQUIRE(strstr(cr.err.data, "reg_a") != nullptr);
    REQUIRE(strstr(cr.err.data, "old_b") != nullptr);
    free_result(cr);

    /* 9. pkg audit lists filc-c packages with c_sources and exported_symbols */
    char aud_fc[PATH_MAX];
    snprintf(aud_fc, sizeof(aud_fc), "%s/audit_filc_c", work);
    snprintf(p, sizeof(p), "%s/src", aud_fc); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", aud_fc); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", aud_fc); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/csrc/shim.c", aud_fc); write_file_str(p, "int shim_run(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", aud_fc);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"aud_fc\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"aud_fc\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nsources = [\"csrc/shim.c\"]\nexported_symbols = [\"shim_init\", \"shim_run\"]\n");
    Result ar = run_cli((const char *const[]){
        compiler, "pkg", "audit", "--manifest-dir", aud_fc, nullptr
    });
    REQUIRE(ar.status == 0);
    REQUIRE(strstr(ar.out.data, "effective_safety: filc-c") != nullptr);
    REQUIRE(strstr(ar.out.data, "c_sources: [csrc/shim.c]") != nullptr);
    REQUIRE(strstr(ar.out.data, "exported_symbols: [shim_init, shim_run]") != nullptr);
    free_result(ar);

    /* 10. Sparse-index safety negatives: spoofed entry.name, NUL byte, truncated JSON,
     *     and malformed {crate}/{version} dl template substitution. */
    char bad_idx_line[512];
    snprintf(bad_idx_line, sizeof(bad_idx_line),
             "{\"name\":\"other_pkg\",\"vers\":\"1.0.0\",\"deps\":[],\"cksum\":\"%s\","
             "\"tree_cksum\":null,\"safety_tier\":\"pure\",\"min_compiler\":null,\"yanked\":false}",
             FAKE_SHA_A);
    publish_index_line(canon_index, "spoof_pkg", bad_idx_line);
    ScPkgIndexPkg bad_ipkg = {};
    REQUIRE(!sc_pkg_index_load_pkg(cache_dir, base_idx_url, "spoof_pkg", true, true, &bad_ipkg, err, sizeof(err)));
    REQUIRE(strstr(err, "name mismatch") != nullptr);

    /* A malformed dependency is refused with a message that says what is wrong with it. */
    static const struct { const char *name, *dep, *message; } BAD_DEPS[] = {
        { "dep_scalar", "7", "dep must be a JSON object in sparse index for 'dep_scalar 1.0.0'" },
        { "dep_null", "null", "dep must be a JSON object in sparse index for 'dep_null 1.0.0'" },
        { "dep_kind", "{\"name\":\"core\",\"req\":\"^1.0\",\"kind\":1}",
          "dep 'kind' must be null or string in sparse index for 'dep_kind 1.0.0'" },
        { "dep_kinds", "{\"name\":\"core\",\"req\":\"^1.0\",\"kind\":[\"dev\"]}",
          "dep 'kind' must be null or string in sparse index for 'dep_kinds 1.0.0'" },
        { "dep_registry", "{\"name\":\"core\",\"req\":\"^1.0\",\"registry\":\"https://registry.invalid\"}",
          "dep must not name another 'registry' (only null or none is supported) in sparse index for 'dep_registry 1.0.0'" },
    };
    for (size_t i = 0; i < sizeof(BAD_DEPS) / sizeof(BAD_DEPS[0]); ++i) {
        snprintf(bad_idx_line, sizeof(bad_idx_line),
                 "{\"name\":\"%s\",\"vers\":\"1.0.0\",\"deps\":[%s],\"cksum\":\"%s\",\"safety_tier\":\"pure\"}",
                 BAD_DEPS[i].name, BAD_DEPS[i].dep, FAKE_SHA_A);
        publish_index_line(canon_index, BAD_DEPS[i].name, bad_idx_line);
        REQUIRE(!sc_pkg_index_load_pkg(cache_dir, base_idx_url, BAD_DEPS[i].name, true, true, &bad_ipkg, err, sizeof(err)));
        REQUIRE(bad_ipkg.count == 0 && strcmp(err, BAD_DEPS[i].message) == 0);
    }
    test_index_transport_errors(cache_dir, base_idx_url);

    /* Truncated / malformed NDJSON line rejected. */
    publish_index_line(canon_index, "trunc_pkg", "{\"name\":\"trunc_pkg\",\"vers\":\"1.0.0\"");
    REQUIRE(!sc_pkg_index_load_pkg(cache_dir, base_idx_url, "trunc_pkg", true, true, &bad_ipkg, err, sizeof(err)));

    /* Embedded NUL byte in sparse index rejected. */
    char nul_rel[128], nul_path[PATH_MAX];
    REQUIRE(sc_pkg_index_bucket_path("nul_pkg", nul_rel, sizeof(nul_rel), err, sizeof(err)));
    snprintf(nul_path, sizeof(nul_path), "%s/%s", canon_index, nul_rel);
    char *nul_sl = strrchr(nul_path, '/');
    REQUIRE(nul_sl != nullptr);
    *nul_sl = '\0'; mkdir_req(nul_path); *nul_sl = '/';
    FILE *nfp = fopen(nul_path, "wb");
    REQUIRE(nfp != nullptr);
    static const char NUL_PAYLOAD[] = "{\"name\":\"nul_pkg\",\"vers\":\"1.0.0\"}\0\n";
    REQUIRE(fwrite(NUL_PAYLOAD, 1, sizeof(NUL_PAYLOAD) - 1, nfp) == sizeof(NUL_PAYLOAD) - 1);
    REQUIRE(fclose(nfp) == 0);
    REQUIRE(!sc_pkg_index_load_pkg(cache_dir, base_idx_url, "nul_pkg", true, true, &bad_ipkg, err, sizeof(err)));
    REQUIRE(strstr(err, "NUL") != nullptr);

    /* Malformed {crate}/{version} dl URL substitution rejected (/, \, .., %, ?, #, whitespace). */
    ScPkgIndexConfig dl_cfg = { .dl = (char *)"https://example.com/dl/{crate}/{version}.tar.gz", .index_version = 1 };
    char dl_out[512];
    REQUIRE(sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "../evil", "1.2.3", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core/evil", "1.2.3", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3/../../x", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3\\x", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3?q=1", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3#frag", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3%2f", false, dl_out, sizeof(dl_out), err, sizeof(err)));
    REQUIRE(!sc_pkg_index_dl_url(&dl_cfg, "core", "1.2.3 bad", false, dl_out, sizeof(dl_out), err, sizeof(err)));

    /* 11. Pack hygiene: excludes .git/, build/, stray root files & rejects symlinks/escapes. */
    char hyg_dir[PATH_MAX], hyg_out[PATH_MAX];
    snprintf(hyg_dir, sizeof(hyg_dir), "%s/pack_hygiene", work);
    snprintf(hyg_out, sizeof(hyg_out), "%s/pack_hygiene_out", work);
    snprintf(p, sizeof(p), "%s/include/hyg", hyg_dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", hyg_dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/.git", hyg_dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/build", hyg_dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/safec23.toml", hyg_dir);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"hyg\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\ninclude_dir = \"include\"\nsources = [\"src/hyg.sc\"]\n");
    snprintf(p, sizeof(p), "%s/include/hyg/hyg.h", hyg_dir); write_file_str(p, "int hyg_val(void);\n");
    snprintf(p, sizeof(p), "%s/src/hyg.sc", hyg_dir); write_file_str(p, "#include \"hyg/hyg.h\"\nint hyg_val(void) { return 7; }\n");
    snprintf(p, sizeof(p), "%s/.git/HEAD", hyg_dir); write_file_str(p, "ref: refs/heads/main\n");
    snprintf(p, sizeof(p), "%s/build/junk.o", hyg_dir); write_file_str(p, "junk\n");
    snprintf(p, sizeof(p), "%s/stray_secret.txt", hyg_dir); write_file_str(p, "secret\n");
    char root_sym[PATH_MAX];
    snprintf(root_sym, sizeof(root_sym), "%s/stray_link", hyg_dir);
    REQUIRE(symlink("/etc/hosts", root_sym) == 0);

    ScPkgPackResult hpr = {};
    REQUIRE(sc_pkg_pack(hyg_dir, hyg_out, true, &hpr, err, sizeof(err)));
    Result tar_list = run_cli((const char *const[]){ "tar", "-tzf", hpr.tgz_path, nullptr });
    REQUIRE(tar_list.status == 0);
    REQUIRE(strstr(tar_list.out.data, "hyg-0.1.0/safec23.toml") != nullptr);
    REQUIRE(strstr(tar_list.out.data, "hyg-0.1.0/include/hyg/hyg.h") != nullptr);
    REQUIRE(strstr(tar_list.out.data, "hyg-0.1.0/src/hyg.sc") != nullptr);
    REQUIRE(strstr(tar_list.out.data, ".git") == nullptr);
    REQUIRE(strstr(tar_list.out.data, "build") == nullptr);
    REQUIRE(strstr(tar_list.out.data, "stray_secret") == nullptr);
    REQUIRE(strstr(tar_list.out.data, "stray_link") == nullptr);
    free_result(tar_list);
    sc_pkg_pack_result_destroy(&hpr);

    /* Symlink inside packed src/ tree must cause sc_pkg_pack to fail closed. */
    char bad_src_sym[PATH_MAX];
    snprintf(bad_src_sym, sizeof(bad_src_sym), "%s/src/bad_link.h", hyg_dir);
    REQUIRE(symlink("../stray_secret.txt", bad_src_sym) == 0);
    REQUIRE(!sc_pkg_pack(hyg_dir, hyg_out, true, &hpr, err, sizeof(err)));
    REQUIRE(strstr(err, "symlink") != nullptr);
    unlink(bad_src_sym);

    /* include_dir = "." must be rejected so package root cannot be swept into archive. */
    snprintf(p, sizeof(p), "%s/safec23.toml", hyg_dir);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"hyg\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\ninclude_dir = \".\"\nsources = [\"src/hyg.sc\"]\n");
    REQUIRE(!sc_pkg_pack(hyg_dir, hyg_out, true, &hpr, err, sizeof(err)));

    unsetenv("SAFEC23_REGISTRY_URL");
}

/* Group 6: Phase 3 — static sparse registry publishing, verification, yanking,
 * self-contained static web catalog generator, and fresh dual-backend consumer. */
static void test_group6_phase3_registry_and_site(const char *compiler, const char *work) {
    char p3_index[PATH_MAX], p3_dl[PATH_MAX], p3_site[PATH_MAX], p[PATH_MAX];
    char canon_idx[PATH_MAX], canon_dl[PATH_MAX], dl_tpl[PATH_MAX + 64], err[512] = {};
    snprintf(p3_index, sizeof(p3_index), "%s/p3_index", work);
    snprintf(p3_dl, sizeof(p3_dl), "%s/p3_dl", work);
    snprintf(p3_site, sizeof(p3_site), "%s/p3_site", work);
    mkdir_req(p3_dl);
    REQUIRE(realpath(p3_dl, canon_dl) != nullptr);
    snprintf(dl_tpl, sizeof(dl_tpl), "file://%s/{crate}-{version}.tar.gz", canon_dl);

    /* 1. registry-init: rejects http:// and file:// without --allow-file-url, succeeds with --allow-file-url. */
    expect_cli_fail("registry-init rejects plain http://", (const char *const[]){
        compiler, "pkg", "registry-init", p3_index, "--dl", "http://example.com/{crate}-{version}.tar.gz", nullptr
    }, "SC0908");
    expect_cli_fail("registry-init rejects file:// without --allow-file-url", (const char *const[]){
        compiler, "pkg", "registry-init", p3_index, "--dl", dl_tpl, nullptr
    }, "SC0908");
    expect_cli_ok("registry-init scaffolds config.json", (const char *const[]){
        compiler, "pkg", "registry-init", p3_index, "--allow-file-url", "--dl", dl_tpl, nullptr
    });
    /* Re-initializing an existing registry must fail closed. */
    expect_cli_fail("registry-init rejects existing registry", (const char *const[]){
        compiler, "pkg", "registry-init", p3_index, "--allow-file-url", "--dl", dl_tpl, nullptr
    }, "already initialized");

    REQUIRE(realpath(p3_index, canon_idx) != nullptr);
    snprintf(p, sizeof(p), "%s/config.json", canon_idx);
    char *cfg_txt = read_file_all(p, nullptr);
    REQUIRE(strstr(cfg_txt, "\"index_version\": 1") != nullptr);
    REQUIRE(strstr(cfg_txt, "\"api\": null") != nullptr);
    free(cfg_txt);

    /* 2. Pack 2 interconnected pure packages: p3_base (1.0.0 & 1.1.0) and p3_ext (1.0.0 -> p3_base ">=1.0, <2.0"). */
    const char *base_vers[2] = { "1.0.0", "1.1.0" };
    const int base_vals[2] = { 10, 25 };
    for (int i = 0; i < 2; ++i) {
        char bdir[PATH_MAX];
        snprintf(bdir, sizeof(bdir), "%s/p3_src/p3_base_%s", work, base_vers[i]);
        snprintf(p, sizeof(p), "%s/include/p3_base", bdir); mkdir_req(p);
        snprintf(p, sizeof(p), "%s/src", bdir); mkdir_req(p);
        char toml[512], code[256];
        snprintf(toml, sizeof(toml),
            "schema = 1\n[package]\nname = \"p3_base\"\nversion = \"%s\"\nedition = \"2026\"\n"
            "license = \"MIT\"\nsafety = \"pure\"\n[lib]\ninclude_dir = \"include\"\nsources = [\"src/base.sc\"]\n",
            base_vers[i]);
        snprintf(p, sizeof(p), "%s/safec23.toml", bdir); write_file_str(p, toml);
        snprintf(p, sizeof(p), "%s/include/p3_base/p3_base.h", bdir); write_file_str(p, "int p3_base_num(void);\n");
        snprintf(code, sizeof(code),
            "#include \"p3_base/p3_base.h\"\nint p3_base_num(void) { return %d; }\n", base_vals[i]);
        snprintf(p, sizeof(p), "%s/src/base.sc", bdir); write_file_str(p, code);

        expect_cli_ok("pkg pack p3_base", (const char *const[]){
            compiler, "pkg", "pack", "--manifest-dir", bdir, "-o", canon_dl, nullptr
        });
        char tgz[PATH_MAX];
        snprintf(tgz, sizeof(tgz), "%s/p3_base-%s.tar.gz", canon_dl, base_vers[i]);
        expect_cli_ok("registry-add p3_base", (const char *const[]){
            compiler, "pkg", "registry-add", "--allow-file-url", canon_idx, tgz, nullptr
        });
    }

    /* Duplicate (name, version) release must be rejected (immutable releases). */
    char base100_tgz[PATH_MAX];
    snprintf(base100_tgz, sizeof(base100_tgz), "%s/p3_base-1.0.0.tar.gz", canon_dl);
    expect_cli_fail("registry-add rejects duplicate release", (const char *const[]){
        compiler, "pkg", "registry-add", "--allow-file-url", canon_idx, base100_tgz, nullptr
    }, "duplicate release");

    /* Build & pack p3_ext 1.0.0 depending on p3_base ">=1.0, <2.0" (exercises '>' and '<' HTML escaping!). */
    char reg_url[PATH_MAX + 24];
    snprintf(reg_url, sizeof(reg_url), "sparse+file://%s", canon_idx);
    REQUIRE(setenv("SAFEC23_REGISTRY_URL", reg_url, 1) == 0);

    char edir[PATH_MAX];
    snprintf(edir, sizeof(edir), "%s/p3_src/p3_ext_1.0.0", work);
    snprintf(p, sizeof(p), "%s/include/p3_ext", edir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", edir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/safec23.toml", edir);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"p3_ext\"\nversion = \"1.0.0\"\nedition = \"2026\"\n"
        "license = \"MIT\"\nsafety = \"pure\"\n[lib]\ninclude_dir = \"include\"\nsources = [\"src/ext.sc\"]\n"
        "[dependencies]\np3_base = \">=1.0, <2.0\"\n");
    snprintf(p, sizeof(p), "%s/include/p3_ext/p3_ext.h", edir); write_file_str(p, "int p3_ext_num(void);\n");
    snprintf(p, sizeof(p), "%s/src/ext.sc", edir);
    write_file_str(p,
        "#include \"p3_base/p3_base.h\"\n"
        "#include \"p3_ext/p3_ext.h\"\n"
        "int p3_ext_num(void) { return p3_base_num() + 17; }\n");

    expect_cli_ok("pkg fetch p3_ext", (const char *const[]){
        compiler, "pkg", "fetch", "--allow-file-url", "--manifest-dir", edir, nullptr
    });
    expect_cli_ok("pkg pack p3_ext", (const char *const[]){
        compiler, "pkg", "pack", "--allow-file-url", "--manifest-dir", edir, "-o", canon_dl, nullptr
    });

    /* Unset SAFEC23_REGISTRY_URL to prove registry-add checks p3_ext against canon_idx itself. */
    unsetenv("SAFEC23_REGISTRY_URL");
    char ext100_tgz[PATH_MAX];
    snprintf(ext100_tgz, sizeof(ext100_tgz), "%s/p3_ext-1.0.0.tar.gz", canon_dl);
    expect_cli_ok("registry-add p3_ext (checks against target index)", (const char *const[]){
        compiler, "pkg", "registry-add", "--allow-file-url", canon_idx, ext100_tgz, nullptr
    });

    /* 3. registry-verify --tarballs verifies all bucket files, checksums, tar safety, and tree_cksum. */
    expect_cli_ok_contains("registry-verify --tarballs passes", (const char *const[]){
        compiler, "pkg", "registry-verify", "--allow-file-url", "--tarballs", canon_dl, canon_idx, nullptr
    }, "2 package(s), 3 version(s), 3 tarball(s)");

    test_verify_dependencies(compiler, work, canon_idx, canon_dl);
    test_published_registries(compiler, work, canon_idx);

    /* Negative: misplaced bucket file fails registry-verify. */
    char bad_bucket[PATH_MAX];
    snprintf(bad_bucket, sizeof(bad_bucket), "%s/1/p3_base", canon_idx);
    snprintf(p, sizeof(p), "%s/1", canon_idx); mkdir_req(p);
    write_file_str(bad_bucket, "{}\n");
    expect_cli_fail("registry-verify rejects misplaced bucket file", (const char *const[]){
        compiler, "pkg", "registry-verify", "--allow-file-url", canon_idx, nullptr
    }, "misplaced bucket");
    unlink(bad_bucket);
    rmdir(p);

    /* 4. registry-yank and --undo preserve checksums & other versions cleanly. */
    char base_bucket[PATH_MAX];
    snprintf(base_bucket, sizeof(base_bucket), "%s/p3/_b/p3_base", canon_idx);
    char *before_yank = read_file_all(base_bucket, nullptr);
    REQUIRE(strstr(before_yank, "\"yanked\":true") == nullptr);
    free(before_yank);

    expect_cli_ok("registry-yank p3_base 1.0.0", (const char *const[]){
        compiler, "pkg", "registry-yank", "--allow-file-url", canon_idx, "p3_base", "1.0.0", nullptr
    });
    char *after_yank = read_file_all(base_bucket, nullptr);
    REQUIRE(strstr(after_yank, "\"vers\":\"1.0.0\"") != nullptr);
    REQUIRE(strstr(after_yank, "\"yanked\":true") != nullptr);
    REQUIRE(strstr(after_yank, "\"yanked\":false") != nullptr);
    free(after_yank);

    expect_cli_ok("registry-yank --undo p3_base 1.0.0", (const char *const[]){
        compiler, "pkg", "registry-yank", "--allow-file-url", "--undo", canon_idx, "p3_base", "1.0.0", nullptr
    });
    char *after_undo = read_file_all(base_bucket, nullptr);
    REQUIRE(strstr(after_undo, "\"yanked\":true") == nullptr);
    free(after_undo);

    /* Re-yank 1.0.0 so registry-verify, registry-site, and consumer verify yanked handling end-to-end. */
    expect_cli_ok("re-yank p3_base 1.0.0", (const char *const[]){
        compiler, "pkg", "registry-yank", "--allow-file-url", canon_idx, "p3_base", "1.0.0", nullptr
    });
    expect_cli_ok("registry-verify --tarballs still passes after yank", (const char *const[]){
        compiler, "pkg", "registry-verify", "--allow-file-url", "--tarballs", canon_dl, canon_idx, nullptr
    });

    /* 5. registry-site generates self-contained static HTML + JSON catalog with HTML escaping & reverse deps. */
    char esc_buf[128];
    REQUIRE(sc_pkg_html_escape("<script>alert(\"x&'y'\")</script>", esc_buf, sizeof(esc_buf)));
    REQUIRE(strcmp(esc_buf, "&lt;script&gt;alert(&quot;x&amp;&#39;y&#39;&quot;)&lt;/script&gt;") == 0);

    expect_cli_ok_contains("registry-site generates catalog", (const char *const[]){
        compiler, "pkg", "registry-site", "--allow-file-url", canon_idx, "-o", p3_site, nullptr
    }, "2 package(s), 3 version(s) (2 pure, 0 filc-c)");

    snprintf(p, sizeof(p), "%s/index.html", p3_site);
    char *site_index = read_file_all(p, nullptr);
    REQUIRE(strstr(site_index, "<title>Bulkheads - MemSafeC Package Registry</title>") != nullptr);
    REQUIRE(strstr(site_index, "<h1>Bulkheads - MemSafeC Package Registry</h1>") != nullptr);
    REQUIRE(strstr(site_index, "href=\"style.css\"") != nullptr);
    REQUIRE(strstr(site_index, "href=\"registry-summary.json\"") != nullptr);
    REQUIRE(strstr(site_index, "href=\"search-index.json\"") != nullptr);
    REQUIRE(strstr(site_index, "fetch('search-index.json')") != nullptr);
    REQUIRE(strstr(site_index, "href=\"pkg/p3_base/index.html\"") != nullptr);
    REQUIRE(strstr(site_index, "href=\"pkg/p3_ext/index.html\"") != nullptr);
    REQUIRE(strstr(site_index, "href=\"/") == nullptr); /* subpath-safe: zero root-relative URLs */
    REQUIRE(strstr(site_index, "src=\"/") == nullptr);
    REQUIRE(strstr(site_index, "fetch('/") == nullptr);
    REQUIRE(strstr(site_index, "fetch(\"/") == nullptr);
    REQUIRE(strstr(site_index, "https://") == nullptr); /* zero external CDN links */
    REQUIRE(strstr(site_index, "innerHTML") == nullptr);
    free(site_index);

    snprintf(p, sizeof(p), "%s/search-index.json", p3_site);
    char *search_json = read_file_all(p, nullptr);
    REQUIRE(strstr(search_json, "\"name\":\"p3_base\"") != nullptr);
    REQUIRE(strstr(search_json, "\"latest\":\"1.1.0\"") != nullptr);
    REQUIRE(strstr(search_json, "\"rev_deps\":[\"p3_ext\"]") != nullptr);
    REQUIRE(strstr(search_json, "\"name\":\"p3_ext\"") != nullptr);
    REQUIRE(strstr(search_json, "\"deps\":[\"p3_base\"]") != nullptr);
    free(search_json);

    snprintf(p, sizeof(p), "%s/registry-summary.json", p3_site);
    char *sum_json = read_file_all(p, nullptr);
    REQUIRE(strstr(sum_json, "\"total_packages\": 2") != nullptr);
    REQUIRE(strstr(sum_json, "\"total_versions\": 3") != nullptr);
    REQUIRE(strstr(sum_json, "\"pure_packages\": 2") != nullptr);
    REQUIRE(strstr(sum_json, "\"filc_c_packages\": 0") != nullptr);
    REQUIRE(strstr(sum_json, "\"yanked_versions\": 1") != nullptr);
    free(sum_json);

    snprintf(p, sizeof(p), "%s/pkg/p3_ext/index.html", p3_site);
    char *ext_html = read_file_all(p, nullptr);
    REQUIRE(strstr(ext_html, "Bulkheads - MemSafeC Package Registry</title>") != nullptr);
    REQUIRE(strstr(ext_html, "href=\"../../style.css\"") != nullptr);
    REQUIRE(strstr(ext_html, "href=\"../../index.html\"") != nullptr);
    REQUIRE(strstr(ext_html, "Bulkheads</a>") != nullptr);
    REQUIRE(strstr(ext_html, "safec23 pkg add p3_ext") != nullptr);
    REQUIRE(strstr(ext_html, "href=\"../p3_base/index.html\"") != nullptr);
    REQUIRE(strstr(ext_html, "href=\"/") == nullptr);
    REQUIRE(strstr(ext_html, "src=\"/") == nullptr);
    /* Verify '>' and '<' in SemVer req ">=1.0, <2.0" are strictly HTML-escaped! */
    REQUIRE(strstr(ext_html, "&gt;=1.0, &lt;2.0") != nullptr);
    REQUIRE(strstr(ext_html, ">=1.0, <2.0") == nullptr);
    free(ext_html);

    snprintf(p, sizeof(p), "%s/pkg/p3_base/index.html", p3_site);
    char *base_html = read_file_all(p, nullptr);
    REQUIRE(strstr(base_html, "Bulkheads - MemSafeC Package Registry</title>") != nullptr);
    REQUIRE(strstr(base_html, "href=\"../../style.css\"") != nullptr);
    REQUIRE(strstr(base_html, "href=\"../../index.html\"") != nullptr);
    REQUIRE(strstr(base_html, "safec23 pkg add p3_base") != nullptr);
    REQUIRE(strstr(base_html, "badge-yanked") != nullptr);
    /* Verify reverse-dependency link back to p3_ext and HTML-escaped constraint. */
    REQUIRE(strstr(base_html, "Reverse Dependencies") != nullptr);
    REQUIRE(strstr(base_html, "href=\"../p3_ext/index.html\"") != nullptr);
    REQUIRE(strstr(base_html, "href=\"/") == nullptr);
    REQUIRE(strstr(base_html, "src=\"/") == nullptr);
    REQUIRE(strstr(base_html, "&gt;=1.0, &lt;2.0") != nullptr);
    free(base_html);

    /* 6. Fresh consumer project consumes the published registry via pkg add + pkg build (filcc & native). */
    REQUIRE(setenv("SAFEC23_REGISTRY_URL", reg_url, 1) == 0);
    char consumer[PATH_MAX];
    snprintf(consumer, sizeof(consumer), "%s/p3_consumer", work);
    expect_cli_ok("pkg init consumer app", (const char *const[]){
        compiler, "pkg", "init", "--bin", "--name", "p3_app", "--dir", consumer, nullptr
    });
    expect_cli_ok("pkg add p3_ext from published registry", (const char *const[]){
        compiler, "pkg", "add", "p3_ext", "--allow-file-url", "--manifest-dir", consumer, nullptr
    });
    snprintf(p, sizeof(p), "%s/src/main.sc", consumer);
    write_file_str(p,
        "#include \"p3_ext/p3_ext.h\"\n"
        "int main(void) {\n"
        "    /* p3_base 1.1.0 (25) + 17 == 42 (skips yanked 1.0.0) */\n"
        "    return p3_ext_num() == 42 ? 0 : 1;\n"
        "}\n");

    char out_filc[PATH_MAX], out_native[PATH_MAX];
    snprintf(out_filc, sizeof(out_filc), "%s/p3_app_filc", work);
    snprintf(out_native, sizeof(out_native), "%s/p3_app_native", work);
    expect_cli_ok("pkg build p3_app filcc", (const char *const[]){
        compiler, "pkg", "build", "--allow-file-url", "--backend=filcc",
        "--manifest-dir", consumer, "-o", out_filc, nullptr
    });
    expect_cli_ok("exec p3_app_filc", (const char *const[]){ out_filc, nullptr });
    expect_cli_ok("pkg build p3_app native", (const char *const[]){
        compiler, "pkg", "build", "--allow-file-url", "--backend=native",
        "--manifest-dir", consumer, "-o", out_native, nullptr
    });
    expect_cli_ok("exec p3_app_native", (const char *const[]){ out_native, nullptr });

    (void)err;
    unsetenv("SAFEC23_REGISTRY_URL");
}

/* Writes a one-binary filc-c package with a single bridge source. */
static void write_abi_pkg(const char *dir, const char *name, const char *symbols, const char *sc_src, const char *c_src) {
    char p[PATH_MAX], toml[1024];
    snprintf(p, sizeof(p), "%s/src", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", dir); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", dir); write_file_str(p, sc_src);
    snprintf(p, sizeof(p), "%s/csrc/bridge.c", dir); write_file_str(p, c_src);
    int n = snprintf(toml, sizeof(toml),
        "schema = 1\n[package]\nname = \"%s\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"%s\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/bridge.c\"]\nexported_symbols = [%s]\n", name, name, symbols);
    REQUIRE(n > 0 && (size_t)n < sizeof(toml));
    snprintf(p, sizeof(p), "%s/safec23.toml", dir); write_file_str(p, toml);
}

/* Both commands must reject the package in the C compiler, with `needle` in
 * its message, and leave TMPDIR empty. */
static void expect_abi_reject(const char *compiler, const char *dir, const char *tmp, const char *needle) {
    char bin[PATH_MAX];
    snprintf(bin, sizeof(bin), "%s/out_bin", dir);
    (void)unlink(bin);
    const char *const check[] = { compiler, "pkg", "check", "--manifest-dir", dir, nullptr };
    const char *const build[] = { compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", dir, "-o", bin, nullptr };
    const char *const *commands[] = { check, build };
    for (size_t i = 0; i < 2; ++i) {
        expect_cli_fail(dir, commands[i], "[filc_c] C-bridge compilation failed");
        expect_cli_fail(dir, commands[i], needle);
        REQUIRE(count_dir_entries(tmp) == 0);
    }
    REQUIRE(access(bin, F_OK) != 0);
}

static void expect_abi_run(const char *compiler, const char *dir, const char *tmp) {
    char bin[PATH_MAX];
    snprintf(bin, sizeof(bin), "%s/out_bin", dir);
    expect_cli_ok(dir, (const char *const[]){ compiler, "pkg", "check", "--manifest-dir", dir, nullptr });
    REQUIRE(count_dir_entries(tmp) == 0);
    expect_cli_ok(dir, (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", dir, "-o", bin, nullptr
    });
    REQUIRE(count_dir_entries(tmp) == 0);
    expect_cli_ok(dir, (const char *const[]){ bin, nullptr });
}

/* The exact header text for one package of a two-package program. */
static void test_bridge_header_text(void) {
    const char *lib =
        "struct TxtOther { int z; };\n"
        "[[sc::filc_extern]] int txt_other(struct TxtOther o);\n";
    const char *app =
        "enum TxtMode : uint8_t { TXT_A, TXT_B = 5 };\n"
        "struct TxtUnused { int u; };\n"
        "struct TxtIn { enum TxtMode mode; double w; };\n"
        "struct TxtOut { struct TxtIn in[2]; const uint8_t[_Slice] raw; };\n"
        "[[sc::filc_extern]] bool txt_fill(struct TxtOut *out, const struct TxtIn[_Slice] xs, size_t n);\n"
        "[[sc::filc_extern]] ssize_t txt_none(void);\n"
        "int main(void) { return 0; }\n";
    const char *lib_syms[] = { "txt_other" };
    const char *app_syms[] = { "txt_fill", "txt_none" };
    const ScFrontendSource fs[] = {
        { .path = "txt_lib.sc", .text = lib, .length = strlen(lib),
          .filc_extern_symbols = lib_syms, .filc_extern_symbol_count = 1 },
        { .path = "txt_app.sc", .text = app, .length = strlen(app),
          .filc_extern_symbols = app_syms, .filc_extern_symbol_count = 2 },
    };
    ScTargetInfo target = sc_target_default();
    const ScFrontendOptions fopts = { .sources = fs, .source_count = 2, .target = &target, .diagnostics = stderr };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &fopts);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_PARSED) == SC_STAGE_PARSED);
    ScDecl *parsed[16] = {};
    size_t parsed_count = fe.tu.decl_count;
    REQUIRE(parsed_count <= 16);
    memcpy(parsed, fe.tu.decls, parsed_count * sizeof(*parsed));
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    const ScFilcBridgeAbi abi = {
        .intern = &fe.intern, .sema = &fe.sema, .tu = &fe.tu,
        .tu_packages = (const uint32_t[]){ 3, 7 },
        .parsed_decls = parsed, .parsed_decl_count = parsed_count,
    };
    static const char prologue[] =
        "/* Generated by safec23: C ABI of this package's [[sc::filc_extern]] functions. */\n"
        "#ifndef SC_FILC_BRIDGE_H\n#define SC_FILC_BRIDGE_H\n\n"
        "#include <stdint.h>\n#include <stddef.h>\n#undef _FEATURES_H\n\n";
    static const char app_body[] =
        "typedef ptrdiff_t ssize_t;\n\n"
        "enum TxtMode : uint8_t {\n    TXT_A = 0,\n    TXT_B = 5,\n};\n\n"
        "struct TxtOut;\nstruct TxtIn;\n"
        "typedef struct sc_slice_c_uint8_t { const uint8_t *ptr; size_t len; } sc_slice_c_uint8_t;\n"
        "typedef struct sc_slice_c_struct_TxtIn { const struct TxtIn *ptr; size_t len; } sc_slice_c_struct_TxtIn;\n\n"
        "struct TxtIn {\n    enum TxtMode mode;\n    double w;\n};\n\n"
        "struct TxtOut {\n    struct TxtIn in[2];\n    sc_slice_c_uint8_t raw;\n};\n\n"
        "extern bool txt_fill(struct TxtOut *restrict out, sc_slice_c_struct_TxtIn xs, size_t n);\n\n"
        "extern ssize_t txt_none(void);\n\n";
    /* Package 9 has no sources, so its header is empty but valid. */
    const struct { uint32_t package; const char *body; } want[] = { { 7, app_body }, { 9, "" } };
    for (size_t i = 0; i < 2; ++i) {
        FILE *fp = tmpfile();
        REQUIRE(fp != nullptr);
        REQUIRE(sc_emit_filc_bridge_header(&abi, want[i].package, fp));
        rewind(fp);
        char got[4096] = {}, expected[4096];
        size_t n = fread(got, 1, sizeof(got) - 1, fp);
        REQUIRE(n < sizeof(got) - 1);
        fclose(fp);
        snprintf(expected, sizeof(expected), "%s%s#endif /* SC_FILC_BRIDGE_H */\n", prologue, want[i].body);
        if (strcmp(got, expected) != 0) fprintf(stderr, "--- got\n%s--- expected\n%s", got, expected);
        REQUIRE(strcmp(got, expected) == 0);
    }
    sc_frontend_destroy(&fe);
}

/* Compile-time ABI enforcement: every bridge source is compiled against its
 * own package's generated sc_filc_bridge.h, whether or not it includes it. */
static void test_group7_bridge_abi(const char *compiler, const char *work, const char *tmp) {
    char dir[PATH_MAX], p[PATH_MAX];

    /* A scalar bridge that never mentions the header keeps working, including
     * one that selects glibc features on its first line. */
    snprintf(dir, sizeof(dir), "%s/abi_scalar", work);
    write_abi_pkg(dir, "abi_scalar", "\"abi_scalar_hypot\"",
        "[[sc::filc_extern]] double abi_scalar_hypot(double x, double y);\n"
        "int main(void) { return abi_scalar_hypot(3.0, 4.0) == 5.0 ? 0 : 1; }\n",
        "#define _GNU_SOURCE\n#include <string.h>\n#include <sys/types.h>\n"
        "double abi_scalar_hypot(double x, double y) {\n"
        "    const char *end = strchrnul(\"ab\", 'z');\n"
        "    ssize_t extra = *end;\n"
        "    return x * x + y * y - 20.0 + (double)extra;\n}\n");
    expect_abi_run(compiler, dir, tmp);

    /* A bridge with no [[sc::filc_extern]] functions gets a valid empty header. */
    snprintf(dir, sizeof(dir), "%s/abi_empty", work);
    write_abi_pkg(dir, "abi_empty", "\"abi_unused\"",
        "int main(void) { return 0; }\n",
        "#ifndef SC_FILC_BRIDGE_H\n#error \"bridge header was not force-included\"\n#endif\n"
        "#include \"sc_filc_bridge.h\"\nint abi_unused(void) { return 0; }\n");
    expect_abi_run(compiler, dir, tmp);

    /* Signature and layout mismatches. None of these sources includes the header. */
    static const struct { const char *name, *sc_src, *c_src, *needle; } bad[] = {
        { "abi_int_width",
          "[[sc::filc_extern]] int32_t abi_fn(int32_t x);\nint main(void) { return abi_fn(0); }\n",
          "#include <stdint.h>\nint32_t abi_fn(int64_t x) { return (int32_t)x; }\n",
          "conflicting types for 'abi_fn'" },
        { "abi_float_width",
          "[[sc::filc_extern]] double abi_fn(double x);\nint main(void) { return abi_fn(0.0) == 0.0 ? 0 : 1; }\n",
          "double abi_fn(float x) { return x; }\n",
          "conflicting types for 'abi_fn'" },
        { "abi_return_type",
          "[[sc::filc_extern]] int64_t abi_fn(void);\nint main(void) { return abi_fn() == 0 ? 0 : 1; }\n",
          "int abi_fn(void) { return 0; }\n",
          "conflicting types for 'abi_fn'" },
        { "abi_param_count",
          "[[sc::filc_extern]] int abi_fn(int a);\nint main(void) { return abi_fn(0); }\n",
          "int abi_fn(int a, int b) { return a + b; }\n",
          "conflicting types for 'abi_fn'" },
        { "abi_struct_layout",
          "struct AbiPair { int a; int b; };\n"
          "[[sc::filc_extern]] int abi_fn(struct AbiPair p);\n"
          "int main(void) { struct AbiPair p = { .a = 0, .b = 0 }; return abi_fn(p); }\n",
          "struct AbiPair { long a; int b; };\nint abi_fn(struct AbiPair p) { return p.b; }\n",
          "redefinition of 'AbiPair'" },
        { "abi_slice_layout",
          "[[sc::filc_extern]] int abi_fn(const int[_Slice] xs);\n"
          "int main(void) { int v[1] = { 0 }; return abi_fn(v[0..1]); }\n",
          "#include <stddef.h>\ntypedef struct { size_t len; const int *ptr; } AbiSlice;\n"
          "int abi_fn(AbiSlice xs) { return xs.ptr[0]; }\n",
          "conflicting types for 'abi_fn'" },
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        snprintf(dir, sizeof(dir), "%s/%s", work, bad[i].name);
        write_abi_pkg(dir, bad[i].name, "\"abi_fn\"", bad[i].sc_src, bad[i].c_src);
        expect_abi_reject(compiler, dir, tmp, bad[i].needle);
    }

    /* The generated header never reaches .sc preprocessing. */
    snprintf(dir, sizeof(dir), "%s/abi_sc_include", work);
    write_abi_pkg(dir, "abi_sc_include", "\"abi_fn\"",
        "#include \"sc_filc_bridge.h\"\nint main(void) { return 0; }\n", "int abi_fn(void) { return 0; }\n");
    expect_cli_fail(".sc cannot include the generated bridge header", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", dir, nullptr
    }, "sc_filc_bridge.h");
    REQUIRE(count_dir_entries(tmp) == 0);

    /* Cross-package isolation: B depends on A. B's bridge can reuse A's symbol
     * and private type names for unrelated things, which only compiles if
     * neither is in B's header, and finds no other package's header on disk. */
    char iso_a[PATH_MAX], iso_b[PATH_MAX];
    snprintf(iso_a, sizeof(iso_a), "%s/abi_iso_a", work);
    snprintf(iso_b, sizeof(iso_b), "%s/abi_iso_b", work);
    snprintf(p, sizeof(p), "%s/include/iso_a", iso_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", iso_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", iso_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/include/iso_a/iso_a.h", iso_a);
    write_file_str(p,
        "#ifndef ISO_A_H\n#define ISO_A_H\n"
        "struct IsoOpaque;\n"
        "struct IsoPublic { int v; };\n"
        "int iso_a_wrap(struct IsoPublic s);\n"
        "#endif\n");
    snprintf(p, sizeof(p), "%s/src/lib.sc", iso_a);
    write_file_str(p,
        "#include \"iso_a/iso_a.h\"\n"
        "struct IsoOpaque { int secret; int layout; };\n"
        "[[sc::filc_extern]] int iso_a_fn(const struct IsoOpaque *o, struct IsoPublic s);\n"
        "int iso_a_wrap(struct IsoPublic s) {\n"
        "    struct IsoOpaque o = { .secret = 40, .layout = 1 };\n"
        "    return iso_a_fn(&o, s);\n"
        "}\n");
    snprintf(p, sizeof(p), "%s/csrc/a.c", iso_a);
    write_file_str(p,
        "#include \"sc_filc_bridge.h\"\n"
        "int iso_a_fn(const struct IsoOpaque *o, struct IsoPublic s) { return o->secret + s.v; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", iso_a);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"iso_a\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[lib]\ninclude_dir = \"include\"\nsources = [\"src/lib.sc\"]\n"
        "[filc_c]\nc_sources = [\"csrc/a.c\"]\nexported_symbols = [\"iso_a_fn\"]\n");

    write_abi_pkg(iso_b, "iso_b", "\"iso_b_fn\", \"iso_b_peek\"",
        "#include \"iso_a/iso_a.h\"\n"
        "[[sc::filc_extern]] int iso_b_fn(struct IsoPublic s);\n"
        "[[sc::filc_extern]] int iso_b_peek(const struct IsoOpaque *o);\n"
        "int main(void) {\n"
        "    struct IsoPublic s = { .v = 2 };\n"
        "    return iso_a_wrap(s) == 42 && iso_b_fn(s) == 5 ? 0 : 1;\n"
        "}\n",
        "#include \"sc_filc_bridge.h\"\n"
        "#if __has_include(\"../abi_0/sc_filc_bridge.h\") + __has_include(\"../abi_1/sc_filc_bridge.h\") != 1\n"
        "#error \"another package's bridge header is reachable\"\n"
        "#endif\n"
        "struct IsoOpaque { char mine; };\n"
        "static float iso_a_fn(float x) { return x + 3.0f; }\n"
        "int iso_b_fn(struct IsoPublic s) { return (int)iso_a_fn((float)s.v); }\n"
        "int iso_b_peek(const struct IsoOpaque *o) { return o->mine; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", iso_b);
    char *toml = read_file_all(p, nullptr);
    char with_dep[2048];
    snprintf(with_dep, sizeof(with_dep), "%s[dependencies]\niso_a = { path = \"../abi_iso_a\" }\n", toml);
    free(toml);
    write_file_str(p, with_dep);
    expect_abi_run(compiler, iso_b, tmp);

    snprintf(p, sizeof(p), "%s/csrc/bridge.c", iso_b);
    write_file_str(p,
        "#include \"sc_filc_bridge.h\"\n"
        "int iso_b_fn(struct IsoPublic s) { return s.v; }\n"
        "int iso_b_peek(const struct IsoOpaque *o) { return iso_a_fn(o, (struct IsoPublic){ .v = 1 }); }\n");
    expect_abi_reject(compiler, iso_b, tmp, "undeclared identifier 'iso_a_fn'");
    write_file_str(p,
        "#include \"sc_filc_bridge.h\"\n"
        "int iso_b_fn(struct IsoPublic s) { return s.v; }\n"
        "int iso_b_peek(const struct IsoOpaque *o) { return o->secret; }\n");
    expect_abi_reject(compiler, iso_b, tmp, "incomplete definition of type 'const struct IsoOpaque'");
}

/* Group 7: Wave 1C source-only [filc_c] C-bridge compilation, package-scoped
 * [[sc::filc_extern]] allowlisting, Fil-C runtime OOB isolation proof,
 * registry/pack/audit integration, and negative fail-closed matrix. */
static void test_group7_wave1c_filc_bridge(const char *compiler, const char *work) {
    char p[PATH_MAX], err[512];

    /* 1. Positive end-to-end [filc-c] library + filc-c binary app build, run, pack,
     *    registry-add, registry-verify --tarballs, registry-site, and pkg audit. */
    char bridge_lib[PATH_MAX], bridge_app[PATH_MAX], bridge_bin[PATH_MAX];
    snprintf(bridge_lib, sizeof(bridge_lib), "%s/w1c_bridge", work);
    snprintf(bridge_app, sizeof(bridge_app), "%s/w1c_app", work);
    snprintf(bridge_bin, sizeof(bridge_bin), "%s/w1c_app_bin", work);

    snprintf(p, sizeof(p), "%s/include/w1c_bridge", bridge_lib); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", bridge_lib); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc/include", bridge_lib); mkdir_req(p);

    snprintf(p, sizeof(p), "%s/csrc/include/bridge_priv.h", bridge_lib);
    write_file_str(p,
        "#ifndef W1C_BRIDGE_PRIV_H\n"
        "#define W1C_BRIDGE_PRIV_H\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "#define W1C_SCALE 7\n"
        "int c_bridge_compute(int x, int y);\n"
        "int c_bridge_hypot_int(int a, int b);\n"
        "#endif\n");

    snprintf(p, sizeof(p), "%s/csrc/bridge.c", bridge_lib);
    write_file_str(p,
        "#include \"sc_filc_bridge.h\"\n"
        "#include \"bridge_priv.h\"\n"
        "#include <math.h>\n"
        "int c_bridge_compute(int x, int y) {\n"
        "    return (x + y) * W1C_SCALE;\n"
        "}\n"
        "int c_bridge_hypot_int(int a, int b) {\n"
        "    double r = sqrt((double)(a * a + b * b));\n"
        "    return (int)(r + 0.5);\n"
        "}\n"
        "int32_t c_bridge_pair_slice(struct W1cPair p, sc_slice_c_int32_t xs) {\n"
        "    int32_t acc = p.a + p.b;\n"
        "    for (size_t i = 0; i < xs.len; ++i) acc += xs.ptr[i];\n"
        "    return acc;\n"
        "}\n");

    snprintf(p, sizeof(p), "%s/include/w1c_bridge/w1c_bridge.h", bridge_lib);
    write_file_str(p,
        "#ifndef W1C_BRIDGE_H\n"
        "#define W1C_BRIDGE_H\n"
        "struct W1cPair { int a; int b; };\n"
        "int w1c_safe_compute(int x, int y);\n"
        "int w1c_safe_hypot(int a, int b);\n"
        "int w1c_safe_pair_slice(struct W1cPair p, const int[_Slice] xs);\n"
        "#endif\n");

    snprintf(p, sizeof(p), "%s/src/wrapper.sc", bridge_lib);
    write_file_str(p,
        "#include \"w1c_bridge/w1c_bridge.h\"\n"
        "[[sc::filc_extern]] int c_bridge_compute(int x, int y);\n"
        "[[sc::filc_extern]] int c_bridge_hypot_int(int a, int b);\n"
        "[[sc::filc_extern]] int c_bridge_pair_slice(struct W1cPair p, const int[_Slice] xs);\n"
        "int w1c_safe_compute(int x, int y) {\n"
        "    return c_bridge_compute(x, y);\n"
        "}\n"
        "int w1c_safe_hypot(int a, int b) {\n"
        "    return c_bridge_hypot_int(a, b);\n"
        "}\n"
        "int w1c_safe_pair_slice(struct W1cPair p, const int[_Slice] xs) {\n"
        "    return c_bridge_pair_slice(p, xs);\n"
        "}\n");

    snprintf(p, sizeof(p), "%s/safec23.toml", bridge_lib);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"w1c_bridge\"\n"
        "version = \"1.0.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"filc-c\"\n"
        "[lib]\n"
        "include_dir = \"include\"\n"
        "sources = [\"src/wrapper.sc\"]\n"
        "[filc_c]\n"
        "c_sources = [\"csrc/bridge.c\"]\n"
        "c_include_dirs = [\"csrc/include\"]\n"
        "exported_symbols = [\"c_bridge_compute\", \"c_bridge_hypot_int\", \"c_bridge_pair_slice\"]\n"
        "filc_sys_libs = [\"m\"]\n");

    snprintf(p, sizeof(p), "%s/src", bridge_app); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", bridge_app);
    write_file_str(p,
        "#include \"w1c_bridge/w1c_bridge.h\"\n"
        "int main(void) {\n"
        "    int v = w1c_safe_compute(2, 4);\n"
        "    int h = w1c_safe_hypot(3, 4);\n"
        "    int vals[3] = { 10, 20, 30 };\n"
        "    struct W1cPair pr = { .a = 3, .b = 4 };\n"
        "    int ps = w1c_safe_pair_slice(pr, vals[0..3]);\n"
        "    sc_print(\"bridge=\");\n"
        "    sc_print_i64(v);\n"
        "    sc_print(\" hypot=\");\n"
        "    sc_print_i64(h);\n"
        "    sc_print(\" pair_slice=\");\n"
        "    sc_print_i64(ps);\n"
        "    sc_print(\"\\n\");\n"
        "    return (v == 42 && h == 5 && ps == 67) ? 0 : 1;\n"
        "}\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", bridge_app);
    write_file_str(p,
        "schema = 1\n"
        "[package]\n"
        "name = \"w1c_app\"\n"
        "version = \"1.0.0\"\n"
        "edition = \"2026\"\n"
        "license = \"MIT\"\n"
        "safety = \"filc-c\"\n"
        "[[bin]]\n"
        "name = \"w1c_app\"\n"
        "entry = \"src/main.sc\"\n"
        "[dependencies]\n"
        "w1c_bridge = { path = \"../w1c_bridge\" }\n");

    /* Isolate TMPDIR around bridge check/build/failure to verify zero stale temp .o dirs remain. */
    char probe_tmp[] = "/tmp/sc_pkg_wf_bridge_tmp_XXXXXX";
    REQUIRE(mkdtemp(probe_tmp) != nullptr);
    const char *prev_tmp = getenv("TMPDIR");
    char saved_tmp[PATH_MAX] = {};
    if (prev_tmp != nullptr) snprintf(saved_tmp, sizeof(saved_tmp), "%s", prev_tmp);
    REQUIRE(setenv("TMPDIR", probe_tmp, 1) == 0);

    expect_cli_ok("wave1c pkg check bridge_app", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", bridge_app, nullptr
    });
    REQUIRE(count_dir_entries(probe_tmp) == 0);
    expect_cli_ok("wave1c pkg build --backend=filcc bridge_app", (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", bridge_app, "-o", bridge_bin, nullptr
    });
    REQUIRE(count_dir_entries(probe_tmp) == 0);
    expect_cli_ok_contains("wave1c exec bridge_app", (const char *const[]){ bridge_bin, nullptr },
                           "bridge=42 hypot=5 pair_slice=67");

    /* Confirm tree_sha256 covers both [filc_c].c_sources and headers under c_include_dirs. */
    ScPkgManifest bm = {};
    char hash_orig[65] = {}, hash_mod_c[65] = {}, hash_mod_h[65] = {};
    REQUIRE(sc_pkg_manifest_load(bridge_lib, nullptr, &bm, err, sizeof(err)));
    REQUIRE(sc_pkg_compute_tree_sha256(bridge_lib, &bm, hash_orig, err, sizeof(err)));
    snprintf(p, sizeof(p), "%s/csrc/bridge.c", bridge_lib);
    char *orig_bridge_c = read_file_all(p, nullptr);
    write_file_str(p,
        "#include \"bridge_priv.h\"\n#include <math.h>\n"
        "int c_bridge_compute(int x, int y) { return (x + y) * W1C_SCALE + 0; }\n"
        "int c_bridge_hypot_int(int a, int b) { return (int)(sqrt((double)(a * a + b * b)) + 0.5); }\n");
    REQUIRE(sc_pkg_compute_tree_sha256(bridge_lib, &bm, hash_mod_c, err, sizeof(err)));
    REQUIRE(strcmp(hash_orig, hash_mod_c) != 0);
    write_file_str(p, orig_bridge_c);
    free(orig_bridge_c);

    snprintf(p, sizeof(p), "%s/csrc/include/bridge_priv.h", bridge_lib);
    char *orig_priv_h = read_file_all(p, nullptr);
    write_file_str(p,
        "#ifndef W1C_BRIDGE_PRIV_H\n#define W1C_BRIDGE_PRIV_H\n"
        "/* drift */\n#define W1C_SCALE 7\n"
        "int c_bridge_compute(int x, int y);\nint c_bridge_hypot_int(int a, int b);\n#endif\n");
    REQUIRE(sc_pkg_compute_tree_sha256(bridge_lib, &bm, hash_mod_h, err, sizeof(err)));
    REQUIRE(strcmp(hash_orig, hash_mod_h) != 0);
    write_file_str(p, orig_priv_h);
    free(orig_priv_h);
    sc_pkg_manifest_destroy(&bm);

    /* Confirm pkg check fails when a [filc_c] C bridge source has a compile error. */
    char broken_bridge[PATH_MAX];
    snprintf(broken_bridge, sizeof(broken_bridge), "%s/w1c_broken_c", work);
    snprintf(p, sizeof(p), "%s/src", broken_bridge); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", broken_bridge); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/lib.sc", broken_bridge);
    write_file_str(p, "[[sc::filc_extern]] int brk(void);\nint wrap_brk(void) { return brk(); }\n");
    snprintf(p, sizeof(p), "%s/csrc/brk.c", broken_bridge);
    write_file_str(p, "int brk(void) { return undeclared_c_ident; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", broken_bridge);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_brk\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[lib]\nsources = [\"src/lib.sc\"]\n"
        "[filc_c]\nc_sources = [\"csrc/brk.c\"]\nexported_symbols = [\"brk\"]\n");
    expect_cli_fail("broken [filc_c] C source fails at pkg check", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", broken_bridge, nullptr
    }, "SC0801");
    REQUIRE(count_dir_entries(probe_tmp) == 0);
    test_bridge_header_text();
    test_group7_bridge_abi(compiler, work, probe_tmp);
    if (prev_tmp != nullptr) REQUIRE(setenv("TMPDIR", saved_tmp, 1) == 0);
    else unsetenv("TMPDIR");
    REQUIRE(rmdir(probe_tmp) == 0);

    /* Confirm pkg pack -> registry-add -> registry-verify --tarballs -> registry-site -> pkg audit
     * cleanly handles [filc-c] packages including c_sources/headers and [filc-c] catalog badge. */
    char w1c_idx[PATH_MAX], w1c_dl[PATH_MAX], w1c_site[PATH_MAX];
    char canon_idx[PATH_MAX], canon_dl[PATH_MAX], dl_tmpl[PATH_MAX + 64];
    snprintf(w1c_idx, sizeof(w1c_idx), "%s/w1c_reg_idx", work);
    snprintf(w1c_dl, sizeof(w1c_dl), "%s/w1c_reg_dl", work);
    snprintf(w1c_site, sizeof(w1c_site), "%s/w1c_reg_site", work);
    mkdir_req(w1c_idx);
    mkdir_req(w1c_dl);
    REQUIRE(realpath(w1c_idx, canon_idx) != nullptr);
    REQUIRE(realpath(w1c_dl, canon_dl) != nullptr);
    snprintf(dl_tmpl, sizeof(dl_tmpl), "file://%s/{crate}-{version}.tar.gz", canon_dl);

    expect_cli_ok("wave1c registry-init", (const char *const[]){
        compiler, "pkg", "registry-init", "--allow-file-url", canon_idx, "--dl", dl_tmpl, nullptr
    });
    expect_cli_ok("wave1c pkg pack w1c_bridge", (const char *const[]){
        compiler, "pkg", "pack", "--manifest-dir", bridge_lib, "-o", canon_dl, nullptr
    });
    char packed_tgz[PATH_MAX];
    snprintf(packed_tgz, sizeof(packed_tgz), "%s/w1c_bridge-1.0.0.tar.gz", canon_dl);
    expect_cli_ok("wave1c registry-add w1c_bridge", (const char *const[]){
        compiler, "pkg", "registry-add", "--allow-file-url", canon_idx, packed_tgz, nullptr
    });
    expect_cli_ok("wave1c registry-verify --tarballs", (const char *const[]){
        compiler, "pkg", "registry-verify", "--allow-file-url", "--tarballs", canon_dl, canon_idx, nullptr
    });
    expect_cli_ok_contains("wave1c registry-site includes filc-c package", (const char *const[]){
        compiler, "pkg", "registry-site", "--allow-file-url", canon_idx, "-o", w1c_site, nullptr
    }, "1 package(s), 1 version(s) (0 pure, 1 filc-c)");

    snprintf(p, sizeof(p), "%s/index.html", w1c_site);
    char *w1c_index_html = read_file_all(p, nullptr);
    REQUIRE(strstr(w1c_index_html, "badge-filc") != nullptr);
    REQUIRE(strstr(w1c_index_html, "w1c_bridge") != nullptr);
    free(w1c_index_html);

    snprintf(p, sizeof(p), "%s/registry-summary.json", w1c_site);
    char *w1c_sum = read_file_all(p, nullptr);
    REQUIRE(strstr(w1c_sum, "\"filc_c_packages\": 1") != nullptr);
    free(w1c_sum);

    Result aud_r = run_cli((const char *const[]){
        compiler, "pkg", "audit", "--manifest-dir", bridge_app, nullptr
    });
    REQUIRE(aud_r.status == 0);
    REQUIRE(strstr(aud_r.out.data, "effective_safety: filc-c") != nullptr);
    REQUIRE(strstr(aud_r.out.data, "c_sources: [csrc/bridge.c]") != nullptr);
    REQUIRE(strstr(aud_r.out.data, "exported_symbols: [c_bridge_compute, c_bridge_hypot_int, c_bridge_pair_slice]") != nullptr);
    REQUIRE(strstr(aud_r.out.data, "filc_sys_libs: [m]") != nullptr);
    free_result(aud_r);

    /* 2. Fil-C runtime isolation proof: [filc-c] C bridge with deliberate OOB write/read
     *    compiles cleanly via /opt/fil/bin/filcc and deterministically traps/aborts at runtime. */
    char oob_pkg[PATH_MAX], oob_bin[PATH_MAX];
    snprintf(oob_pkg, sizeof(oob_pkg), "%s/w1c_oob", work);
    snprintf(oob_bin, sizeof(oob_bin), "%s/w1c_oob_bin", work);
    snprintf(p, sizeof(p), "%s/src", oob_pkg); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", oob_pkg); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc/oob.c", oob_pkg);
    write_file_str(p,
        "int c_trigger_oob(int idx) {\n"
        "    int buf[4] = { 1, 2, 3, 4 };\n"
        "    volatile int i = idx;\n"
        "    buf[i] = 99;\n"
        "    return buf[i];\n"
        "}\n");
    snprintf(p, sizeof(p), "%s/src/main.sc", oob_pkg);
    write_file_str(p,
        "[[sc::filc_extern]] int c_trigger_oob(int idx);\n"
        "int main(void) {\n"
        "    return c_trigger_oob(10);\n"
        "}\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", oob_pkg);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_oob\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_oob\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/oob.c\"]\nexported_symbols = [\"c_trigger_oob\"]\n");
    expect_cli_ok("wave1c OOB bridge builds via /opt/fil/bin/filcc", (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", oob_pkg, "-o", oob_bin, nullptr
    });
    Result oob_r = run_cli((const char *const[]){ oob_bin, nullptr });
    /* Fil-C deterministically aborts/traps (negative signal or non-zero status + safety panic). */
    REQUIRE(oob_r.status != 0);
    REQUIRE(oob_r.status < 0 || strstr(oob_r.err.data, "filc safety error") != nullptr ||
            strstr(oob_r.err.data, "panic") != nullptr);
    free_result(oob_r);

    /* 3. Negative fail-closed matrix. */
    /* 3a. pure package declaring/calling [[sc::filc_extern]] -> rejected (SC0226). */
    char neg_pure[PATH_MAX];
    snprintf(neg_pure, sizeof(neg_pure), "%s/w1c_neg_pure", work);
    snprintf(p, sizeof(p), "%s/src", neg_pure); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_pure);
    write_file_str(p,
        "[[sc::filc_extern]] int c_bridge_compute(int x, int y);\n"
        "int main(void) { return c_bridge_compute(1, 2); }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", neg_pure);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_pure\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"w1c_neg_pure\"\nentry = \"src/main.sc\"\n");
    expect_cli_fail("pure package [[sc::filc_extern]] rejected", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_pure, nullptr
    }, "SC0226");

    /* Direct safec23 check outside a filc-c package also rejects [[sc::filc_extern]] (SC0226). */
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_pure);
    expect_cli_fail("direct CLI [[sc::filc_extern]] rejected", (const char *const[]){
        compiler, "check", p, nullptr
    }, "SC0226");

    /* 3b. filc-c package calling extern NOT listed in [filc_c].exported_symbols -> SC0226. */
    char neg_unlist[PATH_MAX];
    snprintf(neg_unlist, sizeof(neg_unlist), "%s/w1c_neg_unlisted", work);
    snprintf(p, sizeof(p), "%s/src", neg_unlist); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", neg_unlist); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc/u.c", neg_unlist);
    write_file_str(p, "int allowed_fn(void) { return 1; }\nint secret_fn(void) { return 2; }\n");
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_unlist);
    write_file_str(p,
        "[[sc::filc_extern]] int secret_fn(void);\n"
        "int main(void) { return secret_fn(); }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", neg_unlist);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_unlisted\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_neg_unlisted\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/u.c\"]\nexported_symbols = [\"allowed_fn\"]\n");
    expect_cli_fail("unlisted [[sc::filc_extern]] rejected with SC0226", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_unlist, nullptr
    }, "SC0226");

    /* Plain extern without [[sc::filc_extern]] also fails with SC0226 even if symbol is in exported_symbols. */
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_unlist);
    write_file_str(p,
        "extern int allowed_fn(void);\n"
        "int main(void) { return allowed_fn(); }\n");
    expect_cli_fail("plain extern without [[sc::filc_extern]] rejected with SC0226", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_unlist, nullptr
    }, "SC0226");

    /* Taking raw function pointer to [[sc::filc_extern]] symbol rejected with SC0226. */
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_unlist);
    write_file_str(p,
        "[[sc::filc_extern]] int allowed_fn(void);\n"
        "int main(void) { int (*fp)(void) = allowed_fn; return fp(); }\n");
    expect_cli_fail("function pointer to [[sc::filc_extern]] rejected with SC0226", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_unlist, nullptr
    }, "SC0226");

    /* Cross-package direct call/declaration of another filc-c package's bridge symbol rejected. */
    char neg_cross[PATH_MAX];
    snprintf(neg_cross, sizeof(neg_cross), "%s/w1c_neg_cross", work);
    snprintf(p, sizeof(p), "%s/src", neg_cross); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_cross);
    write_file_str(p,
        "[[sc::filc_extern]] int c_bridge_compute(int x, int y);\n"
        "int main(void) { return c_bridge_compute(1, 2); }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", neg_cross);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_cross\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_neg_cross\"\nentry = \"src/main.sc\"\n"
        "[dependencies]\nw1c_bridge = { path = \"../w1c_bridge\" }\n");
    expect_cli_fail("cross-package [[sc::filc_extern]] redeclaration rejected with SC0226", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_cross, nullptr
    }, "SC0226");

    /* Even without redeclaring it, another package cannot invoke w1c_bridge's [[sc::filc_extern]] directly. */
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_cross);
    write_file_str(p,
        "#include \"w1c_bridge/w1c_bridge.h\"\n"
        "int main(void) { return c_bridge_compute(1, 2); }\n");
    expect_cli_fail("cross-package undeclared bridge call rejected", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_cross, nullptr
    }, "SC0212");

    /* 3c. filc-c package .sc file trying to #include "bridge_priv.h" from c_include_dirs -> rejected. */
    char neg_inc[PATH_MAX];
    snprintf(neg_inc, sizeof(neg_inc), "%s/w1c_neg_inc", work);
    snprintf(p, sizeof(p), "%s/src", neg_inc); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc/include", neg_inc); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc/include/bridge_priv.h", neg_inc);
    write_file_str(p, "#define SECRET 1\n");
    snprintf(p, sizeof(p), "%s/csrc/b.c", neg_inc);
    write_file_str(p, "#include \"bridge_priv.h\"\nint b_fn(void) { return SECRET; }\n");
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_inc);
    write_file_str(p, "#include \"bridge_priv.h\"\nint main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", neg_inc);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_inc\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_neg_inc\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/b.c\"]\nc_include_dirs = [\"csrc/include\"]\nexported_symbols = [\"b_fn\"]\n");
    expect_cli_fail(".sc cannot #include private c_include_dirs header", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_inc, nullptr
    }, "bridge_priv.h");

    /* 3d. Non-allowlisted filc_sys_libs ("foo" and "-Wl,--evil") -> rejected. */
    char neg_lib[PATH_MAX];
    snprintf(neg_lib, sizeof(neg_lib), "%s/w1c_neg_syslib", work);
    snprintf(p, sizeof(p), "%s/src", neg_lib); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", neg_lib); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_lib); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/csrc/s.c", neg_lib); write_file_str(p, "int s_fn(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", neg_lib);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_lib\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_neg_lib\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/s.c\"]\nfilc_sys_libs = [\"foo\"]\n");
    ScPkgManifest bad_m = {};
    REQUIRE(!sc_pkg_manifest_load(neg_lib, nullptr, &bad_m, err, sizeof(err)));
    REQUIRE(strstr(err, "filc_sys_libs") != nullptr);

    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_lib\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_neg_lib\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/s.c\"]\nfilc_sys_libs = [\"-Wl,--evil\"]\n");
    REQUIRE(!sc_pkg_manifest_load(neg_lib, nullptr, &bad_m, err, sizeof(err)));
    REQUIRE(strstr(err, "filc_sys_libs") != nullptr);

    /* 3e. filc-c package built with --backend=native -> SC0906. */
    expect_cli_fail("w1c_app rejects --backend=native with SC0906", (const char *const[]){
        compiler, "pkg", "build", "--backend=native", "--manifest-dir", bridge_app, "-o", bridge_bin, nullptr
    }, "SC0906");

    /* 3f. pure app depending transitively on w1c_bridge -> rejected with exact chain. */
    char pure_mid[PATH_MAX], pure_top[PATH_MAX];
    snprintf(pure_mid, sizeof(pure_mid), "%s/w1c_pure_mid", work);
    snprintf(pure_top, sizeof(pure_top), "%s/w1c_pure_top", work);
    snprintf(p, sizeof(p), "%s/src", pure_mid); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src", pure_top); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/mid.sc", pure_mid); write_file_str(p, "int w1c_mid(void) { return 1; }\n");
    snprintf(p, sizeof(p), "%s/src/main.sc", pure_top); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", pure_mid);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_pure_mid\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[lib]\nsources = [\"src/mid.sc\"]\n[dependencies]\nw1c_bridge = { path = \"../w1c_bridge\" }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", pure_top);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_pure_top\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
        "[[bin]]\nname = \"w1c_pure_top\"\nentry = \"src/main.sc\"\n[dependencies]\nw1c_pure_mid = { path = \"../w1c_pure_mid\" }\n");
    expect_cli_fail("pure -> w1c_pure_mid -> w1c_bridge rejected with exact chain", (const char *const[]){
        compiler, "pkg", "verify", "--manifest-dir", pure_top, nullptr
    }, "w1c_pure_top (pure) -> w1c_pure_mid (pure) -> w1c_bridge (filc-c)");

    /* 3g. [[sc::filc_extern]] variadic prototype -> SC0205. */
    char neg_var[PATH_MAX];
    snprintf(neg_var, sizeof(neg_var), "%s/w1c_neg_variadic", work);
    snprintf(p, sizeof(p), "%s/src", neg_var); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", neg_var); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc/v.c", neg_var); write_file_str(p, "int var_fn(int a, ...) { return a; }\n");
    snprintf(p, sizeof(p), "%s/src/main.sc", neg_var);
    write_file_str(p,
        "[[sc::filc_extern]] int var_fn(int a, ...);\n"
        "int main(void) { return var_fn(1, 2); }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", neg_var);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_neg_var\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_neg_var\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nc_sources = [\"csrc/v.c\"]\nexported_symbols = [\"var_fn\"]\n");
    expect_cli_fail("variadic [[sc::filc_extern]] rejected with SC0205", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", neg_var, nullptr
    }, "SC0205");

    /* 3h. Verify Backend B (LIR) fails closed with SC0802 if a [[sc::filc_extern]] TU reaches native lowering. */
    const char *lir_src =
        "[[sc::filc_extern]] int c_only(int x);\n"
        "int main(void) { return c_only(7); }\n";
    const char *allow_syms[] = { "c_only" };
    ScTargetInfo target = sc_target_default();
    ScFrontendSource fs = {
        .path = "w1c_lir_probe.sc",
        .text = lir_src,
        .length = strlen(lir_src),
        .filc_extern_symbols = allow_syms,
        .filc_extern_symbol_count = 1,
    };
    FILE *diag_fp = tmpfile();
    REQUIRE(diag_fp != nullptr);
    ScFrontendOptions fopts = {
        .sources = &fs,
        .source_count = 1,
        .target = &target,
        .diagnostics = diag_fp,
    };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &fopts);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    ScNativeOptions nopts = {};
    ScNativeImage img = {};
    char lerr[256] = {};
    REQUIRE(sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                              &nopts, &img, lerr, sizeof(lerr)) == SC_NATIVE_LOWERING_FAILED);
    sc_native_image_destroy(&img);
    sc_frontend_destroy(&fe);
    fflush(diag_fp);
    rewind(diag_fp);
    char diag_buf[1024] = {};
    size_t dn = fread(diag_buf, 1, sizeof(diag_buf) - 1, diag_fp);
    diag_buf[dn] = '\0';
    fclose(diag_fp);
    REQUIRE(strstr(diag_buf, "SC0802") != nullptr);

    /* 3i. Confirm SC0008 (--link-obj) and SC0241 (__unsafe) remain permanently closed. */
    snprintf(p, sizeof(p), "%s/w1c_unsafe.sc", work);
    write_file_str(p, "int main(void) { __unsafe { return 0; } }\n");
    expect_cli_fail("__unsafe remains permanently closed (SC0241)", (const char *const[]){
        compiler, "check", p, nullptr
    }, "SC0241");
    expect_cli_fail("--link-obj remains permanently closed (SC0008)", (const char *const[]){
        compiler, "build", "--link-obj", "foo.o", p, nullptr
    }, "SC0008");

    /* 3j. Two distinct filc-c packages declaring the same symbol in [filc_c].exported_symbols
     *     are rejected cleanly before compilation or linking. */
    char dup_a[PATH_MAX], dup_b[PATH_MAX], dup_app[PATH_MAX];
    snprintf(dup_a, sizeof(dup_a), "%s/w1c_dup_a", work);
    snprintf(dup_b, sizeof(dup_b), "%s/w1c_dup_b", work);
    snprintf(dup_app, sizeof(dup_app), "%s/w1c_dup_app", work);
    snprintf(p, sizeof(p), "%s/src", dup_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", dup_a); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/lib.sc", dup_a);
    write_file_str(p, "[[sc::filc_extern]] int shared_bridge_sym(void);\nint dup_a_wrap(void) { return shared_bridge_sym(); }\n");
    snprintf(p, sizeof(p), "%s/csrc/a.c", dup_a);
    write_file_str(p, "int shared_bridge_sym(void) { return 1; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", dup_a);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_dup_a\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[lib]\nsources = [\"src/lib.sc\"]\n"
        "[filc_c]\nc_sources = [\"csrc/a.c\"]\nexported_symbols = [\"shared_bridge_sym\"]\n");

    snprintf(p, sizeof(p), "%s/src", dup_b); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", dup_b); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/lib.sc", dup_b);
    write_file_str(p, "[[sc::filc_extern]] int shared_bridge_sym(void);\nint dup_b_wrap(void) { return shared_bridge_sym(); }\n");
    snprintf(p, sizeof(p), "%s/csrc/b.c", dup_b);
    write_file_str(p, "int shared_bridge_sym(void) { return 2; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", dup_b);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_dup_b\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[lib]\nsources = [\"src/lib.sc\"]\n"
        "[filc_c]\nc_sources = [\"csrc/b.c\"]\nexported_symbols = [\"shared_bridge_sym\"]\n");

    snprintf(p, sizeof(p), "%s/src", dup_app); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", dup_app);
    write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", dup_app);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"w1c_dup_app\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"w1c_dup_app\"\nentry = \"src/main.sc\"\n"
        "[dependencies]\nw1c_dup_a = { path = \"../w1c_dup_a\" }\nw1c_dup_b = { path = \"../w1c_dup_b\" }\n");

    expect_cli_fail("duplicate [filc_c].exported_symbols across packages rejected at pkg check", (const char *const[]){
        compiler, "pkg", "check", "--manifest-dir", dup_app, nullptr
    }, "duplicate [filc_c].exported_symbols");
    expect_cli_fail("duplicate [filc_c].exported_symbols across packages rejected before linking", (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", dup_app, "-o", bridge_bin, nullptr
    }, "duplicate [filc_c].exported_symbols");
}

/* Offline unit check for built-in Bulkheads default registry & strict precedence:
 * [registries].<name> in safec23.toml -> SAFEC23_REGISTRY_URL (for "default") -> SC_PKG_DEFAULT_REGISTRY_URL. */
static void test_default_registry_precedence(void) {
    char base[PATH_MAX] = {};
    char src[PATH_MAX + 16] = {};
    char err[256] = {};
    ScPkgManifest empty = {};

    unsetenv("SAFEC23_REGISTRY_URL");
    REQUIRE(strcmp(SC_PKG_DEFAULT_REGISTRY_URL, "https://slighting4275.github.io/bulkheads") == 0);

    /* 1. Unset env & empty manifest -> built-in Bulkheads default. */
    REQUIRE(sc_pkg_manifest_resolve_registry(&empty, nullptr, false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));
    REQUIRE(strcmp(base, "https://slighting4275.github.io/bulkheads") == 0);
    REQUIRE(strcmp(src, "sparse+https://slighting4275.github.io/bulkheads") == 0);

    REQUIRE(sc_pkg_manifest_resolve_registry(&empty, "default", false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));
    REQUIRE(strcmp(base, "https://slighting4275.github.io/bulkheads") == 0);

    /* Unconfigured non-default registry must still fail closed. */
    REQUIRE(!sc_pkg_manifest_resolve_registry(&empty, "mirror", false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));

    /* 2. SAFEC23_REGISTRY_URL overrides built-in default (for "default" only). */
    REQUIRE(setenv("SAFEC23_REGISTRY_URL", "https://slighting4275.gitlab.io/bulkheads/", 1) == 0);
    REQUIRE(sc_pkg_manifest_resolve_registry(&empty, nullptr, false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));
    REQUIRE(strcmp(base, "https://slighting4275.gitlab.io/bulkheads") == 0);
    REQUIRE(strcmp(src, "sparse+https://slighting4275.gitlab.io/bulkheads") == 0);
    REQUIRE(!sc_pkg_manifest_resolve_registry(&empty, "mirror", false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));

    /* 3. Explicit [registries].default in safec23.toml overrides SAFEC23_REGISTRY_URL and built-in default. */
    ScPkgRegistry regs[2] = {
        { .name = (char *)"default", .index_url = (char *)"sparse+https://toml.example.org/bulkheads/" },
        { .name = (char *)"mirror",  .index_url = (char *)"https://mirror.example.org/bulkheads" },
    };
    ScPkgManifest with_regs = { .registries = regs, .registry_count = 2 };
    REQUIRE(sc_pkg_manifest_resolve_registry(&with_regs, nullptr, false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));
    REQUIRE(strcmp(base, "https://toml.example.org/bulkheads") == 0);
    REQUIRE(strcmp(src, "sparse+https://toml.example.org/bulkheads") == 0);

    REQUIRE(sc_pkg_manifest_resolve_registry(&with_regs, "mirror", false, base, sizeof(base), src, sizeof(src), err, sizeof(err)));
    REQUIRE(strcmp(base, "https://mirror.example.org/bulkheads") == 0);
    REQUIRE(strcmp(src, "sparse+https://mirror.example.org/bulkheads") == 0);

    unsetenv("SAFEC23_REGISTRY_URL");
}

static char g_cleanup_work[PATH_MAX];
static char g_cleanup_cache[PATH_MAX];

static void cleanup_temp_dirs(void) {
    if (g_cleanup_work[0] != '\0') {
        sc_pkg_rm_rf(g_cleanup_work);
        g_cleanup_work[0] = '\0';
    }
    if (g_cleanup_cache[0] != '\0') {
        sc_pkg_rm_rf(g_cleanup_cache);
        g_cleanup_cache[0] = '\0';
    }
}

int main(int argc, char **argv) {
    const char *compiler = argc > 1 ? argv[1] : "./build/safec23";

    atexit(cleanup_temp_dirs);
    unsetenv("SAFEC23_REGISTRY_URL");

    char cache_dir[] = "/tmp/sc_pkg_wf_cache_XXXXXX";
    REQUIRE(mkdtemp(cache_dir) != nullptr);
    snprintf(g_cleanup_cache, sizeof(g_cleanup_cache), "%s", cache_dir);
    REQUIRE(setenv("SAFEC23_CACHE_DIR", cache_dir, 1) == 0);

    char work[] = "build/pkg-wf.XXXXXX";
    REQUIRE(mkdtemp(work) != nullptr);
    snprintf(g_cleanup_work, sizeof(g_cleanup_work), "%s", work);

    test_default_registry_precedence();
    test_group1_init_and_multi_pkg(compiler, work);
    test_group2_tar_cache_and_lockfile(compiler, work, cache_dir);
    test_group3_negative_matrix(compiler, work);
    test_group4_malicious_tars(work, cache_dir);
    test_group5_phase2_sparse_registry(compiler, work, cache_dir);
    test_group6_phase3_registry_and_site(compiler, work);
    test_group7_wave1c_filc_bridge(compiler, work);

    cleanup_temp_dirs();
    struct stat st;
    REQUIRE(lstat(cache_dir, &st) != 0);
    REQUIRE(lstat(work, &st) != 0);
    printf("PASS [pkg_wf_test] manifest/TOML, graph/safety-tiers, content-addressed cache/tar validator, lockfile & multi-pkg build (filcc+native)\n");
    return 0;
}
