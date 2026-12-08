/*
 * Compiler fuzz harness, built and run under Fil-C: any out-of-bounds access,
 * use-after-free or other memory error in the compiler is a Fil-C panic.
 *
 * Every input runs the front end and the checkers. An input the checkers
 * accept, as the driver would, also runs every back end in memory: the C23
 * emitter (to /dev/null), and LIR lowering, optimization, register
 * allocation, encoding and call resolution for x86_64-linux-gnu,
 * aarch64-linux-gnu and x86_64-windows-msvc (M5d).
 *
 * Seeds are the built-in snippets, every .sc file in tests/pass and the M5d
 * stress suite joined into one program. Mutations: truncation, byte flips,
 * splices from another seed, range duplication and range deletion.
 *
 * Environment: SC_FUZZ_ITERS (default 2000), SC_FUZZ_SEED (default fixed),
 * SC_FUZZ_CAPTURE (existing directory for the seed corpus, failing inputs,
 * and target/first-failure manifest). Replay with make fuzz-replay.
 */
#define _POSIX_C_SOURCE 200809L

#include "backend/enc.h"
#include "backend/lir.h"
#include "check/check.h"
#include "codegen/emit_c23.h"
#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "common/target.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"
#include "mir/lower.h"
#include "sema/typeck.h"

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t g_rng = 0x9e3779b97f4a7c15ULL;

static uint64_t xorshift64(void) {
    uint64_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    g_rng = x;
    return x;
}

static uint64_t rnd(uint64_t n) {
    return n == 0 ? 0 : xorshift64() % n;
}

static const char *const BUILTIN_SEEDS[] = {
    "int main(void) { int x = 1; int *p = &x; *p = 2; return x; }",
    "int main(void) { int a[4] = {1,2,3,4}; const int[_Slice] s = a[0..3]; return s[1]; }",
    "int main(void) { arena A { int *p = arena_alloc(A, int); *p = 5; } return 0; }",
    "enum K : uint8_t { A = 0, B = 1 }; [[sc::tagged_by(t)]] struct V { enum K t; union { [[sc::when(A)]] int i; [[sc::when(B)]] float f; }; }; int main(void) { struct V v = {.t=A,.i=1}; switch(v.t){case A: return v.i; default: return 0;} }",
    "int main(void) { auto x = 10; static_assert(sizeof(int) == 4, \"ok\"); return x; }",
    "int main(void) { int *_Owned _Nullable p = nullptr; if (p != nullptr) { return *p; } return 0; }",
    "int main(void) { _BitInt(128) b = 1; typeof_unqual(b) c = b + 2; int r = 0; ckd_add(&r, 1, 2); goto end; end: return r; }",
    "#include <stdint.h>\nstruct P { uint64_t a; double b; int16_t c[3]; };\nint main(void) { struct P p = {}; p = (struct P){ .a = 1, .b = 2.0, .c = { 1, 2, 3 } }; uint8_t x[8] = {}; uint8_t y[8] = {}; return sc_memcmp(x, y, 8) + (int)p.a + (int)(double)(uint64_t)p.b; }",
};

typedef struct Seed {
    char *text;
    size_t len;
    char *path;
    bool must_check;
    bool must_encode;
} Seed;

static Seed *g_seeds = nullptr;
static size_t g_seed_count = 0;

static void add_seed(char *text, size_t len, const char *path, bool must_check, bool must_encode) {
    Seed *ns = realloc(g_seeds, (g_seed_count + 1) * sizeof(Seed));
    if (ns == nullptr) abort();
    g_seeds = ns;
    char *name = strdup(path);
    if (name == nullptr) abort();
    g_seeds[g_seed_count++] = (Seed){ .text = text, .len = len, .path = name,
                                    .must_check = must_check, .must_encode = must_encode };
}

