#ifndef MSC_VERIFICATION_ARENA_X86_MODEL_H
#define MSC_VERIFICATION_ARENA_X86_MODEL_H

/* Included in the independent x86 reader to reuse little-endian decoding,
 * ELF segment validation and unwind-range validation. Concrete execution
 * with an abstract memory-service trace, no native pointers to guest words. */
enum { ARENA_MAPS = 5, ARENA_STACK = 4096, ARENA_STEP_LIMIT = 10000 };
typedef struct ArenaMapping {
    uint64_t base, length;
    uint8_t *bytes;
    bool alive;
} ArenaMapping;
typedef struct ArenaMemoryEvent {
    unsigned map, width;
    uint64_t offset, value;
    bool store;
} ArenaMemoryEvent;
static const ArenaMemoryEvent lifecycle_memory[] = {
    {0,1,16,3,true}, {1,8,16+8199*8,7,true}, {2,8,16,11,true},
    {0,1,16,3,false}, {1,8,16+8199*8,7,false}, {2,8,16,11,false},
    {3,8,16,0,false}, {3,8,16+8199*8,0,false},
    {4,8,16,13,true}, {4,8,16,13,false}, {3,8,24,13,true}, {3,8,24,13,false}
};
typedef struct ArenaServiceEvent { bool map; unsigned identity; uint64_t extent; size_t memory_before; } ArenaServiceEvent;
static const ArenaServiceEvent lifecycle_services[] = {
    {true,0,65536,0}, {true,1,69632,1}, {true,2,69632,2},
    {false,2,69632,6}, {false,1,69632,6}, {false,0,65536,6},
    {true,3,69632,6}, {true,4,65536,8}, {false,4,65536,11}, {false,3,69632,12}
};
static const int lifecycle_predecessor[] = {-1,0,1,-1,-1};
typedef struct ArenaMachine {
    uint64_t reg[16];
    uint8_t known[16], stack[ARENA_STACK], written[ARENA_STACK];
    ArenaMapping maps[ARENA_MAPS];
    size_t service, memory;
    unsigned layout, fail_at;
    bool failed, flags, zero, carry;
} ArenaMachine;
typedef struct ArenaOperand { unsigned reg; uint64_t address; bool memory; } ArenaOperand;

static const uint64_t arena_stack_base = UINT64_C(0x7fff01000000);
static uint64_t arena_stack_entry(void) { return arena_stack_base + ARENA_STACK - 8; }
static uint64_t arena_mask(unsigned width) {
    return width == 8 ? UINT64_MAX : (UINT64_C(1) << (width*8)) - 1;
}
static bool arena_get(ArenaMachine *m, unsigned reg, unsigned width, uint64_t *value) {
    unsigned mask = (1u << width) - 1;
    if ((m->known[reg] & mask) != mask) return false;
    *value = m->reg[reg] & arena_mask(width);
    return true;
}
static void arena_set(ArenaMachine *m, unsigned reg, unsigned width, uint64_t value) {
    uint64_t mask = arena_mask(width);
    if (width >= 4) {
        m->reg[reg] = value & mask;
        m->known[reg] = 255;
    } else {
        m->reg[reg] = (m->reg[reg] & ~mask) | (value & mask);
        m->known[reg] |= (uint8_t)((1u << width) - 1);
    }
}
static uint64_t arena_link(const ArenaMachine *m, unsigned id) {
    int previous = lifecycle_predecessor[id];
    return previous < 0 ? 0 : m->maps[previous].base;
}

