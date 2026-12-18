typedef struct {unsigned block,pc;} PrPos;
typedef struct {PrPos at[PR_LIMIT];} PrProof;
static bool pr_equal(PrPos a,PrPos b){return a.block==b.block&&a.pc==b.pc;}
static bool pr_zero(char r){return r&&strchr("hgfsvd",r)!=nullptr;}

/* Untrusted proposal. Walk the selected spine in syntax order, remembering
 * a block position at each source cut. Acceptance checks ALL arcs. */
static void pr_map(bool late_goto,const PrGraph *g,const ScMirFunc *f,PrProof *proof){
    bool seen[PR_LIMIT]={};
    unsigned work[PR_LIMIT]={},tail=1;
    *proof=(PrProof){};
    seen[0]=true;
    for(unsigned head=0;head<tail;head++){
        unsigned i=work[head];
        const PrNode *a=&g->node[i];
        PrPos p=proof->at[i];
        for(unsigned k=0;;k++){
            if(late_goto&&a->rule=='g')break;
            REQUIRE(k<=f->block_count&&p.block<f->block_count);
            const ScMirBlock *b=f->blocks+p.block;
            if(p.pc!=b->stmt_count||b->term.kind!=SC_TERM_GOTO)break;
            p=(PrPos){b->term.target,0};
        }
        proof->at[i]=p;
        if(a->rule=='x'||a->rule=='p')continue;
        const ScMirTerm *t=&f->blocks[p.block].term;
        for(unsigned j=0;j<1u+a->e.branch;j++){
            unsigned id=j?a->other:a->next;
            REQUIRE(id<g->count);
            if(seen[id])continue;
            seen[id]=true;
            work[tail++]=id;
            proof->at[id]=a->e.branch?(PrPos){j?t->false_target:t->target,0}:
                (PrPos){p.block,p.pc+!pr_zero(a->rule)};
        }
    }
    REQUIRE(tail==g->count);
}
static void pr_propose(const PrGraph *g,const ScMirFunc *f,PrProof *proof){
    pr_map(false,g,f,proof);
}
static bool pr_reaches(const ScMirFunc *f,PrPos p,PrPos goal){
    for(unsigned n=0;n<=f->block_count;n++){
        if(p.block>=f->block_count)return false;
        const ScMirBlock *b=f->blocks+p.block;
        if(p.pc>b->stmt_count)return false;
        if(pr_equal(p,goal))return true;
        if(p.pc!=b->stmt_count||b->term.kind!=SC_TERM_GOTO)return false;
        p=(PrPos){b->term.target,0};
    }
    return false;
}
static bool pr_span(ScSpan a,ScSpan b){
    return a.file_id==b.file_id&&a.offset==b.offset&&a.len==b.len;
}
static bool pr_event(const ScMirFunc *f,const void **keys,const FrontEvent *e,const ScMirStmt *s){
    if(!pr_span(e->span,s->span)||e->op!=s->kind||s->in_unsafe)return false;
    if(e->region&&s->arena_region!=e->region)return false;
    if((e->src||e->op==SC_MIR_INIT||e->op==SC_MIR_WRITE_PLACE)&&
       !front_place(f,keys,s->src,e->src,nullptr))return false;
    if(e->dst&&!front_place(f,keys,s->dst,e->dst,e->temporary))return false;
    if(e->op==SC_MIR_CALL){
        if(!s->call_args||!s->ref_args||s->call_arg_count!=2||e->callee!=s->callee_name)return false;
        for(unsigned j=0;j<2;j++)if(s->call_args[j]!=s->ref_args[j]||
            !front_place(f,keys,(ScMirPlace){.local=s->call_args[j]},e->arg[j],nullptr))return false;
    }
    return true;
}
/* A post-fixed simulation relation, checked by local elimination in arbitrary
 * CFG topology. No recursive proof may assume a missing successor. */
