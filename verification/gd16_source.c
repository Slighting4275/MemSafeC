#define main drop_replay
#include "gd11_drop.c"
#undef main
#include "gd15_view.h"
#define main certificate_replay
#include "gd16_check.c"
#undef main
#include "gd16_subject.h"
#include "gd16_roots.h"

/* Symbolic expressions U = unknown memory and P(i,path) = fold of the
 * supplied origin view. Compare free terms, including both argument
 * identities. The child grammar fixes the offset expressions. */
typedef struct {bool equal,unknown,index,path;} Dispatch;
static bool target(const char *p,Dispatch *d){
    return take(&p,"static ScRegionView sc_region_target_view(const ScRegionCheck *check, uint32_t id, ScMirPlace place) {\n"
                   "    if (id ")&&alt(&p,"==","!=",&d->equal)
        &&take(&p," SC_REGION_UNKNOWN) return check->")
        &&alt(&p,"unknown_memory","origins[id].view",&d->unknown)
        &&take(&p,";\n    return sc_region_project(check->origins[")
        &&alt(&p,"id","0",&d->index)&&take(&p,"].view, ")
        &&alt(&p,"place.ref_path","nullptr",&d->path)&&take(&p,");\n}\n");
}
static bool dispatch(Dispatch d){
    enum { U, ROOT, ZERO, PROJECT, PROJECT_ZERO };
    for(unsigned unknown=0;unknown<2;unknown++)
    for(unsigned zero=0;zero<2;zero++)for(unsigned path=0;path<2;path++){
        unsigned root=zero?ZERO:ROOT;
        unsigned base=d.index?root:ZERO;
        unsigned projected=path&&d.path?(base==ZERO?PROJECT_ZERO:PROJECT):base;
        unsigned term=(unknown==d.equal)?(d.unknown?U:root):projected;
        if(term!=(unknown?U:path?(zero?PROJECT_ZERO:PROJECT):root))return false;
        if(unknown&&unknown!=d.equal)return false;
    }
    return true;
}
typedef struct {bool age,input,output,weak,clear;} Rotation;
static bool export_age(const char *p,Rotation *r){
    return take(&p,"static void sc_region_export_flow(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s) {\n"
        "    ScMirFunc *fn = check->export_fn;\n    if (s->kind == SC_MIR_BORROW && s->arena_region != nullptr) {\n\n\n"
        "        const ScRegionAllocation *a = &check->allocations[s->dst.local];\n"
        "        uint32_t width = sc_region_width(a->recent);\n        if (!a->arena || !width) return;\n"
        "        ScLoanFlow *flow = ((ScLoanFlow *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScLoanFlow), alignof(ScLoanFlow)));\n"
        "        flow->width = width;\n        flow->age_allocation = ")
        &&alt(&p,"true","false",&r->age)
        &&take(&p,";\n        sc_region_range(check, &flow->inputs, a->")
        &&alt(&p,"recent","older",&r->input)
        &&take(&p,", false);\n        sc_region_range(check, &flow->outputs, a->")
        &&alt(&p,"older","recent",&r->output)&&take(&p,", ")
        &&alt(&p,"true","false",&r->weak)
        &&take(&p,");\n        if (width > fn->loan_scratch) fn->loan_scratch = width;\n"
                    "        s->loan_flow = flow;\n        return;\n    }\n");
}
static bool clear_age(const char *p,Rotation *r){
    return take(&p,"if (flow->age_allocation) {\n\n        for (uint32_t i = 0; i < flow->width; ++i) {\n"
        "            uint32_t slot = flow->")&&alt(&p,"inputs","outputs",&r->clear)
        &&take(&p,"->first + i;\n            sc_bitset_clear_all(&st->loans[slot]);\n"
                 "            st->invalid[slot] = false;\n        }\n    }\n}\n");
}
static bool compose(Rotation r,ViewOps v){
    for(unsigned bits=0;bits<4;bits++){
        unsigned src=r.input?RECENT:OLD,dst=r.output?OLD:RECENT;
        bool weak=v.exported?(r.weak||dst==OLD):(r.weak&&dst==OLD);
        unsigned captured=bits&src;
        unsigned post=weak?bits:bits&~dst;
        if(captured)post|=dst;
        if(r.age)post&=~(r.clear?src:dst);
        if(post!=(bits?OLD:0))return false;
    }
    return true;
}
int main(int argc,char **argv){
    if(argc!=3)return 4;
    Dispatch d;
    ViewOps v;
    Rotation r;
    if(!roots(subject(argv[1],"ScRegionView recent = { .layout = layout,")))return 1;
    if(!target(subject(argv[1],"static ScRegionView sc_region_target_view("),&d)
       ||!path(subject(argv[1],"static ScRegionView sc_region_child("),&v)
       ||!range(subject(argv[1],"static void sc_region_range("),&v)
       ||!export_age(subject(argv[1],"static void sc_region_export_flow("),&r)
       ||!clear_age(subject(argv[2],"if (flow->age_allocation)"),&r))return 2;
    if(!dispatch(d)||!preserves(v)||!compose(r,v))return 1;
    for(unsigned k=0;k<15;k++)if(dispatch((Dispatch){k&1,k&2,k&4,k&8}))return 1;
    for(unsigned k=0;k<32;k++){
        Rotation altop={k&1,k&2,k&4,k&8,k&16};
        /* Older already carries weak, so explicit weak is redundant. */
        if(compose(altop,v)!=((k&23)==23))return 1;
    }
    for(unsigned m=0;m<64;m++)if(relation(AGE,m))
        for(unsigned row=0;row<4;row++)if(forward(m,row)!=(row?OLD:0))return 1;
    puts("GD16 target dispatch and allocation transfer refined under layout and row contracts");
}
