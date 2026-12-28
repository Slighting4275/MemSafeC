#ifndef MSC_LIFETIME_PRODUCTION_H
#define MSC_LIFETIME_PRODUCTION_H
#include "lifetime_model.h"

/* Compare the fixed-point algorithm of the private production region checker
 * with the independent normal-return path oracle. MIR functions have two
 * immutable reference inputs and a fresh result. The base may be absent. */
static void recursive_lifetimes(void) {
    ScType integer={.kind=SC_TY_PRIM,.prim=SC_PRIM_I32,.is_const=true};
    ScType reference={.kind=SC_TY_PTR,.ptr.inner=&integer};
    CHECK(lifetime_summary_model() && lifetime_atom_model());
    for (unsigned shape=0;shape<256;++shape) {
        ScArena arena;
        sc_arena_init(&arena,4096);
        LifetimeFunction cases[2];
        ScMirFunc functions[2]={};
        ScMirBlock blocks[2][3]={};
        ScMirStmt init[2][2], returns[2], calls[2][2];
        ScMirLocal locals[2][3]={};
        uint32_t args[2][2], pred[2]={0,0};
        ScRegionCheck checks[2]={};
        ScRegionProgram program={.functions=checks,.count=2};
        for (unsigned f=0;f<2;++f) {
            unsigned p=(shape>>(4*f))&15;
            cases[f]=(LifetimeFunction){p&3,(p>>2)&1,(p&8)!=0};
            for (unsigned l=0;l<3;++l)
                locals[f][l]=(ScMirLocal){.id=l,.type=&reference,.is_param=l<2,.is_temp=l==2};
            for (unsigned l=0;l<2;++l)
                init[f][l]=(ScMirStmt){.kind=SC_MIR_INIT,.dst.local=l};
            returns[f]=(ScMirStmt){.kind=SC_MIR_RETURN_VAL,
                .src.local=cases[f].base==3?SC_LOCAL_NONE:cases[f].base?cases[f].base-1:0};
            args[f][0]=cases[f].exchange?1:0;
            args[f][1]=1-args[f][0];
            calls[f][0]=(ScMirStmt){.kind=SC_MIR_CALL,.dst.local=2,
                .callee_name=cases[f].callee+1,.call_args=args[f],.ref_args=args[f],.call_arg_count=2};
            calls[f][1]=(ScMirStmt){.kind=SC_MIR_RETURN_VAL,.src.local=2};
            blocks[f][0]=(ScMirBlock){.id=0,.stmts=init[f],.stmt_count=2,
                .term={.kind=cases[f].base?SC_TERM_BRANCH:SC_TERM_GOTO,
                       .target=cases[f].base?1:2,.false_target=2}};
            blocks[f][1]=(ScMirBlock){.id=1,.stmts=&returns[f],.stmt_count=1,
                .preds=&pred[0],.pred_count=cases[f].base?1:0,.term.kind=SC_TERM_RETURN};
            blocks[f][2]=(ScMirBlock){.id=2,.stmts=calls[f],.stmt_count=2,
                .preds=&pred[1],.pred_count=1,.term.kind=SC_TERM_RETURN};
            functions[f]=(ScMirFunc){.name=f+1,.ret_type=&reference,.locals=locals[f],.local_count=3,
                .blocks=blocks[f],.block_count=3,.is_static=true};
            checks[f]=(ScRegionCheck){.fn=&functions[f],.program=&program,.scratch=&arena,.infer_outlives=true};
            sc_region_collect(&checks[f]);
            sc_region_allocate_solver(&checks[f]);
        }
        unsigned rounds=0;
        for (;;) {
            bool changed=false;
            for (unsigned f=0;f<2;++f)
                changed=sc_region_solve(&checks[f],nullptr)||changed;
            if (!changed) break;
            CHECK(++rounds<=8);
        }
        for (unsigned f=0;f<2;++f) {
            ScRegionCheck *ck=&checks[f];
            unsigned expected=lifetime_returns(cases,f);
            uint64_t want=(expected&4)?UINT64_C(1)<<SC_REGION_STATIC:0;
            for (unsigned i=0;i<2;++i)
                if (expected&(1u<<i)) want|=UINT64_C(1)<<ck->locals[i].parameters[0].origin;
            CHECK(ck->summary.return_count==1 && ck->summary.may_return==(expected!=0));
            CHECK(ck->summary.returns[0].num_words==1 && ck->summary.returns[0].words[0]==want);
            CHECK(!sc_region_solve(ck,nullptr));
        }
        for (unsigned f=0;f<2;++f) free(checks[f].origins);
        sc_arena_destroy(&arena);
    }
    puts("PASS recursive region summaries: 256 call graphs, 512 return relations");
}