static bool pr_named(const PrNode *a){
    if(pr_zero(a->rule))return !a->e.branch&&!a->e.src&&!a->e.dst&&!a->e.region;
    if(a->e.branch)return a->rule=='b';
    switch(a->rule){
    case 'x':return !a->e.src&&!a->e.dst;
    case 'p':case 'a':return a->e.op==SC_MIR_CALL&&a->e.callee!=SC_SYM_NONE;
    case 'r':return a->e.op==SC_MIR_READ_PLACE&&a->e.src;
    case 'i':return a->e.op==SC_MIR_INIT&&a->e.dst&&!a->e.temporary;
    case 't':return a->e.op==SC_MIR_INIT&&a->e.temporary;
    case 'c':return a->e.op==SC_MIR_RETURN_VAL&&a->e.src;
    case 'w':return (a->e.op==SC_MIR_WRITE_PLACE||a->e.op==SC_MIR_RESET_TAG)&&a->e.dst;
    case 'o':return a->e.op==SC_MIR_ARENA_ENTER&&a->e.region;
    case 'y':return a->e.op==SC_MIR_ARENA_RESET&&a->e.region;
    case 'z':return a->e.op==SC_MIR_ARENA_EXIT&&a->e.region;
    default:return false;
    }
}
static bool pr_check(const PrGraph *g,const ScMirFunc *f,const PrProof *proof){
    const void *keys[PR_LIMIT]={};
    if(!front_cfg(f)||f->local_count>PR_LIMIT||!g->count||
       !pr_reaches(f,(PrPos){},proof->at[0]))return false;
    for(unsigned i=0;i<g->count;i++){
        const PrNode *a=g->node+i;
        if(!pr_named(a))return false;
        PrPos p=proof->at[i];
        if(p.block>=f->block_count)return false;
        const ScMirBlock *b=f->blocks+p.block;
        if(p.pc>b->stmt_count)return false;
        if(a->rule=='x'){
            if(i+1!=g->count||p.pc!=b->stmt_count||b->term.kind!=SC_TERM_RETURN)return false;
            continue;
        }
        if(a->rule=='p'){
            if(i+1!=g->count||a->next||a->other||p.pc>=b->stmt_count)return false;
            const ScMirStmt *s=b->stmts+p.pc;
            return s->kind==SC_MIR_CALL&&pr_span(s->span,a->e.span)&&
                s->callee_name==a->e.callee&&s->call_arg_count==1&&s->call_args&&s->ref_args&&
                s->ref_args[0]==s->call_args[0]&&front_place(f,keys,(ScMirPlace){.local=s->call_args[0]},a->e.arg[0],nullptr);
        }
        if(a->next>=g->count)return false;
        if(a->e.branch){
            if(a->rule!='b'||p.pc!=b->stmt_count||b->term.kind!=SC_TERM_BRANCH||
               !pr_span(a->e.span,b->term.span)||a->other>=g->count||
               !pr_reaches(f,(PrPos){b->term.false_target,0},proof->at[a->other]))return false;
            p=(PrPos){b->term.target,0};
        }else if(!pr_zero(a->rule)){
            if(p.pc>=b->stmt_count||!pr_event(f,keys,&a->e,b->stmts+p.pc))return false;
            p.pc++;
        }
        if(!pr_reaches(f,p,proof->at[a->next]))return false;
    }
    return true;
}
/* Fixed-width hexadecimal positions, followed by a redundant checked
 * rendering. No untrusted offset is used for indexing before validation. */
static bool pr_number(FILE *in,unsigned *v){
    *v=0;
    for(unsigned i=0;i<8;i++){
        int c=fgetc(in);
        if(c>='0'&&c<='9')*v=*v*16+(c-'0');
        else if(c>='a'&&c<='f')*v=*v*16+(c-'a'+10);
        else return false;
    }
    return fgetc(in)==' ';
}
static bool pr_certificate(FILE *io,bool encode,const PrGraph *g,const ScMirFunc *f,PrProof *w){
    for(unsigned i=0;i<g->count;i++){
        PrPos *p=w->at+i;
        if(encode)fprintf(io,"%08x %08x ",p->block,p->pc);
        else if(!pr_number(io,&p->block)||!pr_number(io,&p->pc))return false;
        if(p->block>=f->block_count)return false;
        const ScMirBlock *b=f->blocks+p->block;
        if(p->pc>b->stmt_count)return false;
        const ScMirStmt *s=p->pc<b->stmt_count?b->stmts+p->pc:nullptr;
        const PrNode *a=g->node+i;
        if(!pr_named(a))return false;
        char line[256];
        int n=snprintf(line,sizeof line,"PR1 %u %u %c %u %u %u %u %u %u %u %u %u\n",
            f->span.offset,i,a->rule,a->e.span.offset,a->e.span.len,a->next,a->other,
            s?(unsigned)s->kind:256u+b->term.kind,s?s->src.local:b->term.target,
            s?s->dst.local:b->term.false_target,s?s->span.offset:b->term.span.offset,
            s&&s->kind==SC_MIR_CALL?s->callee_name:0u);
        if(n<0||(size_t)n>=sizeof line)return false;
        if(encode)fputs(line,io);
        else for(int j=0;j<n;j++)if(fgetc(io)!=line[j])return false;
    }
    return !ferror(io)&&(encode||pr_check(g,f,w));
}
static size_t pr_path(const PrGraph *g,const FrontRun *run){
    size_t at=0,steps=0;
    for(unsigned i=0;;){
        REQUIRE(++steps<=(run->count+1)*g->count&&i<g->count);
        const PrNode *a=g->node+i;
        REQUIRE(pr_named(a));
        if(a->rule=='x'){REQUIRE(at==run->count);return steps;}
        i=a->next;
        if(pr_zero(a->rule))continue;
        REQUIRE(at<run->count);
        const FrontEvent *e=run->trace+at++;
        REQUIRE(pr_span(e->span,a->e.span)&&e->branch==a->e.branch);
        if(e->branch){if(!e->taken)i=a->other;}
        else REQUIRE(e->op==a->e.op&&e->dst==a->e.dst&&e->src==a->e.src&&
            e->region==a->e.region&&e->arg[0]==a->e.arg[0]&&e->arg[1]==a->e.arg[1]);
    }
}
