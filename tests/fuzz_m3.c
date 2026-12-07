#include "check/check.h"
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

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t g_rng = 0x9e3779b97f4a7c15ULL;

static uint64_t xorshift64(void) {
    uint64_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    g_rng = x;
    return x;
}

static const char *const SEEDS[] = {
    "int main(void) { int x = 1; int *p = &x; *p = 2; return x; }",
    "int main(void) { int a[4] = {1,2,3,4}; const int[_Slice] s = a[0..3]; return s[1]; }",
    "int main(void) { arena A { int *p = arena_alloc(A, int); *p = 5; } return 0; }",
    "enum K : uint8_t { A = 0, B = 1 }; [[sc::tagged_by(t)]] struct V { enum K t; union { [[sc::when(A)]] int i; [[sc::when(B)]] float f; }; }; int main(void) { struct V v = {.t=A,.i=1}; switch(v.t){case A: return v.i; default: return 0;} }",
    "int main(void) { auto x = 10; static_assert(sizeof(int) == 4, \"ok\"); return x; }",
    "int main(void) { int *_Owned _Nullable p = nullptr; if (p != nullptr) { return *p; } return 0; }",
    "int main(void) { _BitInt(128) b = 1; typeof_unqual(b) c = b + 2; int r = 0; ckd_add(&r, 1, 2); goto end; end: return r; }",
};

static void fuzz_one(const char *buf, size_t len, FILE *devnull) {
    ScArena arena = {};
    sc_arena_init(&arena, 16 * 1024);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, devnull);
    ScTargetInfo target = sc_target_default();

    ScTokenVec tokens = {};
    sc_tokvec_init(&tokens);
    ScSemaContext sema = {};
    ScMirProgram mir = {};

    ScFileId fid = sc_srcmgr_add_buffer(&srcmgr, "fuzz.sc", buf, len);
    if (sc_preprocess_file(&arena, &srcmgr, &intern, &diag, fid, nullptr, &tokens)) {
        ScTranslationUnit tu = {};
        if (sc_parse(&arena, &intern, &diag, &tokens, &tu)) {
            if (sc_typecheck(&arena, &intern, &diag, &target, &tu, &sema)) {
                (void)sc_run_vrp(&diag, &tu);
                (void)sc_check_threads(&diag, &sema, &tu);
                if (sc_lower_to_mir(&arena, &intern, &diag, &sema, &tu, &mir)) {
                    (void)sc_check_moves(&diag, &mir);
                    (void)sc_check_borrows(&arena, &diag, &mir);
                    (void)sc_check_flow(&diag, &mir);
                }
            }
        }
    }

    sc_mir_program_destroy(&mir);
    free(sema.structs);
    free(sema.enums);
    sc_tokvec_destroy(&tokens);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

int main(void) {
    FILE *devnull = fopen("/dev/null", "wb");
    if (devnull == nullptr) return 1;

    static constexpr int ITERS = 2000;
    size_t n_seeds = sizeof(SEEDS) / sizeof(SEEDS[0]);
    char mut_buf[512] = {};

    for (int it = 0; it < ITERS; ++it) {
        const char *seed = SEEDS[xorshift64() % n_seeds];
        size_t slen = strlen(seed);
        if (slen >= sizeof(mut_buf)) slen = sizeof(mut_buf) - 1;
        memcpy(mut_buf, seed, slen);
        mut_buf[slen] = '\0';

        /* Apply 1..4 random byte/truncation mutations */
        uint64_t mode = xorshift64() % 4;
        if (mode == 0 && slen > 2) {
            /* Truncate at random offset */
            slen = (size_t)(xorshift64() % slen);
            mut_buf[slen] = '\0';
        } else {
            int flips = 1 + (int)(xorshift64() % 4);
            for (int f = 0; f < flips && slen > 0; ++f) {
                size_t pos = (size_t)(xorshift64() % slen);
                static const char ALPHABET[] = "abcdefghijklmnopqrstuvwxyz0123456789_*&;{}[]()<>.='\"!@#+-/";
                mut_buf[pos] = ALPHABET[xorshift64() % (sizeof(ALPHABET) - 1)];
            }
        }
        fuzz_one(mut_buf, slen, devnull);
    }

    fclose(devnull);
    printf("PASS: fuzz_m3 completed %d mutated inputs under Fil-C with zero crashes/panics!\n", ITERS);
    return 0;
}