static char *slurp(const char *path, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (f == nullptr) {
        fprintf(stderr, "FAIL [fuzz corpus] cannot open %s: %s\n", path, strerror(errno));
        exit(1);
    }
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (buf == nullptr) abort();
    size_t n = 0;
    while ((n = fread(buf + len, 1, cap - len - 1, f)) > 0) {
        len += n;
        if (len + 1 >= cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (nb == nullptr) abort();
            buf = nb;
        }
    }
    if (ferror(f)) {
        fprintf(stderr, "FAIL [fuzz corpus] cannot read %s\n", path);
        exit(1);
    }
    fclose(f);
    buf[len] = '\0';
    *len_out = len;
    return buf;
}

static int compare_seed_path(const void *left, const void *right) {
    const Seed *a = left;
    const Seed *b = right;
    return strcmp(a->path, b->path);
}

static void load_dir_seeds(const char *dir) {
    DIR *d = opendir(dir);
    if (d == nullptr) {
        fprintf(stderr, "FAIL [fuzz corpus] cannot open %s: %s\n", dir, strerror(errno));
        exit(1);
    }
    size_t first = g_seed_count;
    for (;;) {
        errno = 0;
        const struct dirent *de = readdir(d);
        if (de == nullptr) {
            if (errno != 0) {
                fprintf(stderr, "FAIL [fuzz corpus] cannot list %s: %s\n", dir, strerror(errno));
                exit(1);
            }
            break;
        }
        size_t nl = strlen(de->d_name);
        if (nl < 4 || strcmp(de->d_name + nl - 3, ".sc") != 0) continue;
        char path[512];
        int len_path = snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
        if (len_path < 0 || (size_t)len_path >= sizeof path) {
            fprintf(stderr, "FAIL [fuzz corpus] path too long: %s/%s\n", dir, de->d_name);
            exit(1);
        }
        size_t len = 0;
        char *t = slurp(path, &len);
        add_seed(t, len, path, true, false);
    }
    closedir(d);
    if (g_seed_count == first) {
        fprintf(stderr, "FAIL [fuzz corpus] no .sc seeds in %s\n", dir);
        exit(1);
    }
    qsort(g_seeds + first, g_seed_count - first, sizeof(Seed), compare_seed_path);
}

/* The M5d stress suite as one whole program (the driver merges its inputs). */
static void load_stress_program(void) {
    static const char *const PARTS[] = {
        "tests/stress/s0_types.sc", "tests/stress/s1_codec.sc", "tests/stress/s2_records.sc",
        "tests/stress/s3_arena.sc", "tests/stress/s4_vm.sc", "tests/stress/ffi_stub.sc",
        "tests/stress/s5_ffi.sc", "tests/stress/main.sc",
    };
    char *all = nullptr;
    size_t total = 0;
    for (size_t i = 0; i < sizeof PARTS / sizeof PARTS[0]; ++i) {
        size_t len = 0;
        char *t = slurp(PARTS[i], &len);
        char *na = realloc(all, total + len + 2);
        if (na == nullptr) abort();
        all = na;
        memcpy(all + total, t, len);
        total += len;
        all[total++] = '\n';
        all[total] = '\0';
        free(t);
    }
    add_seed(all, total, "tests/stress/combined.sc", true, true);
}

typedef enum FuzzStage {
    FUZZ_REJECTED,
    FUZZ_PARSED,
    FUZZ_CHECKED,
    FUZZ_LOWERING_FAILED = FUZZ_CHECKED,
    FUZZ_OPTIMIZATION_FAILED,
    FUZZ_ENCODING_FAILED,
    FUZZ_RESOLUTION_FAILED,
    FUZZ_ENCODED,
} FuzzStage;

static const char *const TRIPLES[] = { "x86_64-linux-gnu", "aarch64-linux-gnu", "x86_64-windows-msvc" };

