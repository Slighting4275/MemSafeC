#ifndef MSC_VERIFICATION_ARENA_GUARD_MODEL_H
#define MSC_VERIFICATION_ARENA_GUARD_MODEL_H

/* Symbolic Word64 guard semantics. The three predicates are represented by
 * truth tables over arbitrary Boolean assignments. No Word64 values are
 * sampled. A successful derivation is stronger than checking only the
 * feasible combinations of the three predicates. */
enum { GUARD_ALIGNED=0xaa, GUARD_NONZERO=0xcc, GUARD_FITS=0xf0 };
typedef enum GuardKind { GUARD_UNKNOWN, GUARD_RAW, GUARD_CONST, GUARD_RESIDUE, GUARD_BOOL, GUARD_LOW_BOOL } GuardKind;
typedef struct GuardValue { GuardKind kind; uint64_t value; } GuardValue;
typedef struct GuardFlags { int zero, below_equal; } GuardFlags;
typedef struct GuardState {
    GuardValue regs[16], slots[ARENA_STACK/8];
    GuardFlags flags;
    uint64_t stack_low;
} GuardState;

static GuardValue *guard_location(GuardState *s, ArenaOperand o) {
    if (!o.memory) return &s->regs[o.reg];
    if (o.address < s->stack_low || o.address >= arena_stack_entry() ||
        (o.address-arena_stack_base)%8 != 0) return nullptr;
    return &s->slots[(o.address-arena_stack_base)/8];
}
static int guard_not(int truth) { return truth < 0 ? -1 : truth ^ 255; }

static GuardFlags guard_compare(GuardValue left, GuardValue right, uint64_t length) {
    GuardFlags f = {-1,-1};
    if (right.kind != GUARD_CONST) return f;
    if (left.kind == GUARD_RAW && right.value == 0)
        return (GuardFlags){guard_not(GUARD_NONZERO),guard_not(GUARD_NONZERO)};
    if (left.kind == GUARD_RAW && right.value == UINT64_MAX-length)
        f.below_equal = GUARD_FITS;
    if (left.kind == GUARD_RESIDUE && right.value == 0)
        return (GuardFlags){GUARD_ALIGNED,GUARD_ALIGNED};
    if (left.kind == GUARD_BOOL && right.value == 0)
        return (GuardFlags){guard_not((int)left.value),guard_not((int)left.value)};
    if (left.kind == GUARD_CONST)
        return (GuardFlags){left.value == right.value ? 255 : 0,left.value <= right.value ? 255 : 0};
    return f;
}
static int guard_condition(GuardFlags f, unsigned cc) {
    switch (cc) {
        case 4: return f.zero;
        case 5: return guard_not(f.zero);
        case 6: return f.below_equal;
        case 7: return guard_not(f.below_equal);
    }
    return -1;
}

/* Follow transparent unconditional jumps only. A guard's rejection path
 * must reach UD2 before any other effect. The success continuation must
 * leave this transparent control fragment without immediately trapping. */
static int guard_destination(Bytes code) {
    for (size_t n = 0; n < code.length && code.pc < code.length; ++n) {
        uint64_t op, imm;
        if (!take(&code,1,&op)) return -1;
        if (op == 0xe9) {
            if (!take(&code,4,&imm) || !arena_branch(&code,imm)) return -1;
            continue;
        }
        if (op == 0x0f && take(&code,1,&op) && op == 0x0b) return 1;
        return 0;
    }
    return -1;
}

static bool guard_writable(ArenaOperand o) { return o.memory || (o.reg!=RSP && o.reg!=RBP); }

