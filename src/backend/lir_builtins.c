#include "backend/lir_lower.h"

/*
 * Native lowering of the built-in functions (sema/builtins.h): each row of
 * SC_BUILTINS becomes inline LIR here, with no libc call. Syscall rows map to
 * one LIR syscall op; string, memory, printing and parsing rows expand to the
 * loops below. lir.c lowers the arguments (a slice is {ptr, len}) first, and
 * handles the rows that are no function in C either (cells, locks, threads).
 */

uint32_t lir_emit_strlen(ScLirLower *lc, uint32_t s_ptr) {
    uint32_t len_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = len_slot, .imm = 8 });
    uint32_t zero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = zero, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = len_slot, .b = zero, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t cur = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = len_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = cp, .a = s_ptr, .b = cur });
    uint32_t ch = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch, .a = cp, .size_bytes = 1, .is_unsigned = true });
    lir_jnz(lc, ch, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = cur, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = len_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = len_slot, .size_bytes = 8, .is_unsigned = true });
    return out;
}

static uint32_t lir_emit_print_int(ScLirLower *lc, uint32_t val, bool is_signed) {
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 32 });
    uint32_t pos_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = pos_slot, .imm = 8 });
    uint32_t num_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = num_slot, .imm = 8 });
    uint32_t neg_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = neg_slot, .imm = 8 });

    uint32_t c32 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c32, .imm = 32 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = pos_slot, .b = c32, .size_bytes = 8 });
    uint32_t c0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c0, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = c0, .size_bytes = 8 });

    uint32_t loop_bb = lir_add_bb(lc->fn);
    if (is_signed) {
        uint32_t is_neg = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CMP_LT, .dst = is_neg, .a = val, .b = c0 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = is_neg, .size_bytes = 8 });
        uint32_t neg_bb = lir_add_bb(lc->fn);
        uint32_t pos_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, is_neg, neg_bb, pos_bb);

        lc->cur_bb = neg_bb;
        uint32_t abs_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_NEG, .dst = abs_v, .a = val });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = abs_v, .size_bytes = 8 });
        lir_jmp(lc, loop_bb);

        lc->cur_bb = pos_bb;
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = val, .size_bytes = 8 });
        lir_jmp(lc, loop_bb);
    } else {
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = val, .size_bytes = 8 });
        lir_jmp(lc, loop_bb);
    }

    uint32_t sign_bb = lir_add_bb(lc->fn);
    uint32_t write_bb = lir_add_bb(lc->fn);

    lc->cur_bb = loop_bb;
    uint32_t cur = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = num_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t c10 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t rem = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = rem, .a = cur, .b = c10 });
    uint32_t quo = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = quo, .a = cur, .b = c10 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = quo, .size_bytes = 8 });
    uint32_t c48 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c48, .imm = '0' });
    uint32_t ch = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ch, .a = rem, .b = c48 });
    uint32_t p = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = p, .a = pos_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t c1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    uint32_t p1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = p1, .a = p, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = pos_slot, .b = p1, .size_bytes = 8 });
    uint32_t dp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = buf, .b = p1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = ch, .size_bytes = 1 });
    lir_jnz(lc, quo, loop_bb, sign_bb);

    lc->cur_bb = sign_bb;
    if (is_signed) {
        uint32_t was_neg = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = was_neg, .a = neg_slot, .size_bytes = 8 });
        uint32_t minus_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, was_neg, minus_bb, write_bb);

        lc->cur_bb = minus_bb;
        uint32_t mp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = mp, .a = pos_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t m1 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m1, .imm = 1 });
        uint32_t mp1 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = mp1, .a = mp, .b = m1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = pos_slot, .b = mp1, .size_bytes = 8 });
        uint32_t mdp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = mdp, .a = buf, .b = mp1 });
        uint32_t dash = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = dash, .imm = '-' });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = mdp, .b = dash, .size_bytes = 1 });
        lir_jmp(lc, write_bb);
    } else {
        lir_jmp(lc, write_bb);
    }

    lc->cur_bb = write_bb;
    uint32_t sp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = sp, .a = pos_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t sptr = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sptr, .a = buf, .b = sp });
    uint32_t c32b = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c32b, .imm = 32 });
    uint32_t wlen = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = wlen, .a = c32b, .b = sp });
    uint32_t ret = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = ret, .a = sptr, .b = wlen, .imm = 1 });
    return ret;
}