typedef struct Stats {
    size_t inputs, bytes;
    size_t parsed[sizeof TRIPLES / sizeof TRIPLES[0]];
    size_t checked[sizeof TRIPLES / sizeof TRIPLES[0]];
    size_t encoded[sizeof TRIPLES / sizeof TRIPLES[0]];
    size_t failures[sizeof TRIPLES / sizeof TRIPLES[0]][FUZZ_ENCODED - FUZZ_CHECKED];
} Stats;

static const char *const FAILURE_STAGE[] = { "lowering", "optimization-or-allocation", "encoding", "call-resolution" };

static const char *capture_dir;
static FILE *capture_manifest;

typedef struct FuzzSupport {
    const char *object;
    const char *source_path;
    const char *source;
    size_t source_len;
} FuzzSupport;

static bool fuzz_encode(const ScTargetInfo *target, ScInterner *intern,
                        const ScLirProgram *lir, ScCodeObj *obj) {
    return target->arch == SC_ARCH_AARCH64 ? sc_encode_aarch64(intern, target, lir, obj)
                                          : sc_encode_x86_64(intern, target, lir, obj);
}

static FuzzStage run_native(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                            const ScSemaContext *sema, const ScTranslationUnit *tu, bool trap_overflow,
                            const FuzzSupport *support, char *reason, size_t reason_size) {
    const ScTargetInfo *target = sema->target;
    ScLirProgram lir = { .trap_overflow = trap_overflow };
    ScCodeObj obj = {};
    sc_codeobj_init(&obj);
    FuzzStage stage = FUZZ_LOWERING_FAILED;
    if (sc_lir_lower(arena, intern, diag, target, sema, tu, &lir)) {
        sc_lir_optimize(arena, &lir, target);
        sc_lir_regalloc(arena, target, &lir);
        if (!fuzz_encode(target, intern, &lir, &obj)) {
            stage = FUZZ_ENCODING_FAILED;
            snprintf(reason, reason_size, "%s", obj.bad_vreg ? "missing native operand" : "encoder failure");

            /* Compare against the unoptimized path to distinguish failures
             * introduced by the native optimization pipeline. */
            ScLirProgram plain = { .trap_overflow = trap_overflow };
            ScCodeObj check = {};
            sc_codeobj_init(&check);
            if (sc_lir_lower(arena, intern, diag, target, sema, tu, &plain)) {
                sc_lir_regalloc(arena, target, &plain);
                if (fuzz_encode(target, intern, &plain, &check)) {
                    stage = FUZZ_OPTIMIZATION_FAILED;
                    snprintf(reason, reason_size, "unoptimized encoding succeeded");
                }
            }
            sc_codeobj_destroy(&check);
            sc_lir_destroy(&plain);
        } else if ((support != nullptr && support->object != nullptr &&
                    !sc_link_foreign_object(&obj, intern, target, support->object, reason, reason_size)) ||
                   !sc_codeobj_resolve_calls(&obj, intern, reason, reason_size)) {
            stage = FUZZ_RESOLUTION_FAILED;
        } else {
            stage = FUZZ_ENCODED;
        }
    } else {
        snprintf(reason, reason_size, "native lowering failed");
    }
    sc_codeobj_destroy(&obj);
    sc_lir_destroy(&lir);
    return stage;
}

static FILE *capture_open(const char *name, const char *mode) {
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/%s", capture_dir, name);
    if (n < 0 || (size_t)n >= sizeof path) {
        fputs("FAIL [fuzz capture] output path too long\n", stderr);
        exit(1);
    }
    FILE *file = fopen(path, mode);
    if (file == nullptr) {
        fprintf(stderr, "FAIL [fuzz capture] cannot open %s: %s\n", path, strerror(errno));
        exit(1);
    }
    return file;
}

static void capture_write(const char *name, const char *buf, size_t len) {
    FILE *file = capture_open(name, "wb");
    if (fwrite(buf, 1, len, file) != len || fclose(file) != 0) {
        fprintf(stderr, "FAIL [fuzz capture] cannot write %s\n", name);
        exit(1);
    }
}

