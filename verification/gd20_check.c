#define GD20_REPLAY
#include "gd19_check.c"
#undef main
#include "affine_consequence.h"

typedef unsigned char Byte;
enum {
    INPUTS = 9,
    HEADER = 5 + 32 * INPUTS,
    NODES = 19,
    SIZE = HEADER + 12 + 32 + 6 + 5 + 4 + 10 + 4 * NODES + 5
};
static Byte expected20[HEADER] = "GD20h";
static char input20[16000000];
static const char *load20(const char *path, unsigned id) {
    FILE *f = fopen(path, "rb");
    if (!f)
        exit(4);
    size_t n = fread(input20, 1, sizeof input20, f);
    if (ferror(f) || fclose(f))
        exit(4);
    if (!n || n == sizeof input20)
        exit(3);
    input20[n] = 0;
    sc_sha256((const uint8_t *)input20, n, expected20 + 5 + 32 * id);
    return input20;
}
/* Each vector is an affine form >=0. Bit j selects a summand.
 * A strict comparison b>a over integers is b-a-1 >=0. */
static bool derive(Byte mask, Form goal, const Form *facts, unsigned n) {
    if (mask >> n)
        return false;
    unsigned w[6] = {};
    for (unsigned j = 0; j < n; j++)
        w[j] = (mask >> j) & 1;
    return consequence(goal, facts, w, n);
}
#define ROW(...) ((Form){{__VA_ARGS__}})
static bool intervals(const Byte *w) {
    /* 1,q,u,a,e,c: q an old byte, u cursor, a aligned start,
     * e checked end, c capacity. Positive extent includes size-zero normalization. */
    Form room[] = {ROW(-1, -1, 1), ROW(0, 0, -1, 1), ROW(-1, 0, 0, -1, 1), ROW(0, 0, 0, 0, -1, 1)};
    if (!derive(w[0], ROW(-1, -1, 0, 1), room, 4) || !derive(w[1], ROW(-2, -1, 0, 0, 1), room, 4) ||
        !derive(w[2], ROW(-2, -1, 0, 0, 0, 1), room, 4))
        return false;
    /* Free query q inside protected object [l,r), writer subrange
     * [b,d) inside a later allocation [x,y). Reverse order separately. */
    Form left[] = {ROW(-1, -1, 1), ROW(0, 0, -1, 1), ROW(0, 0, 0, -1, 1), ROW(0, 0, 0, 0, -1, 1),
                   ROW(0, 0, 0, 0, 0, -1)};
    /* q < r <= x <= b <= d <= y (substitute coordinates relative to y). */
    if (!derive(w[3], ROW(-1, -1), left, 5) || !derive(w[5], ROW(-1, -1, 0, 0, 1), left, 5))
        return false;
    Form right[] = {ROW(0, 1, -1), ROW(0, 0, 1, -1), ROW(0, 0, 0, 1, -1)};
    if (!derive(w[4], ROW(0, 0, 1, 0, -1), right, 3) || !derive(w[6], ROW(0, 1, 0, 0, -1), right, 3))
        return false;
    /* Growth: positive request n <= cap. Pop: 1<=count<=cap.
     * Query i in [0,n) at offset a with a+n<=cap.
     * Merge: 0<=at, n>=0 and at+n<=total. */
    Form growth[] = {ROW(-1, 1), ROW(0, -1, 1)};
    Form byte[] = {ROW(0, 1), ROW(-1, -1, 1), ROW(0, 0, -1, -1, 1)};
    Form merge[] = {ROW(0, 1), ROW(0, 0, 1), ROW(0, -1, -1, 1)};
    return derive(w[7], ROW(-1, 0, 1), growth, 2) && derive(w[8], ROW(-1, 0, 1), growth, 2) &&
           derive(w[9], ROW(-1, 0, 0, -1, 1), byte, 3) && derive(w[10], ROW(0, 1, 1), merge, 3) &&
           derive(w[11], ROW(0, 0, 0, 1), merge, 3);
}
/* A byte query names an allocation generation and an offset, not
 * a numerical address. Fresh means absent from the entire live list. */
