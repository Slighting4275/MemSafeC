#ifndef MSC_LIFETIME_CFG_H
#define MSC_LIFETIME_CFG_H

/* Restricted concrete path semantics. A holder carries a single issue-site
 * rank and an invalidity bit. No joined sets occur in this interpreter.
 * Every place here has a direct backing declaration, and a reissue is a
 * fresh binding. Indirect conflict completeness is a separate premise. */
enum LifetimeOp { LifeIssue, LifeCopy, LifeWrite, LifeRead, LifeUse, LifeReturn, LifeSilent };
typedef struct LifetimeEvent {
    enum LifetimeOp op;
    unsigned dst, src, issue;
} LifetimeEvent;
typedef struct LifetimeLoan { unsigned object; bool exclusive; } LifetimeLoan;
typedef struct LifetimeGraph {
    LifetimeEvent events[6][2];
    unsigned counts[6], successors[6];
    LifetimeLoan loans[3];
} LifetimeGraph;

/* Transpose of direct loan propagation. Four predicates per holder:
 * three site memberships and invalidity. Bit 8 is the constant true
 * (reachable) fact. A demanded generated site consumes that fact. */
static unsigned demand_before(const LifetimeGraph *g,LifetimeEvent e,unsigned need,bool observe) {
    unsigned dst=4*e.dst, src=4*e.src;
    if (e.op==LifeCopy)
        return (need & ~(15u<<dst)) | (((need>>dst)&15u)<<src);
    if (e.op==LifeUse || e.op==LifeReturn)
        return observe ? need|(8u<<src) : need;
    if (e.op==LifeSilent) return need;
    bool issue=e.op==LifeIssue;
    if (issue) {
        if (need & (1u<<(dst+e.issue))) need|=256;
        need &= ~(15u<<dst);
    }
    unsigned object=issue?g->loans[e.issue].object:e.src;
    bool exclusive=e.op==LifeWrite || (issue && g->loans[e.issue].exclusive);
    for (unsigned h=0;h<8;h+=4) if (need & (8u<<h))
        for (unsigned k=0;k<3;k++)
            if (g->loans[k].object==object && (exclusive || g->loans[k].exclusive))
                need|=1u<<(h+k);
    return need;
}

static unsigned demand_errors(const LifetimeGraph *g) {
    unsigned errors=0;
    for (unsigned target=3;target<=4;target++) {
        unsigned in[6]={},strict=0;
        bool changed;
        do {
            changed=false;
            for (unsigned b=6;b--;) {
                unsigned need=0;
                for (unsigned j=0;j<6;j++)
                    if (g->successors[b] & (1u<<j)) need|=in[j];
                for (unsigned i=g->counts[b];i--;)
                    need=demand_before(g,g->events[b][i],need,b==target);
                CHECK(!(in[b] & ~need));
                if (need!=in[b]) {
                    CHECK(++strict<=6*9);
                    changed=true;
                    in[b]=need;
                }
            }
        } while (changed);
        if (in[0]&256) errors|=1u<<target;
    }
    return errors;
}

/* Encoded holder values: zero for no loan, 1..3 for valid sites,
 * 5..7 for invalid sites. Bit 2 is the invalidity marker. */
static unsigned lifetime_step(const LifetimeGraph *g,LifetimeEvent event,
                              unsigned state,bool *invalid_use) {
    unsigned held[2]={state&7,(state>>3)&7};
    switch (event.op) {
        case LifeIssue:
        case LifeWrite:
        case LifeRead: {
            unsigned object=event.op==LifeIssue?g->loans[event.issue].object:event.src;
            bool write=event.op==LifeWrite||(event.op==LifeIssue&&g->loans[event.issue].exclusive);
            for (unsigned holder=0;holder<2;++holder) {
                if (event.op==LifeIssue&&holder==event.dst) continue;
                unsigned site=held[holder]&3;
                if (!site) continue;
                LifetimeLoan loan=g->loans[site-1];
                if (loan.object==object&&(write||loan.exclusive)) held[holder]|=4;
            }
            if (event.op==LifeIssue) held[event.dst]=event.issue+1;
            break;
        }
        case LifeCopy: held[event.dst]=held[event.src]; break;
        case LifeUse: case LifeReturn: *invalid_use|=(held[event.src]&4)!=0; break;
        case LifeSilent: break;
    }
    return held[0]|(held[1]<<3);
}