/* Concrete structural leaf positions in a pair of nested records. Arrays
 * erase element identity in production. Two reference descriptors may
 * point to the same logical leaf without sharing a holder local. */
static void shared_storage_loads(void) {
    ScArena arena;
    sc_arena_init(&arena,4096);
    ScType integer={.kind=SC_TY_PRIM,.prim=SC_PRIM_I32};
    ScType reference={.kind=SC_TY_PTR,.ptr.inner=&integer};
    ScStructField fields[]={{.type=&reference},{.type=&integer},{.type=&reference}};
    ScStructInfo inner_info={.fields=fields,.field_count=3,.has_reference_fields=true};
    ScType inner={.kind=SC_TY_STRUCT,.record=&inner_info};
    ScType array={.kind=SC_TY_ARRAY,.array.elem=&inner};
    ScStructField outer_fields[]={{.type=&inner},{.type=&array}};
    ScStructInfo outer_info={.fields=outer_fields,.field_count=2,.has_reference_fields=true};
    ScType outer={.kind=SC_TY_STRUCT,.record=&outer_info};
    ScRegionCheck ck={.scratch=&arena};
    const ScRegionLayout *layout=sc_region_layout(&ck,&outer,false);
    const ScRegionLayout *leaf=sc_region_layout(&ck,&reference,false);
    CHECK(layout->slots==4 && layout->origins==8);
    const ScMirFieldPath direct={.field=0}, nested={.field=1}, element={.parent=&nested,.field=SC_FIELD_ELEMENT};
    ScRegionOrigin origins[16]={};
    ScRegionLocal locals[3]={};
    ScMirLocal mir_locals[3]={{.type=&reference},{.type=&reference},{.type=&reference}};
    ScMirFunc fn={.locals=mir_locals,.local_count=3};
    ScBitSet state[11];
    ScBitSet gather[11];
    ck.call_entry=gather;
    for (unsigned i=0;i<11;++i) gather[i]=sc_bitset_new(&arena,16);
    for (unsigned i=0;i<11;++i) state[i]=sc_bitset_new(&arena,16);
    ck.fn=&fn; ck.locals=locals; ck.origins=origins; ck.origin_count=16;
    ck.unknown=sc_bitset_new(&arena,16); ck.combined=sc_bitset_new(&arena,16);
    sc_bitset_set(&ck.unknown,SC_REGION_UNKNOWN);
    for (unsigned i=0;i<3;++i) locals[i].view=(ScRegionView){.layout=leaf,.slot=i};
    origins[3].view=(ScRegionView){.layout=layout,.slot=3,.origin=3};
    for (unsigned bits=0;bits<1024;++bits) {
        bool alias=bits&1, indexed=bits&2, second=bits&4;
        origins[4].view=(ScRegionView){.layout=layout,.slot=alias?3:7,.origin=alias?3:8};
        const ScMirFieldPath path={.parent=indexed?&element:&direct,.field=second?2:0};
        unsigned offset=(indexed?2:0)+(second?1:0);
        ScRegionView projected=sc_region_project(origins[3].view,&path);
        CHECK(projected.layout==leaf && projected.slot==3+offset && projected.weak==indexed);
        unsigned roots=(bits>>3)&3;
        state[0].words[0]=((roots&1)?8:0)|((roots&2)?16:0);
        state[1].words[0]=((roots&1)?16:0)|((roots&2)?8:0);
        for (unsigned i=3;i<11;++i)
            state[i].words[0]=UINT64_C(1)<<((i+((bits>>5)&31))%16);
        for (unsigned holder=0;holder<2;++holder) {
            const uint64_t ptrs=state[holder].words[0];
            uint64_t want=0;
            if (ptrs&8) want|=state[3+offset].words[0];
            if (ptrs&16) want|=state[(alias?3:7)+offset].words[0];
            state[2].words[0]=UINT64_C(0xffff);
            ScMirStmt stmt={.kind=SC_MIR_REF,.ref_kind=SC_REF_LOAD,
                .src={.local=holder,.has_deref=true,.ref_path=&path},.dst.local=2};
            sc_region_load(&ck,state,&stmt);
            CHECK(state[2].words[0]==want);
            CHECK(state[holder].words[0]==ptrs);
        }
    }
    sc_arena_destroy(&arena);
    puts("PASS shared storage projections: 2048 indirect loads");
}


/* Exercise call transfer with two formal output descriptors, including
 * colliding targets and one skipped output. Summary exit sets include the
 * saved incoming value where the effect has a conditional write. The
 * independent oracle evaluates each whole summary against the entry state. */