static bool history(const Byte *inv, const Byte *sep) {
    for (unsigned k = 0; k < 4; k++) {
        bool other_object = k == 0, before = k == 1, after = k == 2;
        if (sep[k] != (other_object || before || after))
            return false;
    }
    if (!inv[0])
        return false; /* empty chain */
    for (unsigned s = 0; s < 32; s++) {
        if (inv[s] > 1)
            return false;
        if (!inv[s])
            continue;
        bool live = s & 1, occupied = s & 2, initialized = s & 4, link = s & 8, header = s & 16;
        if ((occupied && !live) || (initialized && !occupied) || (link && !initialized) ||
            (header && (!live || occupied)))
            return false;
        /* Mark the arbitrary byte as hit. Misses, pop, unrelated writes
         * and terminal prefixes stutter. Old allocations cannot be hits
         * for grow (malloc); interval lemma excludes them for bump. */
        for (unsigned action = 0; action < 7; action++) {
            unsigned t = s;
            switch (action) {
            case 0:
                if (live)
                    continue;
                t = 17;
                break; /* fresh header */
            case 1:
                if (live)
                    continue;
                t = 1;
                break; /* fresh data */
            case 2:
                if (!live || header || occupied)
                    continue;
                t = s | 2;
                break; /* reserve */
            case 3:
                if (!occupied || link)
                    continue;
                t = s | 4;
                break; /* defined store */
            case 4:
                if (!initialized || link)
                    continue;
                t = s | 8;
                break; /* publish */
            case 5:
                if (!header)
                    continue;
                break; /* cursor/link transfer */
            case 6:
                break; /* frame */
            }
            if (!inv[t] || (t & s) != s || (link && t != s))
                return false;
        }
    }
    return true;
}
static Scope19 scope;
static unsigned depths[10];
static bool transitions(const Byte *v) {
    /* Header/data failures are terminal. The first allocation is
     * unpublished until both succeed. Derived no-success outcomes. */
    for (unsigned bits = 0; bits < 256; bits++) {
        bool max = bits & 1, mul = bits & 2, head = bits & 4, pad = bits & 8, end = bits & 16,
             room = bits & 32, header = bits & 64, data = bits & 128;
        bool fast = head && !end && room;
        unsigned out = v[0];
        if (max || mul || (head && pad))
            out = v[2];
        else if (fast || (header && data))
            out = v[1];
        else
            out = v[2];
        bool success = !max && !mul && (!head || !pad) && (fast || (header && data));
        if (out != (success ? 2u : 4u) || v[0] != 1)
            return false;
    }
    for (unsigned k = 0; k < 3; k++) {
        bool nonempty = k != 0, allocated = k == 2;
        unsigned result = nonempty && !allocated ? 4u : allocated ? 2u : 0;
        if (v[k + 3] != result)
            return false;
    }
    const Byte *node = v + 6;
    if (!scope.guard || !scope.parent || !scope.pre || !scope.publish || !scope.pop)
        return false;
    for (unsigned parent = 0; parent <= 1; parent++) {
        unsigned ref[] = {0, parent, 2};
        if (node[0] > 2 || node[2] > 2 || node[3] > 2 || ref[node[0]] != parent || node[1] != 1 ||
            ref[node[2]] != 2 || ref[node[3]] != parent || node[4])
            return false;
    }
    for (unsigned i = 0; i < 10; i++)
        if (v[15 + i] != depths[i])
            return false;
    return true;
}
/* Interpret the nine pass descriptors and the stage loop. A run can
 * stop at any stage and resume. Once failed there is no next pass.
 * Range and thread failures must both participate in ok. */
static const char *passes[] = {"frontend_parse", "pass_typecheck", "pass_ranges",
                               "pass_threads",   "pass_mir",       "pass_moves",
                               "pass_borrows",   "pass_flow",      "pass_no_errors"};
