#define _POSIX_C_SOURCE 200809L

#include "native_harness.h"

#include "backend/sha256.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

ScProcResult proc_result(Result r) {
    return (ScProcResult){ .exit_code = r.status, .stdout_buf = r.out.data, .stderr_buf = r.err.data };
}

void sc_proc_free(ScProcResult *r) {
    free(r->stdout_buf);
    free(r->stderr_buf);
    r->stdout_buf = nullptr;
    r->stderr_buf = nullptr;
}

bool has_tool(const char *tool) {
    static struct { char name[64]; bool present; } cache[16];
    static size_t cached;
    for (size_t i = 0; i < cached; ++i) {
        if (strcmp(cache[i].name, tool) == 0) return cache[i].present;
    }
    const char *argv[] = { "which", tool, nullptr };
    Result r = run_command(argv);
    bool present = r.status == 0;
    free_result(r);
    if (cached < sizeof cache / sizeof cache[0] && strlen(tool) < sizeof cache[0].name) {
        snprintf(cache[cached].name, sizeof cache[cached].name, "%s", tool);
        cache[cached++].present = present;
    }
    return present;
}

bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

bool host_has_avx2(void) {
    FILE *cpuinfo = fopen("/proc/cpuinfo", "r");
    if (cpuinfo == nullptr) return false;
    char *line = nullptr;
    size_t capacity = 0;
    bool seen = false, available = true;
    while (getline(&line, &capacity, cpuinfo) >= 0) {
        if (strncmp(line, "flags", 5) != 0) continue;
        seen = true;
        available &= strstr(line, " avx2 ") != nullptr;
    }
    free(line);
    fclose(cpuinfo);
    return seen && available;
}

void write_text_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        exit(1);
    }
    fputs(text, fp);
    fclose(fp);
}

void bp(Buf *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    if (n < 0) abort();
    if (b->len + (size_t)n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 8192;
        while (nc < b->len + (size_t)n + 1) nc *= 2;
        char *np = realloc(b->p, nc);
        if (np == nullptr) abort();
        b->p = np;
        b->cap = nc;
    }
    vsnprintf(b->p + b->len, b->cap - b->len, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
}

void write_buf(const char *path, const Buf *b) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        exit(1);
    }
    fwrite(b->p, 1, b->len, fp);
    fclose(fp);
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static const char *const MISSING_CODE_SLOTS = "CodeDirectory slots do not cover the signed code range";

static const char *macho_code_directory_error(const uint8_t *data, uint32_t code_size,
                                             const uint8_t *cd, uint32_t cd_capacity,
                                             uint32_t page_size, uint32_t *pages_out) {
    if (cd_capacity < 40) return "truncated CS_CodeDirectory";
    uint32_t cd_size = rd_be32(cd + 4);
    uint32_t hash_off = rd_be32(cd + 16);
    uint32_t slots = rd_be32(cd + 28);
    if (rd_be32(cd) != 0xFADE0C02U || (rd_be32(cd + 12) & 0x20002U) != 0x20002U ||
        cd_size < 40 || cd_size > cd_capacity || cd[36] != 32 || cd[37] != 2 ||
        cd[39] >= 32 || (1U << cd[39]) != page_size || rd_be32(cd + 32) != code_size) {
        return "invalid CS_CodeDirectory metadata";
    }
    uint32_t required_slots = code_size / page_size + (code_size % page_size != 0);
    if (slots != required_slots) return MISSING_CODE_SLOTS;
    if (hash_off < 40 || hash_off > cd_size || slots > (cd_size - hash_off) / 32) {
        return "truncated CodeDirectory hash table";
    }
    for (uint32_t slot = 0; slot < slots; ++slot) {
        size_t p_start = (size_t)slot * page_size;
        size_t left = code_size - p_start;
        size_t chunk = left < page_size ? left : page_size;
        uint8_t h[32] = {};
        sc_sha256(data + p_start, chunk, h);
        if (memcmp(h, cd + hash_off + (size_t)slot * 32, 32) != 0) return "SHA-256 page hash mismatch";
    }
    *pages_out = slots;
    return nullptr;
}