static void shared_call_effects(void) {
    ScArena arena;
    sc_arena_init(&arena,4096);
    ScType integer={.kind=SC_TY_PRIM,.prim=SC_PRIM_I32};
    ScType reference={.kind=SC_TY_PTR,.ptr.inner=&integer};
    ScRegionLayout layout={.type=&reference,.slots=1,.origins=1};
    ScRegionOrigin origins[5]={};
    for (unsigned id=0;id<3;++id) origins[id].kind=(ScRegionKind)id;
    ScRegionLocal locals[3]={
        {.view={.layout=&layout,.slot=0}}, {.view={.layout=&layout,.slot=1}}, {.view={.layout=&layout,.slot=4}}
    };
    ScMirLocal mir_locals[3]={{.type=&reference},{.type=&reference},{.type=&reference}};
    ScMirFunc caller={.locals=mir_locals,.local_count=3},callee={.name=1};
    ScRegionInput inputs[]={{.arg=0,.member=0,.end=1},{.arg=1,.member=0,.end=1}};
    ScRegionOutput outputs[]={{.arg=0,.layout=&layout,.effect_count=1},{.arg=1,.layout=&layout,.first_effect=1,.effect_count=1}};
    ScRegionEffect effects[2];
    ScBitSet result=sc_bitset_new(&arena,5);
    for (unsigned i=0;i<2;++i) {
        effects[i].writes=sc_bitset_new(&arena,5);
        effects[i].exit=sc_bitset_new(&arena,5);
    }
    ScRegionCheck callee_check={.fn=&callee,.summary={.inputs=inputs,.input_count=2,
        .outputs=outputs,.output_count=2,.effects=effects,.effect_count=2,.returns=&result,.return_count=1}};
    ScRegionProgram program={.functions=&callee_check,.count=1};
    ScBitSet state[5],entry[5];
    bool written[5]={};
    for (unsigned i=0;i<5;++i) {
        state[i]=sc_bitset_new(&arena,5);
        entry[i]=sc_bitset_new(&arena,5);
    }
    ScRegionCheck ck={.scratch=&arena,.fn=&caller,.program=&program,.origins=origins,.origin_count=5,
        .locals=locals,.slot_count=5,.call_entry=entry,.call_written=written,
        .mapped=sc_bitset_new(&arena,5),.unknown=sc_bitset_new(&arena,5)};
    origins[3].view=(ScRegionView){.layout=&layout,.slot=2};
    uint32_t args[]={0,1};
    ScMirStmt call={.kind=SC_MIR_CALL,.callee_name=1,.ref_args=args,.call_arg_count=2,.dst.local=2};
    unsigned cases=0;
    for (unsigned bits=0;bits<8192;++bits) {
        unsigned roots[2]={bits&3,(bits>>2)&3};
        unsigned old[2]={(bits>>4)&7,(bits>>7)&7};
        bool alias=bits&1024, keep=bits&2048, skip=bits&4096;
        origins[4].view=(ScRegionView){.layout=&layout,.slot=alias?2:3};
        unsigned backing[2]={0,alias?0:1};
        unsigned loaded[2]={};
        for (unsigned f=0;f<2;++f) {
            state[f].words[0]=(uint64_t)roots[f]<<3;
            for (unsigned r=0;r<2;++r)
                if (roots[f]&(1u<<r)) loaded[f]|=old[backing[r]];
            effects[f].writes.words[0]=(f==1&&skip)?0:UINT64_C(1)<<(4-f);
            effects[f].exit.words[0]=(UINT64_C(1)<<(4-f))|(keep?(UINT64_C(1)<<(3+f)):0);
        }
        state[2].words[0]=old[0];
        state[3].words[0]=old[1];
        state[4].words[0]=31;
        result.words[0]=(UINT64_C(1)<<3)|(UINT64_C(1)<<4);
        callee_check.summary.may_return=true;
        unsigned want[2]={old[0],old[1]};
        bool contributed[2]={};
        for (unsigned f=0;f<2;++f) {
            if (f==1&&skip) continue;
            unsigned value=loaded[1-f]|(keep?loaded[f]:0);
            for (unsigned slot=0;slot<2;++slot) {
                bool target=false;
                for (unsigned r=0;r<2;++r)
                    target|=(roots[f]&(1u<<r))&&backing[r]==slot;
                if (!target) continue;
                if (roots[f]==1||roots[f]==2) {
                    if (!contributed[slot]) want[slot]=0;
                }
                want[slot]|=value;
                contributed[slot]=true;
            }
        }
        CHECK(sc_region_call(&ck,state,&call,nullptr));
        CHECK(state[2].words[0]==want[0] && state[3].words[0]==want[1]);
        CHECK(state[4].words[0]==(loaded[0]|loaded[1]));
        CHECK(entry[2].words[0]==old[0] && entry[3].words[0]==old[1]);
        ++cases;
    }
    CHECK(cases==8192);
    sc_arena_destroy(&arena);
    puts("PASS shared call effects: 8192 entry-snapshot and colliding-output cases");
}

#endif