static bool fuzz_parse(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                       ScSourceManager *srcmgr, const char *path, const char *buf, size_t len,
                       ScTranslationUnit *tu) {
    ScTokenVec tokens = {};
    sc_tokvec_init(&tokens);
    ScFileId fid = sc_srcmgr_add_buffer(srcmgr, path, buf, len);
    bool ok = sc_preprocess_file(arena, srcmgr, intern, diag, fid, nullptr, &tokens) &&
              sc_parse(arena, intern, diag, &tokens, tu);
    sc_tokvec_destroy(&tokens);
    return ok;
}

/* Type checking annotates and mutates the AST, so every target gets its own
 * preprocessing, parse tree, semantic context and safety checks. */
static FuzzStage fuzz_target(const char *buf, size_t len, const char *path, const ScTargetInfo *target,
                             FILE *diagnostics, FILE *c_out, bool trap_overflow,
                             const FuzzSupport *support, char *reason, size_t reason_size) {
    ScArena arena = {};
    sc_arena_init(&arena, 16 * 1024);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, diagnostics);
    ScSemaContext sema = {};
    ScMirProgram mir = {};
    ScTranslationUnit tu = {};
    FuzzStage stage = FUZZ_REJECTED;

    if (!fuzz_parse(&arena, &intern, &diag, &srcmgr, path, buf, len, &tu)) goto cleanup;
    stage = FUZZ_PARSED;
    if (support != nullptr && support->source != nullptr) {
        /* A separate preprocessing unit, just as with multiple driver inputs. */
        ScTranslationUnit extra = {};
        if (!fuzz_parse(&arena, &intern, &diag, &srcmgr, support->source_path,
                        support->source, support->source_len, &extra)) goto cleanup;
        size_t count = tu.decl_count + extra.decl_count;
        ScDecl **decls = sc_arena_alloc_array(&arena, ScDecl *, count);
        if (tu.decl_count > 0) memcpy(decls, tu.decls, tu.decl_count * sizeof(*decls));
        if (extra.decl_count > 0) memcpy(decls + tu.decl_count, extra.decls, extra.decl_count * sizeof(*decls));
        tu = (ScTranslationUnit){ .decls = decls, .decl_count = count };
    }
    if (!sc_typecheck(&arena, &intern, &diag, target, &tu, &sema)) goto cleanup;
    bool ok_vrp = sc_run_vrp(&sema, &tu);
    bool ok_thr = sc_check_threads(&diag, &sema, &tu);
    if (!ok_vrp || !ok_thr || !sc_lower_to_mir(&arena, &intern, &diag, &sema, &tu, &mir)) goto cleanup;
    bool ok_mv = sc_check_moves(&diag, &mir);
    bool ok_bc = sc_check_borrows(&arena, &diag, &mir);
    bool ok_fl = sc_check_flow(&diag, &mir);
    if (!ok_mv || !ok_bc || !ok_fl || sc_diag_has_errors(&diag)) goto cleanup;
    stage = FUZZ_CHECKED;

    if (c_out != nullptr) {
        ScEmitOptions opts = { .trap_overflow = trap_overflow };
        (void)sc_emit_c23(&intern, &sema, &tu, &opts, c_out);
    }
    stage = run_native(&arena, &intern, &diag, &sema, &tu, trap_overflow, support, reason, reason_size);

cleanup:
    sc_mir_program_destroy(&mir);
    free(sema.structs);
    free(sema.enums);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return stage;
}

