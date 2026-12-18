#include "arena_lir.h"
#include "evidence.h"

#include <inttypes.h>
#include <stdlib.h>

/* Opaque values have distinct symbolic identities. They may coincide
 * numerically, but the verifier never relies on inequality of identities. */
typedef struct Symbol { bool constant; uint64_t word; } Symbol;
typedef struct Expression { AlOp op; Symbol a,b; } Expression;
typedef struct AlCounts {
    unsigned blocks, instructions, folded, identity, redirected, removed;
    unsigned maps, releases, init, growth, reset, drain;
    bool witness[AL_VALUES];
} AlCounts;

#include "arena_lir_construction.h"
#include "arena_lir_composition.h"
#include "arena_lir_passes.h"
#include "arena_paths.h"

static bool symbol_equal(Symbol a,Symbol b) { return a.constant==b.constant && a.word==b.word; }
static Symbol literal(uint64_t word) { return (Symbol){true,word}; }
static Expression value(Symbol s) { return (Expression){.op=AL_COPY,.a=s}; }

static Expression normalize(const AlInst *i,const Symbol state[AL_VALUES]) {
    if (i->op==AL_CONST) return value(literal(i->imm));
    Symbol a=i->a==AL_NONE?(Symbol){}:state[i->a];
    Symbol b=i->b==AL_NONE?(Symbol){}:state[i->b];
    if (i->op==AL_COPY) return value(a);
    if (al_pure(i->op)) {
        uint64_t word;
        if (a.constant && b.constant && al_constant(i->op,a.word,b.word,&word)) return value(literal(word));
        if (i->op==AL_ADD && b.constant && b.word==0) return value(a);
        if (i->op==AL_ADD && a.constant && a.word==0) return value(b);
    }
    return (Expression){i->op,a,b};
}
static bool expression_equal(Expression a,Expression b) {
    return a.op==b.op && symbol_equal(a.a,b.a) && symbol_equal(a.b,b.b);
}
static bool term_equal(AlTerm a,AlTerm b,const Symbol state[AL_VALUES]) {
    if (a.kind!=b.kind || a.yes!=b.yes || a.no!=b.no || a.width!=b.width) return false;
    return (a.kind!=AL_RETURN && a.kind!=AL_BRANCH) || symbol_equal(state[a.value],state[b.value]);
}

/* Parallel instruction proof, before vs. the output with its dead markings
 * temporarily ignored. Every block starts with arbitrary equal word files.
 * A fresh symbol represents the identical result of an unchanged operation,
 * including a coupled service response or a read of equal modeled memory. */
static TvStatus same_blocks(const AlProgram *p,const AlProgram *q,AlCounts *counts) {
    if (p->blocks!=q->blocks || p->values!=q->values || p->count!=q->count) return TV_UNSUPPORTED;
    for (uint32_t b=0;b<p->blocks;++b) {
        const AlBlock *x=&p->block[b], *y=&q->block[b];
        if (x->start!=y->start || x->end!=y->end) return TV_UNSUPPORTED;
        Symbol state[AL_VALUES];
        for (uint32_t v=0;v<p->values;++v) state[v]=(Symbol){false,v};
        for (size_t n=x->start;n<x->end;++n) {
            const AlInst *a=&p->inst[n], *c=&q->inst[n];
            if (a->dead) return TV_UNSUPPORTED;
            if (a->dst!=c->dst || a->width!=c->width || a->alignment!=c->alignment ||
                a->flags!=c->flags) return TV_UNSUPPORTED;
            if (!al_pure(a->op) && (a->op!=c->op || a->imm!=c->imm)) return TV_INVALID;
            if (al_pure(a->op) && !al_pure(c->op)) return TV_INVALID;
            Expression before=normalize(a,state), after=normalize(c,state);
            if (!expression_equal(before,after)) {
                fprintf(stderr,"arena LIR value/effect obligation failed at block %u instruction %zu\n",b,n-x->start);
                return TV_INVALID;
            }
            if (a->op!=c->op) {
                if (c->op==AL_CONST) ++counts->folded;
                else if (c->op==AL_COPY) ++counts->identity;
                else return TV_UNSUPPORTED;
            } else if (a->a!=c->a || a->b!=c->b) ++counts->redirected;
            if (a->dst!=AL_NONE)
                state[a->dst]=before.op==AL_COPY?before.a:(Symbol){false,p->values+n};
            ++counts->instructions;
        }
        if (!term_equal(x->term,y->term,state)) return TV_INVALID;
        ++counts->blocks;
    }
    return TV_VERIFIED;
}

/* Project away the destinations of removed total operations. Their original
 * definitions are unique and no retained instruction or terminator can read
 * them, on any execution path. This is deliberately stronger than liveness
 * at a particular observed execution. */
static TvStatus dead_removal(const AlProgram *p,AlCounts *counts) {
    unsigned definitions[AL_VALUES]={};
    bool used[AL_VALUES]={};
    for (size_t n=0;n<p->count;++n) {
        const AlInst *i=&p->inst[n];
        if (i->dst!=AL_NONE) ++definitions[i->dst];
        if (i->dead) continue;
        if (i->a!=AL_NONE) used[i->a]=true;
        if (i->b!=AL_NONE) used[i->b]=true;
    }
    for (uint32_t b=0;b<p->blocks;++b) {
        AlTerm t=p->block[b].term;
        if (t.kind==AL_RETURN || t.kind==AL_BRANCH) used[t.value]=true;
        if (t.kind==AL_EMPTY) return TV_UNSUPPORTED;
    }
    for (size_t n=0;n<p->count;++n) {
        const AlInst *i=&p->inst[n];
        if (!i->dead) continue;
        if ((i->op!=AL_CONST && i->op!=AL_COPY) || i->dst==AL_NONE ||
            definitions[i->dst]!=1 || used[i->dst] || counts->witness[i->dst]) return TV_INVALID;
        ++counts->removed;
    }
    return TV_VERIFIED;
}