static bool arena_memory(ArenaMachine *m, uint64_t address, unsigned width, uint64_t *value, bool store) {
    uint64_t sp;
    if (!arena_get(m, RSP, 8, &sp) || sp < arena_stack_base || sp > arena_stack_entry()) return false;
    if (address >= sp && address < arena_stack_entry() && within(address-sp,width,arena_stack_entry()-sp)) {
        size_t offset = (size_t)(address-arena_stack_base);
        if (store) {
            for (unsigned b = 0; b < width; ++b) {
                m->stack[offset+b] = (uint8_t)(*value >> (8*b));
                m->written[offset+b] = 1;
            }
        } else {
            for (unsigned b = 0; b < width; ++b) if (!m->written[offset+b]) return false;
            *value = little(m->stack+offset,width);
        }
        return true;
    }
    if (m->failed) return false;
    for (unsigned i = 0; i < ARENA_MAPS; ++i) {
        ArenaMapping *map = &m->maps[i];
        if (!map->alive || address < map->base || !within(address-map->base,width,map->length)) continue;
        size_t off = (size_t)(address-map->base);
        if (off < 16) {
            if (width != 8 || (off != 0 && off != 8)) return false;
            uint64_t expected = off == 0 ? arena_link(m,i) : map->length;
            if (store ? *value != expected : little(map->bytes+off,width) != expected) return false;
        } else {
            /* The address, width, initialized value and order are derived
             * from the independent lifecycle fixture, not from the emitter. */
            if (little(map->bytes,8) != arena_link(m,i) ||
                little(map->bytes+8,8) != map->length ||
                m->memory >= sizeof lifecycle_memory / sizeof lifecycle_memory[0]) return false;
            ArenaMemoryEvent e = lifecycle_memory[m->memory++];
            if (e.map != i || e.width != width || e.offset != off || e.store != store ||
                e.value != (store ? *value : little(map->bytes+off,width))) return false;
        }
        if (store) {
            for (unsigned b = 0; b < width; ++b) map->bytes[off+b] = (uint8_t)(*value >> (8*b));
        } else *value = little(map->bytes+off,width);
        return true;
    }
    return false;
}

static bool arena_operand(Bytes *code, ArenaMachine *m, unsigned rex, uint64_t modrm, ArenaOperand *out) {
    unsigned mod = (unsigned)modrm >> 6, base = (unsigned)modrm & 7;
    if (mod == 3) {
        *out = (ArenaOperand){.reg = base + ((rex & 1u) << 3)};
        return true;
    }
    uint64_t scaled=0;
    if (base == 4) {
        uint64_t sib;
        if (!take(code,1,&sib)) return false;
        base=(unsigned)(sib&7);
        unsigned index=(unsigned)((sib>>3)&7);
        if (index!=4 || (rex&2u)) {
            if (!arena_get(m,index+((rex&2u)<<2),8,&scaled)) return false;
            scaled <<= (unsigned)(sib>>6);
        }
    }
    if (mod == 0 && base == 5) return false;
    uint64_t addr, disp = 0;
    unsigned width = mod == 1 ? 1 : mod == 2 ? 4 : 0;
    if (!arena_get(m,base+((rex & 1u)<<3),8,&addr) || !take(code,width,&disp)) return false;
    *out = (ArenaOperand){.address = addr+scaled+(width ? (uint64_t)signed_immediate(disp,width) : 0),.memory = true};
    return true;
}
static bool arena_read_operand(ArenaMachine *m, ArenaOperand o, unsigned width, uint64_t *value) {
    return o.memory ? arena_memory(m,o.address,width,value,false) : arena_get(m,o.reg,width,value);
}
static bool arena_write_operand(ArenaMachine *m, ArenaOperand o, unsigned width, uint64_t value) {
    value &= arena_mask(width);
    if (o.memory) return arena_memory(m,o.address,width,&value,true);
    arena_set(m,o.reg,width,value);
    return true;
}

static bool arena_branch(Bytes *code, uint64_t disp) {
    int64_t target = (int64_t)code->pc + signed_immediate(disp,4);
    if (target < 0 || (uint64_t)target >= code->length) return false;
    code->pc = (size_t)target;
    return true;
}
static bool arena_condition(const ArenaMachine *m, unsigned cc) {
    switch (cc) {
        case 2: return m->carry;
        case 3: return !m->carry;
        case 4: return m->zero;
        case 5: return !m->zero;
        case 6: return m->zero || m->carry;
        case 7: return !m->zero && !m->carry;
    }
    return false;
}

