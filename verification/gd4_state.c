#define main previous_checks
#include "gd3_state.c"
#undef main

/* A fold over any nonempty list of path rows, pointwise at any
 * non-aliased root. Check the base and closure, including mixed dead
 * states and the non-singleton MAYBE_UNINIT abstract value. */
static void closure(void){
    const ScMoveState concrete[]={SC_MV_UNINIT,SC_MV_INIT,SC_MV_MOVED,SC_MV_DROPPED};
    ScType type={.kind=SC_TY_PRIM,.prim=SC_PRIM_I32};
    for(unsigned a=0;a<=SC_MV_MAYBE_UNINIT;a++){
        for(unsigned j=0;j<4;j++){
            ScMoveState b=concrete[j];
            REQUIRE((sc_mv_join(a,b)==SC_MV_INIT)==
                    ((a==SC_MV_UNREACHABLE||a==SC_MV_INIT)&&b==SC_MV_INIT));
            REQUIRE((sc_mv_join_may(a,b)==SC_MV_INIT)==(a==SC_MV_INIT||b==SC_MV_INIT));
        }
        if(!a)continue;
        for(unsigned b=1;b<=SC_MV_MAYBE_UNINIT;b++){
            if(a==SC_MV_INIT&&b!=SC_MV_INIT)continue;
            ScExitAction action={.type=&type,.name=42,.owns=SC_OWNS_UNKNOWN};
            sc_record_owns(&action,a,b);
            ScDropPlan plan=sc_exit_drop_plan(&action);
            if(a==SC_MV_INIT)REQUIRE(plan.guard==SC_DROP_ALWAYS);
            else if(b!=SC_MV_INIT)REQUIRE(plan.guard==SC_DROP_SKIP);
            else REQUIRE(plan.guard==SC_DROP_SCOPE_FLAG&&plan.flag==action.name);
            for(unsigned live=0;live<=1;live++){
                if((!live&&a==SC_MV_INIT)||(live&&b!=SC_MV_INIT))continue;
                bool selected=plan.guard==SC_DROP_ALWAYS||(plan.guard==SC_DROP_SCOPE_FLAG&&live);
                REQUIRE(selected==live);
            }
        }
    }
}
static const ScExpr *last,*prev,*first;
static unsigned loc,prevloc,firstloc,bb,seen;
void sc_verify_expression(const ScMirFunc *f,uint32_t b,const ScExpr *e,uint32_t result){
    (void)f;
    first=prev;prev=last;last=e;
    firstloc=prevloc;prevloc=loc;loc=result;bb=b;
}
void sc_verify_condition(const ScMirFunc *f,uint32_t b,const ScExpr *e,uint32_t yes,uint32_t no){
    const char *name=sc_intern_str(&fe.intern,f->name);
    ScMirBlock q=f->blocks[b];
    REQUIRE(e==last&&b==bb&&q.term.kind==SC_TERM_BRANCH&&q.term.target==yes&&q.term.false_target==no);
    REQUIRE(loc<f->local_count);
    if(!strcmp(name,"choose")){
        REQUIRE(e->kind==SC_EXPR_BINARY&&e->binary.op==SC_TOK_LT);
        REQUIRE(first==e->binary.lhs&&prev==e->binary.rhs&&firstloc==0&&prevloc==1);
        REQUIRE(!b&&yes==1&&no==2&&q.stmt_count>=3);
        ScMirStmt *tail=q.stmts+q.stmt_count-3;
        for(unsigned i=0;i<2;i++){
            REQUIRE(tail[i].kind==SC_MIR_READ_PLACE&&tail[i].src.local==i);
            REQUIRE(f->locals[i].is_param&&f->locals[i].name==(i?prev:first)->ident);
        }
        REQUIRE(tail[2].kind==SC_MIR_INIT&&tail[2].dst.local==loc);
    }else if(!strcmp(name,"loans")||!strcmp(name,"empty")){
        REQUIRE(e->kind==SC_EXPR_IDENT&&f->locals[loc].is_param);
        REQUIRE(!strcmp(sc_intern_str(&fe.intern,f->locals[loc].name),"flag"));
        REQUIRE(!b&&yes==1&&no==2);
    }else if(!strcmp(name,"both")||!strcmp(name,"either")){
        bool both=*name=='b';
        if(!b){
            REQUIRE(e->kind==SC_EXPR_CALL&&yes==(both?1u:2u)&&no==(both?2u:1u));
        }else{
            REQUIRE(b==2&&e->kind==SC_EXPR_BINARY&&e->binary.op==(both?SC_TOK_AMPAMP:SC_TOK_PIPEPIPE));
            REQUIRE(yes==3&&no==4);
        }
    }else{
        REQUIRE(!strcmp(name,"down")&&!b&&yes==1&&no==2);
        REQUIRE(e->kind==SC_EXPR_BINARY&&e->binary.op==SC_TOK_GT&&firstloc==0);
        REQUIRE(first==e->binary.lhs&&prev==e->binary.rhs&&prev->kind==SC_EXPR_INT&&!prev->int_lit.val);
    }
    seen++;
}
static void effects(void){
    char word[64]={};
    unsigned n=0;
    for(unsigned i=1;i<=2;i++){
        ScMirFunc *f=fe.mir.funcs+i;
        REQUIRE(f->block_count==6);
        unsigned calls=0;
        for(unsigned b=0;b<6;b++)for(unsigned j=0;j<f->blocks[b].stmt_count;j++){
            ScMirStmt s=f->blocks[b].stmts[j];
            if(s.kind!=SC_MIR_CALL)continue;
            REQUIRE(b==calls&&s.call_arg_count==1&&s.call_args[0]==b);
            REQUIRE(!strcmp(sc_intern_str(&fe.intern,s.callee_name),"mark"));
            calls++;
        }
        REQUIRE(calls==2&&f->blocks[1].term.kind==SC_TERM_GOTO&&f->blocks[1].term.target==2);
        const unsigned inputs[][2]={{0,1},{1,0},{1,1},{1,0},{0,0},{0,1}};
        for(unsigned j=(i-1)*3;j<i*3;j++){
            unsigned x=inputs[j][0],y=inputs[j][1];
            word[n++]='0'+x;
            bool right=i==1?x:!x;
            ScMirTerm t=f->blocks[0].term;
            REQUIRE((x?t.target:t.false_target)==(right?1u:2u));
            if(right)word[n++]='0'+y;
            word[n++]='0'+(right?y:x);
        }
    }
    for(unsigned depth=0;depth<=4;depth++){
        unsigned x=4-depth;
        ScMirTerm t=fe.mir.funcs[3].blocks->term;
        REQUIRE((x?t.target:t.false_target)==(depth==4?2u:1u));
        if(x)word[n++]='0'+x;
    }
    run("verification/gd4_effect.sc",7,word);
}
/* Exact ordering of the fixture's binary64 encodings. The two zeros
 * share rank, signed minimum subnormals flank them, NaNs are unordered. */
static void values(void){
    static const int rank[]={0,0,1,-1,2,-2,3,-3};
    char word[1024];
    size_t n=0;
    for(unsigned i=0;i<10;i++)for(unsigned j=0;j<10;j++){
        unsigned result=8;
        if(i<8&&j<8)
            result=rank[i]==rank[j]?22:rank[i]<rank[j]?11:56;
        if(i<2)result+=64;
        int k=snprintf(word+n,sizeof word-n,"%u999",result);
        REQUIRE(k>0&&(size_t)k<sizeof word-n);
        n+=k;
    }
    run("verification/gd4_values.sc",0,word);
}
int main(void){
    closure();
    REQUIRE(!previous_checks()&&seen==3);
    first=prev=last=nullptr;
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    ScFrontendSource s={.path="verification/gd4_effect.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&s,.source_count=1,.target=&target,.diagnostics=stderr});
    REQUIRE(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    REQUIRE(seen==8&&fe.mir.func_count==5);
    effects();
    sc_frontend_destroy(&fe);
    run("verification/gd4.sc",17,"");
    values();
    puts("PASS GD4 join induction, guarded moves, loans, short circuit and recursive traces");
}