static uint32_t lir_emit_print_hex64(ScLirLower *lc, uint32_t val) {
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 24 });
    uint32_t c0 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c0, .imm = '0' });
    uint32_t cx = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cx, .imm = 'x' });
    uint32_t c1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = buf, .b = c0, .size_bytes = 1 });
    uint32_t p1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = p1, .a = buf, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = p1, .b = cx, .size_bytes = 1 });

    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });

    uint32_t ch_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = ch_slot, .imm = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t dig_bb = lir_add_bb(lc->fn);
    uint32_t hex_bb = lir_add_bb(lc->fn);
    uint32_t st_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t c16 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c16, .imm = 16 });
    uint32_t cond = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = c16 });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t c15 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c15, .imm = 15 });
    uint32_t rev = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = rev, .a = c15, .b = iv });
    uint32_t c2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c2, .imm = 2 });
    uint32_t sh = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHL, .dst = sh, .a = rev, .b = c2 });
    uint32_t sr = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = sr, .a = val, .b = sh });
    uint32_t nib = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = nib, .a = sr, .b = c15 });
    uint32_t c10 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t is_d = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = is_d, .a = nib, .b = c10 });
    lir_jnz(lc, is_d, dig_bb, hex_bb);

    lc->cur_bb = dig_bb;
    uint32_t dc = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dc, .a = nib, .b = c0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ch_slot, .b = dc, .size_bytes = 8 });
    lir_jmp(lc, st_bb);

    lc->cur_bb = hex_bb;
    uint32_t ca = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = ca, .imm = 'a' - 10 });
    uint32_t hc = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = hc, .a = nib, .b = ca });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ch_slot, .b = hc, .size_bytes = 8 });
    lir_jmp(lc, st_bb);

    lc->cur_bb = st_bb;
    uint32_t cv = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cv, .a = ch_slot, .size_bytes = 8 });
    uint32_t off = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = off, .a = iv, .b = c2 });
    uint32_t dp = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = buf, .b = off });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = cv, .size_bytes = 1 });
    uint32_t ni = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ni, .a = iv, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = ni, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
    uint32_t c18 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c18, .imm = 18 });
    uint32_t ret = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = ret, .a = buf, .b = c18, .imm = 1 });
    return ret;
}

/* M5c: write a short constant string to stdout; returns the byte count written. */
static uint32_t lir_write_const_str(ScLirLower *lc, const char *s) {
    uint32_t len = (uint32_t)strlen(s);
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 16 });
    for (uint32_t i = 0; i < len; ++i) {
        uint32_t ch = lir_k(lc, (unsigned char)s[i]);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, buf, i), .b = ch, .size_bytes = 1 });
    }
    uint32_t w = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w, .a = buf, .b = lir_k(lc, len), .imm = 1 });
    return w;
}

