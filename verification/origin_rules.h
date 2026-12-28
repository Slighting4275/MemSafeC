/* Lift arbitrary site, invalidity and projected-origin bits.  The grammar
 * binds the statements and their order. Decode the semantic choices too,
 * so the bit proofs can be challenged independently of syntax matching. */
#include "origin_source_rules.h"

static bool origin_offsets(unsigned omit) {
    /* 1, root, outer, inner, length, limit, with scaled offsets in bytes.
     * inner+length <= outer length has already been checked by each
     * projection. Here the outer coordinate is the absolute child base. */
    Form p[]={{{0,-1,1,0,0,0}},{{0,0,-1,-1,-1,1}},{{0,0,0,1,0,0}},{{0,0,0,0,1,0}}};
    unsigned w[]={1,1,1,1};
    if(omit<4) w[omit]=0;
    if(!consequence((Form){{0,-1,0,0,0,1}},p,w,4))return false;
    /* A child ordinal j < width w within a layout prefix p+w <= n
     * maps to p+j < n. Also applies to contiguous holder ranges. */
    Form bound[]={{{-1,0,-1,1,0,0}},{{0,-1,0,-1,1,0}}};
    if(!consequence((Form){{-1,-1,-1,0,1,0}},bound,w,2))return false;
    /* Index normalization for any fixed nonnegative stride. Since
     * (b+i)*s=b*s+i*s, variables stand for already scaled terms.
     * n - b - length >= 0 and length - i - s >= 0. */
    Form slice[]={{{0,-1,-1,0,0,1}},{{0,0,1,-1,-1,0}}};
    return consequence((Form){{0,-1,0,-1,-1,1}},slice,w,2);
}

typedef struct {
    bool keep_strong, overwrite_weak, forget_invalid, wrong_lane, lose_coarse, wrong_targets;
} OriginOps;

static bool origin_decode(const char *r,const char *b,OriginOps *op) {
    const char *assign=strstr(b,"static void sc_loan_assign(");
    const char *flow=strstr(b,"static void sc_apply_loan_flow(");
    const char *export=strstr(r,"static void sc_region_export_flow(");
    const char *range=strstr(r,"static void sc_region_range(");
    if(!assign||!flow||!export||!range)return false;
    Source s={.next=strstr(assign,"if (dst == src)")};
    if(!s.next||!need(&s,"if(dst==src)return;if("))return false;
    op->keep_strong=!take(&s,"!");
    op->overwrite_weak=op->keep_strong;
    if(!need(&s,"weak){sc_bitset_clear_all(&st->loans[dst]);st->invalid[dst]=false;}"
        "(void)sc_bitset_union_with(&st->loans[dst],&st->loans[src]);sc_inherit_invalid(st,dst,src);}"))return false;
    s=(Source){.next=strstr(b,"static void sc_inherit_invalid(")};
    if(!s.next||!need(&s,"static void sc_inherit_invalid(ScBorrowState *st,uint32_t dst,uint32_t src){if(!st->invalid[src]||"))return false;
    op->forget_invalid=take(&s,"!");
    if(!need(&s,"st->invalid[dst])return;st->invalid[dst]=true;"))return false;
    s=(Source){.next=strstr(flow,"uint32_t dst = r->width")};
    if(!s.next||!need(&s,"uint32_t dst=r->width"))return false;
    op->wrong_lane=borrow_choice(&s,"!=","==");
    if(!need(&s,"flow->width?base+i:combined;sc_loan_assign(st,dst,r->first+i,true);"))return false;
    s=(Source){.next=strstr(range,".weak = weak")};
    if(!s.next||!need(&s,".weak=weak"))return false;
    op->lose_coarse=borrow_choice(&s,"&&","||");
    if(!need(&s,"view.weak,"))return false;
    s=(Source){.next=strstr(export,"sc_region_range(check, store ?")};
    if(!s.next||!need(&s,"sc_region_range(check,store?&flow->outputs:&flow->inputs,view,targets"))return false;
    op->wrong_targets=borrow_choice(&s,"==","!=");
    return need(&s,"1);");
}

/* Arbitrary leaf and arbitrary origin, including a collapsed source.
 * Before a gather step x is the prefix OR for this lane and z for all
 * unmatched widths. The alternate leaf has independent membership y. */
