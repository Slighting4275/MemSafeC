/* GD1. The test links the actual move implementation in this unit so that
 * its static transfer and both fixed points can be queried without hooks. */
#include "check/moveck.c"
#include "primitive_state.h"
/* Abstract a nonempty SET of complete related rows by the presence of a
 * queried responsibility. 1 absent, 2 present, 3 either. The rows themselves
 * are retained by gd_product. No independence assumption about the slots. */
static unsigned gd_presence(ScMoveState must,ScMoveState may){
    return (must!=SC_MV_INIT?1u:0u)|(may==SC_MV_INIT?2u:0u);
}
static bool gd_moves(unsigned fault){
    ScMirFunc fn={.local_count=2};
    for(ScMoveState a=SC_MV_UNINIT;a<=SC_MV_MAYBE_UNINIT;a++)
    for(ScMoveState b=SC_MV_UNINIT;b<=SC_MV_MAYBE_UNINIT;b++)
    for(ScMoveState c=SC_MV_UNINIT;c<=SC_MV_MAYBE_UNINIT;c++)
    for(ScMoveState d=SC_MV_UNINIT;d<=SC_MV_MAYBE_UNINIT;d++){
        unsigned left=gd_presence(a,b),right=gd_presence(c,d);
        if(!left||!right)continue;
        ScMoveState must=sc_mv_join(a,c),may=sc_mv_join_may(b,d);
        if(gd_presence(must,may)!=(left|right))return false;
        ScExitAction action={.owns=SC_OWNS_UNKNOWN};
        sc_record_owns(&action,a,b);
        sc_record_owns(&action,c,d);
        ScExitOwns choice=(left|right)==3?SC_OWNS_MAYBE:left==2?SC_OWNS_YES:SC_OWNS_NO;
        if(fault==1&&choice==SC_OWNS_MAYBE)choice=SC_OWNS_YES;
        if(action.owns!=choice)return false;
        action.owns=SC_OWNS_UNKNOWN;
        sc_record_owns(&action,must,may);
        if(action.owns!=choice)return false;
        for(unsigned i=0;i<4;i++){
            ScMirStmt stmt={.kind=(ScMirStmtKind[]){SC_MIR_INIT,SC_MIR_WRITE_PLACE,
                              SC_MIR_MOVE,SC_MIR_DROP}[i],.src.local=0,.dst.local=1};
            ScMoveState lo[]={a,c},hi[]={b,d};
            sc_transfer_stmt(&fn,&stmt,lo,nullptr);
            sc_transfer_stmt(&fn,&stmt,hi,nullptr);
            unsigned src=i==2&&fault!=2?1:left;
            unsigned dst=i==3&&fault!=3?1:2;
            if(gd_presence(lo[0],hi[0])!=src||gd_presence(lo[1],hi[1])!=dst)return false;
        }
    }
    return true;
}
/* Syntax-only size derivation. Calls count once at this boundary. No MIR
 * event or producer count is consulted. An unsupported term is not a proof. */