static TvStatus arena_guard(Bytes code, bool mapping, uint64_t length,
                            uint64_t sp, uint64_t bp, size_t *branch_pc) {
    if (sp<arena_stack_base || bp<sp || bp>=arena_stack_entry()) return TV_UNSUPPORTED;
    GuardState s = {.flags={-1,-1},.stack_low=sp};
    ArenaMachine addresses = {};
    arena_set(&addresses,RBP,8,bp);
    s.regs[RAX] = (GuardValue){.kind=GUARD_RAW};
    for (unsigned step=0; step<128 && code.pc<code.length; ++step) {
        uint64_t op, raw, imm;
        if (!take(&code,1,&op)) return TV_INVALID;
        unsigned rex=0;
        if (op>=0x40 && op<=0x4f) {
            rex=(unsigned)op;
            if (!take(&code,1,&op)) return TV_INVALID;
        }
        bool wide=(rex&8u)!=0;
        if (op>=0xb8 && op<=0xbf) {
            if (!take(&code,wide?8:4,&imm)) return TV_INVALID;
            unsigned reg=(unsigned)(op-0xb8)+((rex&1u)<<3);
            if (!guard_writable((ArenaOperand){.reg=reg})) return TV_UNSUPPORTED;
            s.regs[reg] = (GuardValue){GUARD_CONST,imm};
            continue;
        }
        if (op==0x0f) {
            if (!take(&code,1,&op)) return TV_INVALID;
            if (!rex && (op==0x84 || op==0x85)) {
                if (branch_pc != nullptr) *branch_pc = code.pc-1;
                if (!take(&code,4,&imm)) return TV_INVALID;
                int truth=guard_condition(s.flags,(unsigned)(op&15));
                if (truth<0) return TV_UNSUPPORTED;
                Bytes taken=code;
                if (!arena_branch(&taken,imm)) return TV_INVALID;
                int yes=guard_destination(taken), no=guard_destination(code);
                if (yes<0 || no<0 || yes==no) return TV_INVALID;
                int accepted=yes==0 ? truth : guard_not(truth);
                return accepted==(mapping ? (GUARD_ALIGNED&GUARD_NONZERO&GUARD_FITS) : guard_not(GUARD_NONZERO))
                       ? TV_VERIFIED : TV_INVALID;
            }
            if (op!=0xb6 && (op<0x94 || op>0x97)) return TV_UNSUPPORTED;
            if (!take(&code,1,&raw)) return TV_INVALID;
            ArenaOperand o;
            if (!arena_operand(&code,&addresses,rex,raw,&o)) return TV_UNSUPPORTED;
            GuardValue *v=guard_location(&s,o);
            unsigned reg=(unsigned)((raw>>3)&7)+((rex&4u)<<1);
            if (v==nullptr) return TV_UNSUPPORTED;
            if (op==0xb6) {
                if (v->kind!=GUARD_LOW_BOOL || (!o.memory && o.reg>=4 && !rex) ||
                    !guard_writable((ArenaOperand){.reg=reg})) return TV_UNSUPPORTED;
                s.regs[reg]=(GuardValue){GUARD_BOOL,v->value};
            } else {
                int truth=guard_condition(s.flags,(unsigned)(op&15));
                if (truth<0 || o.memory || (!rex && o.reg>=4) || reg!=0 || !guard_writable(o)) return TV_UNSUPPORTED;
                *v=(GuardValue){GUARD_LOW_BOOL,(uint64_t)truth};
            }
            continue;
        }
        if (!wide || (op!=0x89 && op!=0x8b && op!=0x21 && op!=0x39 && op!=0x85 &&
                     op!=0x81 && op!=0x83 && op!=0xc7)) return TV_UNSUPPORTED;
        if (!take(&code,1,&raw)) return TV_INVALID;
        ArenaOperand o;
        if (!arena_operand(&code,&addresses,rex,raw,&o)) return TV_UNSUPPORTED;
        GuardValue *dst=guard_location(&s,o);
        unsigned group=(unsigned)((raw>>3)&7), reg=group+((rex&4u)<<1);
        if (dst==nullptr) return TV_UNSUPPORTED;
        GuardValue right=s.regs[reg];
        if (op==0x89 || op==0x8b) {
            GuardValue *to=op==0x89 ? dst : &s.regs[reg];
            GuardValue from=op==0x89 ? right : *dst;
            if (from.kind==GUARD_UNKNOWN || from.kind==GUARD_LOW_BOOL ||
                !guard_writable(op==0x89 ? o : (ArenaOperand){.reg=reg})) return TV_UNSUPPORTED;
            *to=from;
            continue;
        }
        if (op==0x81 || op==0x83 || op==0xc7) {
            unsigned width=op==0x83 ? 1 : 4;
            if (!take(&code,width,&imm)) return TV_INVALID;
            right=(GuardValue){GUARD_CONST,(uint64_t)signed_immediate(imm,width)};
            if (op==0xc7) {
                if (group!=0 || !guard_writable(o)) return TV_UNSUPPORTED;
                *dst=right;
                continue;
            }
        } else group=op==0x21 || op==0x85 ? 4 : 7;
        if (group==7) s.flags=guard_compare(*dst,right,length);
        else if (group==4) {
            GuardValue value={};
            if (dst->kind==GUARD_RAW && right.kind==GUARD_CONST && right.value==4095)
                value=(GuardValue){.kind=GUARD_RESIDUE};
            else if (dst->kind==GUARD_BOOL && right.kind==GUARD_BOOL)
                value=(GuardValue){GUARD_BOOL,dst->value&right.value};
            else return TV_UNSUPPORTED;
            s.flags=guard_compare(value,(GuardValue){GUARD_CONST,0},length);
            if (op!=0x85) {
                if (!guard_writable(o)) return TV_UNSUPPORTED;
                *dst=value;
            }
        } else if (group==5 && dst->kind==GUARD_CONST && right.kind==GUARD_CONST && guard_writable(o)) {
            uint64_t old=dst->value;
            dst->value=old-right.value;
            s.flags=(GuardFlags){dst->value==0 ? 255 : 0, old<=right.value ? 255 : 0};
        } else return TV_UNSUPPORTED;
    }
    return TV_UNSUPPORTED;
}
#endif