static bool origin_lanes(OriginOps op) {
    for(unsigned mask=0;mask<2048;mask++) {
        bool x=mask&1,y=mask&2,z=mask&4,member=mask&8,same=mask&16;
        bool other=mask&32,old=mask&64,many=mask&128,coarse=mask&256;
        bool earlier=mask&512,wide=mask&1024;
        bool same_lane=same!=op.wrong_lane;
        bool lane=x||(same_lane&&member);
        bool combined=z||(!same_lane&&(member||other));
        lane|=combined;
        combined|=lane||y||(same_lane&&other);
        bool selected=wide?combined:lane;
        bool want=x||member||z||(!same&&other)||(wide&&(other||y));
        bool weak=op.lose_coarse?((many!=op.wrong_targets)&&coarse):((many!=op.wrong_targets)||coarse);
        weak|=earlier;
        bool kept=old&&(weak?!op.overwrite_weak:op.keep_strong);
        bool invalid=kept||(selected&&(op.forget_invalid?kept:!kept));
        bool expected=want||(old&&(many||coarse||earlier));
        if((kept||selected)!=expected||invalid!=expected)return false;
    }
    return true;
}

/* Induction by reflexive transitive closure of a one-coordinate
 * simulation. Pair index 2*c+a records concrete membership and its may
 * bit. Every input of a multi-premise rule is universally quantified
 * over the proposed invariant, with no assumption about correlations.
 * Only rules whose input pairs satisfy inclusion can be used in a step. */
enum OriginRule { KEEP_FACT, ISSUE_FACT, CLEAR_FACT, STORE_FACT, JOIN_FACT,
    DERIVE_FACT, CONFLICT_FACT, DEMAND_FACT, RETURN_FACT, ORIGIN_RULES };

static unsigned origin_pair(bool concrete,bool represented) {
    return 2u*concrete+represented;
}

static bool origin_induction(unsigned missing,unsigned mutation) {
    unsigned edges[4]={},covered=0;
    for(unsigned rule=0;rule<ORIGIN_RULES;rule++){
        if(rule==missing)continue;
        for(unsigned p=0;p<4;p++)for(unsigned q=0;q<4;q++)for(unsigned t=0;t<4;t++){
            if(q==2||t==2)continue;
            bool x=p&2,X=p&1,y=q&2,Y=q&1,z=t&2,Z=t&1;
            for(unsigned guards=0;guards<8;guards++){
                bool chosen=guards&1,multiple=guards&2,selected=guards&4;
                bool c,a;
                switch(rule) {
                case KEEP_FACT: c=x; a=X; break;
                case ISSUE_FACT: c=chosen; a=chosen||selected; break;
                case CLEAR_FACT: c=false; a=false; break;
                case STORE_FACT:
                    /* A non-selected destination can be present only
                     * as an alternative, never a definite target. */
                    c=chosen?y:x;
                    a=chosen||multiple?Y||(multiple&&X&&mutation!=1):X;
                    break;
                case JOIN_FACT: c=chosen?x:y; a=X||(Y&&mutation!=2); break;
                case DERIVE_FACT:
                    c=x||(y&&(chosen||z));
                    a=X||(Y&&(chosen||(Z&&mutation!=3))); break;
                case CONFLICT_FACT:
                    /* One represented holder, one represented ancestor
                     * and an overlapping incompatible operation. */
                    c=x||(y&&z&&chosen);
                    a=X||(Y&&Z&&(chosen||selected)&&mutation!=4); break;
                case DEMAND_FACT:
                    c=y||(!chosen&&x)||(selected&&z);
                    a=Y||(!chosen&&X)||(selected&&Z&&mutation!=5); break;
                case RETURN_FACT:
                    c=x||(y&&z); a=X||(Y&&Z&&mutation!=6); break;
                default:return false;
                }
                edges[p]|=1u<<origin_pair(c,a);
                covered|=1u<<rule;
            }
        }
    }
    if(covered!=(1u<<ORIGIN_RULES)-1)return false;
    /* Initial empty and seeded pairs. Extra facts may already be present
     * at an entry with a backedge. Include zero edges for empty blocks. */
    unsigned invariant=0;
    for(unsigned c=0;c<2;c++)for(unsigned extra=0;extra<2;extra++)
        invariant|=1u<<origin_pair(c,(c&&mutation!=7)||extra);
    unsigned reached=invariant;
    for(;;){
        unsigned next=reached;
        for(unsigned p=0;p<4;p++)if(reached&(1u<<p))next|=edges[p];
        if(next==reached)break;
        reached=next;
    }
    return !(reached&(1u<<2)) && reached==invariant;
}

