#include "common/arena.h"
#include "common/target.h"
#include "backend/abi.h"
#include "sema/layout.h"

#include <assert.h>
#include <stdio.h>

static void test_target_triples(void) {
    ScTargetInfo t = {};

    assert(sc_target_parse("x86_64-linux-gnu", &t));
    assert(t.long_size == 8 && t.wchar_size == 4 && t.char_is_signed == true);
    assert(t.page_size == 4096 && t.shadow_space == 0 && !t.slice_uses_hidden_ptr);

    assert(sc_target_parse("aarch64-linux-gnu", &t));
    assert(t.long_size == 8 && t.char_is_signed == false && t.page_size == 4096);

    assert(sc_target_parse("x86_64-windows-msvc", &t));
    assert(t.long_size == 4 && t.llong_size == 8 && t.wchar_size == 2);
    assert(t.shadow_space == 32 && t.stack_probe_size == 4096 && t.slice_uses_hidden_ptr == true);

    assert(sc_target_parse("aarch64-macos", &t));
    assert(t.long_size == 8 && t.char_is_signed == true && t.page_size == 16384 && t.pie_mandatory);

    assert(sc_target_parse("x86_64-macos", &t));
    assert(t.long_size == 8 && t.page_size == 4096 && t.pie_mandatory);

    assert(!sc_target_parse("mips64-unknown-none", &t));
}

static void test_struct_layout_and_padding(void) {
    ScTargetInfo lin = {};
    ScTargetInfo win = {};
    assert(sc_target_parse("x86_64-linux-gnu", &lin));
    assert(sc_target_parse("x86_64-windows-msvc", &win));

    ScType t_u8   = { .kind = SC_TY_PRIM, .prim = SC_PRIM_U8 };
    ScType t_i32  = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
    ScType t_long = { .kind = SC_TY_PRIM, .prim = SC_PRIM_LONG };

    /* 1. Interior padding: struct { u8 a; i32 b; } -> size 8, align 4, has_padding=true */
    ScStructField f_interior[2] = {
        { .name = 1, .type = &t_u8,  .index = 0 },
        { .name = 2, .type = &t_i32, .index = 1 },
    };
    ScStructInfo s_interior = { .name = 10, .fields = f_interior, .field_count = 2 };
    ScType ty_interior = { .kind = SC_TY_STRUCT, .record = &s_interior };
    ScLayout l1 = sc_layout_of(&lin, &ty_interior);
    assert(l1.size == 8 && l1.align == 4 && l1.has_padding == true);
    assert(s_interior.fields[0].byte_offset == 0);
    assert(s_interior.fields[1].byte_offset == 4);
    assert(!sc_type_is_bit_cast_valid(&lin, &ty_interior));

    /* 2. Trailing tail padding: struct { i32 a; u8 b; } -> size 8, align 4, has_padding=true */
    ScStructField f_tail[2] = {
        { .name = 1, .type = &t_i32, .index = 0 },
        { .name = 2, .type = &t_u8,  .index = 1 },
    };
    ScStructInfo s_tail = { .name = 11, .fields = f_tail, .field_count = 2 };
    ScType ty_tail = { .kind = SC_TY_STRUCT, .record = &s_tail };
    ScLayout l2 = sc_layout_of(&lin, &ty_tail);
    assert(l2.size == 8 && l2.align == 4 && l2.has_padding == true);
    assert(!sc_type_is_bit_cast_valid(&lin, &ty_tail));

    /* 3. Recursive padding: struct { struct Tail t; } -> has_padding=true */
    ScStructField f_rec[1] = {
        { .name = 1, .type = &ty_tail, .index = 0 },
    };
    ScStructInfo s_rec = { .name = 12, .fields = f_rec, .field_count = 1 };
    ScType ty_rec = { .kind = SC_TY_STRUCT, .record = &s_rec };
    ScLayout l3 = sc_layout_of(&lin, &ty_rec);
    assert(l3.size == 8 && l3.align == 4 && l3.has_padding == true);
    assert(!sc_type_is_bit_cast_valid(&lin, &ty_rec));

    /* 4. Zero-padding struct: struct { i32 a; i32 b; } -> size 8, align 4, has_padding=false */
    ScStructField f_tight[2] = {
        { .name = 1, .type = &t_i32, .index = 0 },
        { .name = 2, .type = &t_i32, .index = 1 },
    };
    ScStructInfo s_tight = { .name = 13, .fields = f_tight, .field_count = 2 };
    ScType ty_tight = { .kind = SC_TY_STRUCT, .record = &s_tight };
    ScLayout l4 = sc_layout_of(&lin, &ty_tight);
    assert(l4.size == 8 && l4.align == 4 && l4.has_padding == false);
    assert(sc_type_is_bit_cast_valid(&lin, &ty_tight));

    /* 5. LP64 vs LLP64 struct { i32 a; long b; }:
     *    Linux LP64:  offset(b)=8, size=16, has_padding=true
     *    Win64 LLP64: offset(b)=4, size=8,  has_padding=false */
    ScStructField f_lp64[2] = {
        { .name = 1, .type = &t_i32,  .index = 0 },
        { .name = 2, .type = &t_long, .index = 1 },
    };
    ScStructInfo s_lp64 = { .name = 14, .fields = f_lp64, .field_count = 2 };
    ScType ty_lp64 = { .kind = SC_TY_STRUCT, .record = &s_lp64 };
    ScLayout l_lin = sc_layout_of(&lin, &ty_lp64);
    assert(l_lin.size == 16 && l_lin.align == 8 && l_lin.has_padding == true);
    assert(s_lp64.fields[1].byte_offset == 8);

    ScStructField f_llp64[2] = {
        { .name = 1, .type = &t_i32,  .index = 0 },
        { .name = 2, .type = &t_long, .index = 1 },
    };
    ScStructInfo s_llp64 = { .name = 15, .fields = f_llp64, .field_count = 2 };
    ScType ty_llp64 = { .kind = SC_TY_STRUCT, .record = &s_llp64 };
    ScLayout l_win = sc_layout_of(&win, &ty_llp64);
    assert(l_win.size == 8 && l_win.align == 4 && l_win.has_padding == false);
    assert(s_llp64.fields[1].byte_offset == 4);
}