static uint32_t lir_emit_print_f64(ScLirLower *lc, uint32_t val) {
    /* Format double into a single stack buffer with 6 fixed decimal places:
     * [-]int.ffffff (or nan / [-]inf / [-]ovf), then emit one LIR_SYSCALL_WRITE
     * so error returns are never corrupted across multiple writes. */
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 40 });
    uint32_t n_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = n_slot, .imm = 8 });
    uint32_t res_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });

    uint32_t done_bb = lir_add_bb(lc->fn);
    uint32_t num_bb = lir_add_bb(lc->fn);
    uint32_t nan_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_FCMP_EQ, val, val), num_bb, nan_bb);
    lc->cur_bb = nan_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_write_const_str(lc, "nan"), .size_bytes = 8 });
    lir_jmp(lc, done_bb);

    lc->cur_bb = num_bb;
    uint32_t c0 = lir_k(lc, 0);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = n_slot, .b = c0, .size_bytes = 8 });
    uint32_t is_neg = lir_op2(lc, LIR_FCMP_LT, val, c0);
    uint32_t neg_bb = lir_add_bb(lc->fn);
    uint32_t cont_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, is_neg, neg_bb, cont_bb);

    lc->cur_bb = neg_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = buf, .b = lir_k(lc, '-'), .size_bytes = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = n_slot, .b = lir_k(lc, 1), .size_bytes = 8 });
    lir_jmp(lc, cont_bb);

    lc->cur_bb = cont_bb;
    uint32_t absv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_FABS, .dst = absv, .a = val });
    double d_scale = 1000000.0, d_half = 0.5, d_lim = 9223372036854775808.0, d_inf = __builtin_inf();
    int64_t b_scale = 0, b_half = 0, b_lim = 0, b_inf = 0;
    memcpy(&b_scale, &d_scale, sizeof b_scale);
    memcpy(&b_half, &d_half, sizeof b_half);
    memcpy(&b_lim, &d_lim, sizeof b_lim);
    memcpy(&b_inf, &d_inf, sizeof b_inf);
    uint32_t scaled = lir_op2(lc, LIR_FMUL, absv, lir_k(lc, b_scale));
    uint32_t rnded = lir_op2(lc, LIR_FADD, scaled, lir_k(lc, b_half));

    uint32_t in_range_bb = lir_add_bb(lc->fn);
    uint32_t big_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_FCMP_GE, rnded, lir_k(lc, b_lim)), big_bb, in_range_bb);

    lc->cur_bb = big_bb;
    uint32_t inf_bb = lir_add_bb(lc->fn);
    uint32_t ovf_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_FCMP_EQ, absv, lir_k(lc, b_inf)), inf_bb, ovf_bb);

    lc->cur_bb = inf_bb;
    {
        uint32_t n = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = n, .a = n_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t dst = lir_op2(lc, LIR_ADD, buf, n);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dst, .b = lir_k(lc, 'i'), .size_bytes = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, dst, 1), .b = lir_k(lc, 'n'), .size_bytes = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, dst, 2), .b = lir_k(lc, 'f'), .size_bytes = 1 });
        uint32_t w = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w, .a = buf, .b = lir_op2(lc, LIR_ADD, n, lir_k(lc, 3)), .imm = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = w, .size_bytes = 8 });
        lir_jmp(lc, done_bb);
    }

    lc->cur_bb = ovf_bb;
    {
        uint32_t n = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = n, .a = n_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t dst = lir_op2(lc, LIR_ADD, buf, n);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dst, .b = lir_k(lc, 'o'), .size_bytes = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, dst, 1), .b = lir_k(lc, 'v'), .size_bytes = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, dst, 2), .b = lir_k(lc, 'f'), .size_bytes = 1 });
        uint32_t w = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w, .a = buf, .b = lir_op2(lc, LIR_ADD, n, lir_k(lc, 3)), .imm = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = w, .size_bytes = 8 });
        lir_jmp(lc, done_bb);
    }

    lc->cur_bb = in_range_bb;
    uint32_t total_u = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_F2I, .dst = total_u, .a = rnded });
    uint32_t c1m = lir_k(lc, 1000000);
    uint32_t ipart = lir_op2(lc, LIR_UDIV, total_u, c1m);
    uint32_t fpart = lir_op2(lc, LIR_UREM, total_u, c1m);

    uint32_t digits = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = digits, .imm = 24 });
    uint32_t nd_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = nd_slot, .imm = 8 });
    uint32_t ip_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = ip_slot, .imm = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = nd_slot, .b = lir_k(lc, 0), .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ip_slot, .b = ipart, .size_bytes = 8 });

    uint32_t dig_bb = lir_add_bb(lc->fn);
    uint32_t copy_cond_bb = lir_add_bb(lc->fn);
    uint32_t copy_body_bb = lir_add_bb(lc->fn);
    uint32_t frac_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, dig_bb);

    lc->cur_bb = dig_bb;
    {
        uint32_t cur = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = ip_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t c10 = lir_k(lc, 10);
        uint32_t rem = lir_op2(lc, LIR_UREM, cur, c10);
        uint32_t quo = lir_op2(lc, LIR_UDIV, cur, c10);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ip_slot, .b = quo, .size_bytes = 8 });
        uint32_t ch = lir_op2(lc, LIR_ADD, rem, lir_k(lc, '0'));
        uint32_t nd = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = nd, .a = nd_slot, .size_bytes = 8, .is_unsigned = true });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, digits, nd), .b = ch, .size_bytes = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = nd_slot, .b = lir_op2(lc, LIR_ADD, nd, lir_k(lc, 1)), .size_bytes = 8 });
        lir_jnz(lc, quo, dig_bb, copy_cond_bb);
    }

    lc->cur_bb = copy_cond_bb;
    {
        uint32_t nd = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = nd, .a = nd_slot, .size_bytes = 8, .is_unsigned = true });
        lir_jnz(lc, nd, copy_body_bb, frac_bb);
    }

    lc->cur_bb = copy_body_bb;
    {
        uint32_t nd = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = nd, .a = nd_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t nd1 = lir_op2(lc, LIR_SUB, nd, lir_k(lc, 1));
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = nd_slot, .b = nd1, .size_bytes = 8 });
        uint32_t ch = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch, .a = lir_op2(lc, LIR_ADD, digits, nd1), .size_bytes = 1, .is_unsigned = true });
        uint32_t n = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = n, .a = n_slot, .size_bytes = 8, .is_unsigned = true });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, buf, n), .b = ch, .size_bytes = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = n_slot, .b = lir_op2(lc, LIR_ADD, n, lir_k(lc, 1)), .size_bytes = 8 });
        lir_jmp(lc, copy_cond_bb);
    }

    lc->cur_bb = frac_bb;
    {
        uint32_t n = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = n, .a = n_slot, .size_bytes = 8, .is_unsigned = true });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, buf, n), .b = lir_k(lc, '.'), .size_bytes = 1 });
        uint32_t frac_base = lir_op2(lc, LIR_ADD, buf, lir_op2(lc, LIR_ADD, n, lir_k(lc, 1)));
        uint32_t fslot = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = fslot, .imm = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fslot, .b = fpart, .size_bytes = 8 });
        uint32_t c10 = lir_k(lc, 10);
        uint32_t c48 = lir_k(lc, '0');
        for (int d = 5; d >= 0; --d) {
            uint32_t cur = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = fslot, .size_bytes = 8, .is_unsigned = true });
            uint32_t rem = lir_op2(lc, LIR_UREM, cur, c10);
            uint32_t quo = lir_op2(lc, LIR_UDIV, cur, c10);
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fslot, .b = quo, .size_bytes = 8 });
            uint32_t ch = lir_op2(lc, LIR_ADD, rem, c48);
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, frac_base, (uint32_t)d), .b = ch, .size_bytes = 1 });
        }
        uint32_t total_len = lir_op2(lc, LIR_ADD, n, lir_k(lc, 7));
        uint32_t w = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w, .a = buf, .b = total_len, .imm = 1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = w, .size_bytes = 8 });
        lir_jmp(lc, done_bb);
    }

    lc->cur_bb = done_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
    return out;
}