const char *macho_signature_error(const char *path, uint32_t page_size, uint32_t *pages_out) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) return "cannot open";
    fseek(fp, 0, SEEK_END);
    long sz_l = ftell(fp);
    rewind(fp);
    if (sz_l < 64) { fclose(fp); return "file too small"; }
    size_t sz = (size_t)sz_l;
    uint8_t *data = malloc(sz);
    if (data == nullptr) abort();
    bool read_ok = fread(data, 1, sz, fp) == sz;
    fclose(fp);
    const char *err = "short read";
    if (!read_ok) goto done;

    uint32_t ncmds = rd_le32(data + 16);
    uint32_t command_size = rd_le32(data + 20);
    err = "bad Mach-O header, load commands, or missing MH_PIE";
    if (rd_le32(data) != 0xFEEDFACFU || (rd_le32(data + 24) & 0x00200000U) == 0 ||
        command_size > sz - 32) goto done;

    uint32_t sig_off = 0, sig_sz = 0;
    size_t off = 32;
    size_t commands_end = off + command_size;
    for (uint32_t i = 0; i < ncmds; ++i) {
        if (commands_end - off < 8) goto done;
        uint32_t cmd = rd_le32(data + off);
        uint32_t cmdsize = rd_le32(data + off + 4);
        if (cmdsize < 8 || cmdsize > commands_end - off) goto done;
        if (cmd == 0x1DU) {
            if (cmdsize < 16 || sig_off != 0) goto done;
            sig_off = rd_le32(data + off + 8);
            sig_sz = rd_le32(data + off + 12);
        }
        off += cmdsize;
    }
    if (off != commands_end) goto done;

    err = "missing or out-of-range LC_CODE_SIGNATURE";
    if (sig_off < commands_end || sig_off > sz || sig_sz < 20 || sig_sz > sz - sig_off) goto done;
    const uint8_t *signature = data + sig_off;
    err = "invalid CS_SuperBlob";
    if (rd_be32(signature) != 0xFADE0CC0U || rd_be32(signature + 4) != sig_sz ||
        rd_be32(signature + 8) != 1 || rd_be32(signature + 12) != 0) goto done;
    uint32_t cd_off = rd_be32(signature + 16);
    if (cd_off < 20 || cd_off > sig_sz - 20) goto done;

    uint8_t *cd = data + sig_off + cd_off;
    err = macho_code_directory_error(data, sig_off, cd, sig_sz - cd_off, page_size, pages_out);
    if (err == nullptr) {
        /* Regression: removing the slots must fail even when all other
         * metadata is valid. Only the in-memory test copy is changed. */
        memset(cd + 28, 0, 4);
        uint32_t ignored = 0;
        if (macho_code_directory_error(data, sig_off, cd, sig_sz - cd_off, page_size, &ignored) !=
            MISSING_CODE_SLOTS) {
            err = "signature validator accepted missing hash slots";
        }
    }
done:
    free(data);
    return err;
}

static bool nh_step(const char *name, const char *backend, const char *what, const char *const argv[], int expected,
                    bool show_stderr) {
    Result r = run_command(argv);
    bool ok = r.status == expected;
    if (!ok) {
        fprintf(stderr, "FAIL %s %s %s: expected %d, got %d\n", name, backend, what, expected, r.status);
        if (show_stderr) fprintf(stderr, "%s\n", r.err.data);
    }
    free_result(r);
    return ok;
}

bool nh_triple(const char *compiler, const char *name, const char *src, const char *out_stem,
               const char *const args[], int expected) {
    static const struct { const char *suffix, *target; } NATIVE[] = {
        { "x64", "--target=x86_64-linux-gnu" },
        { "a64", "--target=aarch64-linux-gnu" },
    };
    size_t argc = 0;
    while (args != nullptr && args[argc] != nullptr) ++argc;
    char out[512];
    const char *run[16];
    if (argc > 12) {
        fprintf(stderr, "FAIL %s: too many arguments\n", name);
        return false;
    }
    for (size_t t = 0; t < 3; ++t) {
        const char *backend = t < 2 ? NATIVE[t].suffix : "filc";
        snprintf(out, sizeof out, "%s_%s", out_stem, backend);
        if (t < 2) {
            const char *build[] = { compiler, "build", "--backend=native", NATIVE[t].target, "--static-syscall",
                                    "-o", out, src, nullptr };
            if (!nh_step(name, backend, "build", build, 0, true)) return false;
        } else {
            const char *build[] = { compiler, "verify-filc", "-o", out, src, nullptr };
            if (!nh_step(name, backend, "build", build, 0, true)) return false;
        }
        size_t n = 0;
        if (t == 1) {
            if (!has_tool("qemu-aarch64")) continue;
            run[n++] = "qemu-aarch64";
        }
        run[n++] = out;
        for (size_t i = 0; i < argc; ++i) run[n++] = args[i];
        run[n] = nullptr;
        if (!nh_step(name, backend, "run", run, expected, false)) return false;
    }
    return true;
}