static bool arena_syscall(ArenaMachine *m) {
    uint64_t call, a, b;
    if (m->failed || m->service >= sizeof lifecycle_services/sizeof lifecycle_services[0] ||
        !arena_get(m,RAX,8,&call) || !arena_get(m,7,8,&a) || !arena_get(m,6,8,&b)) return false;
    ArenaServiceEvent e = lifecycle_services[m->service];
    if (m->memory != e.memory_before) return false;
    ArenaMapping *map = &m->maps[e.identity];
    bool fail = ++m->service == m->fail_at;
    uint64_t result;
    if (e.map) {
        uint64_t prot, flags, fd, offset;
        if (call != 9 || a != 0 || b != e.extent ||
            !arena_get(m,2,8,&prot) || prot != 3 || !arena_get(m,10,8,&flags) || flags != 0x22 ||
            !arena_get(m,8,8,&fd) || fd != UINT64_MAX || !arena_get(m,9,8,&offset) || offset != 0 ||
            map->bytes != nullptr) return false;
        result = UINT64_MAX - 11; /* raw -ENOMEM */
        if (!fail) {
            unsigned slot = e.identity;
            if (m->layout == 1 && slot >= 3) slot = slot == 3 ? 1 : 0;
            uint64_t base = (m->layout == 0 ? UINT64_C(0x20000000) : UINT64_C(0x600000000000)) + slot*UINT64_C(0x20000);
            for (unsigned i = 0; i < ARENA_MAPS; ++i) {
                ArenaMapping *other = &m->maps[i];
                if (other->alive && base < other->base+other->length && other->base < base+e.extent) return false;
            }
            *map = (ArenaMapping){.base=base,.length=e.extent,.bytes=calloc((size_t)e.extent,1),.alive=true};
            if (map->bytes == nullptr) return false;
            result = base;
        }
    } else {
        /* Linux permits some unmaps without a current allocation. Require
         * the actual allocator-owned identity and matching extent anyway. */
        if (call != 11 || !map->alive || a != map->base || b != map->length ||
            b != e.extent || little(map->bytes,8) != arena_link(m,e.identity) ||
            little(map->bytes+8,8) != b) return false;
        result = fail ? UINT64_MAX - 21 : 0; /* raw -EINVAL */
        if (!fail) map->alive = false;
    }
    m->failed = fail;
    arena_set(m,RAX,8,result);
    m->known[1] = m->known[11] = 0;
    m->flags = false;
    return true;
}

#include "arena_guard_model.h"