/* Alpha of one concrete occurrence. Pack the same coordinates consumed
 * by demand_before. Empty, valid and invalid bindings remain distinct. */
static unsigned lifetime_alpha(unsigned state) {
    unsigned facts=0;
    for (unsigned h=0;h<2;h++) {
        unsigned value=(state>>(3*h))&7u, id=value&3u;
        CHECK(id || !value);
        if (id) facts|=((1u<<(id-1))|((value&4u)<<1))<<(4*h);
    }
    return facts;
}

static unsigned lifetime_row(const ScBorrowState *s) {
    unsigned facts=0;
    for (unsigned l=0;l<4;l++) {
        CHECK(s->loans[l].num_words==1 && !(s->loans[l].words[0]>>s->loans[l].num_bits));
        unsigned row=(unsigned)s->loans[l].words[0]|((unsigned)s->invalid[l]<<3);
        if (l<2) CHECK(!row);
        else facts|=row<<(4*(l-2));
    }
    return facts;
}

/* Observe the very same production solver used by sc_check_borrows_func.
 * Compare its entire IN and OUT projection, including the dead predecessor.
 * Independently transpose each block against every singleton output query. */
static void lifetime_solution(ScArena *arena,const LifetimeGraph *g,const ScMirFunc *fn,
                              const unsigned *entry,const unsigned *exit_facts) {
    ScLoan loans[3]={};
    uint32_t map[6][2]={},*maps[6]={},count=0;
    ScBorrowState in[6]={},out[6]={},scratch={};
    for (unsigned b=0;b<6;b++) {
        maps[b]=map[b];
        for (unsigned j=0;j<g->counts[b];j++) {
            const ScMirStmt *s=&fn->blocks[b].stmts[j];
            if (s->kind!=SC_MIR_BORROW) continue;
            CHECK(count<3 && count==g->events[b][j].issue);
            loans[count]=(ScLoan){.id=count,.is_mut=s->is_mut,.place=s->src};
            map[b][j]=count++;
        }
    }
    sc_bstate_alloc(arena,&scratch,4,count);
    scratch.types=sc_arena_alloc_array(arena,const ScType *,4);
    for (unsigned b=0;b<6;b++) {
        sc_bstate_alloc(arena,&in[b],4,count);
        sc_bstate_alloc(arena,&out[b],4,count);
        CHECK(!lifetime_row(&in[b]) && !lifetime_row(&out[b]));
    }
    /* GD8 dense schedule, with the optional root filter absent. These
     * graphs only issue direct loans so there are no shared ancestry rows. */
    ScBorrowState before[6]={},after[6]={};
    for(unsigned b=0;b<6;b++){
        sc_bstate_alloc(arena,before+b,4,count);
        sc_bstate_alloc(arena,after+b,4,count);
    }
    bool changed=true;
    while(changed){
        changed=false;
        for(unsigned b=0;b<6;b++){
            const ScMirBlock *bb=fn->blocks+b;
            for(size_t p=0;p<bb->pred_count;p++)
                (void)sc_bstate_join(before+b,after+bb->preds[p],4);
            sc_bstate_copy(&scratch,before+b,4);
            changed|=sc_transfer_borrow_block(fn,bb,loans,count,maps[b],&scratch,nullptr);
            if(!sc_bstate_equals(after+b,&scratch,4)){
                sc_bstate_copy(after+b,&scratch,4);
                changed=true;
            }
        }
    }
    uint8_t index[4]={};
    for(unsigned k=0;k<count;k++){
        CHECK(!loans[k].place.has_deref&&loans[k].place.local<4);
        index[loans[k].place.local]|=loans[k].is_mut?3:1;
    }
    scratch.roots=index;
    sc_solve_borrow_states(fn,loans,count,maps,in,out,&scratch);
    for (unsigned b=0;b<6;b++) {
        CHECK(sc_bstate_equals(before+b,in+b,4)&&sc_bstate_equals(after+b,out+b,4));
        unsigned input=lifetime_row(&in[b]),output=lifetime_row(&out[b]);
        CHECK(input==entry[b] && output==exit_facts[b]);
        unsigned joined=0;
        for (unsigned p=0;p<6;p++)
            if (g->successors[p]&(1u<<b)) joined|=lifetime_row(&out[p]);
        CHECK(input==joined);
        for (unsigned bit=1;bit<256;bit<<=1) {
            unsigned need=bit;
            for (unsigned j=g->counts[b];j--;) need=demand_before(g,g->events[b][j],need,false);
            CHECK(!!(need&(input|256u))==!!(output&bit));
        }
        sc_bstate_copy(&scratch,&in[b],4);
        CHECK(!sc_transfer_borrow_block(fn,&fn->blocks[b],loans,count,maps[b],&scratch,nullptr));
        CHECK(sc_bstate_equals(&scratch,&out[b],4));
    }
}

