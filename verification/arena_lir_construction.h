#ifndef MSC_VERIFICATION_ARENA_LIR_CONSTRUCTION_H
#define MSC_VERIFICATION_ARENA_LIR_CONSTRUCTION_H

#include "arena_guard_logic.h"

/* Static CFG reasoning excludes the structural continuation of a terminal
 * LIR TRAP. Each reachable operand must have a unique dominating definition. */
typedef unsigned _BitInt(AL_BLOCKS) AlBlockSet;
typedef struct AlGraph {
    AlBlockSet pred[AL_BLOCKS], dom[AL_BLOCKS], reachable;
    uint32_t def_block[AL_VALUES];
    size_t def_at[AL_VALUES];
} AlGraph;
typedef struct AlRegion { uint32_t head, cursor, cap; } AlRegion;
typedef struct AlConstruction {
    AlRegion regions[AL_BLOCKS];
    unsigned count;
} AlConstruction;

static AlBlockSet al_bit(uint32_t block) { return (AlBlockSet)1<<block; }
static bool block_traps(const AlProgram *p,uint32_t b) {
    const AlBlock *block=&p->block[b];
    for (size_t k=block->start;k<block->end;++k)
        if (!p->inst[k].dead && p->inst[k].op==AL_TRAP) return true;
    return false;
}
static bool al_control_graph(const AlProgram *p,AlGraph *g) {
    g->reachable=1;
    for (uint32_t v=0;v<p->values;++v) g->def_block[v]=AL_NONE;
    bool changed;
    do {
        changed=false;
        for (uint32_t b=0;b<p->blocks;++b) {
            if (!(g->reachable&al_bit(b)) || block_traps(p,b)) continue;
            AlTerm t=p->block[b].term;
            if (t.kind==AL_EMPTY) return false;
            if (t.kind==AL_RETURN) continue;
            AlBlockSet edges=al_bit(t.yes);
            g->pred[t.yes]|=al_bit(b);
            if (t.kind==AL_BRANCH) {
                edges|=al_bit(t.no);
                g->pred[t.no]|=al_bit(b);
            }
            changed|=(edges&~g->reachable)!=0;
            g->reachable|=edges;
        }
    } while (changed);
    if (g->pred[0]!=0) return false;
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g->reachable&al_bit(b))) continue;
        g->dom[b]=b==0?1:g->reachable;
        const AlBlock *block=&p->block[b];
        for (size_t k=block->start;k<block->end;++k)
            if (!p->inst[k].dead && p->inst[k].op==AL_TRAP && k+1!=block->end) return false;
    }
    do {
        changed=false;
        for (uint32_t b=1;b<p->blocks;++b) {
            if (!(g->reachable&al_bit(b))) continue;
            AlBlockSet intersection=g->reachable;
            if (g->pred[b]==0) return false;
            for (uint32_t prev=0;prev<p->blocks;++prev)
                if (g->pred[b]&al_bit(prev)) intersection&=g->dom[prev];
            AlBlockSet next=intersection|al_bit(b);
            changed|=next!=g->dom[b];
            g->dom[b]=next;
        }
    } while (changed);
    return true;
}
static bool al_graph(const AlProgram *p,AlGraph *g) {
    if (!al_control_graph(p,g)) return false;
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g->reachable&al_bit(b))) continue;
        const AlBlock *block=&p->block[b];
        for (size_t k=block->start;k<block->end;++k) {
            const AlInst *i=&p->inst[k];
            if (i->dead || i->dst==AL_NONE) continue;
            if (g->def_block[i->dst]!=AL_NONE) return false;
            g->def_block[i->dst]=b;
            g->def_at[i->dst]=k;
        }
    }
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g->reachable&al_bit(b))) continue;
        const AlBlock *block=&p->block[b];
        for (size_t k=block->start;k<=block->end;++k) {
            uint32_t operands[2]={AL_NONE,AL_NONE};
            if (k==block->end) {
                if (!block_traps(p,b) && (block->term.kind==AL_BRANCH || block->term.kind==AL_RETURN))
                    operands[0]=block->term.value;
            } else if (!p->inst[k].dead) {
                operands[0]=p->inst[k].a;
                operands[1]=p->inst[k].b;
            }
            for (unsigned n=0;n<2;++n) {
                uint32_t v=operands[n];
                if (v==AL_NONE) continue;
                uint32_t def=g->def_block[v];
                if (def==AL_NONE || !(g->dom[b]&al_bit(def)) || (def==b && g->def_at[v]>=k))
                    return false;
            }
        }
    }
    return true;
}

