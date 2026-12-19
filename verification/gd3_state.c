#include "sema/exits.h"
#include "driver/frontend.h"
#include "check/moveck.c"
#include "check/borrowck.c"
#include "test_process.h"
#include <string.h>
static ScFrontend fe;
static ScMirFunc *function(const char *name){
    for(unsigned i=0;i<fe.mir.func_count;i++){
        ScMirFunc *f=fe.mir.funcs+i;
        if(!strcmp(sc_intern_str(&fe.intern,f->name),name)){
            REQUIRE(f->block_count==4&&f->local_count<64);
            ScMirTerm t=f->blocks->term;
            REQUIRE(t.kind==SC_TERM_BRANCH&&t.target==1&&t.false_target==2);
            for(unsigned b=1;b<3;b++)REQUIRE(f->blocks[b].term.kind==SC_TERM_GOTO&&f->blocks[b].term.target==3);
            REQUIRE(f->blocks[3].term.kind==SC_TERM_RETURN);
            return f;
        }
    }
    REQUIRE(false);return nullptr;
}
static unsigned local(ScMirFunc *f,const char *name){
    for(unsigned j=0;j<f->local_count;j++)
        if(!f->locals[j].is_temp&&!strcmp(sc_intern_str(&fe.intern,f->locals[j].name),name))return j;
    REQUIRE(false);return 0;
}
/* A set of complete rows, indexed by the two live-root bits. Projecting
 * afterwards must agree with production. Never reconstruct rows by product. */