static unsigned lifetime_path_errors(const LifetimeGraph *graph,unsigned *entry,unsigned *exit_facts) {
    bool seen[6][64]={};
    unsigned queue[6*64], head=0, tail=1, errors=0;
    queue[0]=0; seen[0][0]=true;
    while (head<tail) {
        unsigned node=queue[head++], block=node/64, state=node%64;
        entry[block]|=lifetime_alpha(state);
        for (unsigned i=0;i<graph->counts[block];++i) {
            bool invalid_use=false;
            state=lifetime_step(graph,graph->events[block][i],state,&invalid_use);
            if (invalid_use) errors|=1u<<block;
        }
        exit_facts[block]|=lifetime_alpha(state);
        for (unsigned next=0;next<6;++next)
            if ((graph->successors[block]&(1u<<next))&&!seen[next][state]) {
                seen[next][state]=true;
                queue[tail++]=next*64+state;
            }
    }
    return errors;
}

static LifetimeGraph lifetime_graph(unsigned shape) {
    LifetimeGraph graph={};
    graph.loans[0]=(LifetimeLoan){0,(shape&1)!=0};
    graph.loans[1]=(LifetimeLoan){(shape>>1)&1,(shape&4)!=0};
    graph.loans[2]=(LifetimeLoan){(shape>>3)&1,(shape&16)!=0};
    graph.events[0][0]=(LifetimeEvent){LifeIssue,0,0,0};
    graph.events[0][1]=(LifetimeEvent){LifeIssue,1,0,1};
    graph.counts[0]=2;
    graph.successors[0]=(1u<<1)|((shape&32)?(1u<<2):0);
    graph.events[1][0]=(LifetimeEvent){(shape&64)?LifeWrite:LifeRead,0,(shape>>7)&1,0};
    graph.counts[1]=1;
    graph.successors[1]=(1u<<2)|(1u<<3);
    graph.events[2][0]=(LifetimeEvent){(shape&256)?LifeIssue:LifeCopy,(shape>>9)&1,1-((shape>>9)&1),2};
    graph.counts[2]=1;
    graph.successors[2]=1u<<3;
    graph.events[3][0]=(LifetimeEvent){LifeUse,0,(shape>>10)&1,0};
    graph.counts[3]=1;
    graph.successors[3]=(1u<<4)|((shape&2048)?(1u<<1):0);
    graph.events[4][0]=(LifetimeEvent){LifeReturn,0,1-((shape>>10)&1),0};
    graph.counts[4]=1;
    /* Unreachable predecessor contributes no concrete path. Its abstract
     * warning can be conservative under the actual borrow solver. */
    graph.events[5][0]=(LifetimeEvent){LifeWrite,0,0,0};
    graph.counts[5]=1;
    graph.successors[5]=1u<<2;
    return graph;
}

/* Independent forward collecting semantics versus the production solver.
 * A mathematical induction on a finite path justifies this inclusion
 * given represented events and sound direct conflict witnesses. */