static const AlInst *block_code(const AlProgram *p,uint32_t b,size_t count,bool exact) {
    const AlBlock *block=&p->block[b];
    size_t n=block->end-block->start;
    return n>=count && (!exact || n==count)?&p->inst[block->start]:nullptr;
}
static bool op_is(const AlInst *i,AlOp op,uint32_t a,uint32_t b) {
    return !i->dead && i->op==op && i->a==a && i->b==b;
}
static bool const_is(const AlInst *i,uint64_t v) { return op_is(i,AL_CONST,AL_NONE,AL_NONE) && i->imm==v; }
static bool load_is(const AlInst *i,uint32_t a) { return op_is(i,AL_LOAD,a,AL_NONE) && i->width==8; }
static bool store_is(const AlInst *i,uint32_t a,uint32_t b) { return op_is(i,AL_STORE,a,b) && i->width==8; }
static bool slot_is(const AlInst *i) { return op_is(i,AL_SLOT,AL_NONE,AL_NONE) && i->imm==8; }
static bool jump_is(const AlProgram *p,uint32_t b,uint32_t target) {
    AlTerm t=p->block[b].term;
    return t.kind==AL_JUMP && t.yes==target;
}
static bool trap_is(const AlProgram *p,uint32_t b) {
    const AlInst *i=block_code(p,b,1,true);
    return i!=nullptr && op_is(i,AL_TRAP,AL_NONE,AL_NONE);
}
static const AlRegion *region_for(const AlConstruction *c,uint32_t head) {
    for (unsigned n=0;n<c->count;++n) if (c->regions[n].head==head) return &c->regions[n];
    return nullptr;
}
static uint32_t unique_pred(const AlProgram *p,const AlGraph *g,uint32_t b) {
    for (uint32_t n=0;n<p->blocks;++n) if (g->pred[b]==al_bit(n)) return n;
    return AL_NONE;
}

/* A symbolic guard starts at the actual service return. No memory access,
 * additional service or publication may intervene before its branch. */
static bool lir_guard(const AlProgram *p,uint32_t b,size_t service_at) {
    const AlBlock *block=&p->block[b];
    const AlInst *service=&p->inst[service_at];
    bool map=service->op==AL_MAP;
    uint64_t length=0;
    GuardValue state[AL_VALUES]={};
    if (map) {
        if (service_at!=block->start+1) return false;
        const AlInst *size=&p->inst[block->start];
        if (!const_is(size,size->imm) || size->dst!=service->a ||
            size->imm<65536 || size->imm%4096 || size->imm>INT64_MAX) return false;
        length=size->imm;
        state[size->dst]=(GuardValue){GUARD_CONST,length};
    }
    state[service->dst]=(GuardValue){.kind=GUARD_RAW};
    for (size_t k=service_at+1;k<block->end;++k) {
        const AlInst *i=&p->inst[k];
        if (i->dead) continue;
        GuardValue a=i->a==AL_NONE?(GuardValue){}:state[i->a];
        GuardValue c=i->b==AL_NONE?(GuardValue){}:state[i->b];
        GuardValue v={};
        uint64_t word;
        if (i->op==AL_CONST) v=(GuardValue){GUARD_CONST,i->imm};
        else if (i->op==AL_COPY) v=a;
        else if (a.kind==GUARD_CONST && c.kind==GUARD_CONST && al_constant(i->op,a.value,c.value,&word))
            v=(GuardValue){GUARD_CONST,word};
        else if (i->op==AL_AND && a.kind==GUARD_RAW && c.kind==GUARD_CONST && c.value==4095)
            v=(GuardValue){.kind=GUARD_RESIDUE};
        else if (i->op==AL_AND && a.kind==GUARD_BOOL && c.kind==GUARD_BOOL)
            v=(GuardValue){GUARD_BOOL,a.value&c.value};
        else if (i->op==AL_EQ || i->op==AL_NE || i->op==AL_ULE) {
            GuardFlags flags=guard_compare(a,c,length);
            int truth=i->op==AL_EQ?flags.zero:i->op==AL_NE?guard_not(flags.zero):flags.below_equal;
            if (truth<0) return false;
            v=(GuardValue){GUARD_BOOL,(uint64_t)truth};
        }
        if (v.kind==GUARD_UNKNOWN || i->dst==AL_NONE) return false;
        state[i->dst]=v;
    }
    AlTerm t=block->term;
    return t.kind==AL_BRANCH && t.yes!=t.no && trap_is(p,t.no) && !block_traps(p,t.yes) &&
           state[t.value].kind==GUARD_BOOL && state[t.value].value==(uint64_t)guard_expected(map);
}