static void gd_outside(void){
    fputs("GD1 unsupported syntax or signature\n",stderr);
    exit(2);
}
static size_t gd_expr(const ScExpr *e){
    if(!e||!ex_scalar(e->ty))gd_outside();
    switch(e->kind){
    case SC_EXPR_INT:return 2;
    case SC_EXPR_IDENT:return 1;
    case SC_EXPR_CALL:
        if(e->call.arg_count!=2||e->call.callee->kind!=SC_EXPR_IDENT)gd_outside();
        return 1+gd_expr(e->call.args[0])+gd_expr(e->call.args[1]);
    case SC_EXPR_BINARY:
        switch(e->binary.op){
        case SC_TOK_EQ:case SC_TOK_PLUS_EQ:
            if(e->binary.lhs->kind!=SC_EXPR_IDENT||e->binary.overwrite)gd_outside();
            return (e->binary.op==SC_TOK_EQ?3:5)+gd_expr(e->binary.rhs);
        case SC_TOK_PLUS:case SC_TOK_LT:case SC_TOK_EQEQ:
            return 2+gd_expr(e->binary.lhs)+gd_expr(e->binary.rhs);
        default:gd_outside();
        }
        break;
    default:gd_outside();
    }
    return 0;
}
static size_t gd_stmt_size(const ScStmt *s,bool root){
    if(!s||(root&&s->kind!=SC_STMT_BLOCK))gd_outside();
    switch(s->kind){
    case SC_STMT_BLOCK:{
        if(s->block.is_unsafe||(root&&!s->block.count))gd_outside();
        size_t n=2;
        for(size_t i=0;i<s->block.count;i++){
            const ScStmt *x=s->block.stmts[i];
            if(root&&i+1==s->block.count){
                if(x->kind!=SC_STMT_RETURN)gd_outside();
                n+=1+gd_expr(x->ret.expr);
            }else if(x->kind==SC_STMT_DEFER)n+=2+gd_stmt_size(x->defer_s.body,false);
            else n+=gd_stmt_size(x,false);
        }
        return n;
    }
    case SC_STMT_VAR:
        if(s->var.is_static||!ex_scalar(s->var.resolved_type))gd_outside();
        return 1+gd_expr(s->var.init);
    case SC_STMT_EXPR:return gd_expr(s->expr.expr);
    case SC_STMT_ARENA:return 2+gd_stmt_size(s->arena_s.body,false);
    case SC_STMT_ARENA_RESET:return 1;
    case SC_STMT_IF:case SC_STMT_WHILE:{
        bool loop=s->kind==SC_STMT_WHILE;
        const ScExpr *guard=loop?s->while_s.cond:s->if_s.cond;
        const ScStmt *yes=loop?s->while_s.body:s->if_s.then_br,*no=loop?nullptr:s->if_s.else_br;
        if(guard->kind!=SC_EXPR_BINARY||yes->kind!=SC_STMT_BLOCK||
           (no&&no->kind!=SC_STMT_BLOCK))gd_outside();
        return 1+gd_expr(guard)+gd_stmt_size(yes,false)+(no?gd_stmt_size(no,false):0);
    }
    default:gd_outside();
    }
    return 0;
}

/* One queried arena generation, receiver, incoming temporary and captured
 * value. Loans are exclusive and at most one reborrow deep. */
typedef struct { unsigned owner,epoch,depth; } GSource;
typedef struct { unsigned flags,region,loans; } GAbstract;
static bool gd_related(GSource s,GAbstract m){
    if(!atom_responsibility(s.owner,m.flags)||!atom_valid(s.epoch,m.region))return false;
    if(s.owner&&s.epoch!=3)return false;
    if(s.depth&&s.owner!=1)return false;
    /* parent present, child present, parent suspended */
    return m.loans==(s.depth==2?7u:s.depth);
}
static bool gd_step(GSource *s,unsigned a){
    if(s->owner==6)return false;
    if(a<9){
        if(s->depth||s->epoch!=3)return false;
        int v=atom_owner(s->owner,a);
        if(v<0)return false;
        s->owner=(unsigned)v;
    }else if(a<15){
        if(s->owner)return false;
        int v=atom_epoch(s->epoch,a-9);
        if(v<0)return false;
        s->epoch=(unsigned)v;
    }else{
        if(s->owner!=1)return false;
        if(a==15&&s->depth<2)s->depth++;
        else if(a==16&&s->depth)s->depth--;
        else return false;
    }
    return true;
}
static bool gd_product(unsigned fault,unsigned *arcs){
    if(!gd_related((GSource){},(GAbstract){}))return false;
    *arcs=0;
    for(unsigned o=0;o<7;o++)for(unsigned e=0;e<6;e++)for(unsigned d=0;d<3;d++)
    for(unsigned f=0;f<16;f++)for(unsigned r=0;r<8;r++)for(unsigned l=0;l<8;l++){
        GSource before={o,e,d};
        if(!gd_related(before,(GAbstract){f,r,l}))continue;
        for(unsigned a=0;a<17;a++){
            GSource after=before;
            if(!gd_step(&after,a))continue;
            GAbstract m={f,r,l};
            if(a<9)m.flags=atom_flags(f,a);
            else if(a<15)m.region=atom_region(r,a-9);
            else if(a==15)m.loans=l?l|6u:1u;
            else m.loans=l&2?1:0;
            if(fault==1&&a==5)m.flags|=1;
            if(fault==2&&a==16)m.loans=l&1;
            if(fault==3&&a==13)m.region=r;
            if(fault==4&&a==4)m.flags|=4;
            if(fault==5&&a==8)m.flags=0;
            if(!gd_related(after,m))return false;
            ++*arcs;
        }
    }
    return true;
}

/* States are whole tuples, never Cartesian products of joined bits.
 * Stack links are cut numbers plus one (zero is the empty stack). */