static void fuzz_one(const char *buf, size_t len, const Seed *seed, bool unmutated, FILE *devnull, Stats *st) {
    ++st->inputs;
    st->bytes += len;
    bool trap_overflow = (xorshift64() & 1U) != 0;
    bool captured = false;
    for (size_t t = 0; t < sizeof TRIPLES / sizeof TRIPLES[0]; ++t) {
        ScTargetInfo target = {};
        if (!sc_target_parse(TRIPLES[t], &target)) abort();
        char reason[256] = {};
        FuzzStage stage = fuzz_target(buf, len, seed->path, &target, devnull, t == 0 ? devnull : nullptr,
                                      trap_overflow, nullptr, reason, sizeof reason);
        if (stage >= FUZZ_PARSED) ++st->parsed[t];
        if (stage >= FUZZ_CHECKED) ++st->checked[t];
        if (stage == FUZZ_ENCODED) ++st->encoded[t];
        if (stage >= FUZZ_CHECKED && stage < FUZZ_ENCODED) {
            size_t kind = (size_t)(stage - FUZZ_CHECKED);
            ++st->failures[t][kind];
            if (capture_manifest != nullptr) {
                char name[64];
                snprintf(name, sizeof name, "case-%06zu.sc", st->inputs);
                if (!captured) capture_write(name, buf, len);
                captured = true;
                fprintf(capture_manifest, "%s\t%s\t%s\t%d\t%s\t%s\n", name, target.triple,
                        FAILURE_STAGE[kind], trap_overflow, seed->path, reason);
            }
        }
        if (unmutated && ((seed->must_check && stage < FUZZ_CHECKED) ||
                          (seed->must_encode && stage < FUZZ_ENCODED))) {
            fprintf(stderr, "FAIL [fuzz corpus] seed %s failed on %s at stage %d\n",
                    seed->path, TRIPLES[t], stage);
            (void)fuzz_target(buf, len, seed->path, &target, stderr, nullptr, trap_overflow, nullptr, reason, sizeof reason);
            exit(1);
        }
    }
}

static void test_target_contexts(FILE *devnull) {
    static const char probe[] = "static_assert(sizeof(long) == 8); int main(void) { return 0; }";
    for (size_t t = 0; t < sizeof TRIPLES / sizeof TRIPLES[0]; ++t) {
        ScTargetInfo target = {};
        if (!sc_target_parse(TRIPLES[t], &target)) abort();
        char reason[256] = {};
        FuzzStage stage = fuzz_target(probe, sizeof probe - 1, "target_probe.sc", &target,
                                      devnull, nullptr, false, nullptr, reason, sizeof reason);
        FuzzStage expected = target.os == SC_OS_WINDOWS ? FUZZ_PARSED : FUZZ_ENCODED;
        if (stage != expected) {
            fprintf(stderr, "FAIL [fuzz targets] sizeof(long) probe behaved incorrectly for %s\n", TRIPLES[t]);
            exit(1);
        }
    }
    puts("PASS [fuzz targets] LP64 and LLP64 checked in separate semantic contexts");
}

static size_t mutate(char *out, size_t cap, const Seed *s) {
    size_t len = s->len < cap - 1 ? s->len : cap - 1;
    memcpy(out, s->text, len);
    int rounds = 1 + (int)rnd(3);
    for (int r = 0; r < rounds; ++r) {
        switch (rnd(6)) {
            case 0: /* truncate */
                if (len > 2) len = (size_t)rnd(len);
                break;
            case 1:
            case 2: { /* byte flips */
                static const char ALPHABET[] = "abcdefghijklmnopqrstuvwxyz0123456789_*&;{}[]()<>.='\"!@#+-/ \n";
                int flips = 1 + (int)rnd(4);
                for (int f = 0; f < flips && len > 0; ++f) {
                    out[rnd(len)] = ALPHABET[rnd(sizeof(ALPHABET) - 1)];
                }
                break;
            }
            case 3: { /* splice a range of another seed in */
                const Seed *o = &g_seeds[rnd(g_seed_count)];
                if (o->len == 0) break;
                size_t a = (size_t)rnd(o->len);
                size_t n = 1 + (size_t)rnd(o->len - a < 200 ? o->len - a : 200);
                size_t at = (size_t)rnd(len + 1);
                if (len + n >= cap) break;
                memmove(out + at + n, out + at, len - at);
                memcpy(out + at, o->text + a, n);
                len += n;
                break;
            }
            case 4: { /* duplicate a range */
                if (len == 0) break;
                size_t a = (size_t)rnd(len);
                size_t n = 1 + (size_t)rnd(len - a < 120 ? len - a : 120);
                if (len + n >= cap) break;
                memmove(out + a + n, out + a, len - a);
                len += n;
                break;
            }
            default: { /* delete a range */
                if (len == 0) break;
                size_t a = (size_t)rnd(len);
                size_t n = 1 + (size_t)rnd(len - a < 80 ? len - a : 80);
                memmove(out + a, out + a + n, len - a - n);
                len -= n;
                break;
            }
        }
    }
    out[len] = '\0';
    return len;
}

