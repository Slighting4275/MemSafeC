#ifndef MSC_VERIFICATION_ARENA_LIR_PASSES_H
#define MSC_VERIFICATION_ARENA_LIR_PASSES_H

typedef unsigned _BitInt(AL_VALUES) AlValueSet;
typedef struct AlPassCounts { unsigned slots,loads,stores,hoisted,rotated,unchanged; } AlPassCounts;

static bool exact_term(AlTerm a,AlTerm b) {
    return a.kind==b.kind && a.value==b.value && a.yes==b.yes && a.no==b.no && a.width==b.width;
}
static bool exact_inst(AlInst a,AlInst b) {
    return a.op==b.op && a.dst==b.dst && a.a==b.a && a.b==b.b && a.imm==b.imm &&
           a.width==b.width && a.alignment==b.alignment && a.flags==b.flags && a.dead==b.dead;
}
static AlValueSet val_bit(uint32_t v) { return (AlValueSet)1<<v; }

/* Independent must-initialization fixed point for direct, private slots.
 * The entry set is empty. Other blocks descend from the top set. An ALLOCA
 * starts a new uninitialized instance, a full-width store initializes it. */
static bool promotion_initialization(const AlProgram *p,const AlGraph *g,AlValueSet slots) {
    AlValueSet out[AL_BLOCKS]={};
    for (uint32_t b=1;b<p->blocks;++b) if (g->reachable&al_bit(b)) out[b]=slots;
    bool changed;
    do {
        changed=false;
        for (uint32_t b=0;b<p->blocks;++b) {
            if (!(g->reachable&al_bit(b))) continue;
            AlValueSet f=b==0?0:slots;
            for (uint32_t prev=0;prev<p->blocks;++prev)
                if (g->pred[b]&al_bit(prev)) f&=out[prev];
            const AlBlock *block=&p->block[b];
            for (size_t n=block->start;n<block->end;++n) {
                const AlInst *i=&p->inst[n];
                if (i->dead) continue;
                if (i->op==AL_SLOT) f&=~val_bit(i->dst);
                if (i->op==AL_STORE && (slots&val_bit(i->a))) f|=val_bit(i->a);
            }
            if (f&~out[b] && b!=0) return false; /* iteration must descend */
            changed|=f!=out[b];
            out[b]=f;
        }
    } while (changed);
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g->reachable&al_bit(b))) continue;
        AlValueSet f=b==0?0:slots;
        for (uint32_t prev=0;prev<p->blocks;++prev)
            if (g->pred[b]&al_bit(prev)) f&=out[prev];
        const AlBlock *block=&p->block[b];
        for (size_t n=block->start;n<block->end;++n) {
            const AlInst *i=&p->inst[n];
            if (i->dead) continue;
            if (i->op==AL_SLOT) f&=~val_bit(i->dst);
            if (i->op==AL_LOAD && (slots&val_bit(i->a)) && !(f&val_bit(i->a))) return false;
            if (i->op==AL_STORE && (slots&val_bit(i->a))) f|=val_bit(i->a);
        }
        if (f!=out[b]) return false;
    }
    return true;
}

/* Only direct, full-width, nonescaping private slot addresses may be
 * promoted. The actual assigned fresh register must be consistent and
 * injective across every load, store and control-flow path. */