static void project(const ScExitAction actions[2]){
    for(unsigned set=1;set<16;set++){
        unsigned must=3,may=0;
        for(unsigned r=0;r<4;r++)if(set&(1u<<r)){must&=r;may|=r;}
        for(unsigned bit=1;bit<=2;bit*=2){
            ScMoveState low=SC_MV_UNREACHABLE,high=low;
            for(unsigned r=0;r<4;r++)if(set&(1u<<r)){
                ScMoveState v=r&bit?SC_MV_INIT:SC_MV_MOVED;
                low=sc_mv_join(low,v);high=sc_mv_join_may(high,v);
            }
            ScExitAction action=actions[bit==1?0:1];
            action.owns=SC_OWNS_UNKNOWN;
            sc_record_owns(&action,low,high);
            ScDropPlan guard=sc_exit_drop_plan(&action);
            REQUIRE(guard.guard==((must&bit)?SC_DROP_ALWAYS:(may&bit)?SC_DROP_SCOPE_FLAG:SC_DROP_SKIP));
            if(guard.guard==SC_DROP_SCOPE_FLAG)REQUIRE(guard.flag==action.name);
            REQUIRE((low==SC_MV_INIT)==!!(must&bit)&&(high==SC_MV_INIT)==!!(may&bit));
            for(unsigned r=0;r<4;r++)if(set&(1u<<r)){
                bool selected=guard.guard==SC_DROP_ALWAYS||(guard.guard==SC_DROP_SCOPE_FLAG&&(r&bit));
                REQUIRE(selected==!!(r&bit));
            }
        }
    }
}
static void moves(bool take){
    ScMirFunc *f=function(take?"empty":"choose");
    unsigned roots[]={local(f,take?"s":"a"),local(f,take?"s":"b")},n=f->local_count;
    ScMoveState must[256]={},may[256]={},out[256]={},tmp[64]={};
    sc_moves_fixpoint(f,sc_mv_join,must,out,tmp);
    memset(out,0,sizeof out);
    sc_moves_fixpoint(f,sc_mv_join_may,may,out,tmp);
    unsigned rows=0;
    for(unsigned side=0;side<2;side++){
        ScMirBlock b=f->blocks[side+1];
        unsigned root=roots[side];
        REQUIRE(must[n*(side+1)+root]==SC_MV_INIT);
        ScMirStmt s=b.stmts[0];
        REQUIRE(s.src.local==root&&s.kind==(take?SC_MIR_TAKE:SC_MIR_MOVE));
        if(take){
            REQUIRE(s.src.field_depth==1&&s.src.fields[0]==side&&!s.src.has_index&&!s.src.has_deref);
            REQUIRE(b.stmts[1].kind==SC_MIR_MOVE&&b.stmts[1].src.local==s.dst.local);
            REQUIRE(b.stmts[b.stmt_count-1].kind==SC_MIR_DROP&&b.stmts[b.stmt_count-1].dst.local==b.stmts[1].dst.local);
        }else{
            REQUIRE(!s.src.field_depth&&b.stmt_count==2&&b.stmts[1].kind==SC_MIR_CALL);
            REQUIRE(b.stmts[1].call_arg_count==1&&b.stmts[1].call_args[0]==s.dst.local);
            REQUIRE(!strcmp(sc_intern_str(&fe.intern,b.stmts[1].callee_name),"consume"));
            const ScStmt *d=f->locals[root].decl;
            REQUIRE(d&&d->kind==SC_STMT_VAR&&d->var.drop_flag);
            REQUIRE(s.origin&&s.origin->kind==SC_EXPR_IDENT&&s.origin->ident==f->locals[root].name&&s.origin->clears_drop_flag);
        }
        unsigned live=3^(1u<<side);
        rows|=1u<<live;
        for(unsigned j=0;j<2;j++){
            REQUIRE((out[n*(side+1)+roots[j]]==SC_MV_INIT)==(take||side!=j));
            REQUIRE((must[n*3+roots[j]]==SC_MV_INIT)==take&&may[n*3+roots[j]]==SC_MV_INIT);
        }
    }
    REQUIRE(rows==6); /* only 01 and 10, never 00 or 11 */
    ScMirBlock join=f->blocks[3];
    unsigned drops=0;
    ScExitAction actions[2]={};
    for(unsigned j=0;j<join.stmt_count;j++){
        ScMirStmt s=join.stmts[j];
        if(s.kind!=SC_MIR_DROP)continue;
        REQUIRE(drops<2&&s.dst.local==roots[1-drops]&&s.exit_action);
        REQUIRE(s.exit_action->owns==(take?SC_OWNS_YES:SC_OWNS_MAYBE));
        if(!take){
            actions[1-drops]=*s.exit_action;
            REQUIRE(s.exit_action->name==f->locals[s.dst.local].name);
        }
        drops++;
    }
    REQUIRE(drops==(take?1u:2u));
    if(!take){
        REQUIRE(actions[0].depth>0&&actions[0].depth==actions[1].depth);
        ScExitStack stack={.entries=actions,.count=2,.cap=2};
        ScArena arena;sc_arena_init(&arena,4096);
        ScExitPlan plan=sc_exits_plan(&stack,&arena,0,false);
        REQUIRE(plan.count==2);
        for(unsigned j=0;j<2;j++){
            ScDropPlan p=sc_exit_drop_plan(plan.actions+j);
            REQUIRE(p.guard==SC_DROP_SCOPE_FLAG&&p.flag==actions[1-j].name);
        }
        project(actions);
        sc_arena_destroy(&arena);
    }
}
/* Least backward future demand for the one conditional reborrow. A
 * definition kills demand for the previous value, dereference generates it. */