static long env_long(const char *name, long dflt) {
    const char *v = getenv(name);
    if (v == nullptr || *v == '\0') return dflt;
    char *end = nullptr;
    long x = strtol(v, &end, 10);
    return (end != nullptr && *end == '\0' && x > 0) ? x : dflt;
}

typedef enum ReplayDependency {
    REPLAY_NONE, REPLAY_ENTRY, REPLAY_ALLOCATOR, REPLAY_UNKNOWN
} ReplayDependency;

static ReplayDependency replay_dependency(FuzzStage stage, const char *reason) {
    if (stage == FUZZ_ENCODED) return REPLAY_NONE;
    if (stage != FUZZ_RESOLUTION_FAILED) return REPLAY_UNKNOWN;
    if (strstr(reason, "missing executable entry function 'main'") == reason) return REPLAY_ENTRY;
    if (strstr(reason, "undefined function 'malloc'") == reason ||
        strstr(reason, "undefined function 'free'") == reason) return REPLAY_ALLOCATOR;
    return REPLAY_UNKNOWN;
}

static void replay_path(char *out, size_t size, const char *dir, const char *name) {
    int n = snprintf(out, size, "%s/%s", dir, name);
    if (n < 0 || (size_t)n >= size) {
        fputs("FAIL [fuzz replay] path too long\n", stderr);
        exit(1);
    }
}