static void lir_emit_dyn_memcpy(ScLirLower *lc, uint32_t dst_ptr, uint32_t src_ptr, uint32_t n) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = n });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t sp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sp, .a = src_ptr, .b = iv });
    uint32_t byte_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = byte_v, .a = sp, .size_bytes = 1, .is_unsigned = true });
    uint32_t dp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = dst_ptr, .b = iv });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = byte_v, .size_bytes = 1 });
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
}

static void lir_emit_dyn_memset(ScLirLower *lc, uint32_t dst_ptr, uint32_t val, uint32_t n) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = n });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t dp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = dst_ptr, .b = iv });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = val, .size_bytes = 1 });
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
}

static uint32_t lir_emit_dyn_memcmp(ScLirLower *lc, uint32_t a_ptr, uint32_t b_ptr, uint32_t n) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t res_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = z, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t diff_bb = lir_add_bb(lc->fn);
    uint32_t step_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = n });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t ap = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ap, .a = a_ptr, .b = iv });
    uint32_t av = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = av, .a = ap, .size_bytes = 1, .is_unsigned = true });
    uint32_t bp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = bp, .a = b_ptr, .b = iv });
    uint32_t bv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bv, .a = bp, .size_bytes = 1, .is_unsigned = true });
    uint32_t diff = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = diff, .a = av, .b = bv });
    lir_jnz(lc, diff, diff_bb, step_bb);

    lc->cur_bb = diff_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = diff, .size_bytes = 8 });
    lir_jmp(lc, x_bb);

    lc->cur_bb = step_bb;
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
    return out;
}

static uint32_t lir_emit_str_eq(ScLirLower *lc, uint32_t a_ptr, uint32_t b_ptr) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t res_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = z, .size_bytes = 8 });

    uint32_t loop_bb = lir_add_bb(lc->fn);
    uint32_t eq_bb = lir_add_bb(lc->fn);
    uint32_t step_bb = lir_add_bb(lc->fn);
    uint32_t hit_bb = lir_add_bb(lc->fn);
    uint32_t exit_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, loop_bb);

    lc->cur_bb = loop_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t ap = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ap, .a = a_ptr, .b = iv });
    uint32_t av = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = av, .a = ap, .size_bytes = 1, .is_unsigned = true });
    uint32_t bp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = bp, .a = b_ptr, .b = iv });
    uint32_t bv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bv, .a = bp, .size_bytes = 1, .is_unsigned = true });
    uint32_t same = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = same, .a = av, .b = bv });
    lir_jnz(lc, same, eq_bb, exit_bb);

    lc->cur_bb = eq_bb;
    lir_jnz(lc, av, step_bb, hit_bb);

    lc->cur_bb = hit_bb;
    uint32_t c1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = c1, .size_bytes = 8 });
    lir_jmp(lc, exit_bb);

    lc->cur_bb = step_bb;
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = exit_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
    return out;
}

