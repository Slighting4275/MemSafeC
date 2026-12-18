#ifndef MSC_FLOW_RULES_H
#define MSC_FLOW_RULES_H
#include "flow_source_rules.h"
#include "lifetime_model.h"

/* One arbitrary backing atom. A concrete witness through a reference
 * may use either predecessor. Output substitution uses the entry snapshot,
 * even if two formal results alias. Missing roots must be conservative. */
static bool flow_projection(void) {
    for (unsigned i=0;i<65536;i++) {
        unsigned actual=i&3, targets=(i>>2)&3, values=(i>>4)&3, may=(i>>6)&3;
        unsigned join=(i>>8)&3, other=(i>>10)&3;
        bool unknown=i&4096, weak=i&8192, old=i&16384, alternative=i&32768;
        if ((actual & ~targets) || (values & ~may)) continue;
        unsigned merged=targets | join;
        if (unknown) merged=3;
        bool mapped=false;
        for (unsigned bit=1;bit<=2;bit*=2)
            if (merged & bit) mapped|=(may & bit)!=0;
        if ((actual & values) && !mapped) return false;
        /* One concrete write chooses a leaf. A singleton strong update is
         * sound only when that leaf is definitely its destination. */
        if (!actual || actual==3) continue;
        bool selected=actual==1;
        bool out=old;
        if (merged&1) {
            if (merged==1 && !weak && !alternative) out=false;
            out|=mapped;
        }
        if (alternative) out|=(other & may)!=0;
        if ((selected ? !!(actual & values) : old) && !out) return false;
        if (alternative && (other & values) && !out) return false;
    }
    /* A common atom implies common field prefix and intersecting half-open
     * element ranges. Erasing index information never separates the atom. */
    for (unsigned l=0;l<4;l++) for (unsigned r=l;r<=4;r++)
    for (unsigned a=0;a<4;a++) for (unsigned b=a;b<=4;b++) {
        bool common=false;
        for (unsigned k=0;k<4;k++) common|=l<=k && k<r && a<=k && k<b;
        if (common!=(l<r && a<b && l<b && a<r)) return false;
    }
    return alias_induction();
}

/* Backward demand is dual to the forward invalidation bit. For one
 * holder, copies substitute the source for the overwritten destination.
 * Join is existential over successors, including an arbitrary back edge. */
static unsigned demand_step(unsigned next,unsigned reads,unsigned kill,unsigned source) {
    return reads | (next & ~kill) | ((next & kill)?source:0);
}
static bool demand_induction(void) {
    for (unsigned i=0;i<4096;i++) {
        unsigned next=i&3, other=(i>>2)&3, use=(i>>4)&3;
        unsigned kill=(i>>6)&3, source=(i>>8)&3, bad=i>>10;
        if (kill==3 || source==3 || (!kill && source)) continue;
        unsigned want=demand_step(next,use,kill,source);
        unsigned join=demand_step(next|other,use,kill,source);
        if (join!=(want|demand_step(other,use,kill,source))) return false;
        unsigned after=bad;
        for (unsigned bit=1;bit<=2;bit*=2) if (kill & bit) {
            after &= ~bit;
            if (source & bad) after |= bit;
        }
        if (!!(bad & want)!=((bad & use)!=0 || (after & next)!=0)) return false;
    }
    return loan_induction();
}

/* Observe one permission through nested parent/child loans. A read-only
 * sibling blocks writes. Activation of an exclusive loan requires a clear
 * path and cannot restore a right lost by an intervening invalidation. */
static bool nested_authority(void) {
    for (unsigned i=0;i<4096;i++) {
        unsigned root=i&3, child=(i>>2)&3, grand=(i>>4)&3;
        unsigned siblings=(i>>6)&3, revoked=(i>>8)&3;
        bool stale=i&1024, exclusive=i&2048;
        if ((child & ~root) || (grand & ~child) || (child & siblings)) continue;
        unsigned available=stale?0:root & ~revoked & ~siblings;
        unsigned live=grand & available;
        if (live & ~(child & available)) return false;
        unsigned blocked=exclusive?3u:2u;
        if (!exclusive && (child&2)) continue;
        unsigned parent=available & ~blocked;
        if ((parent&2) || (exclusive && parent)) return false;
        unsigned restored=root;
        restored &= ~siblings;
        restored &= ~revoked;
        if (stale) restored=0;
        if (restored!=available || (parent & ~restored)) return false;
    }
    return authority_induction();
}

/* A contract denotes a partial state transformer and a trace ending at
 * the first terminal event. Compare a recursive specification with a
 * left-to-right interpreter of a selected capture, replacement and tail.
 * A destructor may inspect the new slot and update a framed mutable bit. */