static TvStatus read_file_lir(const char *path,AlProgram *p) {
    FILE *f=fopen(path,"rb");
    if (f==nullptr) return TV_INVALID;
    TvStatus s=al_read(f,p);
    return fclose(f)==0?s:TV_INVALID;
}

static TvStatus verify_passes(const char *dir,AlProgram *p,AlProgram *q,AlPassCounts *counts) {
    static const char *const names[]={
        "after.lir","pass-fold.lir","pass-promote.lir","pass-refold.lir",
        "pass-inline.lir","pass-hoist.lir","pass-hoist-fold.lir","pass-rotate.lir"
    };
    char previous[EVIDENCE_PATH_CAPACITY],current[EVIDENCE_PATH_CAPACITY];
    if (!evidence_path(previous,sizeof previous,dir,names[0])) return TV_INVALID;
    for (unsigned i=1;i<sizeof names/sizeof names[0];++i) {
        if (!evidence_path(current,sizeof current,dir,names[i])) return TV_INVALID;
        if (i==1 || i==3 || i==4 || i==6) {
            if (!evidence_same_file(previous,current)) return TV_UNSUPPORTED;
            if (i!=1) ++counts->unchanged;
        } else {
            *p=(AlProgram){}; *q=(AlProgram){};
            TvStatus status=read_file_lir(previous,p);
            if (status==TV_VERIFIED) status=read_file_lir(current,q);
            if (status!=TV_VERIFIED) return status;
            if (i==7 && !client_paths(q)) return TV_INVALID;
            bool ok=i==2?check_promotion(p,q,counts):i==5?check_hoist(p,q,counts):check_rotation(p,q,counts);
            if (!ok) {
                fprintf(stderr,"arena pass obligations failed at %s\n",names[i]);
                return TV_INVALID;
            }
        }
        memcpy(previous,current,strlen(current)+1);
    }
    return TV_VERIFIED;
}

static TvStatus validate(const char *dir) {
    char before[EVIDENCE_PATH_CAPACITY], after[EVIDENCE_PATH_CAPACITY];
    if (!evidence_path(before,sizeof before,dir,"before.lir") ||
        !evidence_path(after,sizeof after,dir,"after.lir")) return TV_INVALID;
    AlProgram *p=calloc(1,sizeof *p), *q=calloc(1,sizeof *q);
    if (p==nullptr || q==nullptr) { free(p); free(q); return TV_INVALID; }
    AlCounts counts={};
    TvStatus s=read_file_lir(before,p);
    if (s==TV_VERIFIED) s=read_file_lir(after,q);
    if (s==TV_VERIFIED) s=same_blocks(p,q,&counts);
    if (s==TV_VERIFIED) s=check_construction(p,&counts,true);
    if (s==TV_VERIFIED && !client_paths(p)) s=TV_INVALID;
    if (s==TV_VERIFIED) s=dead_removal(q,&counts);
    AlCounts after_counts={};
    if (s==TV_VERIFIED) s=check_construction(q,&after_counts,false);
    if (s==TV_VERIFIED && (counts.maps!=after_counts.maps ||
                           counts.releases!=after_counts.releases)) s=TV_INVALID;
    AlPassCounts passes={};
    if (s==TV_VERIFIED) s=verify_passes(dir,p,q,&passes);
    if (s==TV_VERIFIED && !compose_arena_translation()) s=TV_INVALID;
    if (s==TV_VERIFIED) {
        printf("PASS arena first-fold equivalence: %u blocks, %u instructions, %u literal folds, %u identities, %u operand rewrites, %u dead definitions\n",
               counts.blocks,counts.instructions,counts.folded,counts.identity,counts.redirected,counts.removed);
        printf("PASS arena LIR construction: %u initial maps, %u growth/commit fragments, %u drain loops, %u reset tails\n",
               counts.init,counts.growth,counts.drain,counts.reset);
        printf("PASS arena LIR symbolic guards: %u map and %u release sites before folding, %u map and %u release sites after folding\n",
               counts.maps,counts.releases,after_counts.maps,after_counts.releases);
        puts("PASS arena client paths: 64 observations before and after optimization");
        puts("PASS arena lifecycle proof composition: init, fit, grow, reset and destroy, including terminal branches");
        printf("PASS arena stack promotion: %u private slots, %u loads, %u stores\n",passes.slots,passes.loads,passes.stores);
        printf("PASS arena optimizer composition: %u literal relocations, %u rotated edges, %u unchanged passes\n",
               passes.hoisted,passes.rotated,passes.unchanged);
    }
    free(p);
    free(q);
    return s;
}

int main(int argc,char **argv) {
    const char *dir;
    if (argc==2) dir=argv[1];
    else if (argc==6 && strcmp(argv[1],"--bundle")==0) {
        if (strcmp(argv[5],"unbound")==0 || !arena_lir_evidence(argv[2],argv[3],argv[4],argv[5],false)) return TV_INVALID;
        dir=argv[2];
    } else return TV_INVALID;
    TvStatus status=validate(dir);
    if (status==TV_UNSUPPORTED) puts("UNSUPPORTED arena LIR projection");
    if (status==TV_INVALID) fputs("REJECT arena LIR proof obligations\n",stderr);
    return status;
}