static uint32_t lir_emit_parse_i64(ScLirLower *lc, uint32_t s_ptr) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t neg_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = neg_slot, .imm = 8 });
    uint32_t acc_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = acc_slot, .imm = 8 });

    uint32_t c0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c0, .imm = 0 });
    uint32_t c1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = c0, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = c0, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = acc_slot, .b = c0, .size_bytes = 8 });

    /* Check leading '-' or '+' */
    uint32_t ch0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch0, .a = s_ptr, .size_bytes = 1, .is_unsigned = true });
    uint32_t cminus = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cminus, .imm = '-' });
    uint32_t is_m = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = is_m, .a = ch0, .b = cminus });

    uint32_t m_bb = lir_add_bb(lc->fn);
    uint32_t chk_p_bb = lir_add_bb(lc->fn);
    uint32_t p_bb = lir_add_bb(lc->fn);
    uint32_t loop_bb = lir_add_bb(lc->fn);
    uint32_t body_bb = lir_add_bb(lc->fn);
    uint32_t done_bb = lir_add_bb(lc->fn);
    uint32_t neg_bb = lir_add_bb(lc->fn);
    uint32_t exit_bb = lir_add_bb(lc->fn);

    lir_jnz(lc, is_m, m_bb, chk_p_bb);

    lc->cur_bb = m_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = c1, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = c1, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = chk_p_bb;
    uint32_t cplus = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cplus, .imm = '+' });
    uint32_t is_p = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = is_p, .a = ch0, .b = cplus });
    lir_jnz(lc, is_p, p_bb, loop_bb);

    lc->cur_bb = p_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = c1, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = loop_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = cp, .a = s_ptr, .b = iv });
    uint32_t ch = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch, .a = cp, .size_bytes = 1, .is_unsigned = true });
    uint32_t czero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = czero, .imm = '0' });
    uint32_t dig = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = dig, .a = ch, .b = czero });
    uint32_t c10 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t is_d = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = is_d, .a = dig, .b = c10 });
    lir_jnz(lc, is_d, body_bb, done_bb);

    lc->cur_bb = body_bb;
    uint32_t acc = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = acc, .a = acc_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t mul10 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = mul10, .a = acc, .b = c10 });
    uint32_t nacc = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nacc, .a = mul10, .b = dig });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = acc_slot, .b = nacc, .size_bytes = 8 });
    uint32_t ni = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ni, .a = iv, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = ni, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = done_bb;
    uint32_t was_neg = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = was_neg, .a = neg_slot, .size_bytes = 8 });
    lir_jnz(lc, was_neg, neg_bb, exit_bb);

    lc->cur_bb = neg_bb;
    uint32_t fv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = fv, .a = acc_slot, .size_bytes = 8 });
    uint32_t nfv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_NEG, .dst = nfv, .a = fv });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = acc_slot, .b = nfv, .size_bytes = 8 });
    lir_jmp(lc, exit_bb);

    lc->cur_bb = exit_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = acc_slot, .size_bytes = 8 });
    return out;
}