typedef struct FlowEffect {
    unsigned trace, live, released, state, observation;
    bool stop;
} FlowEffect;
static void flow_event(FlowEffect *f,unsigned tag) {
    f->trace=f->trace*8+tag;
}
static bool contract_induction(void) {
    for (unsigned i=0;i<256;i++) {
        bool occupied=i&1, capture=i&2, move=i&4, mutate=i&8;
        bool terminal=i&16, release=i&32, defer=i&64, initial=i&128;
        FlowEffect spec={.live=1,.state=initial},run={.live=occupied,.state=initial};
        bool pending=capture && !move;
        /* 1 capture old, 2 install, 3 old call, 4 release, 5 temporary,
         * 6 deferred operation, 7 return. */
        spec.trace=012;
        if (occupied) {
            spec.trace=0123;
            spec.state^=mutate;
            spec.stop=terminal;
            if (!terminal && release) { spec.trace=01234; spec.released=1; }
        }
        if (!spec.stop) {
            if (pending) { spec.trace=8*spec.trace+5; spec.state^=1; }
            if (defer) { spec.trace=8*spec.trace+6; spec.state=0; }
            spec.trace=8*spec.trace+7;
            spec.observation=spec.state+2;
        }
        bool saved=false;
        for (unsigned tag=1;tag<=7 && !run.stop;tag++) {
            switch (tag) {
                case 1: saved=run.live; break;
                case 2: run.live=1; break;
                case 3:
                    if (!saved) continue;
                    if (!run.live) return false;
                    run.state^=mutate;
                    run.stop=terminal;
                    break;
                case 4: if (!saved || !release) continue; ++run.released; break;
                case 5: if (!capture || move) continue; run.state^=1; break;
                case 6: if (!defer) continue; run.state=0; break;
                case 7: run.observation=run.state+2*run.live; break;
            }
            flow_event(&run,tag);
        }
        if (spec.trace!=run.trace || spec.live!=run.live || spec.state!=run.state ||
            spec.stop!=run.stop || spec.released!=run.released ||
            spec.observation!=run.observation) return false;
    }
    return effect_induction();
}

enum FlowFact { F_REGION,F_MIR,F_LIR,F_GLUE,F_TARGET,F_DEMAND,F_CHILD,F_CONTRACT,F_PRIOR,
                F_ORIGIN,F_LEGAL,F_TRACE,F_COMPOSED };
static bool flow_derive(ArenaFacts facts) {
    static const ArenaInference steps[]={
        {CL(F_REGION)|CL(F_MIR)|CL(F_TARGET),CL(F_ORIGIN)},
        {CL(F_ORIGIN)|CL(F_DEMAND)|CL(F_CHILD),CL(F_LEGAL)},
        {CL(F_LEGAL)|CL(F_GLUE)|CL(F_CONTRACT),CL(F_TRACE)},
        {CL(F_TRACE)|CL(F_PRIOR)|CL(F_LIR),CL(F_COMPOSED)}
    };
    for (unsigned i=0;i<sizeof steps/sizeof steps[0];i++)
        if (!arena_infer(&facts,steps[i])) return false;
    return (facts&CL(F_COMPOSED))!=0;
}

static bool verify_flow(char units[][1024*1024],ArenaFacts previous) {
    static const struct { unsigned unit; bool (*accept)(const char *); const char *change; } checks[]={
        {ALIASES,admit_region_inputs,"while (inner->depth > outer->depth)"},
        {PLACES,admit_mir_flow,"sc_mir_term_branch(lc, then_bb, else_bb, cond->span);"},
        {SLOTS,admit_lir_flow,"bb->term = (ScLirTerm){ .kind = LIR_TERM_JNZ"},
        {EFFECTS,admit_destructor_selection,"sc_glue_mark(tc, t->array.elem);"}
    };
    ArenaFacts facts=0;
    for (unsigned i=0;i<sizeof checks/sizeof checks[0];i++) {
        char *unit=units[checks[i].unit];
        if (!checks[i].accept(unit) || !reject_cleanup_mutation(unit,checks[i].change,0,'X',checks[i].accept)) {
            fprintf(stderr,"REJECT flow source group %u\n",i);
            return false;
        }
        facts|=CL(i);
    }
    if (flow_projection()) facts|=CL(F_TARGET);
    if (demand_induction()) facts|=CL(F_DEMAND);
    if (nested_authority()) facts|=CL(F_CHILD);
    if (contract_induction()) facts|=CL(F_CONTRACT);
    if (ownership_derive(previous)) facts|=CL(F_PRIOR);
    if (!flow_derive(facts)) return false;
    for (unsigned i=0;i<F_ORIGIN;i++) if (flow_derive(facts & ~CL(i))) return false;
    puts("PASS frontend flow: 68 bodies, 4 mutations and 9 missing premises rejected");
    if (!lifetime_summary_model() || !lifetime_atom_model()) return false;
    puts("PASS lifetime model partitions: 256 recursive equations and 1024 storage atom cases");
    return true;
}
#endif
