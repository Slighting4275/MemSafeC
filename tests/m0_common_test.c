#include "common/arena.h"
#include "common/bitset.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "common/union_find.h"
#include "safec23.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_arena(void) {
    ScArena a = {};
    sc_arena_init(&a, 4096);

    int *x = sc_arena_alloc(&a, int);
    assert(x != nullptr);
    assert(*x == 0);
    *x = 42;

    double *arr = sc_arena_alloc_array(&a, double, 100);
    assert(((uintptr_t)arr % alignof(double)) == 0);
    arr[99] = 3.14;

    /* Force multi-chunk allocation */
    uint8_t *big = sc_arena_alloc_array(&a, uint8_t, 8192);
    big[0] = 1;
    big[8191] = 2;

    char *s = sc_arena_strndup(&a, "hello world", 5);
    assert(strcmp(s, "hello") == 0);

    sc_arena_reset(&a);
    assert(a.total_allocated == 0);
    char *s2 = sc_arena_strdup(&a, "safec23");
    assert(strcmp(s2, "safec23") == 0);

    sc_arena_destroy(&a);
}

static void test_interner(void) {
    ScArena a = {};
    sc_arena_init(&a, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &a, 16);

    ScSymId id1 = sc_intern(&intern, "alpha");
    ScSymId id2 = sc_intern(&intern, "beta");
    ScSymId id3 = sc_intern_n(&intern, "alpha_suffix", 5);
    assert(id1 != SC_SYM_NONE);
    assert(id1 == id3);
    assert(id1 != id2);
    assert(strcmp(sc_intern_str(&intern, id1), "alpha") == 0);
    assert(sc_intern_len(&intern, id2) == 4);

    /* Stress rehash with 600 distinct symbols */
    ScSymId ids[600] = {};
    char buf[32] = {};
    for (int i = 0; i < 600; ++i) {
        snprintf(buf, sizeof(buf), "sym_%d", i);
        ids[i] = sc_intern(&intern, buf);
        assert(ids[i] != SC_SYM_NONE);
    }
    for (int i = 0; i < 600; ++i) {
        snprintf(buf, sizeof(buf), "sym_%d", i);
        assert(sc_intern(&intern, buf) == ids[i]);
        assert(strcmp(sc_intern_str(&intern, ids[i]), buf) == 0);
    }

    sc_intern_destroy(&intern);
    sc_arena_destroy(&a);
}

static void test_span_and_diag(void) {
    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);

    const char *src =
        "int main(void) {\n"
        "    int *p = &x;\n"
        "    x = 5;\n"
        "    return *p;\n"
        "}\n";
    ScFileId fid = sc_srcmgr_add_buffer(&sm, "test.sc", src, strlen(src));
    assert(fid != SC_FILE_NONE);

    /* Offset of "x = 5;" is on line 3, col 5 */
    const char *assign_pos = strstr(src, "x = 5;");
    assert(assign_pos != nullptr);
    ScSpan assign_span = sc_span_make(fid, (uint32_t)(assign_pos - src), 5);
    ScLineCol lc = sc_srcmgr_line_col(&sm, assign_span);
    assert(lc.line == 3);
    assert(lc.col == 5);

    const char *borrow_pos = strstr(src, "&x");
    assert(borrow_pos != nullptr);
    ScSpan borrow_span = sc_span_make(fid, (uint32_t)(borrow_pos - src), 2);

    FILE *mem = tmpfile();
    assert(mem != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &sm, mem);

    ScDiagLabel labels[1] = {
        { .span = borrow_span, .message = "immutable borrow occurs here", .is_primary = false },
    };
    sc_diag_emit(&diag, SC_DIAG_ERROR, "SC0401", assign_span,
                 "cannot assign to `x` because it is borrowed",
                 labels, 1,
                 "borrow is later used on line 4",
                 "end the borrow before mutating `x`");

    assert(sc_diag_has_errors(&diag));
    assert(diag.error_count == 1);

    rewind(mem);
    char out[1024] = {};
    size_t n = fread(out, 1, sizeof(out) - 1, mem);
    out[n] = '\0';
    fclose(mem);

    assert(strstr(out, "error[SC0401]: cannot assign to `x`") != nullptr);
    assert(strstr(out, "--> test.sc:3:5") != nullptr);
    assert(strstr(out, "^^^^^") != nullptr);
    assert(strstr(out, "immutable borrow occurs here") != nullptr);
    assert(strstr(out, "= help: end the borrow before mutating `x`") != nullptr);

    sc_srcmgr_destroy(&sm);
}

static void test_bitset(void) {
    ScArena a = {};
    sc_arena_init(&a, 4096);

    ScBitSet b1 = sc_bitset_new(&a, 200);
    ScBitSet b2 = sc_bitset_new(&a, 200);
    sc_bitset_set(&b1, 0);
    sc_bitset_set(&b1, 63);
    sc_bitset_set(&b1, 64);
    sc_bitset_set(&b1, 199);
    assert(sc_bitset_count(&b1) == 4);
    assert(sc_bitset_test(&b1, 64));
    assert(!sc_bitset_test(&b1, 65));

    sc_bitset_set(&b2, 64);
    sc_bitset_set(&b2, 130);
    assert(sc_bitset_intersects(&b1, &b2));

    assert(sc_bitset_union_with(&b1, &b2));
    assert(!sc_bitset_union_with(&b1, &b2)); /* idempotent fixed-point check */
    assert(sc_bitset_count(&b1) == 5);
    assert(sc_bitset_test(&b1, 130));

    ScBitSet b3 = sc_bitset_clone(&a, &b1);
    assert(sc_bitset_equals(&b1, &b3));
    assert(sc_bitset_diff_with(&b3, &b2));
    assert(sc_bitset_count(&b3) == 3);
    assert(!sc_bitset_test(&b3, 64));

    sc_arena_destroy(&a);
}

static void test_union_find(void) {
    ScUnionFind uf = {};
    sc_uf_init(&uf, 4);

    uint32_t ids[32] = {};
    for (int i = 0; i < 32; ++i) {
        ids[i] = sc_uf_make_set(&uf);
    }
    assert(!sc_uf_connected(&uf, ids[0], ids[1]));
    sc_uf_unite(&uf, ids[0], ids[1]);
    sc_uf_unite(&uf, ids[1], ids[2]);
    sc_uf_unite(&uf, ids[2], ids[15]);
    assert(sc_uf_connected(&uf, ids[0], ids[15]));
    assert(!sc_uf_connected(&uf, ids[0], ids[16]));

    sc_uf_destroy(&uf);
}

static void test_safec23_header(void) {
    int *p = malloc(sizeof(int));
    assert(p != nullptr);
    *p = 7;
    SC_ASSUME(*p == 7);

    int *moved = _Take(p);
    assert(p == nullptr);
    assert(moved != nullptr && *moved == 7);
    SC_FREE_SIZED(moved, sizeof(int));

    float f = 1.0f;
    uint32_t bits = sc_bit_cast(uint32_t, f);
    assert(bits == 0x3f800000U);
}

int main(void) {
    test_arena();
    test_interner();
    test_span_and_diag();
    test_bitset();
    test_union_find();
    test_safec23_header();
    puts("PASS: m0_common_test (arena, intern, span, diag, bitset, union_find, safec23.h)");
    return 0;
}