static TvStatus arena_execute(Bytes code, unsigned layout, unsigned failure, size_t *steps_out) {
    ArenaMachine m = {.layout=layout,.fail_at=failure};
    static const unsigned saved[] = {3,5,12,13,14,15};
    for (unsigned i = 0; i < sizeof saved/sizeof saved[0]; ++i)
        arena_set(&m,saved[i],8,UINT64_C(0x1234567800000000)+i);
    arena_set(&m,RSP,8,arena_stack_entry());
    TvStatus status = TV_INVALID;
    for (size_t steps = 0; steps < ARENA_STEP_LIMIT && code.pc < code.length; ++steps) {
        *steps_out = steps+1;
        uint64_t op, imm, raw, left, right, result;
        if (!take(&code,1,&op)) break;
        unsigned rex = 0;
        if (op >= 0x40 && op <= 0x4f) {
            rex = (unsigned)op;
            if (!take(&code,1,&op)) break;
        }
        unsigned width = (rex & 8u) ? 8 : 4;
        if (!rex && op == 0xc3) {
            if (failure || m.failed || m.service != sizeof lifecycle_services/sizeof lifecycle_services[0] ||
                m.memory != sizeof lifecycle_memory/sizeof lifecycle_memory[0] ||
                !arena_get(&m,RSP,8,&left) || left != arena_stack_entry() ||
                !arena_get(&m,RAX,4,&left) || left != 0) break;
            bool restored = true;
            for (unsigned i = 0; i < sizeof saved/sizeof saved[0]; ++i)
                restored &= arena_get(&m,saved[i],8,&left) && left == UINT64_C(0x1234567800000000)+i;
            for (unsigned i = 0; i < ARENA_MAPS; ++i) restored &= !m.maps[i].alive;
            if (restored) status = TV_VERIFIED;
            break;
        }
        if (!rex && op == 0x55) {
            if (!arena_get(&m,RSP,8,&left) || left < arena_stack_base+8 ||
                !arena_get(&m,RBP,8,&right)) break;
            arena_set(&m,RSP,8,left-8);
            if (!arena_memory(&m,left-8,8,&right,true)) break;
            continue;
        }
        if (!rex && op == 0x5d) {
            if (!arena_get(&m,RSP,8,&left) || !arena_memory(&m,left,8,&right,false)) break;
            arena_set(&m,RSP,8,left+8);
            arena_set(&m,RBP,8,right);
            continue;
        }
        if (!rex && op == 0x90) continue;
        if (!rex && op == 0xe9) {
            if (!take(&code,4,&imm) || !arena_branch(&code,imm)) break;
            continue;
        }
        if (op >= 0xb8 && op <= 0xbf) {
            if (!take(&code,width,&imm)) break;
            arena_set(&m,(unsigned)(op-0xb8)+((rex&1u)<<3),width,imm);
            continue;
        }
        if (op == 0x0f) {
            if (!take(&code,1,&op)) break;
            if (!rex && op == 0x0b) {
                if (m.failed && m.service == failure) status = TV_VERIFIED;
                break;
            }
            if (!rex && op == 0x05) {
                if (m.service >= sizeof lifecycle_services/sizeof lifecycle_services[0]) break;
                const ArenaServiceEvent service = lifecycle_services[m.service];
                if (!arena_get(&m,RSP,8,&left) || !arena_get(&m,RBP,8,&right)) break;
                TvStatus guard = arena_guard(code,service.map,service.extent,left,right,nullptr);
                if (guard != TV_VERIFIED) { status = guard; break; }
                if (!arena_syscall(&m)) break;
                continue;
            }
            if (!rex && (op == 0x82 || op == 0x83 || op == 0x84 || op == 0x85)) {
                if (!m.flags || !take(&code,4,&imm)) break;
                if (arena_condition(&m,(unsigned)(op&15)) && !arena_branch(&code,imm)) break;
                continue;
            }
            if ((op < 0x94 || op > 0x97) && op != 0xb6) { status = TV_UNSUPPORTED; break; }
            if (!take(&code,1,&raw)) break;
            ArenaOperand o;
            if (!arena_operand(&code,&m,rex,raw,&o)) { status = TV_UNSUPPORTED; break; }
            unsigned reg = (unsigned)((raw>>3)&7)+((rex&4u)<<1);
            if (op >= 0x94 && op <= 0x97) {
                if (!m.flags || reg != 0 || (!o.memory && o.reg >= 4 && rex == 0) ||
                    !arena_write_operand(&m,o,1,arena_condition(&m,(unsigned)(op&15)))) break;
            } else if (op == 0xb6) {
                if ((!o.memory && o.reg >= 4 && rex == 0) || !arena_read_operand(&m,o,1,&left)) break;
                arena_set(&m,reg,width,left);
            } else { status = TV_UNSUPPORTED; break; }
            continue;
        }
        if (op != 0x01 && op != 0x09 && op != 0x21 && op != 0x29 && op != 0x31 &&
            op != 0x39 && op != 0x81 && op != 0x83 && op != 0x85 && op != 0x88 &&
            op != 0x89 && op != 0x8a && op != 0x8b && op != 0x8d && op != 0xc7 && op != 0xd3) {
            status = TV_UNSUPPORTED;
            break;
        }
        if (!take(&code,1,&raw)) break;
        ArenaOperand o;
        if (!arena_operand(&code,&m,rex,raw,&o)) { status = TV_UNSUPPORTED; break; }
        unsigned group = (unsigned)((raw>>3)&7), reg = group+((rex&4u)<<1);
        if (op == 0x88 || op == 0x8a) {
            width = 1;
            if (rex == 0 && (reg >= 4 || (!o.memory && o.reg >= 4))) { status = TV_UNSUPPORTED; break; }
        }
        if (op == 0x89 || op == 0x88) {
            if (!arena_get(&m,reg,width,&right) || !arena_write_operand(&m,o,width,right)) break;
            continue;
        }
        if (op == 0x8b || op == 0x8a) {
            if (!arena_read_operand(&m,o,width,&right)) break;
            arena_set(&m,reg,width,right);
            continue;
        }
        if (op == 0x8d) {
            if (width != 8 || !o.memory) { status = TV_UNSUPPORTED; break; }
            arena_set(&m,reg,8,o.address);
            continue;
        }
        if (op == 0xc7) {
            if (group != 0 || !take(&code,4,&imm) ||
                !arena_write_operand(&m,o,width,(uint64_t)signed_immediate(imm,4))) break;
            continue;
        }
        if (op == 0x31 && !o.memory && o.reg == reg) {
            arena_set(&m,reg,width,0);
            m.flags = m.zero = true;
            m.carry = false;
            continue;
        }
        if (!arena_read_operand(&m,o,width,&left)) break;
        if (op == 0xd3) {
            if (width != 8 || (group != 4 && group != 5) || !arena_get(&m,1,1,&right)) {
                status = TV_UNSUPPORTED;
                break;
            }
            unsigned shift=(unsigned)(right&63);
            if (shift == 0) continue;
            if (group == 4) {
                result=left<<shift;
                m.carry=((left>>(64-shift))&1u)!=0;
            } else {
                result=left>>shift;
                m.carry=((left>>(shift-1))&1u)!=0;
            }
            m.flags=true;
            m.zero=result==0;
            if (!arena_write_operand(&m,o,width,result)) break;
            continue;
        }
        if (op == 0x81 || op == 0x83) {
            unsigned n = op == 0x81 ? 4 : 1;
            if (!take(&code,n,&imm)) break;
            right = (uint64_t)signed_immediate(imm,n) & arena_mask(width);
        } else {
            if (!arena_get(&m,reg,width,&right)) break;
            switch (op) {
                case 0x01: group = 0; break;
                case 0x09: group = 1; break;
                case 0x21: case 0x85: group = 4; break;
                case 0x29: group = 5; break;
                case 0x31: group = 6; break;
                case 0x39: group = 7; break;
                default: group = 8; break;
            }
        }
        switch (group) {
            case 0: result = left+right; break;
            case 1: result = left|right; break;
            case 4: result = left&right; break;
            case 5: case 7: result = left-right; break;
            case 6: result = left^right; break;
            default: status = TV_UNSUPPORTED; goto done;
        }
        result &= arena_mask(width);
        m.flags = true;
        m.zero = result == 0;
        m.carry = group == 0 ? result < left : (group == 5 || group == 7) && left < right;
        if (group != 7 && op != 0x85 && !arena_write_operand(&m,o,width,result)) break;
    }
done:
    if (*steps_out == ARENA_STEP_LIMIT && status == TV_INVALID) status = TV_UNSUPPORTED;
    if (status == TV_UNSUPPORTED) fprintf(stderr,"arena instruction model stopped near byte %zu\n",code.pc);
    for (unsigned i = 0; i < ARENA_MAPS; ++i) free(m.maps[i].bytes);
    return status;
}

#endif