static void production_lifetime_cfg(void) {
    unsigned concrete_reject=0, conservative_reject=0;
    ScSourceManager sources;
    sc_srcmgr_init(&sources);
    ScFileId diagnostic_file=sc_srcmgr_add_buffer(&sources,"lifetime-cfg.sc","use\nreturn\n",11);
    for (unsigned shape=0;shape<4096;++shape) {
        ScArena arena;
        sc_arena_init(&arena,4096);
        LifetimeGraph g=lifetime_graph(shape);
        ScMirStmt statements[6][2]={};
        ScMirBlock blocks[6]={};
        uint32_t predecessors[6][6];
        for (unsigned b=0;b<6;++b) {
            blocks[b]=(ScMirBlock){.id=b,.stmts=statements[b],.stmt_count=g.counts[b],.preds=predecessors[b]};
            for (unsigned pred=0;pred<6;++pred)
                if (g.successors[pred]&(1u<<b)) predecessors[b][blocks[b].pred_count++]=pred;
            for (unsigned j=0;j<g.counts[b];++j) {
                LifetimeEvent e=g.events[b][j];
                ScMirStmt *s=&statements[b][j];
                switch (e.op) {
                    case LifeIssue:
                        s->kind=SC_MIR_BORROW;
                        s->dst.local=e.dst+2;
                        s->src.local=g.loans[e.issue].object;
                        s->is_mut=g.loans[e.issue].exclusive;
                        break;
                    case LifeCopy:
                        s->kind=SC_MIR_COPY_BORROW; s->dst.local=e.dst+2; s->src.local=e.src+2; break;
                    case LifeWrite: s->kind=SC_MIR_WRITE_PLACE; s->dst.local=e.src; break;
                    case LifeRead: s->kind=SC_MIR_READ_PLACE; s->src.local=e.src; break;
                    case LifeUse: s->kind=SC_MIR_DEREF_READ; s->src.local=e.src+2; s->span=sc_span_make(diagnostic_file,0,3); break;
                    case LifeReturn: s->kind=SC_MIR_RETURN_VAL; s->src.local=e.src+2; s->span=sc_span_make(diagnostic_file,4,6); break;
                    case LifeSilent: s->kind=SC_MIR_INIT; break;
                }
            }
        }
        ScType plain={};
        ScMirLocal locals[]={{.type=&plain},{.type=&plain},{.type=&plain},{.type=&plain}};
        ScMirFunc fn={.locals=locals,.local_count=4,.blocks=blocks,.block_count=6};
        FILE *diagnostics=tmpfile();
        CHECK(diagnostics);
        ScDiagEngine diag={.srcmgr=&sources,.out=diagnostics};
        unsigned entry[6]={},exit_facts[6]={};
        unsigned concrete=lifetime_path_errors(&g,entry,exit_facts);
        lifetime_solution(&arena,&g,&fn,entry,exit_facts);
        CHECK(demand_errors(&g)==concrete);
        sc_check_borrows_func(&arena,&diag,&fn);
        CHECK(!concrete || diag.error_count!=0);
        CHECK(fflush(diagnostics)==0 && fseek(diagnostics,0,SEEK_SET)==0);
        char text[8192]={};
        CHECK(fread(text,1,sizeof text-1,diagnostics)<sizeof text-1 && feof(diagnostics));
        CHECK(fclose(diagnostics)==0);
        unsigned observed=0;
        if (strstr(text," --> lifetime-cfg.sc:1:1")) observed|=1u<<3;
        if (strstr(text," --> lifetime-cfg.sc:2:1")) observed|=1u<<4;
        CHECK(!(concrete & ~observed));
        CHECK(diag.error_count==(unsigned)((observed>>3)&1)+((observed>>4)&1));
        concrete_reject+=concrete!=0;
        conservative_reject+=!concrete&&diag.error_count!=0;
        sc_arena_destroy(&arena);
    }
    sc_srcmgr_destroy(&sources);
    puts("PASS production fixed points: 49152 boundary states, 196608 transposed coordinates");
    printf("PASS collecting lifetime paths: 4096 CFGs, %u concrete rejects, %u conservative rejects\n",
           concrete_reject,conservative_reject);
}
#endif