static void test_packed_layout_and_abi(void) {
    const char *const triples[] = {
        "x86_64-linux-gnu", "aarch64-linux-gnu", "x86_64-windows-msvc", "aarch64-macos", "x86_64-macos",
    };
    ScType byte = { .kind = SC_TY_PRIM, .prim = SC_PRIM_U8 };
    ScType word = { .kind = SC_TY_PRIM, .prim = SC_PRIM_U64 };
    for (size_t i = 0; i < sizeof triples / sizeof triples[0]; ++i) {
        ScTargetInfo target = {};
        assert(sc_target_parse(triples[i], &target));
        ScStructField fields[] = {{ .type = &byte }, { .type = &word }};
        ScStructInfo record = { .fields = fields, .field_count = 2, .is_packed = true };
        ScType packed = { .kind = SC_TY_STRUCT, .record = &record };
        ScType array = { .kind = SC_TY_ARRAY, .array = { .elem = &packed, .len = 2 } };
        ScLayout layout = sc_layout_of(&target, &packed);
        assert(layout.size == 9 && layout.align == 1 && !layout.has_padding);
        assert(fields[0].byte_offset == 0 && fields[1].byte_offset == 1);
        assert(sc_layout_of(&target, &array).size == 18);
        ScStructField nested_fields[] = {{ .type = &byte }, { .type = &packed }};
        ScStructInfo nested_record = { .fields = nested_fields, .field_count = 2 };
        ScType nested = { .kind = SC_TY_STRUCT, .record = &nested_record };
        assert(sc_layout_of(&target, &nested).size == 10 && nested_fields[1].byte_offset == 1);

        ScAbiClass argument = sc_abi_classify(&target, &packed, false);
        ScAbiClass result = sc_abi_classify(&target, &packed, true);
        if (target.call_conv == SC_CC_SYSV_AMD64) {
            assert(argument.pass == SC_PASS_STACK_COPY && result.pass == SC_PASS_INDIRECT);
        } else if (target.call_conv == SC_CC_WIN64) {
            assert(argument.pass == SC_PASS_INDIRECT && result.pass == SC_PASS_INDIRECT);
        } else {
            assert(argument.pass == SC_PASS_DIRECT && argument.part_count == 2);
            assert(result.pass == SC_PASS_DIRECT && result.part_count == 2);
        }
        ScStructField bytes[] = {{ .type = &byte }, { .type = &byte }};
        ScStructInfo byte_record = { .fields = bytes, .field_count = 2, .is_packed = true };
        ScType byte_pair = { .kind = SC_TY_STRUCT, .record = &byte_record };
        assert(sc_abi_classify(&target, &byte_pair, false).pass == SC_PASS_DIRECT);
        assert(sc_abi_classify(&target, &byte_pair, true).pass == SC_PASS_DIRECT);
    }
    puts("PASS packed field offsets, stride and ABI classification on five target descriptions");
}

int main(void) {
    test_target_triples();
    test_struct_layout_and_padding();
    test_packed_layout_and_abi();
    puts("PASS: m1_5_target_layout_test (TargetInfo LP64/LLP64, interior/tail/recursive padding)");
    return 0;
}
