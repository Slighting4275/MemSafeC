/* The shared LIR def and use counts in src/backend/cfg.c, checked on a hand-built function. */
#include <stdio.h>

#include "backend/cfg.h"

static unsigned failures;

static void expect(bool ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", what);
        ++failures;
    }
}

static ScLirInst inst(ScLirOp op, uint32_t dst, uint32_t a, uint32_t b) {
    return (ScLirInst){ .op = op, .dst = dst, .dst2 = SC_VREG_NONE, .a = a, .b = b };
}

int main(void) {
    const uint32_t none = SC_VREG_NONE;
    uint32_t call_args[] = { 5, 0 };

    ScLirInst first[7];
    first[0] = inst(LIR_CONST, 0, none, none);
    first[0].imm = 4;
    first[1] = inst(LIR_CONST, 1, none, none);
    first[1].mutable_def = true;
    first[2] = inst(LIR_ADD, 2, 0, 0);
    first[3] = inst(LIR_CKD_ADD, 3, 2, 1);
    first[3].dst2 = 4;
    first[4] = inst(LIR_CONST, 0, none, none);
    first[4].is_dead = true;
    first[5] = inst(LIR_LOAD, 5, 2, none);
    first[5].sel.reads_index = true; /* as AArch64 selection marks an indexed load */
    first[5].sel.index = 1;
    first[6] = inst(LIR_CALL, none, none, none);
    first[6].args = call_args;
    first[6].arg_count = 2;

    ScLirInst second[1] = { inst(LIR_COPY, 1, 4, none) };

    ScLirBlock blocks[2] = {
        { .id = 0, .insts = first, .inst_count = 7,
          .term = { .kind = LIR_TERM_JNZ, .cond = 3, .target = 1, .false_target = 1,
                    .ret_val = none, .ret_val2 = none } },
        { .id = 1, .insts = second, .inst_count = 1,
          .term = { .kind = LIR_TERM_RET, .cond = none, .ret_val = 6, .ret_val2 = none } },
    };
    ScLirFunc fn = { .vreg_count = 8, .blocks = blocks, .block_count = 2 };

    ScArena arena;
    sc_arena_init(&arena, 0);
    const ScLirValue *v = sc_lir_values(&arena, &fn);

    expect(v[0].defs == 1 && v[0].uses == 3, "v0: a dead write is not counted; both ADD operands and a call argument are");
    expect(sc_lir_single_def(&fn, v, 0) == &first[0], "v0: its one definition is the live CONST");
    expect(v[1].defs == 3, "v1: a mutable write counts twice and a later copy once");
    expect(v[1].uses == 2, "v1: the CKD operand and a selected index operand are reads");
    expect(v[1].block == 1 && v[1].index == 0, "v1: block and index place the last write");
    expect(sc_lir_single_def(&fn, v, 1) == nullptr, "v1: no single definition");
    expect(v[2].defs == 1 && v[2].uses == 2, "v2: read by CKD and LOAD");
    expect(v[3].defs == 1 && v[3].uses == 1, "v3: a JNZ condition is a read");
    expect(v[4].defs == 1 && v[4].uses == 1, "v4: a dst2 write counts once");
    expect(sc_lir_single_def(&fn, v, 4) == &first[3], "v4: its definition is the CKD that writes dst2");
    expect(v[5].defs == 1 && v[5].uses == 1, "v5: read as a call argument");
    expect(v[6].defs == 0 && v[6].uses == 1, "v6: a returned value is a read");
    expect(v[7].defs == 0 && v[7].uses == 0, "v7: untouched");
    expect(sc_lir_single_def(&fn, v, none) == nullptr, "SC_VREG_NONE has no definition");

    first[2].is_dead = true;
    ScLirValue again[8];
    sc_lir_count_values(&fn, again);
    expect(again[0].uses == 1 && again[2].defs == 0, "recounting sees a write that became dead");

    sc_arena_destroy(&arena);
    if (failures != 0) return 1;
    puts("PASS LIR def and use counts");
    return 0;
}