static bool demand(ScMirFunc *f,unsigned c,bool in[4]){
    bool change=false;
    for(unsigned i=4;i--;){
        ScMirBlock b=f->blocks[i];
        bool d=b.term.kind==SC_TERM_BRANCH?(in[1]||in[2]):b.term.kind==SC_TERM_GOTO?in[3]:false;
        for(size_t j=b.stmt_count;j--;){
            ScMirStmt s=b.stmts[j];
            if((s.kind==SC_MIR_INIT||s.kind==SC_MIR_COPY_BORROW)&&s.dst.local==c)d=false;
            if(s.kind==SC_MIR_DEREF_READ&&s.src.local==c)d=true;
        }
        if(d!=in[i]){REQUIRE(d);in[i]=d;change=true;}
    }
    return change;
}
static void loans(void){
    ScMirFunc *f=function("loans");
    unsigned x=local(f,"x"),p=local(f,"p"),c=local(f,"c"),n=f->local_count+f->loan_slots;
    ScArena a;sc_arena_init(&a,4096);
    ScLoan l[2]={};
    ScBorrowState in[4]={},out[4]={},tmp={};
    sc_bstate_alloc(&a,&tmp,n+f->loan_scratch+1,2);
    unsigned issued=0,*maps[4];
    for(unsigned i=0;i<4;i++){
        sc_bstate_alloc(&a,in+i,n,2);sc_bstate_alloc(&a,out+i,n,2);
        ScMirBlock b=f->blocks[i];
        maps[i]=sc_arena_alloc_array(&a,unsigned,b.stmt_count);
        for(unsigned j=0;j<b.stmt_count;j++){
            ScMirStmt s=b.stmts[j];maps[i][j]=UINT32_MAX;
            REQUIRE(!s.return_sources);
            if(s.kind!=SC_MIR_BORROW)continue;
            REQUIRE(issued<2&&i==issued&&s.src.local==(i?p:x)&&s.src.has_deref==(i==1));
            REQUIRE(s.is_mut&&!s.is_two_phase&&!s.arena_region);
            maps[i][j]=issued++;
            l[i]=(ScLoan){.id=i,.place=s.src,.is_mut=true,.origin_span=s.span};
        }
    }
    REQUIRE(issued==2);
    l[1].parents=sc_bitset_new(&a,2);l[1].ancestors=sc_bitset_new(&a,2);
    sc_solve_borrow_states(f,l,2,maps,in,out,&tmp);
    REQUIRE(sc_bitset_test(&l[1].parents,0)&&sc_bitset_test(&l[1].ancestors,0));
    REQUIRE(sc_bitset_test(out[1].loans+c,1)&&!sc_bitset_test(out[2].loans+c,1));
    REQUIRE(sc_bitset_test(in[3].loans+c,1)&&sc_bitset_test(in[3].loans+p,0));
    bool d[4]={};
    while(demand(f,c,d)){}
    REQUIRE(!d[3]&&!d[0]);
    unsigned reads=0,writes=0;
    for(unsigned i=1;i<4;i++){
        ScMirBlock b=f->blocks[i];
        sc_bstate_copy(&tmp,in+i,n);
        for(unsigned j=0;j<b.stmt_count;j++){
            ScMirStmt *s=b.stmts+j;
            if(s->kind==SC_MIR_DEREF_READ){
                REQUIRE(s->src.local==(i==1?c:p)&&!tmp.invalid[s->src.local]);
                reads|=1u<<i;
            }
            if(s->kind==SC_MIR_DEREF_WRITE){
                REQUIRE(i==3&&s->dst.local==p&&!d[3]&&!tmp.invalid[p]);
                writes++;
            }
            ScMirBlock one={.stmts=s,.stmt_count=1};
            REQUIRE(!sc_transfer_borrow_block(f,&one,l,2,maps[i]+j,&tmp,nullptr));
        }
        REQUIRE(sc_bstate_equals(&tmp,out+i,n));
    }
    REQUIRE(reads==14&&writes==1&&out[3].invalid[c]&&!out[3].invalid[p]);
    /* Negative control: a future child read at the join blocks restoration. */
    ScMirBlock saved=f->blocks[3];
    ScMirStmt use={.kind=SC_MIR_DEREF_READ,.src.local=c};
    f->blocks[3]=(ScMirBlock){.stmts=&use,.stmt_count=1,.term.kind=SC_TERM_RETURN};
    while(demand(f,c,d)){}
    REQUIRE(d[3]&&d[2]&&!d[1]);
    f->blocks[3]=saved;
    sc_arena_destroy(&a);
}
static void run(const char *path,int status,const char *word){
#ifdef SC_VERIFY_CONDITION
    const char *bin="build/tests/gd4-run";
#else
    const char *bin="build/tests/gd3-run";
#endif
    for(unsigned j=0;j<2;j++){
        Result r=run_command((const char *[]){"build/safec23","build","--no-review",j?"--backend=filcc":"--backend=native","-o",bin,path,nullptr});
        if(r.status)fprintf(stderr,"%s",r.err.data);
        REQUIRE(!r.status);free_result(r);
        r=run_command((const char *[]){bin,nullptr});
        REQUIRE(r.status==status&&!strcmp(r.out.data,word));free_result(r);
    }
}
int main(void){
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    ScFrontendSource s={.path="verification/gd3_state.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&s,.source_count=1,.target=&target,.diagnostics=stderr});
    REQUIRE(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    moves(false);moves(true);loans();sc_frontend_destroy(&fe);
    run("verification/gd3.sc",17,"");
    run("verification/gd3_order.sc",0,"123");
    run(s.path,8,"81219438343921");
    puts("PASS GD3 state 15 correlated sets, conditional moves, nullable takes and reborrow join");
    return 0;
}