static bool retained_object(const char *label, const char *path) {
    FILE *in = fopen(path, "rb");
    bool present = in != nullptr && fgetc(in) != EOF;
    if (in != nullptr) fclose(in);
    if (present) printf("Retained rejection subject %s %s\n", label, path);
    else fprintf(stderr, "UNSUPPORTED retained input %s\n", path);
    return present;
}

/* Refuses to link object, then builds without it. command is "build" or "verify-filc". */
static bool build_without(const NhMatrix *m, const char *label, const char *compiler, const char *command,
                          const char *triple, const char *object, const char *out, const char *source) {
    char link[256];
    snprintf(link, sizeof link, "--link-obj=%s", object);
    const char *argv[9] = { compiler, command };
    size_t n = 2;
    if (triple != nullptr) {
        argv[n++] = "--backend=native";
        argv[n++] = triple;
    }
    argv[n++] = "-o";
    argv[n++] = out;
    argv[n++] = source;
    Result checked = run_command(argv);
    argv[n] = link;
    Result foreign = run_command(argv);
    bool refused = foreign.status == 2 && strstr(foreign.err.data, "error[SC0008]") != nullptr;
    if (!refused) {
        fprintf(stderr, "FAIL [%s] %s: expected unchecked object rejection: %s\n", m->tag, label, foreign.err.data);
    } else if (checked.status != 0) {
        fprintf(stderr, "FAIL [%s] %s:\n%s%s\n", m->tag, label, checked.out.data, checked.err.data);
    }
    bool ok = refused && checked.status == 0;
    free_result(checked);
    free_result(foreign);
    return ok;
}

int nh_checked_matrix(const char *compiler, const NhMatrix *m) {
    static const struct {
        const char *label, *object, *triple, *suffix, *runner;
    } rows[] = {
        { "x86_64-linux-gnu (Clang object)", "c_x64.o", "--target=x86_64-linux-gnu", "x64", nullptr },
        { "x86_64-linux-gnu (GCC object)", "c_x64_gcc.o", "--target=x86_64-linux-gnu", "x64_gcc", nullptr },
        { "aarch64-linux-gnu (Clang object, qemu-aarch64)", "c_a64.o", "--target=aarch64-linux-gnu", "a64", "qemu-aarch64" },
        { "x86_64-windows-msvc (Clang object, wine)", "c_win.obj", "--target=x86_64-windows-msvc", "win.exe", "wine" },
        { "verify-filc", nullptr, nullptr, "filc", nullptr },
    };
    int failures = 0;
    char source[256], object[256], out[256];
    snprintf(source, sizeof source, "%s/%s_cases.sc", m->dir, m->name);
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        const char *label = rows[i].label, *runner = rows[i].runner;
        snprintf(out, sizeof out, "%s/%s_%s", m->dir, m->name, rows[i].suffix);
        /* verify-filc compiles the C side itself, so its foreign object is the C source. */
        if (rows[i].object != nullptr) snprintf(object, sizeof object, "%s/%s", m->dir, rows[i].object);
        else snprintf(object, sizeof object, "%s/%s_cases.c", m->dir, m->name);
        if ((rows[i].object != nullptr && !retained_object(label, object)) ||
            !build_without(m, label, compiler, rows[i].object != nullptr ? "build" : "verify-filc", rows[i].triple,
                           object, out, source)) {
            ++failures;
            continue;
        }
        if (runner != nullptr && !has_tool(runner)) {
            printf("SKIP [%s] %s not found (%s build verified only)\n", m->tag, runner, rows[i].triple);
            continue;
        }
        const char *argv[8] = {};
        size_t n = 0;
        if (runner != nullptr && strcmp(runner, "wine") == 0) {
            argv[n++] = "env";
            argv[n++] = "WINEDEBUG=-all";
            if (has_tool("firejail") && file_exists("/usr/bin/wine")) {
                argv[n++] = "firejail";
                argv[n++] = "--quiet";
                argv[n++] = "--deterministic-exit-code";
                runner = "/usr/bin/wine";
            }
        }
        if (runner != nullptr) argv[n++] = runner;
        argv[n] = out;
        Result r = run_command(argv);
        m->report(label, r.status);
        if (r.err.size != 0) fprintf(stderr, "%s\n", r.err.data);
        free_result(r);
    }
    return failures;
}