/* Creation: map success is the sole nonterminal predecessor. The header's
 * initial predecessor is zero by the fresh mapping contract. */
static bool check_initial(const AlProgram *p,const AlGraph *g,AlConstruction *c,uint32_t b,const AlInst *map) {
    uint32_t success=p->block[b].term.yes;
    const AlInst *i=block_code(p,success,10,false);
    if (i==nullptr || p->inst[p->block[b].start].imm!=65536 || g->pred[success]!=al_bit(b) || !const_is(i,8) ||
        !op_is(i+1,AL_ADD,map->dst,i[0].dst) || !store_is(i+2,i[1].dst,map->a) ||
        !slot_is(i+3) || !store_is(i+4,i[3].dst,map->dst) ||
        !slot_is(i+5) || !const_is(i+6,16) || !store_is(i+7,i[5].dst,i[6].dst) ||
        !slot_is(i+8) || !store_is(i+9,i[8].dst,map->a) ||
        region_for(c,i[3].dst)!=nullptr || c->count==AL_BLOCKS) return false;
    c->regions[c->count++]=(AlRegion){i[3].dst,i[5].dst,i[8].dst};
    return true;
}

/* Conditional allocation, including the growth arm and common commitment.
 * Exact predecessor sets prevent entry into the guarded fragment through
 * any other edge. The same page-rounded request and cursor commit are used
 * for every admitted successful execution of the fragment. */
static bool check_growth(const AlProgram *p,const AlGraph *g,const AlConstruction *c,uint32_t b,
                         const AlInst *map,AlCounts *counts) {
    uint32_t success=p->block[b].term.yes;
    const AlInst *i=block_code(p,success,9,true);
    uint32_t fit=unique_pred(p,g,b);
    if (i==nullptr || fit==AL_NONE || g->pred[success]!=al_bit(b)) return false;
    const AlRegion *r=region_for(c,i[0].a);
    if (r==nullptr || !load_is(i,r->head) || !store_is(i+1,map->dst,i[0].dst) ||
        !const_is(i+2,8) || !op_is(i+3,AL_ADD,map->dst,i[2].dst) || !store_is(i+4,i[3].dst,map->a) ||
        !store_is(i+5,r->head,map->dst) || !store_is(i+6,r->cap,map->a) ||
        !const_is(i+7,16) || !store_is(i+8,r->cursor,i[7].dst)) return false;
    const AlBlock *guard=&p->block[fit];
    if (guard->end-guard->start<7 || guard->term.kind!=AL_BRANCH || guard->term.yes!=b) return false;
    const AlInst *f=&p->inst[guard->end-7];
    if (!load_is(f,r->cursor) || !load_is(f+1,r->cap) || !const_is(f+2,f[2].imm) ||
        f[2].imm==0 || f[2].imm%8 || !op_is(f+3,AL_UGT,f[0].dst,f[1].dst) ||
        !op_is(f+4,AL_SUB,f[1].dst,f[0].dst) || !op_is(f+5,AL_UGT,f[2].dst,f[4].dst) ||
        !op_is(f+6,AL_OR,f[3].dst,f[5].dst) || guard->term.value!=f[6].dst) return false;
    uint64_t extent=p->inst[p->block[b].start].imm;
    if (f[2].imm>INT64_MAX-16) return false;
    uint64_t bytes=f[2].imm+16;
    uint64_t pages=bytes/4096+(bytes%4096!=0);
    if (pages>INT64_MAX/4096) return false;
    uint64_t planned=pages*4096;
    if (planned<65536) planned=65536;
    if (extent!=planned) return false;
    uint32_t join=guard->term.no;
    if (!jump_is(p,success,join) || g->pred[join]!=(al_bit(fit)|al_bit(success))) return false;
    const AlInst *j=block_code(p,join,5,false);
    if (!(j!=nullptr && load_is(j,r->cursor) && load_is(j+1,r->head) &&
           op_is(j+2,AL_ADD,j[0].dst,f[2].dst) && store_is(j+3,r->cursor,j[2].dst) &&
           op_is(j+4,AL_ADD,j[1].dst,j[0].dst))) return false;
    counts->witness[j[4].dst]=true;
    return true;
}

