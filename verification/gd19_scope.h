/* Project the actual lowerer onto its private context. Lexical strings,
 * characters and preprocessing locations must never supply a use. */
typedef struct { const char *s; size_t n; } Word19;
static Word19 words[150000];
static size_t length19;
static bool is19(size_t i,const char *s){
    return i<length19&&strlen(s)==words[i].n&&!memcmp(words[i].s,s,words[i].n);
}
static void lex19(const char *p){
    length19=0;
    while(*p){
        if(isspace((unsigned char)*p)){++p;continue;}
        if(*p=='#'){p+=strcspn(p,"\n");continue;}
        size_t n=token(p);
        if(*p=='"'||*p=='\''){
            n=1;
            while(p[n]&&p[n]!=*p){
                if(p[n]=='\\'&&p[n+1])++n;
                ++n;
            }
            if(!p[n])exit(2);
            ++n;
        }
        if(length19==sizeof words/sizeof *words)exit(3);
        words[length19++]=(Word19){p,n};
        p+=n;
    }
}
static bool same19(size_t i,size_t j){
    return words[i].n==words[j].n&&!memcmp(words[i].s,words[j].s,words[i].n);
}
static bool context19(size_t name){
    for(size_t i=1;i+4<length19;i++){
        if(!is19(i,"ScLowerCtx")||!is19(i+1,"*")||!is19(i+2,"lc"))continue;
        size_t open=i-1-is19(i-1,"const");
        if(open&&is19(open,"(")&&same19(open-1,name))return true;
    }
    return false;
}
typedef struct {
    unsigned entries,literals;
    bool guard,parent,pre,publish,pop;
} Scope19;