static bool check_promotion(const AlProgram *p,const AlProgram *q,AlPassCounts *counts) {
    if (p->blocks!=q->blocks || p->count!=q->count || q->values<p->values) return false;
    AlGraph g={};
    if (!al_graph(p,&g)) return false;
    AlValueSet slots=0, assigned=0;
    uint32_t home[AL_VALUES];
    for (uint32_t v=0;v<AL_VALUES;++v) home[v]=AL_NONE;
    for (size_t n=0;n<p->count;++n) {
        AlInst a=p->inst[n], b=q->inst[n];
        if (a.op!=AL_SLOT || a.dead || !b.dead) continue;
        AlInst restored=b;
        restored.dead=false;
        if (!exact_inst(a,restored) || a.imm!=8) return false;
        slots|=val_bit(a.dst);
        ++counts->slots;
    }
    for (uint32_t b=0;b<p->blocks;++b) {
        AlBlock x=p->block[b],y=q->block[b];
        if (x.start!=y.start || x.end!=y.end || !exact_term(x.term,y.term)) return false;
        if ((x.term.kind==AL_BRANCH || x.term.kind==AL_RETURN) && (slots&val_bit(x.term.value))) return false;
        for (size_t n=x.start;n<x.end;++n) {
            AlInst a=p->inst[n], c=q->inst[n];
            if (a.dead) { if (!exact_inst(a,c)) return false; continue; }
            if (a.op==AL_SLOT && (slots&val_bit(a.dst))) continue;
            bool private_access=a.a!=AL_NONE && (slots&val_bit(a.a));
            if (a.b!=AL_NONE && (slots&val_bit(a.b))) return false; /* address escape */
            if (private_access) {
                if ((a.op!=AL_LOAD && a.op!=AL_STORE) || a.width!=8 ||
                    c.dead || c.op!=AL_COPY || c.b!=AL_NONE || c.imm || c.width || c.alignment) return false;
                uint32_t reg;
                if (a.op==AL_LOAD) {
                    if (c.dst!=a.dst || c.flags!=0) return false;
                    reg=c.a;
                    ++counts->loads;
                } else {
                    if (c.a!=a.b || c.flags!=4) return false;
                    reg=c.dst;
                    ++counts->stores;
                }
                if (reg<p->values || reg>=q->values) return false;
                if (home[a.a]==AL_NONE) {
                    if (assigned&val_bit(reg)) return false;
                    assigned|=val_bit(reg);
                    home[a.a]=reg;
                } else if (home[a.a]!=reg) return false;
            } else if (!exact_inst(a,c)) return false;
        }
    }
    for (uint32_t v=0;v<p->values;++v)
        if ((slots&val_bit(v)) && home[v]==AL_NONE) return false;
    for (uint32_t v=p->values;v<q->values;++v)
        if (!(assigned&val_bit(v))) return false;
    return promotion_initialization(p,&g,slots);
}

/* Constant hoisting permits different values in unobserved registers
 * before their first definitions. Every use of a relocated literal must
 * have the same unique dominating definition on both sides. */
typedef struct AlConstants {
    uint32_t block[AL_VALUES];
    size_t at[AL_VALUES];
    uint64_t word[AL_VALUES];
} AlConstants;
static bool const_definitions(const AlProgram *p,const AlGraph *g,AlConstants *c) {
    unsigned defs[AL_VALUES]={};
    for (uint32_t v=0;v<p->values;++v) c->block[v]=AL_NONE;
    for (uint32_t b=0;b<p->blocks;++b) {
        const AlBlock *block=&p->block[b];
        for (size_t n=block->start;n<block->end;++n) {
            const AlInst *i=&p->inst[n];
            if (i->dead || i->dst==AL_NONE) continue;
            ++defs[i->dst];
            if (i->op==AL_CONST) {
                if (c->block[i->dst]!=AL_NONE) return false;
                c->block[i->dst]=b; c->at[i->dst]=n; c->word[i->dst]=i->imm;
            }
        }
    }
    for (uint32_t v=0;v<p->values;++v) if (c->block[v]!=AL_NONE && defs[v]!=1) return false;
    for (uint32_t b=0;b<p->blocks;++b) {
        if (!(g->reachable&al_bit(b))) continue;
        const AlBlock *block=&p->block[b];
        for (size_t n=block->start;n<=block->end;++n) {
            uint32_t uses[2]={AL_NONE,AL_NONE};
            if (n==block->end) {
                if (!block_traps(p,b) && (block->term.kind==AL_RETURN || block->term.kind==AL_BRANCH))
                    uses[0]=block->term.value;
            } else if (!p->inst[n].dead) {
                uses[0]=p->inst[n].a; uses[1]=p->inst[n].b;
            }
            for (unsigned j=0;j<2;++j) {
                uint32_t v=uses[j];
                if (v==AL_NONE || c->block[v]==AL_NONE) continue;
                uint32_t def=c->block[v];
                if (!(g->dom[b]&al_bit(def)) || (def==b && c->at[v]>=n)) return false;
            }
        }
    }
    return true;
}
static size_t next_nonliteral(const AlProgram *p,size_t n,size_t end) {
    while (n<end && (p->inst[n].dead || p->inst[n].op==AL_CONST)) ++n;
    return n;
}
static bool check_hoist(const AlProgram *p,const AlProgram *q,AlPassCounts *counts) {
    if (p->blocks!=q->blocks || p->values!=q->values) return false;
    AlGraph g={},h={};
    AlConstants first={},second={};
    if (!al_control_graph(p,&g) || !al_control_graph(q,&h) ||
        !const_definitions(p,&g,&first) || !const_definitions(q,&h,&second)) return false;
    for (uint32_t v=0;v<p->values;++v) {
        if ((first.block[v]==AL_NONE)!=(second.block[v]==AL_NONE)) return false;
        if (first.block[v]==AL_NONE) continue;
        if (first.word[v]!=second.word[v]) return false;
        if (first.block[v]!=second.block[v]) ++counts->hoisted;
    }
    for (uint32_t b=0;b<p->blocks;++b) {
        AlBlock x=p->block[b],y=q->block[b];
        if (!exact_term(x.term,y.term)) return false;
        size_t i=next_nonliteral(p,x.start,x.end), j=next_nonliteral(q,y.start,y.end);
        while (i<x.end && j<y.end) {
            if (!exact_inst(p->inst[i],q->inst[j])) return false;
            i=next_nonliteral(p,i+1,x.end); j=next_nonliteral(q,j+1,y.end);
        }
        if (i!=x.end || j!=y.end) return false;
    }
    return true;
}