static void dispatch(const char *front) {
    const char *p = locate(front, "static const FrontendPass PASSES[] = {", 1);
    EXPECT(
        static const FrontendPass PASSES[] =
        {);
            unsigned level[9];
            bool required[9];
            const char *stage[] = {"SC_STAGE_PARSED", "SC_STAGE_TYPED", "SC_STAGE_ANALYZED",
                                   "SC_STAGE_CHECKED"};
            for (unsigned i = 0; i < 9; i++) {
                match(&p, "{");
                unsigned j = 0;
                while (j < 4 && !take(&p, stage[j]))
                    j++;
                if (j == 4)
                    exit(2);
                level[i] = 1 + j;
                match(&p, ",");
                p += strspn(p, " \n");
                if (*p++ != '"' || !strchr(p, '"'))
                    exit(2);
                p = strchr(p, '"') + 1;
                match(&p, ",");
                match(&p, passes[i]);
                match(&p, ",");
                required[i] = choice(&p, "true", "false");
                match(&p, "},");
            }
    EXPECT(
        };
        static bool frontend_step(ScFrontend * fe, ScFrontendStage next) {
            bool ok = true;
            for (size_t i = 0; i < sizeof PASSES / sizeof PASSES[0]; ++i) {
                const FrontendPass *pass = &PASSES[i];
                if (pass->stage != next)
                    continue;
                bool passed = pass->run(fe);
                ok = ok && passed;
                if (!passed && pass->required)
                    break;
            }
            return ok;
        } ScFrontendStage sc_frontend_run(ScFrontend * fe, ScFrontendStage until) {
            while (!fe->failed && fe->stage < until) {
                ScFrontendStage next = (ScFrontendStage)(fe->stage + 1);
                if (!frontend_step(fe, next)) {
                    fe->failed = true;
                    break;
                }
                fe->stage = next;
            }
            return fe->stage;
        });
    for (unsigned outcomes = 0; outcomes < 512; outcomes++) {
        unsigned called = 0;
        for (unsigned s = 1; s <= 4; s++) {
            bool ok = true;
            for (unsigned i = 0; i < 9; i++)
                if (level[i] == s) {
                    if (i == 4 && called != 15)
                        exit(1);
                    called |= 1u << i;
                    if (!(outcomes & (1u << i))) {
                        ok = false;
                        if (required[i])
                            break;
                    }
                }
            if (!ok)
                break;
        }
        if (((called & 16) != 0) != ((outcomes & 15) == 15) || (!(outcomes & 16) && (called & 480)))
            exit(1);
    }
}
#include "gd20_slice.h"
static void source20(char **argv) {
    const char *a = input19(argv[2], 1);
    locate(a, "static constexpr size_t SC_ARENA_MIN_CHUNK = 4096;", 1);
    const char *p = locate(a, "typedef struct ScArenaChunk {", 1);
    EXPECT(
        typedef struct ScArenaChunk {
            struct ScArenaChunk *next;
            uint8_t *data;
            size_t cap;
            size_t used;
        } ScArenaChunk;
        typedef struct ScArena {
            ScArenaChunk *head;
            size_t default_chunk_size;
            size_t total_allocated;
        } ScArena;);
    p = locate(a, "char *sc_arena_strndup(ScArena *arena, const char *s, size_t len) {", 1);
    EXPECT(char *sc_arena_strndup(ScArena * arena, const char *s, size_t len) {
        size_t alloc_len = 0;
        if (__builtin_add_overflow((len), (1), (&alloc_len))) {
            sc_arena_oom();
        }
        char *dst = sc_arena_alloc_aligned(arena, alloc_len, alignof(char));
        if (len > 0) {
            memcpy(dst, s, len);
        }
        dst[len] = '\0';
        return dst;
    });
    /* default=65536, empty head and zero counter by GD19 init. */
    const char *front = input19(argv[4], 3);
    dispatch(front);
    p = locate(front, "void sc_frontend_init(ScFrontend *fe, const ScFrontendOptions *options) {", 1);
    EXPECT(void sc_frontend_init(ScFrontend *fe,const ScFrontendOptions *options){
        *fe = (ScFrontend){.options = *options};
        sc_arena_init(&fe->arena, 64 * 1024);
        sc_intern_init(&fe->intern, &fe->arena, 256););
        p = locate(front, "total += units[i].decl_count;", 1);
    EXPECT(total+=units[i].decl_count;}if(ok){
        fe->tu = (ScTranslationUnit){
            .decl_count = total,
            .decls = total > 0 ? ((ScDecl **)sc_arena_calloc_aligned((&fe->arena), (total),
                                                                     sizeof(ScDecl *), alignof(ScDecl *)))
                               : nullptr,
        };
        size_t at = 0;
        for (size_t i = 0; i < o->source_count; ++i) {
            if (units[i].decl_count > 0)
                memcpy(fe->tu.decls + at, units[i].decls, units[i].decl_count * sizeof(ScDecl *));
            at += units[i].decl_count;
        }}free(units);return ok;
});
const char *lower = input19(argv[1], 0);
scope = scope19(lower);
p = locate(lower, "size_t fn_count = 0;", 1);
EXPECT(size_t fn_count = 0; for (size_t i = 0; i < tu->decl_count; ++i) {
    if (tu->decls[i]->kind == SC_DECL_FUNC && tu->decls[i]->func.body != nullptr) {
        fn_count++;
    }
} ScMirFunc *funcs = fn_count > 0 ? calloc(fn_count, sizeof(ScMirFunc)) : nullptr;
       if (fn_count > 0 && funcs == nullptr) abort(); out_prog->func_count = fn_count;
       out_prog->funcs = funcs;);