static Scope19 scope19(const char *unit){
    const char *p=locate(unit,"typedef struct ScMirScope {",1);
    EXPECT(typedef struct ScMirScope {const struct ScMirScope *parent;uint32_t depth;}ScMirScope;);
    p=locate(unit,"typedef struct ScLowerCtx {",1);
    EXPECT(typedef struct ScLowerCtx {ScArena *arena;ScInterner *intern;ScDiagEngine *diag;
        const ScSemaContext *sema;ScMirFunc *fn;uint32_t cur_block;
        uint32_t scope_depth;const ScMirScope *scope;);
    const char *start=p;
    p=locate(unit,"static void sc_mir_emit(ScLowerCtx *lc, ScMirStmt st) {",1);
    EXPECT(static void sc_mir_emit(ScLowerCtx *lc,ScMirStmt st){
        if(lc->diag->recursion_limit_exceeded)return;
        ScMirBlock *bb=&lc->fn->blocks[lc->cur_block];if(bb->term.kind!=SC_TERM_NONE){return;}
        st.in_unsafe=lc->in_unsafe;if(bb->stmt_count>=bb->stmt_cap){
        size_t nc=bb->stmt_cap==0?16:bb->stmt_cap*2;
        ScMirStmt *ns=realloc(bb->stmts,nc*sizeof(ScMirStmt));
        if(ns==nullptr)abort();bb->stmts=ns;bb->stmt_cap=nc;}
        bb->stmts[bb->stmt_count++]=st;});
    p=locate(unit,"ScLowerCtx lc = {",1);
    EXPECT(ScLowerCtx lc={.arena=arena,.intern=intern,.diag=diag,.sema=sema,.fn=fn,
        .cur_block=sc_mir_add_block(fn),.in_unsafe=d->func.is_unsafe,
        .break_target={.block=SC_BLOCK_NONE},.continue_target={.block=SC_BLOCK_NONE},};
        sc_enter_scope(&lc););
    Scope19 result={};
    p=locate(unit,"static void sc_enter_scope(ScLowerCtx *lc) {",1);
    const char *begin=p;
    match(&p,"static void sc_enter_scope(ScLowerCtx *lc){if(lc->scope_depth");
    result.guard=choice(&p,"==","!=");
    match(&p,"4294967295u)abort();");
    EXPECT(ScMirScope *scope=((ScMirScope *)sc_arena_calloc_aligned((lc->arena),1,sizeof(ScMirScope),alignof(ScMirScope)));
        *scope=(ScMirScope){.parent=);
    result.parent=choice(&p,"lc->scope","nullptr");
    EXPECT(,.depth=);
    result.pre=choice(&p,"++lc->scope_depth","lc->scope_depth++");
    EXPECT(};lc->scope=);
    result.publish=choice(&p,"scope","nullptr");
    EXPECT(;}static void sc_leave_scope(ScLowerCtx *lc){
        while(lc->var_count>0&&lc->vars[lc->var_count-1].scope_depth==lc->scope_depth){
            lc->var_count--;}
        if(lc->scope_depth>0){lc->scope_depth--;lc->scope=);
    result.pop=choice(&p,"lc->scope->parent","lc->scope");
    EXPECT(; } });
    const char *end=p;
    lex19(start);
    const char *cases[]={"SC_STMT_BLOCK","SC_STMT_FOR","SC_STMT_SWITCH"};
    unsigned done=0,depth=0,entered=0,ctor=0,arena=0,reads=0,roots=0;
    for(size_t i=0;i<length19;i++){
        if(is19(i,"{"))depth++;
        if(is19(i,"}")){
            if(depth==0){if(i>100)exit(2);continue;}
            if(entered&&depth==entered)exit(2);
            depth--;
        }
        if(words[i].s>=begin&&words[i].s<end)continue;
        if(is19(i,"ScMirScope")||is19(i,"goto"))exit(2);
        if(entered&&(is19(i,"case")||is19(i,"default")))exit(2);
        if(entered&&is19(i,"continue")&&!(done==2&&depth==entered+1&&is19(i-2,"is_default")))exit(2);
        if(is19(i,"case")&&done<3&&is19(i+1,cases[done])&&is19(i+2,":")&&is19(i+3,"{"))ctor=depth+1;
        if(is19(i,"sc_enter_scope")){
            if(is19(i+2,"&")){
                if(!is19(i+3,"lc")||done!=3||++roots!=1)exit(2);
            }else{
                if(!ctor||depth!=ctor||entered||!is19(i+2,"lc")||
                   !(is19(i-1,";")||is19(i-1,"{")))exit(2);
                entered=depth;
            }
            result.entries++;
        }
        if(is19(i,"sc_leave_scope")){
            if(!entered||depth!=entered||!is19(i+2,"lc")||
               !(is19(i-1,";")||is19(i-1,"}")))exit(2);
            entered=ctor=0;done++;
        }
        if(entered&&(is19(i,"return")||is19(i,"goto")||is19(i,"break")||
                     (is19(i,"continue")&&depth==entered)))exit(2);
        if(is19(i,"sc_arena_destroy")||is19(i,"sc_arena_reset")||is19(i,"sc_arena_init"))exit(2);
        if(is19(i,"lc")){
            if(is19(i-1,"*")&&is19(i-2,"ScLowerCtx"))continue;
            if(is19(i-1,"ScLowerCtx")&&is19(i+1,"="))continue;
            if(is19(i+1,".")&&is19(i+2,"vars")&&is19(i-1,"(")&&is19(i-2,"free"))continue;
            if(is19(i+1,"->")){
                if(is19(i+2,"arena")){
                    if(!is19(i-1,"(")||!is19(i-3,"sc_arena_calloc_aligned")||!is19(i+3,")"))exit(2);
                    arena++;
                }
                if(is19(i+2,"scope")||is19(i+2,"scope_depth")){
                    if(!is19(i-1,"=")||!is19(i-3,".")||!is19(i+3,","))exit(2);
                    if(!is19(i-2,reads==0?"scope":reads==1?"scope_depth":"arena_scope"))exit(2);
                    reads++;
                }
                continue;
            }
            size_t open=i-1-is19(i-1,"&");
            if(!is19(open,"(")||!context19(open-1)||!(is19(i+1,",")||is19(i+1,")"))){
                fprintf(stderr,"unsupported context %.65s\n",words[i].s);exit(2);
            }
        }
        if(is19(i,"sc_mir_emit")&&!is19(i+2,"ScLowerCtx")){
            size_t k=i+2+is19(i+2,"&");
            if(!is19(k,"lc")||!is19(k+1,",")||!is19(k+2,"(")||!is19(k+3,"ScMirStmt")||
               !is19(k+4,")")||!is19(k+5,"{"))exit(2);
            size_t args=0;bool field=true;
            for(size_t j=k+6,level=1;level;j++){
                if(j>=length19)exit(2);
                if(is19(j,"{"))level++;
                if(is19(j,"}"))level--;
                if(level!=1)continue;
                if(is19(j,"drop_transfers")||is19(j,"return_sources")||
                   is19(j,"loan_flow")||is19(j,"loan_call")||is19(j,"drop_reads"))exit(2);
                if(field&&(!is19(j,".")||!is19(j+2,"=")))exit(2);
                if(is19(j,"(")||is19(j,"["))args++;
                if(is19(j,")")||is19(j,"]")){if(!args)exit(2);args--;}
                field=!args&&is19(j,",");
            }
            result.literals++;
        }
    }
    if(depth||done!=3||!roots||arena!=12||reads!=3||result.literals!=83||result.entries!=4)exit(2);
    return result;
}