static int fuzz_replay(const char *archive, const char *object_dir, FILE *devnull) {
    static const char BRIDGE[] = "tests/native_coverage/alloc_bridge.sc";
    capture_dir = archive;
    FILE *manifest = capture_open("failures.tsv", "r");
    size_t bridge_len;
    char *bridge = slurp(BRIDGE, &bridge_len);
    char *line = nullptr;
    size_t cap = 0;
    size_t passed[sizeof TRIPLES / sizeof TRIPLES[0]][3] = {};
    size_t total[sizeof TRIPLES / sizeof TRIPLES[0]] = {};
    size_t failures = 0, rows = 0;

    if (getline(&line, &cap, manifest) < 0 ||
        strcmp(line, "case\ttarget\tstage\ttrap_overflow\tseed_path\treason\n") != 0) {
        fputs("FAIL [fuzz replay] invalid capture manifest header\n", stderr);
        exit(1);
    }
    while (getline(&line, &cap, manifest) >= 0) {
        ++rows;
        char *save = nullptr;
        const char *name = strtok_r(line, "\t", &save);
        const char *triple = strtok_r(nullptr, "\t", &save);
        const char *baseline = strtok_r(nullptr, "\t", &save);
        const char *trap = strtok_r(nullptr, "\t", &save);
        const char *seed_path = strtok_r(nullptr, "\t", &save);
        if (name == nullptr || triple == nullptr || baseline == nullptr || trap == nullptr ||
            seed_path == nullptr || (strcmp(trap, "0") != 0 && strcmp(trap, "1") != 0)) {
            fprintf(stderr, "FAIL [fuzz replay] malformed capture row %zu\n", rows);
            exit(1);
        }
        size_t t = 0;
        while (t < sizeof TRIPLES / sizeof TRIPLES[0] && strcmp(triple, TRIPLES[t]) != 0) ++t;
        ScTargetInfo target;
        if (t == sizeof TRIPLES / sizeof TRIPLES[0] || !sc_target_parse(triple, &target)) {
            fprintf(stderr, "FAIL [fuzz replay] unknown target %s\n", triple);
            exit(1);
        }
        ++total[t];

        char path[1024], reason[256] = {};
        replay_path(path, sizeof path, archive, name);
        size_t len;
        char *buf = slurp(path, &len);
        bool trap_overflow = strcmp(trap, "1") == 0;
        FuzzStage stage = fuzz_target(buf, len, seed_path, &target, devnull, nullptr,
                                      trap_overflow, nullptr, reason, sizeof reason);
        ReplayDependency dependency = replay_dependency(stage, reason);
        if (dependency == REPLAY_ENTRY || dependency == REPLAY_ALLOCATOR) {
            char dir[1024], object[1024];
            replay_path(dir, sizeof dir, object_dir, triple);
            replay_path(object, sizeof object, dir, dependency == REPLAY_ENTRY ? "entry.o" : "alloc.o");
            FuzzSupport support = { .object = object };
            if (dependency == REPLAY_ALLOCATOR) {
                support.source_path = BRIDGE;
                support.source = bridge;
                support.source_len = bridge_len;
            }
            reason[0] = '\0';
            stage = fuzz_target(buf, len, seed_path, &target, stderr, nullptr, trap_overflow,
                                &support, reason, sizeof reason);
        }
        free(buf);
        if (stage != FUZZ_ENCODED) {
            fprintf(stderr, "FAIL [fuzz replay] %s %s (baseline %s, stage %d): %s\n",
                    name, triple, baseline, stage, reason);
            ++failures;
            continue;
        }
        ++passed[t][dependency];
        printf("PASS [fuzz replay] %s %s %s\n", name, triple,
               dependency == REPLAY_ENTRY ? "linked main" :
               (dependency == REPLAY_ALLOCATOR ? "linked allocator" : "resolved without support"));
    }
    if (ferror(manifest) || rows == 0) {
        fputs("FAIL [fuzz replay] empty or unreadable failure manifest\n", stderr);
        ++failures;
    }
    for (size_t t = 0; t < sizeof TRIPLES / sizeof TRIPLES[0]; ++t) {
        printf("INFO [fuzz replay] %s resolved %zu/%zu (entry %zu, allocator %zu, without support %zu)\n",
               TRIPLES[t], passed[t][0] + passed[t][1] + passed[t][2], total[t],
               passed[t][REPLAY_ENTRY], passed[t][REPLAY_ALLOCATOR], passed[t][REPLAY_NONE]);
    }
    fclose(manifest);
    free(line);
    free(bridge);
    return failures == 0 ? 0 : 1;
}


