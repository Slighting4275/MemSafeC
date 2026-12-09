#include "backend/lir_lower.h"

/*
 * Native lowering of the built-in functions (sema/builtins.h): each row of
 * SC_BUILTINS becomes inline LIR here, with no libc call. Syscall rows map to
 * one LIR syscall op; string, memory, printing and parsing rows expand to the
 * loops below. lir.c lowers the arguments (a slice is {ptr, len}) and calls
 * lir_lower_builtin once the row and its arity match.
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
    /* Format double with 6 fixed decimal places: [-]int.ffffff
     * M5c: this algorithm is the specification (include/safec23.h mirrors it):
     * NaN prints "nan"; when |v| * 1e6 + 0.5 >= 2^63, infinities print "[-]inf"
     * and finite values outside the fixed-point range print "[-]ovf". */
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

    uint32_t fzero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = fzero, .imm = 0 });
    uint32_t is_neg = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_FCMP_LT, .dst = is_neg, .a = val, .b = fzero });

    uint32_t neg_bb = lir_add_bb(lc->fn);
    uint32_t cont_bb = lir_add_bb(lc->fn);
    uint32_t tot_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = tot_slot, .imm = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = tot_slot, .b = fzero, .size_bytes = 8 });
    lir_jnz(lc, is_neg, neg_bb, cont_bb);

    lc->cur_bb = neg_bb;
    uint32_t mbuf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = mbuf, .imm = 8 });
    uint32_t mdash = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = mdash, .imm = '-' });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = mbuf, .b = mdash, .size_bytes = 1 });
    uint32_t c1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    uint32_t mw = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = mw, .a = mbuf, .b = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = tot_slot, .b = mw, .size_bytes = 8 });
    lir_jmp(lc, cont_bb);

    lc->cur_bb = cont_bb;
    uint32_t absv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_FABS, .dst = absv, .a = val });
    /* Scale by 1000000.0 + 0.5 and round to nearest integer micro-units */
    double d_scale = 1000000.0;
    double d_half = 0.5;
    int64_t b_scale = 0, b_half = 0;
    memcpy(&b_scale, &d_scale, sizeof(b_scale));
    memcpy(&b_half, &d_half, sizeof(b_half));
    uint32_t v_scale = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = v_scale, .imm = b_scale });
    uint32_t v_half = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = v_half, .imm = b_half });
    uint32_t scaled = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_FMUL, .dst = scaled, .a = absv, .b = v_scale });
    uint32_t rnded = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_FADD, .dst = rnded, .a = scaled, .b = v_half });
    {
        double d_lim = 9223372036854775808.0, d_inf = __builtin_inf();
        int64_t b_lim = 0, b_inf = 0;
        memcpy(&b_lim, &d_lim, sizeof b_lim);
        memcpy(&b_inf, &d_inf, sizeof b_inf);
        uint32_t in_range_bb = lir_add_bb(lc->fn);
        uint32_t big_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, lir_op2(lc, LIR_FCMP_GE, rnded, lir_k(lc, b_lim)), big_bb, in_range_bb);
        lc->cur_bb = big_bb;
        uint32_t inf_bb = lir_add_bb(lc->fn);
        uint32_t ovf_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, lir_op2(lc, LIR_FCMP_EQ, absv, lir_k(lc, b_inf)), inf_bb, ovf_bb);
        lc->cur_bb = inf_bb;
        uint32_t wi = lir_write_const_str(lc, "inf");
        uint32_t pi = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = pi, .a = tot_slot, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_op2(lc, LIR_ADD, pi, wi), .size_bytes = 8 });
        lir_jmp(lc, done_bb);
        lc->cur_bb = ovf_bb;
        uint32_t wo = lir_write_const_str(lc, "ovf");
        uint32_t po = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = po, .a = tot_slot, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_op2(lc, LIR_ADD, po, wo), .size_bytes = 8 });
        lir_jmp(lc, done_bb);
        lc->cur_bb = in_range_bb;
    }
    uint32_t total_u = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_F2I, .dst = total_u, .a = rnded });

    uint32_t c1m = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1m, .imm = 1000000 });
    uint32_t ipart = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = ipart, .a = total_u, .b = c1m });
    uint32_t fpart = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = fpart, .a = total_u, .b = c1m });

    uint32_t w_int = lir_emit_print_int(lc, ipart, false);

    /* Format ".ffffff" (7 bytes) on stack */
    uint32_t fbuf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = fbuf, .imm = 16 });
    uint32_t cdot = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cdot, .imm = '.' });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fbuf, .b = cdot, .size_bytes = 1 });

    uint32_t fslot = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = fslot, .imm = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fslot, .b = fpart, .size_bytes = 8 });
    uint32_t c10 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t c48 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c48, .imm = '0' });
    for (int d = 6; d >= 1; --d) {
        uint32_t cur = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = fslot, .size_bytes = 8, .is_unsigned = true });
        uint32_t rem = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = rem, .a = cur, .b = c10 });
        uint32_t quo = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = quo, .a = cur, .b = c10 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fslot, .b = quo, .size_bytes = 8 });
        uint32_t ch = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ch, .a = rem, .b = c48 });
        uint32_t cd = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cd, .imm = d });
        uint32_t dp = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = fbuf, .b = cd });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = ch, .size_bytes = 1 });
    }
    uint32_t c7 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c7, .imm = 7 });
    uint32_t w_frac = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w_frac, .a = fbuf, .b = c7, .imm = 1 });

    uint32_t prev = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = prev, .a = tot_slot, .size_bytes = 8 });
    uint32_t sum1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sum1, .a = prev, .b = w_int });
    uint32_t sum2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sum2, .a = sum1, .b = w_frac });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = sum2, .size_bytes = 8 });
    lir_jmp(lc, done_bb);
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
    case SC_BI_ALLOC_PAGES: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_MMAP, .dst = r, .a = args[0] });
        return r;
    }
    case SC_BI_FREE_PAGES: {
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_MUNMAP, .dst = r, .a = args[0], .b = args[1] });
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
        lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_NANOSLEEP, .dst = r, .a = ts });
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
        ScLirOp cop = bi->id == SC_BI_CKD_ADD ? LIR_CKD_ADD
                      : (bi->id == SC_BI_CKD_SUB ? LIR_CKD_SUB : LIR_CKD_MUL);
        uint32_t res_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = cop, .dst = r, .dst2 = res_v, .a = args[1], .b = args[2] });
        const ScType *pt = e->call.args[0]->ty;
        uint8_t sz = (pt != nullptr && pt->kind == SC_TY_PTR)
                         ? lir_scalar_size(lc->target, pt->ptr.inner)
                         : 8;
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = args[0], .b = res_v, .size_bytes = sz });
        return r;
    }
    }
}
