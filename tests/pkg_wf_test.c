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
 *          `http://` URL, `[filc_c]` in pure package, `..` / absolute / symlink
 *          path escapes, dependency cycles, transitive `pure -> mid -> filc-c`
 *          chain rejection, `filc-c` + `--backend=native` rejection, and
 *          `[filc_c]` Wave 1C diagnostic).
 * Group 4: Pre-extraction tar safety gate rejecting absolute paths, `..`
 *          traversal, symlinks, hardlinks, FIFOs, and setuid/setgid modes.
 */

#include "pkg/cache.h"
#include "pkg/fetch.h"
#include "pkg/graph.h"
#include "pkg/lockfile.h"
#include "pkg/manifest.h"
#include "pkg/toml.h"
#include "test_process.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void write_file_str(const char *path, const char *text) {
    FILE *fp = fopen(path, "wb");
    REQUIRE(fp != nullptr);
    size_t len = strlen(text);
    REQUIRE(fwrite(text, 1, len, fp) == len);
    REQUIRE(fclose(fp) == 0);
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

    /* 10. filc-c package with [filc_c] C sources passes verify and reports Wave 1C on build (SC0907). */
    char fc_bridge[PATH_MAX];
    snprintf(fc_bridge, sizeof(fc_bridge), "%s/fc_bridge", work);
    snprintf(p, sizeof(p), "%s/src", fc_bridge); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/csrc", fc_bridge); mkdir_req(p);
    snprintf(p, sizeof(p), "%s/src/main.sc", fc_bridge); write_file_str(p, "int main(void) { return 0; }\n");
    snprintf(p, sizeof(p), "%s/csrc/shim.c", fc_bridge); write_file_str(p, "int shim(void) { return 1; }\n");
    snprintf(p, sizeof(p), "%s/safec23.toml", fc_bridge);
    write_file_str(p,
        "schema = 1\n[package]\nname = \"fc_bridge\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"filc-c\"\n"
        "[[bin]]\nname = \"fc_bridge\"\nentry = \"src/main.sc\"\n"
        "[filc_c]\nsources = [\"csrc/shim.c\"]\n");
    expect_cli_ok("filc-c with [filc_c] passes pkg verify", (const char *const[]){
        compiler, "pkg", "verify", "--manifest-dir", fc_bridge, nullptr
    });
    expect_cli_fail("filc-c with [filc_c] reports Wave 1C on build", (const char *const[]){
        compiler, "pkg", "build", "--backend=filcc", "--manifest-dir", fc_bridge, "-o", fc_out, nullptr
    }, "Wave 1C");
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

    char cache_dir[] = "/tmp/sc_pkg_wf_cache_XXXXXX";
    REQUIRE(mkdtemp(cache_dir) != nullptr);
    snprintf(g_cleanup_cache, sizeof(g_cleanup_cache), "%s", cache_dir);
    REQUIRE(setenv("SAFEC23_CACHE_DIR", cache_dir, 1) == 0);

    char work[] = "build/pkg-wf.XXXXXX";
    REQUIRE(mkdtemp(work) != nullptr);
    snprintf(g_cleanup_work, sizeof(g_cleanup_work), "%s", work);

    test_group1_init_and_multi_pkg(compiler, work);
    test_group2_tar_cache_and_lockfile(compiler, work, cache_dir);
    test_group3_negative_matrix(compiler, work);
    test_group4_malicious_tars(work, cache_dir);

    cleanup_temp_dirs();
    struct stat st;
    REQUIRE(lstat(cache_dir, &st) != 0);
    REQUIRE(lstat(work, &st) != 0);
    printf("PASS [pkg_wf_test] manifest/TOML, graph/safety-tiers, content-addressed cache/tar validator, lockfile & multi-pkg build (filcc+native)\n");
    return 0;
}