/* Complete drain loop. The source state relation on entry supplies the
 * independently owned, live list and private head slot. This recognizer
 * establishes that a nonempty iteration consumes precisely the head token
 * or traps before updating that slot, and that nil exits the loop. */
static bool check_drain(const AlProgram *p,const AlGraph *g,const AlConstruction *c,uint32_t body,
                        const AlInst *release,AlCounts *counts) {
    const AlInst *i=block_code(p,body,8,true);
    if (i==nullptr || release!=i+5) return false;
    const AlRegion *r=region_for(c,i[0].a);
    if (r==nullptr || !load_is(i,r->head) || !load_is(i+1,i[0].dst) ||
        !const_is(i+2,8) || !op_is(i+3,AL_ADD,i[0].dst,i[2].dst) ||
        !load_is(i+4,i[3].dst) || !op_is(release,AL_UNMAP,i[0].dst,i[4].dst)) return false;
    uint32_t head=unique_pred(p,g,body);
    if (head==AL_NONE) return false;
    const AlInst *h=block_code(p,head,3,true);
    AlTerm test=p->block[head].term;
    if (h==nullptr || test.kind!=AL_BRANCH || test.yes!=body ||
        test.value!=h[2].dst || !load_is(h,r->head) || !const_is(h+1,0) ||
        !op_is(h+2,AL_NE,h[0].dst,h[1].dst)) return false;
    uint32_t success=p->block[body].term.yes;
    const AlInst *s=block_code(p,success,1,true);
    if (s==nullptr || g->pred[success]!=al_bit(body) || !store_is(s,r->head,i[1].dst) ||
        !jump_is(p,success,head) || g->pred[test.no]!=al_bit(head)) return false;
    const AlInst *end=block_code(p,test.no,3,false);
    if (end!=nullptr && const_is(end,0) && store_is(end+1,r->cursor,end[0].dst) &&
        store_is(end+2,r->cap,end[0].dst)) ++counts->reset;
    ++counts->drain;
    return true;
}

static TvStatus check_construction(const AlProgram *p,AlCounts *counts,bool first) {
    AlGraph g={};
    if (!al_graph(p,&g)) return TV_INVALID;
    AlConstruction c={};
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g.reachable&al_bit(b))) continue;
        const AlBlock *block=&p->block[b];
        for (size_t k=block->start;k<block->end;++k) {
            const AlInst *i=&p->inst[k];
            if (i->dead || (i->op!=AL_MAP && i->op!=AL_UNMAP)) continue;
            if (!lir_guard(p,b,k)) return TV_INVALID;
            if (i->op==AL_MAP) {
                ++counts->maps;
                if (!first) continue;
                const AlInst *start=block_code(p,block->term.yes,1,false);
                if (start==nullptr) return TV_INVALID;
                if (start->op==AL_CONST) {
                    if (!check_initial(p,&g,&c,b,i)) return TV_INVALID;
                    ++counts->init;
                }
            } else ++counts->releases;
        }
    }
    if (!first) return TV_VERIFIED;
    for (unsigned n=0;n<c.count;++n) {
        counts->witness[c.regions[n].head]=true;
        counts->witness[c.regions[n].cursor]=true;
        counts->witness[c.regions[n].cap]=true;
    }
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g.reachable&al_bit(b))) continue;
        for (size_t k=p->block[b].start;k<p->block[b].end;++k) {
            const AlInst *i=&p->inst[k];
            if (i->op==AL_MAP && block_code(p,p->block[b].term.yes,1,false)->op!=AL_CONST) {
                if (!check_growth(p,&g,&c,b,i,counts)) return TV_INVALID;
                ++counts->growth;
            } else if (i->op==AL_UNMAP && !check_drain(p,&g,&c,b,i,counts)) return TV_INVALID;
        }
    }
    return counts->init+counts->growth==counts->maps && counts->drain==counts->releases
           ? TV_VERIFIED:TV_INVALID;
}

#endif