static unsigned value_uses(const AlProgram *p,uint32_t v) {
    unsigned count=0;
    for (size_t k=0;k<p->count;++k) if (!p->inst[k].dead) {
        count+=p->inst[k].a==v;
        count+=p->inst[k].b==v;
    }
    for (uint32_t b=0;b<p->blocks;++b) {
        AlTerm t=p->block[b].term;
        if ((t.kind==AL_BRANCH || t.kind==AL_RETURN) && t.value==v) ++count;
    }
    return count;
}
static unsigned value_defs(const AlProgram *p,uint32_t v) {
    unsigned count=0;
    for (size_t k=0;k<p->count;++k) if (!p->inst[k].dead && p->inst[k].dst==v) ++count;
    return count;
}
static bool copy_is(const AlInst *i,uint32_t source) { return op_is(i,AL_COPY,source,AL_NONE) && i->flags==0; }

/* Rotate only a jump to a silent two-instruction head test. The cloned
 * destinations must be fresh, and the bypassed original destinations must
 * have no uses other than that head's compare and branch. Thus one target
 * edge corresponds to the source jump followed by the silent head test. */
static bool check_rotation(const AlProgram *p,const AlProgram *q,AlPassCounts *counts) {
    if (p->blocks!=q->blocks || q->values<p->values) return false;
    AlGraph g={},h={};
    AlConstants first={},second={};
    if (!al_control_graph(p,&g) || !al_control_graph(q,&h) ||
        !const_definitions(p,&g,&first) || !const_definitions(q,&h,&second)) return false;
    AlValueSet fresh=0;
    for (uint32_t b=0;b<p->blocks;++b) {
        AlBlock x=p->block[b],y=q->block[b];
        size_t old=x.end-x.start, now=y.end-y.start;
        if (now<old) return false;
        for (size_t n=0;n<old;++n) if (!exact_inst(p->inst[x.start+n],q->inst[y.start+n])) return false;
        if (now==old && exact_term(x.term,y.term)) continue;
        if (now!=old+2 || x.term.kind!=AL_JUMP || y.term.kind!=AL_BRANCH) return false;
        AlBlock head=p->block[x.term.yes], target_head=q->block[x.term.yes];
        if (head.term.kind!=AL_BRANCH || !exact_term(head.term,target_head.term) ||
            head.end-head.start!=target_head.end-target_head.start) return false;
        const AlInst *test[2]={};
        unsigned live=0;
        for (size_t n=0;n<head.end-head.start;++n) {
            const AlInst *a=&p->inst[head.start+n], *c=&q->inst[target_head.start+n];
            if (!exact_inst(*a,*c)) return false;
            if (a->dead) continue;
            if (live==2) return false;
            test[live++]=a;
        }
        if (live!=2 || !copy_is(test[0],test[0]->a) || !op_is(test[1],AL_NE,test[0]->dst,test[1]->b) ||
            value_defs(p,test[0]->dst)!=1 || value_defs(p,test[1]->dst)!=1 ||
            value_uses(p,test[0]->dst)!=1 || value_uses(p,test[1]->dst)!=1 ||
            head.term.value!=test[1]->dst) return false;
        const AlInst *clone=&q->inst[y.start+old];
        if (!copy_is(clone,test[0]->a) || !op_is(clone+1,AL_NE,clone[0].dst,test[1]->b) ||
            y.term.value!=clone[1].dst || y.term.yes!=head.term.yes || y.term.no!=head.term.no) return false;
        for (unsigned n=0;n<2;++n) {
            uint32_t v=clone[n].dst;
            if (v<p->values || (fresh&val_bit(v)) || value_defs(q,v)!=1 || value_uses(q,v)!=1) return false;
            fresh|=val_bit(v);
        }
        ++counts->rotated;
    }
    for (uint32_t v=p->values;v<q->values;++v) if (!(fresh&val_bit(v))) return false;
    return true;
}
#endif
