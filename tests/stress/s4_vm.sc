/* M5d stress: a stack VM over a tagged-union value type. Variant reads are
 * guarded by plain `if (v.tag == ...)`: the tag-narrowing checker does not
 * narrow through `&&` or `?:` (conservative, tracked as a usability gap). */
#include <stdint.h>
#include <stddef.h>

static double val_real(struct Value v) {
    if (v.tag == VK_INT) {
        return (double)v.i;
    }
    if (v.tag == VK_REAL) {
        return v.r;
    }
    return 0.0;
}

static struct Value val_add(struct Value a, struct Value b) {
    if (a.tag == VK_INT) {
        if (b.tag == VK_INT) {
            return (struct Value){ .tag = VK_INT, .i = (int64_t)((uint64_t)a.i + (uint64_t)b.i) };
        }
    }
    return (struct Value){ .tag = VK_REAL, .r = val_real(a) + val_real(b) };
}

static struct Value val_mul(struct Value a, struct Value b) {
    if (a.tag == VK_INT) {
        if (b.tag == VK_INT) {
            return (struct Value){ .tag = VK_INT, .i = (int64_t)((uint64_t)a.i * (uint64_t)b.i) };
        }
    }
    return (struct Value){ .tag = VK_REAL, .r = val_real(a) * val_real(b) };
}

static uint64_t val_bits(struct Value v) {
    if (v.tag == VK_INT) {
        return (uint64_t)v.i;
    }
    return sc_bit_cast(uint64_t, val_real(v)) ^ 0x8000U;
}
static uint64_t vm_run(const struct Insn[_Slice] code) {
    struct Value stack[64] = {};
    size_t sp = 0;
    uint64_t trace = 0;
    for (size_t pc = 0; pc < code.len; ++pc) {
        struct Insn in = code[pc];
        switch (in.op) {
            case OP_PUSH_INT:
                if (sp < 64) {
                    stack[sp] = (struct Value){ .tag = VK_INT, .i = in.imm };
                    ++sp;
                }
                break;
            case OP_PUSH_REAL:
                if (sp < 64) {
                    stack[sp] = (struct Value){ .tag = VK_REAL, .r = in.rimm };
                    ++sp;
                }
                break;
            case OP_ADD:
                if (sp >= 2) {
                    stack[sp - 2] = val_add(stack[sp - 2], stack[sp - 1]);
                    --sp;
                }
                break;
            case OP_MUL:
                if (sp >= 2) {
                    stack[sp - 2] = val_mul(stack[sp - 2], stack[sp - 1]);
                    --sp;
                }
                break;
            case OP_NEG:
                if (sp >= 1) {
                    struct Value t = stack[sp - 1];
                    if (t.tag == VK_INT) {
                        stack[sp - 1] = (struct Value){ .tag = VK_INT, .i = (int64_t)(0U - (uint64_t)t.i) };
                    } else {
                        stack[sp - 1] = (struct Value){ .tag = VK_REAL, .r = -val_real(t) };
                    }
                }
                break;
            case OP_TO_REAL:
                if (sp >= 1) {
                    struct Value t = stack[sp - 1];
                    if (t.tag == VK_INT) {
                        stack[sp - 1] = (struct Value){ .tag = VK_REAL, .r = (double)t.i };
                    }
                }
                break;
        }
        if (sp > 0) {
            trace = sc_rotl64(trace, 3) ^ val_bits(stack[sp - 1]);
        }
    }
    return trace ^ (uint64_t)sp;
}

uint64_t stress_vm(uint64_t seed) {
    struct Insn prog[400] = {};
    uint64_t s = seed;
    size_t depth = 0;
    for (size_t i = 0; i < 400; ++i) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        uint64_t pick = (s >> 40) % 6U;
        if (depth < 2) {
            pick = (s >> 50) & 1U;
        }
        prog[i].op = (enum OpKind)pick;
        prog[i].imm = (int64_t)(s >> 48) - 32768;
        prog[i].rimm = (double)(int64_t)((s >> 30) & 0xFFFFU) * 0.0625;
        if (pick <= 1U) {
            ++depth;
        } else if (pick <= 3U) {
            --depth;
        }
    }
    uint64_t digest = 0;
    for (int rep = 0; rep < 50; ++rep) {
        digest = digest * 31U + vm_run(prog[0..400]);
        prog[(size_t)rep * 7U].imm += 1;
    }
    return digest;
}