typedef struct {
    unsigned scope,defer,arena,captured;
    unsigned char active[PR_LIMIT];
} GState;
static bool gd_equal(const GState *a,const GState *b){
    return a->scope==b->scope&&a->defer==b->defer&&a->arena==b->arena&&
        a->captured==b->captured&&!memcmp(a->active,b->active,sizeof a->active);
}
static const ScMirStmt *gd_stmt(const ScMirFunc *f,PrPos p){
    const ScMirBlock *b=f->blocks+p.block;
    return p.pc<b->stmt_count?b->stmts+p.pc:nullptr;
}
static bool gd_projection(const PrGraph *g,const ScMirFunc *f,const PrProof *w,
                          const GState *in,bool may,unsigned fault){
    size_t n=f->local_count;
    ScMoveState *entry=calloc(f->block_count,n*sizeof *entry);
    ScMoveState *out=calloc(f->block_count,n*sizeof *out);
    ScMoveState tmp[PR_LIMIT];
    REQUIRE(entry&&out);
    sc_moves_fixpoint(f,may?sc_mv_join_may:sc_mv_join,entry,out,tmp);
    bool ok=true;
    for(unsigned i=0;i<g->count;i++){
        PrPos p=w->at[i];
        memcpy(tmp,entry+n*p.block,n*sizeof *tmp);
        for(unsigned j=0;j<p.pc;j++)sc_transfer_stmt(f,f->blocks[p.block].stmts+j,tmp,nullptr);
        if(fault&&i==1)tmp[gd_stmt(f,w->at[0])->dst.local]=SC_MV_UNINIT;
        for(size_t j=0;j<n;j++)if(in[i].active[j]&&tmp[j]!=SC_MV_INIT)ok=false;
    }
    free(entry);
    free(out);
    return ok;
}
static bool gd_induct(const PrGraph *g,const ScMirFunc *f,const PrProof *w,unsigned fault){
    if(!pr_check(g,f,w)||!f->local_count)return false;
    static GState in[PR_LIMIT];
    unsigned home[PR_LIMIT]={},last[PR_LIMIT]={};
    const void *key[PR_LIMIT]={};
    /* Recover a bijection from unique static producers. A read may not
     * switch to a different local bearing the same declaration. */
    for(unsigned i=0;i<g->count;i++){
        const PrNode *a=g->node+i;
        if(pr_zero(a->rule)||a->rule=='b'||a->rule=='x')continue;
        const ScMirStmt *s=gd_stmt(f,w->at[i]);
        if(!s)return false;
        if(a->rule=='i'||a->rule=='t'||a->rule=='a'){
            unsigned j=s->dst.local;
            if(j>=f->local_count||key[j]||f->locals[j].is_temp!=(a->rule!='i'))return false;
            for(size_t k=0;k<f->local_count;k++)if(key[k]==a->e.dst)return false;
            key[j]=a->e.dst;
            last[j]=i;
        }
        if(a->e.src)last[s->src.local]=i;
        if(a->rule=='a')for(unsigned k=0;k<2;k++)last[s->call_args[k]]=i;
    }
    for(size_t j=0;j<f->local_count;j++)if(!key[j]||f->locals[j].is_static)return false;
    GState state={};
    for(unsigned i=0;i<g->count;i++){
        const PrNode *a=g->node+i;
        in[i]=state;
        switch(a->rule){
        case 'h':if(fault!=1)state.scope=i+1;break;
        case 'g':{
            if(!state.scope)return false;
            unsigned h=state.scope-1;
            if(!pr_span(g->node[h].e.span,a->e.span)||state.defer!=in[h].defer||
               state.arena!=in[h].arena)return false;
            for(size_t j=0;j<f->local_count;j++)if(home[j]==state.scope)state.active[j]=0;
            state.scope=in[h].scope;
            break;
        }
        case 'f':state.defer=i+1;break;
        case 's':
            if(!state.defer||in[state.defer-1].scope!=state.scope)return false;
            state.defer=in[state.defer-1].defer;
            break;
        case 'o':state.arena=i+1;break;
        case 'z':case 'y':
            if(!state.arena||g->node[state.arena-1].e.region!=a->e.region)return false;
            if(a->rule=='z')state.arena=in[state.arena-1].arena;
            break;
        case 'x':
            if(state.scope||state.defer||state.arena||!state.captured)return false;
            break;
        case 'b':case 'v':case 'd':break;
        default:{
            const ScMirStmt *s=gd_stmt(f,w->at[i]);
            if(!s)return false;
            if(a->e.src&&(!state.active[s->src.local]||key[s->src.local]!=a->e.src))return false;
            if(a->rule=='a')for(unsigned k=0;k<2;k++){
                unsigned j=s->call_args[k];
                if(!state.active[j]||key[j]!=a->e.arg[k])return false;
            }
            if(a->rule=='c'){
                if(state.captured)return false;
                if(fault!=2)state.captured=i+1;
            }else if(a->rule=='w'){
                if(!state.active[s->dst.local]||key[s->dst.local]!=a->e.dst)return false;
            }else if(a->rule=='i'||a->rule=='t'||a->rule=='a'){
                unsigned j=s->dst.local;
                if(state.active[j])return false;
                home[j]=state.scope;
                state.active[j]=1;
            }else if(a->rule!='r')return false;
        }}
        for(size_t j=0;j<f->local_count;j++)if(f->locals[j].is_temp&&last[j]==i)state.active[j]=0;
        /* The syntax-order proposal is valid only if all non-linear arcs
         * below land on exactly the same tuple as the adjacent cut. */
    }
    for(unsigned i=0;i+1<g->count;i++){
        const PrNode *a=g->node+i;
        if(!gd_equal(in+i+1,in+a->next)||(a->e.branch&&!gd_equal(in+i+1,in+a->other)))return false;
    }
    return gd_projection(g,f,w,in,false,fault==3)&&gd_projection(g,f,w,in,true,0);
}
static void gd_run(const char *input,const char *path,bool emit){
    ScFrontend fe;
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    front_open(&fe,&(ScFrontendSource){.path=input},&target);
    FILE *io=fopen(path,emit?"wb":"rb"),*src=fopen(input,"rb");
    REQUIRE(io&&src);
    if(emit)fputs("GD1\n",io);
    else REQUIRE(fgetc(io)=='G'&&fgetc(io)=='D'&&fgetc(io)=='1'&&fgetc(io)=='\n');
    for(int c;(c=fgetc(src))!=EOF;){
        REQUIRE(c);
        if(emit)fputc(c,io);
        else REQUIRE(fgetc(io)==c);
    }
    REQUIRE(!ferror(src)&&!fclose(src));
    if(emit)fputc(0,io);
    else REQUIRE(fgetc(io)==0);
    static PrGraph graph;
    PrProof w={};
    unsigned total=0,cuts=0,arcs=0;
    clock_t start=clock();
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body)continue;
        if(!strcmp(sc_intern_str(&fe.intern,d->name),"main"))continue;
        if(d->func.param_count!=2||!ex_scalar(d->func.resolved_ret_type)||
           !ex_scalar(d->func.params[0].resolved_type)||!ex_scalar(d->func.params[1].resolved_type))gd_outside();
        size_t size=3+gd_stmt_size(d->func.body,true);
        const ScMirFunc *f=ex_mir(&fe,d);
        REQUIRE(f);
        if(size>PR_LIMIT||f->local_count>PR_LIMIT){fputs("GD1 resource limit\n",stderr);exit(3);}
        pr_source(&graph,d);
        REQUIRE(size==graph.count);
        if(emit)pr_map(true,&graph,f,&w);
        REQUIRE(pr_certificate(io,emit,&graph,f,&w));
        if(!emit){
            REQUIRE(gd_induct(&graph,f,&w,0));
            for(unsigned fault=1;fault<=3;fault++)REQUIRE(!gd_induct(&graph,f,&w,fault));
        }
        ++total;
        cuts+=graph.count;
    }
    if(!total)gd_outside();
    REQUIRE((emit||fgetc(io)==EOF)&&!ferror(io)&&!fclose(io));
    if(!emit){
        REQUIRE(gd_moves(0));
        for(unsigned fault=1;fault<=3;fault++)REQUIRE(!gd_moves(fault));
        for(unsigned fault=1;fault<=5;fault++)REQUIRE(!gd_product(fault,&arcs));
        REQUIRE(gd_product(0,&arcs));
        printf("PASS GD1 %u bodies %u cuts both move fixed points %u joint arcs %u negatives %.3f ms\n",
               total,cuts,arcs,3*total+8,1000.*(clock()-start)/CLOCKS_PER_SEC);
    }
    sc_frontend_destroy(&fe);
}
static void gd_tests(void){
    gd_run(pr_input,"build/tests/general.cert",true);
    gd_run(pr_input,"build/tests/general.cert",false);
    gd_run("verification/general_recursive.sc","build/tests/recur.cert",true);
    gd_run("verification/general_recursive.sc","build/tests/recur.cert",false);
    ex_execute("verification/general_recursive.sc","general-recursive",0,"4");
    ex_execute("verification/general_order.sc","general-order",0,"123456789");
}