uint32_t lir_lower_builtin(ScLirLower *lc, const ScBuiltin *bi, const ScExpr *e, const uint32_t *args, uint32_t r) {
    switch (bi->id) {
    case SC_BI_WRITE_STDOUT: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = r, .a = args[0], .b = args[1], .imm = 1 });
        return r;
    }
    case SC_BI_WRITE_STDERR: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = r, .a = args[0], .b = args[1], .imm = 2 });
        return r;
    }
    case SC_BI_READ_STDIN: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_READ, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_ALLOC_PAGES:
    case SC_BI_FREE_PAGES: {
        sc_diag_error(lc->diag, "SC0806", e->span,
                      "unchecked page lifetime built-ins are disabled; use `arena A`");
        lc->unsupported = true;
        lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
        return r;
    }
    case SC_BI_EXIT: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_EXIT, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_CLOCK_NS: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_CLOCK_NS, .dst = r });
        return r;
    }
    case SC_BI_STRLEN: {
        return lir_emit_strlen(lc, args[0]);
    }
    case SC_BI_PRINT: {
        uint32_t slen = lir_emit_strlen(lc, args[0]);
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = r, .a = args[0], .b = slen, .imm = 1 });
        return r;
    }
    case SC_BI_PRINT_I64: {
        return lir_emit_print_int(lc, args[0], true);
    }
    case SC_BI_PRINT_U64: {
        return lir_emit_print_int(lc, args[0], false);
    }
    case SC_BI_PRINT_HEX64: {
        return lir_emit_print_hex64(lc, args[0]);
    }
    case SC_BI_PRINT_F64: {
        return lir_emit_print_f64(lc, args[0]);
    }
    case SC_BI_MEMCPY: {
        lir_emit_dyn_memcpy(lc, args[0], args[1], args[2]);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
        return r;
    }
    case SC_BI_MEMSET: {
        lir_emit_dyn_memset(lc, args[0], args[1], args[2]);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
        return r;
    }
    case SC_BI_MEMCMP: {
        return lir_emit_dyn_memcmp(lc, args[0], args[1], args[2]);
    }
    case SC_BI_OPEN_READ: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_OPENAT, .dst = r, .a = args[0], .imm = 0 });
        return r;
    }
    case SC_BI_OPEN_WRITE: {
        /* Linux O_WRONLY|O_CREAT|O_TRUNC = 0x241 on both x86-64 and AArch64 */
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_OPENAT, .dst = r, .a = args[0], .imm = 0x241 });
        return r;
    }
    case SC_BI_READ_FD: {
        uint32_t *len_arg = sc_arena_alloc_array(lc->arena, uint32_t, 1);
        len_arg[0] = args[2];
        lir_emit(lc, (ScLirInst){
            .op = LIR_SYSCALL_READ_FD, .dst = r, .a = args[0], .b = args[1],
            .args = len_arg, .arg_count = 1,
        });
        return r;
    }
    case SC_BI_WRITE_FD: {
        uint32_t *len_arg = sc_arena_alloc_array(lc->arena, uint32_t, 1);
        len_arg[0] = args[2];
        lir_emit(lc, (ScLirInst){
            .op = LIR_SYSCALL_WRITE_FD, .dst = r, .a = args[0], .b = args[1],
            .args = len_arg, .arg_count = 1,
        });
        return r;
    }
    case SC_BI_CLOSE_FD: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_CLOSE, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_UNLINK: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_UNLINKAT, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_RENAME: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_RENAMEAT2, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_CLZ64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_CLZ64, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_CTZ64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_CTZ64, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_BSWAP64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_BSWAP64, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_ROTL64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_ROTL64, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_ROTR64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_ROTR64, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_ABS_I64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_ABS_I64, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_MIN_I64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_MIN_I64, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_MAX_I64: {
        lir_emit(lc, (ScLirInst){ .op = LIR_MAX_I64, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_CLAMP_I64: {
        uint32_t hi_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_MAX_I64, .dst = hi_v, .a = args[0], .b = args[1] });
        lir_emit(lc, (ScLirInst){ .op = LIR_MIN_I64, .dst = r, .a = hi_v, .b = args[2] });
        return r;
    }
    case SC_BI_FNV1A64: {
        uint32_t i_slot = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
        uint32_t h_slot = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = h_slot, .imm = 8 });
        uint32_t z = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
        uint32_t init_h = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = init_h, .imm = (int64_t)0xcbf29ce484222325ULL });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = h_slot, .b = init_h, .size_bytes = 8 });

        uint32_t c_bb = lir_add_bb(lc->fn);
        uint32_t b_bb = lir_add_bb(lc->fn);
        uint32_t x_bb = lir_add_bb(lc->fn);
        lir_jmp(lc, c_bb);

        lc->cur_bb = c_bb;
        uint32_t iv = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t cond = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = args[1] });
        lir_jnz(lc, cond, b_bb, x_bb);

        lc->cur_bb = b_bb;
        uint32_t bp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = bp, .a = args[0], .b = iv });
        uint32_t bv = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bv, .a = bp, .size_bytes = 1, .is_unsigned = true });
        uint32_t hv = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = hv, .a = h_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t xh = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_XOR, .dst = xh, .a = hv, .b = bv });
        uint32_t prime = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = prime, .imm = (int64_t)0x00000100000001b3ULL });
        uint32_t nh = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = nh, .a = xh, .b = prime });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = h_slot, .b = nh, .size_bytes = 8 });
        uint32_t c1 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
        uint32_t ni = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ni, .a = iv, .b = c1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = ni, .size_bytes = 8 });
        lir_jmp(lc, c_bb);

        lc->cur_bb = x_bb;
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = r, .a = h_slot, .size_bytes = 8, .is_unsigned = true });
        return r;
    }
    case SC_BI_SQRT: {
        lir_emit(lc, (ScLirInst){ .op = LIR_FSQRT, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_FABS: {
        lir_emit(lc, (ScLirInst){ .op = LIR_FABS, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_STR_EQ: {
        return lir_emit_str_eq(lc, args[0], args[1]);
    }
    case SC_BI_PARSE_I64: {
        return lir_emit_parse_i64(lc, args[0]);
    }
    case SC_BI_GETPID: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_GETPID, .dst = r });
        return r;
    }
    case SC_BI_GETRANDOM: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_GETRANDOM, .dst = r, .a = args[0], .b = args[1] });
        return r;
    }
    case SC_BI_SLEEP_MS: {
        uint32_t res_slot = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
        uint32_t max_ms = lir_k(lc, INT64_MAX / 1000000LL);
        uint32_t too_big = lir_op2(lc, LIR_UCMP_GT, args[0], max_ms);
        uint32_t bad_bb = lir_add_bb(lc->fn);
        uint32_t ok_bb = lir_add_bb(lc->fn);
        uint32_t done_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, too_big, bad_bb, ok_bb);

        lc->cur_bb = bad_bb;
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_k(lc, -1), .size_bytes = 8 });
        lir_jmp(lc, done_bb);

        lc->cur_bb = ok_bb;
        uint32_t c1000 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1000, .imm = 1000 });
        uint32_t c1m = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1m, .imm = 1000000 });
        uint32_t sec = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = sec, .a = args[0], .b = c1000 });
        uint32_t rem = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = rem, .a = args[0], .b = c1000 });
        uint32_t nsec = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = nsec, .a = rem, .b = c1m });
        uint32_t ts = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = ts, .imm = 16 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ts, .b = sec, .size_bytes = 8 });
        uint32_t c8 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c8, .imm = 8 });
        uint32_t ts8 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ts8, .a = ts, .b = c8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ts8, .b = nsec, .size_bytes = 8 });
        uint32_t sr = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_NANOSLEEP, .dst = sr, .a = ts });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = sr, .size_bytes = 8 });
        lir_jmp(lc, done_bb);

        lc->cur_bb = done_bb;
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = r, .a = res_slot, .size_bytes = 8 });
        return r;
    }
    case SC_BI_POPCOUNT64: {
        /* Branchless O(1) SWAR 64-bit popcount */
        uint32_t x = args[0];
        uint32_t c1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
        uint32_t c2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c2, .imm = 2 });
        uint32_t c4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c4, .imm = 4 });
        uint32_t c56 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c56, .imm = 56 });
        uint32_t m1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m1, .imm = (int64_t)0x5555555555555555ULL });
        uint32_t m2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m2, .imm = (int64_t)0x3333333333333333ULL });
        uint32_t m4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m4, .imm = (int64_t)0x0F0F0F0F0F0F0F0FULL });
        uint32_t h01 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = h01, .imm = (int64_t)0x0101010101010101ULL });
        uint32_t t1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = t1, .a = x, .b = c1 });
        uint32_t t2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = t2, .a = t1, .b = m1 });
        uint32_t x1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = x1, .a = x, .b = t2 });
        uint32_t t3 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = t3, .a = x1, .b = m2 });
        uint32_t t4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = t4, .a = x1, .b = c2 });
        uint32_t t5 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = t5, .a = t4, .b = m2 });
        uint32_t x2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = x2, .a = t3, .b = t5 });
        uint32_t t6 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = t6, .a = x2, .b = c4 });
        uint32_t t7 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = t7, .a = x2, .b = t6 });
        uint32_t x3 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = x3, .a = t7, .b = m4 });
        uint32_t x4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = x4, .a = x3, .b = h01 });
        lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = r, .a = x4, .b = c56 });
        return r;
    }
    case SC_BI_CKD_ADD:
    case SC_BI_CKD_SUB:
    case SC_BI_CKD_MUL: {
        /* Exact C23 <stdckdint.h> infinite-precision semantics across all signed
         * and unsigned widths (8..64 bits) and mixed operand/result signedness.
         * Represent operands as a = sa*2^64 + ua, b = sb*2^64 + ub with
         * sa, sb in {0, -1}, compute exact mathematical (hi, lo) such that
         * M = hi*2^64 + lo, store truncated lo into *result, and return
         * (lo != canon_lo) || (hi != expected_hi). */
        const ScType *pt = e->call.args[0]->ty;
        const ScType *rt = (pt != nullptr && pt->kind == SC_TY_PTR && pt->ptr.inner != nullptr)
                               ? pt->ptr.inner
                               : lc->sema->ty_i64;
        ScCType rct = sc_ctype_of_type(lc->target, rt);
        ScCType act = sc_ctype_of_type(lc->target, e->call.args[1]->ty);
        ScCType bct = sc_ctype_of_type(lc->target, e->call.args[2]->ty);
        uint8_t r_sz = (rct.bits >= 8 && rct.bits <= 64) ? (uint8_t)(rct.bits / 8U) : 8;
        uint8_t a_sz = (act.bits >= 8 && act.bits <= 64) ? (uint8_t)(act.bits / 8U) : 8;
        uint8_t b_sz = (bct.bits >= 8 && bct.bits <= 64) ? (uint8_t)(bct.bits / 8U) : 8;

        uint32_t ua = args[1];
        if (a_sz < 8) {
            uint32_t ext = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_EXTEND, .dst = ext, .a = ua,
                                      .size_bytes = a_sz, .is_unsigned = act.is_u });
            ua = ext;
        }
        uint32_t ub = args[2];
        if (b_sz < 8) {
            uint32_t ext = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_EXTEND, .dst = ext, .a = ub,
                                      .size_bytes = b_sz, .is_unsigned = bct.is_u });
            ub = ext;
        }

        uint32_t c63 = lir_k(lc, 63);
        uint32_t sa = act.is_u ? lir_k(lc, 0) : lir_op2(lc, LIR_SAR, ua, c63);
        uint32_t sb = bct.is_u ? lir_k(lc, 0) : lir_op2(lc, LIR_SAR, ub, c63);

        uint32_t lo = lir_new_vreg(lc->fn);
        uint32_t aux = lir_new_vreg(lc->fn);
        uint32_t hi = SC_VREG_NONE;
        if (bi->id == SC_BI_CKD_ADD) {
            lir_emit(lc, (ScLirInst){ .op = LIR_CKD_ADD, .dst = aux, .dst2 = lo,
                                      .a = ua, .b = ub, .is_unsigned = true });
            hi = lir_op2(lc, LIR_ADD, lir_op2(lc, LIR_ADD, sa, sb), aux);
        } else if (bi->id == SC_BI_CKD_SUB) {
            lir_emit(lc, (ScLirInst){ .op = LIR_CKD_SUB, .dst = aux, .dst2 = lo,
                                      .a = ua, .b = ub, .is_unsigned = true });
            hi = lir_op2(lc, LIR_SUB, lir_op2(lc, LIR_SUB, sa, sb), aux);
        } else {
            lir_emit(lc, (ScLirInst){ .op = LIR_CKD_MUL, .dst = aux, .dst2 = lo,
                                      .a = ua, .b = ub, .is_unsigned = true });
            uint32_t adj_a = lir_op2(lc, LIR_AND, sa, ub);
            uint32_t adj_b = lir_op2(lc, LIR_AND, sb, ua);
            hi = lir_op2(lc, LIR_SUB, lir_op2(lc, LIR_SUB, aux, adj_a), adj_b);
        }

        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = args[0], .b = lo, .size_bytes = r_sz });

        uint32_t canon_lo = lo;
        if (r_sz < 8) {
            canon_lo = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_EXTEND, .dst = canon_lo, .a = lo,
                                      .size_bytes = r_sz, .is_unsigned = rct.is_u });
        }
        uint32_t expected_hi = rct.is_u ? lir_k(lc, 0) : lir_op2(lc, LIR_SAR, canon_lo, c63);
        uint32_t lo_mismatch = lir_op2(lc, LIR_CMP_NE, lo, canon_lo);
        uint32_t hi_mismatch = lir_op2(lc, LIR_CMP_NE, hi, expected_hi);
        lir_emit(lc, (ScLirInst){ .op = LIR_OR, .dst = r, .a = lo_mismatch, .b = hi_mismatch });
        return r;
    }
    /* lir.c lowers these itself: they do not take their arguments as scalars. */
    case SC_BI_CELL_GET:
    case SC_BI_CELL_REPLACE:
    case SC_BI_CELL_SET:
    case SC_BI_LOCK_ACQUIRE:
    case SC_BI_LOCK_RELEASE:
    case SC_BI_LOCK_UNLOCK:
    case SC_BI_MUTEX_LOCK:
    case SC_BI_MUTEX_UNLOCK:
    case SC_BI_THREAD_DROP_HANDLE:
    case SC_BI_THREAD_JOIN:
    case SC_BI_THREAD_SCOPE:
    case SC_BI_THREAD_SCOPE_DROP:
    case SC_BI_THREAD_SCOPE_SPAWN:
    case SC_BI_THREAD_SPAWN:
    case SC_BI_NONE: break;
    }
    abort();
}