/* For one byte, follow its covering issue site along a dynamic line
 * of descent. State bits denote direct membership and membership via
 * an ancestor. A root must start direct. Assignment and join are covered
 * by the single-coordinate rules. Derivation moves coverage into the
 * ancestry row. Include arbitrary extra may facts at each step. */
static bool origin_pair_closure(unsigned fault) {
    unsigned reachable=1u<<1;
    for(;;){
        unsigned next=reachable;
        for(unsigned x=0;x<4;x++)if(reachable&(1u<<x)){
            for(unsigned extra=0;extra<4;extra++) {
                unsigned inherited=((x&1)&&fault!=1)||((x&2)&&fault!=2);
                next|=1u<<(extra|(inherited<<1));
                next|=1u<<(extra|x);
            }
        }
        if(next==reachable)break;
        reachable=next;
    }
    /* Two arbitrary histories including unequal numbers of derivations.
     * Either a common covering site, or both aligned places survive.
     * A direct root access consults the child's place and its row.
     * A copied parent access intersects the child's row. */
    for(unsigned a=0;a<4;a++)for(unsigned b=0;b<4;b++){
        if(!(reachable&(1u<<a))||!(reachable&(1u<<b)))continue;
        for(unsigned same=0;same<2;same++){
            bool shared=same&&(a&3)&&(b&3)&&fault!=3;
            bool aligned=!same&&((a&1)||((a&2)&&fault!=4))&&((b&1)||(b&2));
            if(!shared&&!aligned)return false;
        }
    }
    return true;
}
static bool origin_sources(const char *r,const char *b) {
    OriginOps op={};
    return origin_decode(r,b,&op)&&origin_lanes(op)&&origin_borrow_body(b)&&origin_region_body(r);
}

static bool origin_proof(char *l,char *r,char *b) {
    if(!origin_pair_closure(0))return false;
    for(unsigned i=1;i<=4;i++)if(origin_pair_closure(i))return false;
    if(!origin_sources(r,b)||!origin_offsets(4)||!origin_induction(ORIGIN_RULES,0))return false;
    for(unsigned i=0;i<4;i++)if(origin_offsets(i))return false;
    for(unsigned i=0;i<ORIGIN_RULES;i++)if(origin_induction(i,0))return false;
    for(unsigned i=1;i<=7;i++)if(origin_induction(ORIGIN_RULES,i))return false;
    if(origin_lanes((OriginOps){.keep_strong=true})||origin_lanes((OriginOps){.overwrite_weak=true})||
       origin_lanes((OriginOps){.lose_coarse=true})||origin_lanes((OriginOps){.forget_invalid=true})||
       origin_lanes((OriginOps){.wrong_lane=true})||origin_lanes((OriginOps){.wrong_targets=true}))return false;
    if(!reject_cleanup_mutation(b,"sc_loan_assign(st, i, combined",19,'x',origin_borrow_body)||
       !reject_cleanup_mutation(r,"if (i == 0) continue;",6,'!',origin_region_body)||
       !reject_cleanup_mutation(r,"targets != 1);",8,'=',origin_region_body))return false;
    if(!cleanup_body(l,"if (e->index.base->ty->kind == SC_TY_SLICE) {",
        "ScMirPlace access=has_base&&e->index.base->kind==SC_EXPR_IDENT?base_pl:storage;"
        "access.has_deref=true;sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_DEREF_READ,.span=e->span,.src=access});}")||
       !cleanup_body(l,"if (base->ty->kind == SC_TY_SLICE && !sc_type_is_owned(base->ty))","base_pl=storage;"))return false;
    puts("PASS origin induction: 9 rules, 4 missing inequalities, 9 absent rules, 7 unsound steps, 6 lane mutants, 3 source mutants rejected");
    return true;
}
