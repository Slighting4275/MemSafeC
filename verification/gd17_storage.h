/* Private compiler arena. A successful request owns a fresh suffix of
 * the active chunk or a prefix of fresh malloc storage. The allocation
 * counter is instrumentation, never a bound on the returned interval. */
#include "storage_units.h"
static bool storage(ArenaRule r){
    /* Affine expressions over (alignment, nonzero remainder).
     * Exact quotient cancellation on success, overflow is terminal. */
    int a=r.complement?1:0,b=r.complement?-1:1;
    if(a!=1||b+1!=0)return false;
    enum { PRODUCT, SUM, COUNT, ZERO, ALIGNED, END };
    unsigned total=r.multiply?PRODUCT:SUM;
    for(unsigned flags=0;flags<256;flags++){
        bool overflow=flags&1,head=flags&2,add_overflow=flags&4,room=flags&8;
        bool short_chunk=flags&16,header=flags&32,data=flags&64,empty=flags&128;
        if(total!=PRODUCT)return false;
        if(overflow)continue; /* failed plan cannot publish an address */
        bool fast=head&&!add_overflow&&(!r.end||room);
        if(fast){
            unsigned cursor=r.advance?END:ALIGNED,base=r.base?ALIGNED:END;
            if(!room||base!=ALIGNED||cursor!=END)return false;
        }else{
            if(!header||!data)continue;
            bool use_size=short_chunk==r.capacity;
            /* A zero product reserves one byte. A fresh slab starts
             * at zero, and its used cursor is the planned end. */
            unsigned cursor=r.fresh&&r.advance?PRODUCT:ZERO;
            if(!r.base)return false;
            if((short_chunk&&!use_size)||cursor!=PRODUCT)return false;
        }
        if(!empty&&(r.zero?total:COUNT)!=PRODUCT)return false;
    }
    return true;
}

/* Each successful solver call checks both endpoints against the same
 * H as the logical rows. The sweep decoder binds all allocation sites. */
#ifndef GD19_ALLOCATOR_ONLY
static bool take_u32_max(const char **s){
    const char *p=*s;
    bool paren=*p=='(';
    if(paren)p++;
    char *end=nullptr;
    unsigned long long v=strtoull(p,&end,0);
    if(end==p||v!=0xffffffffULL)return false;
    while(*end=='u'||*end=='U'||*end=='l'||*end=='L')end++;
    if(paren){if(*end!=')')return false;end++;}
    *s=end;
    return true;
}
static bool endpoints(const char *p){
    bool from,to,disjoin;
    if(!take(&p,"if (fn->loan_slots > ")||!take_u32_max(&p)||!take(&p," - fn->local_count) abort();\n"
        "    uint32_t holders = fn->local_count + fn->loan_slots;\n"
        "    uint32_t n_loans = 0;\n    for (uint32_t b = 0; b < fn->block_count; ++b) {\n"
        "        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {\n"
        "            const ScMirStmt *stmt = &fn->blocks[b].stmts[i];\n"
        "            if (stmt->kind == SC_MIR_DROP) {\n\n\n"
        "                for (const ScDropTransfer *r = stmt->drop_transfers; r; r = r->next)\n"
        "                    if (r->from ")||!alt(&p,">=",">",&from)||!take(&p," holders ")||
        !alt(&p,"||","&&",&disjoin)||!take(&p," r->to ")||!alt(&p,">=",">",&to)||
        !take(&p," holders) abort();\n            }\n"))return false;
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++){
        bool left=i>1||(i==1&&from),right=j>1||(j==1&&to);
        bool rejected=disjoin?(left||right):(left&&right);
        if(rejected!=(i!=0||j!=0))return false;
    }
    return true;
}


/* Bind the dimensions of the solver and replay arrays. Distinguish a
 * universally chosen word allocation from every other live allocation
 * by its characteristic function. Copy preserves ownership, exchange
 * permutes it. A zero width contributes no live word allocation. */
typedef struct {bool scratch,input,output,save,publish,restore;} LayoutRule;
static bool layout_decode(const char *p,const char *s,LayoutRule *r){
    return take(&p,"uint32_t n_blocks = fn->block_count;\n"
        "    uint32_t n_locals = fn->local_count + fn->loan_slots;\n"
        "    ScBorrowState *in_st = ((ScBorrowState *)sc_arena_calloc_aligned((arena), (n_blocks), sizeof(ScBorrowState), alignof(ScBorrowState)));\n"
        "    ScBorrowState *out_st = ((ScBorrowState *)sc_arena_calloc_aligned((arena), (n_blocks), sizeof(ScBorrowState), alignof(ScBorrowState)));\n"
        "    ScBorrowState tmp = {};\n    if (fn->loan_scratch >= ")
        &&take_u32_max(&p)
        &&take(&p," - n_locals) abort();\n"
        "    sc_bstate_alloc(arena, &tmp, n_locals + fn->loan_scratch + 1, ")
        &&alt(&p,"n_loans","n_locals",&r->scratch)
        &&take(&p,");\n    for (uint32_t b = 0; b < n_blocks; ++b) {\n"
        "        sc_bstate_alloc(arena, &in_st[b], n_locals, ")
        &&alt(&p,"n_loans","n_locals",&r->input)
        &&take(&p,");\n        sc_bstate_alloc(arena, &out_st[b], n_locals, ")
        &&alt(&p,"n_loans","n_locals",&r->output)
        &&take(&p,");\n    }\n")
        &&take(&s,"uint64_t *old = ")&&alt(&s,"dst","tmp",&r->save)
        &&take(&s,"->loans[l].words;\n                    dst->loans[l].words = ")
        &&alt(&s,"tmp","dst",&r->publish)
        &&take(&s,"->loans[l].words;\n                    tmp->loans[l].words = ")
        &&alt(&s,"old","dst->loans[l].words",&r->restore)&&take(&s,";\n");
}
static bool ownership(LayoutRule r){
    for(unsigned t=0;t<32;t++){
        bool k=t&1,h=t&2,prior=t&4,scratch=t&8,out=t&16;
        if((r.scratch?k:h)!=k||(r.input?k:h)!=k||(r.output?k:h)!=k)return false;
        if(prior+scratch+out>(int)k)continue;
        bool old=r.save?out:scratch;
        bool published=r.publish?scratch:out;
        bool retained=r.restore?old:published;
        if(prior+published+retained!=prior+scratch+out||published!=scratch||retained!=out)return false;
    }
    return true;
}
#endif