p = locate(lower, "static void sc_lower_stmt(ScLowerCtx *lc, const ScStmt *s) {", 1);
    EXPECT(static void sc_lower_stmt(ScLowerCtx *lc,const ScStmt *s){
    if (s == nullptr || !sc_recursion_enter(lc->diag, s->span))
        return;
    sc_lower_stmt_impl(lc, s);
    sc_recursion_leave(lc->diag);}
        static void sc_lower_stmt_impl(ScLowerCtx *lc,const ScStmt *s){
    switch (s->kind) {);
        lex19(p);
        unsigned nesting = 2, delta = 0, calls = 0, cases = 0;
        for (size_t i = 0; i < length19 && nesting; i++) {
            if (is19(i, "{"))
                nesting++;
            if (is19(i, "}"))
                nesting--;
            if (is19(i, "case")) {
                if (delta)
                    exit(2);
                cases++;
            }
            if (is19(i, "sc_enter_scope"))
                delta++;
            if (is19(i, "sc_leave_scope")) {
                if (!delta)
                    exit(2);
                delta--;
            }
            if (is19(i, "sc_lower_stmt")) {
                if (calls == 10 || !is19(i + 2, "lc"))
                    exit(2);
                depths[calls++] = delta;
            }
        }
        if (delta || nesting || calls != 10 || cases != 18) {
            fprintf(stderr, "dispatcher %u %u\n", cases, calls);
            exit(2);
        }
    }
    /* Topological graph and independent acceptance interfaces. A mask is
     * a set of premise indices. Earlier conclusions only, including shared
     * global GD-01 and the discharged padding import. */
    static unsigned graph20[NODES];
    /* For an old node at reverse index i in a list of length L,
     * i < L and its successor (if any) is i+1. Extend by storing
     * the old head in fresh.next. Check rank, next and injectivity
     * on symbolic indices under the proposed embedding i -> i+k.
     * Prefix sums are unbounded ghost values, never C counters. */
    static bool prepend(const Byte *w) {
        int k = w[0], head = w[1], size = w[2];
        if (head != 0 || k != head + 1 || size != k)
            return false;
        /* old arbitrary pair i<j: order difference after translation.
         * live end sentinel L maps to new end L+size. */
        int old[] = {0, 1, 0}, next[] = {1, 1, 0}, end[] = {0, 0, 1};
        for (unsigned i = 0; i < 3; i++) {
            int delta = i ? 0 : k;
            if (next[i] + delta != old[i] + delta + (i == 0) || end[i] + delta != end[i] + (i ? 0 : size))
                return false;
        }
        /* Injective embedding also preserves all old (chunk,offset)
         * identities. A fresh zero index cannot hit the old suffix. */
        return k > 0;
    }
    static char ids[NODES][32];
    static void ledger(const char *path) {
        char line[1024];
        FILE *f = fopen(path, "r");
        if (!f || !fgets(line, sizeof line, f))
            exit(4);
        for (unsigned i = 0; i < NODES; i++) {
            if (!fgets(line, sizeof line, f) || sscanf(line, "%31s", ids[i]) != 1)
                exit(5);
            char *q = strrchr(line, '\t');
            if (!q)
                exit(5);
            for (unsigned j = 0; j < i; j++)
                if (!strcmp(ids[j], ids[i]))
                    exit(1);
            for (char *s = q + 1; *s;) {
                size_t n = strcspn(s, " \n");
                if (!n)
                    exit(5);
                if (*s != '-') {
                    unsigned k = i;
                    while (k && !(strlen(ids[k - 1]) == n && !memcmp(ids[k - 1], s, n)))
                        k--;
                    if (!k || graph20[i] & (1u << (k - 1)))
                        exit(1);
                    graph20[i] |= 1u << (k - 1);
                }
                s += n;
                if (*s)
                    s++;
            }
        }
        if (fgetc(f) != EOF || ferror(f) || fclose(f))
            exit(5);
    }
    static bool proof20(const Byte *b, size_t n, bool report) {
        if (n != SIZE || memcmp(b, expected20, HEADER))
            return false;
        const Byte *w = b + HEADER;
        if (!intervals(w) || !history(w + 12, w + 55) || !transitions(w + 44))
            return false;
        if (!prepend(w + 69))
            return false;
        const Byte *edges = w + 72;
        unsigned reach[NODES] = {}, direct = 0, pairs = 0, missing = 0;
        for (unsigned i = 0; i < NODES; i++) {
            unsigned mask = 0;
            for (unsigned j = 0; j < 4; j++)
                mask |= (unsigned)edges[4 * i + j] << (8 * j);
            if (mask != graph20[i] || mask >= (1u << i))
                return false;
            reach[i] = mask;
            for (unsigned j = 0; j < i; j++)
                if (mask & (1u << j)) {
                    reach[i] |= reach[j];
                    direct++;
                }
            for (unsigned j = 0; j < i; j++)
                if (reach[i] & (1u << j)) {
                    if (report)
                        printf("edge\t%s\t%s\t%s\n", ids[i], ids[j],
                               mask & (1u << j) ? "direct" : "indirect");
                    pairs++;
                }
        }
        if (reach[NODES - 1] != (1u << (NODES - 1)) - 1)
            return false;
        /* No rule yet for merge provenance, pre-MIR frame, nested
         * aliases, complete recursive invocation, or consumer lifetime. */
        for (unsigned j = 13; j <= 17; j++)
            if (reach[NODES - 1] & (1u << j))
                missing++;
        /* Each entry lists the unresolved prerequisites of that acceptance
         * judgment. In particular replay of a conditional certificate cannot
         * establish S for an absent universal conclusion. */
        enum { MERGE = 1, PRIOR = 2, NESTED = 4, CONTROL = 8, CONSUMER = 16, ALL = 31 };
        const unsigned need[] = {0,
                                 0,
                                 PRIOR,
                                 PRIOR | NESTED,
                                 0,
                                 PRIOR | NESTED | CONSUMER,
                                 PRIOR | NESTED,
                                 MERGE | PRIOR | NESTED,
                                 CONTROL,
                                 CONTROL,
                                 CONTROL,
                                 CONTROL,
                                 PRIOR | NESTED,
                                 CONTROL | NESTED,
                                 CONTROL,
                                 ALL,
                                 CONSUMER,
                                 ALL,
                                 ALL,
                                 0};
        unsigned residual = 0;
        for (unsigned i = 13; i <= 17; i++)
            if (reach[NODES - 1] & (1u << i))
                residual |= 1u << (i - 13);
        bool universal = !missing;
        for (unsigned i = 0; i < sizeof need / sizeof *need; i++) {
            unsigned open = residual & need[i];
            if (open)
                universal = false;
            if (report)
                printf("criterion\t%c\t%s\t%u\n", 'A' + i, open ? "incomplete" : "checked", open);
        }
        if (report)
            printf("h\tdirect=%u\tpairs=%u\topen=%u\tuniversal=%u\n", direct, pairs, missing, universal);
        return b[n - 2] == missing && b[n - 1] == universal;
    }
    int main(int argc, char **argv) {
        if (argc != 16)
            return 4;
        int code = gd19_replay(7, argv);
        if (code)
            return code;
        source20(argv);
        for (unsigned i = 0; i < INPUTS; i++)
            load20(argv[6 + i], i);
        Byte hash[32];
        sc_sha256(expected20, HEADER, hash);
        const char *pin = "9821f72c5c119460bbffe391c6a4d64538ca96e4c49b7be708818eebcf4d8c29";
        char hex[65];
        for (unsigned i = 0; i < 32; i++)
            snprintf(hex + 2 * i, 3, "%02x", hash[i]);
        if (strcmp(hex, pin)) {
            fprintf(stderr, "changed GD20 subject, incomplete correspondence\n");
            return 2;
        }
        ledger(argv[12]);
        slice20(argv[8], argv[9]);
        FILE *f = fopen(argv[15], "rb");
        Byte cert[SIZE + 1];
        if (!f)
            return 4;
        size_t n = fread(cert, 1, sizeof cert, f);
        if (ferror(f) || fclose(f))
            return 4;
        if (n != SIZE)
            return 5;
        if (!proof20(cert, n, true))
            return 1;
        for (size_t i = 0; i < n; i++) {
            if (proof20(cert, i, false))
                return 1;
            cert[i] ^= 255;
            if (proof20(cert, n, false))
                return 1;
            cert[i] ^= 255;
        }
        /* negative replay */
        /* Single-bit omissions, distinct from malformed complements.
         * Remove each actual premise in turn, try a self loop, then attempt
         * false closure without changing any other witness. */
        unsigned refused = 0;
        for (unsigned i = 0; i < NODES; i++) {
            for (unsigned j = 0; j <= i; j++) {
                if (i != j && !(graph20[i] & (1u << j)))
                    continue;
                Byte *p = cert + HEADER + 72 + 4 * i + j / 8;
                *p ^= 1u << (j % 8);
                if (proof20(cert, n, false))
                    return 1;
                *p ^= 1u << (j % 8);
                refused++;
            }
        }
        cert[n - 2] = 0;
        cert[n - 1] = 1;
        if (proof20(cert, n, false))
            return 1;
        printf("refusals\t%u deleted premises, self loops and false promotion\n", refused + 1);
        printf("GD20\tconditional replay\t%zu bytes\t%zu refusals\tincomplete production correspondence\n",
               n, 2 * n);
        return 0;
    }