int main(int argc, char **argv) {
    FILE *devnull = fopen("/dev/null", "wb");
    if (devnull == nullptr) return 1;
    if (argc != 1) {
        int rc = 1;
        if (argc == 4 && strcmp(argv[1], "--replay") == 0) {
            rc = fuzz_replay(argv[2], argv[3], devnull);
        } else {
            fprintf(stderr, "usage: %s [--replay archive-dir object-dir]\n", argv[0]);
        }
        fclose(devnull);
        return rc;
    }

    long iters = env_long("SC_FUZZ_ITERS", 2000);
    long seed = env_long("SC_FUZZ_SEED", 0);
    if (seed > 0) g_rng ^= (uint64_t)seed * 0xD1B54A32D192ED03ULL;
    if (g_rng == 0) g_rng = 1;

    for (size_t i = 0; i < sizeof BUILTIN_SEEDS / sizeof BUILTIN_SEEDS[0]; ++i) {
        size_t len = strlen(BUILTIN_SEEDS[i]);
        char *t = malloc(len + 1);
        if (t == nullptr) abort();
        memcpy(t, BUILTIN_SEEDS[i], len + 1);
        add_seed(t, len, "fuzz.sc", false, false);
    }
    load_dir_seeds("tests/pass");
    load_stress_program();
    test_target_contexts(devnull);

    capture_dir = getenv("SC_FUZZ_CAPTURE");
    if (capture_dir != nullptr) {
        FILE *corpus = capture_open("corpus.tsv", "w");
        fprintf(corpus, "# seed=%ld mutations=%ld seeds=%zu\n", seed, iters, g_seed_count);
        for (size_t i = 0; i < g_seed_count; ++i) {
            char name[64];
            snprintf(name, sizeof name, "seed-%03zu.sc", i);
            capture_write(name, g_seeds[i].text, g_seeds[i].len);
            fprintf(corpus, "%s\t%zu\t%s\n", name, g_seeds[i].len, g_seeds[i].path);
        }
        if (fclose(corpus) != 0) exit(1);
        capture_manifest = capture_open("failures.tsv", "w");
        fputs("case\ttarget\tstage\ttrap_overflow\tseed_path\treason\n", capture_manifest);
    }

    size_t cap = 1;
    for (size_t i = 0; i < g_seed_count; ++i) cap = g_seeds[i].len > cap ? g_seeds[i].len : cap;
    cap = cap * 2 + 1024;
    char *buf = malloc(cap);
    if (buf == nullptr) abort();

    /* Every seed unmutated first: the corpus itself must pass through cleanly. */
    Stats st = {};
    struct timespec t0 = {}, t1 = {};
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (size_t i = 0; i < g_seed_count; ++i) {
        memcpy(buf, g_seeds[i].text, g_seeds[i].len + 1);
        fuzz_one(buf, g_seeds[i].len, &g_seeds[i], true, devnull, &st);
    }
    const char *dump = getenv("SC_FUZZ_DUMP"); /* triage: each input is written here before it runs */
    for (long it = 0; it < iters; ++it) {
        const Seed *seed = &g_seeds[rnd(g_seed_count)];
        size_t len = mutate(buf, cap, seed);
        if (dump != nullptr) {
            FILE *df = fopen(dump, "wb");
            if (df != nullptr) {
                fwrite(buf, 1, len, df);
                fclose(df);
            }
        }
        fuzz_one(buf, len, seed, false, devnull, &st);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double secs = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    if (capture_manifest != nullptr && fclose(capture_manifest) != 0) exit(1);
    fclose(devnull);
    printf("INFO fuzz_m3: %zu seeds, %ld mutated inputs (seed %ld), %zu inputs total, %.1f MiB of source\n",
           g_seed_count, iters, seed, st.inputs, (double)st.bytes / (1024.0 * 1024.0));
    for (size_t t = 0; t < sizeof TRIPLES / sizeof TRIPLES[0]; ++t) {
        printf("INFO fuzz_m3: %s parsed %zu, checked %zu, encoded %zu (%zu not encodable)\n",
               TRIPLES[t], st.parsed[t], st.checked[t], st.encoded[t], st.checked[t] - st.encoded[t]);
        for (size_t i = 0; i < sizeof FAILURE_STAGE / sizeof FAILURE_STAGE[0]; ++i) {
            printf("INFO fuzz_m3: %s %s failures %zu\n", TRIPLES[t], FAILURE_STAGE[i], st.failures[t][i]);
        }
    }
    printf("INFO fuzz_m3: %.2f s, %.0f inputs/s under Fil-C\n", secs, secs > 0 ? (double)st.inputs / secs : 0.0);
    printf("PASS: fuzz_m3 completed %zu inputs under Fil-C with zero crashes/panics!\n", st.inputs);
    for (size_t i = 0; i < g_seed_count; ++i) {
        free(g_seeds[i].text);
        free(g_seeds[i].path);
    }
    free(g_seeds);
    free(buf);
    return 0;
}
