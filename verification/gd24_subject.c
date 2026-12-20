/* Independent subject reconstruction. The GD22 grammar consumes the full
 * load test, rehash, entry replacement and publication from the pinned TU.
 * Replay the operands again here, including both prefix inductions. */
#define GD22_DRIVER gd24_history_main
#include "gd22_history.c"
#undef GD22_DRIVER
#include "gd24_subject.h"
/* A free injection of n indices into 1..m. Delete the last input and
 * compress the remaining values around its image p using x-[x>p].
 * Each order case is independent of the word width. The base n=0 has
 * m>=0. A positive n supplies p, so m>=1. Variables 1,x,y,p,m,n. */
static bool remove_last(int delta){
    Form one=ROW22(1),xp=ROW22(-1,1),mx=ROW22(0,-1,0,0,1);
    Form pp=ROW22(-1,0,0,1),mp=ROW22(0,0,0,-1,1);
    Form below=ROW22(-1,-1,0,1),above=ROW22(-1,1,0,-1);
    Form asc=ROW22(-1,-1,1),right=ROW22(-1,0,1,-1);
    unsigned pair[]={1,1};
    if(!consequence(ROW22(-1,0,0,0,1),(Form[]){pp,mp},pair,2))return false;
    /* For x<p, x is in 1..m-1. For x>p, x-delta is in 1..m-1. */
    for(int hi=0;hi<2;hi++){
        int adjust=hi*delta;
        Form low=ROW22(-1-adjust,1),high=ROW22(-1+adjust,-1,0,0,1);
        if(hi){
            if(!consequence(low,(Form[]){pp,above},pair,2)||
               !consequence(high,&mx,pair,1))return false;
        }else if(!consequence(low,&xp,pair,1)||
                 !consequence(high,(Form[]){below,mp},pair,2))return false;
        /* Strict order implies injection, including the crossing case. */
        for(int other=hi;other<2;other++){
            Form gap=ROW22(-1+adjust-other*delta,-1,1);
            if(hi==other){
                if(!consequence(gap,&asc,pair,1))return false;
            }else if(!consequence(gap,(Form[]){below,right},pair,2))return false;
        }
    }
    /* n-1 is nonnegative and strictly smaller. Lift the IH m-1 >= n-1
       to m >= n. No claim about the pre-state inverse is used as IH. */
    Form smaller=ROW22(-1,0,0,0,0,1),size=ROW22(0,0,0,0,0,1);
    /* For the lift use coordinates 1,m,n,m',n'. The three premises
       are the two rank equations in the required directions and IH. */
    Form reduce_m=ROW22(-1,1,0,-1),reduce_n=ROW22(1,0,-1,0,1);
    Form ih=ROW22(0,0,0,1,-1);
    return consequence(size,(Form[]){smaller,one},pair,2) &&
           consequence(ROW22(0,1,-1),(Form[]){reduce_m,reduce_n,ih},(unsigned[]){1,1,1},3);
}

/* For active image M, distinct occupied slots imply distinct identifiers
 * by the functional inverse. A path already occupied contains no newly
 * filled vacancy. Check its preservation at an arbitrary path position.
 * The endpoint of a fresh path must have been vacant. */
static bool paths(bool erase){
    for(unsigned row=0;row<32;row++){
        bool member=row&1,occupied=row&2,at=row&4,walked=row&8,endpoint=row&16;
        if((member||walked)&&!occupied)continue;
        if(at&&occupied)continue;
        if(endpoint!=at)continue;
        bool after=at||(!erase&&occupied);
        if((member||walked||endpoint)&&!after)return false;
    }
    return true;
}


/* Closed production rules for the auxiliary calls on the bindgen route.
   With a fresh manager the sharing loop has zero iterations. */
static void private_route(Subject24 *s) {
    const char *unit=unit22("build/gd20/tools/bindgen.i");
    const char *p=locate(unit,"bool sc_run_bindgen(const char *header_path, FILE *out) {",1);
    EXPECT(bool sc_run_bindgen(const char *header_path,FILE *out){
        ScArena arena={}; sc_arena_init(&arena,64*1024); ScInterner intern={};
        sc_intern_init(&intern,&arena,256); ScSourceManager srcmgr={}; sc_srcmgr_init(&srcmgr);
        ScDiagEngine diag={}; sc_diag_init(&diag,&srcmgr,stderr);
        ScTokenVec tokens={}; sc_tokvec_init(&tokens); bool ok=false;
        ScFileId fid=sc_srcmgr_load_file(&srcmgr,header_path);
        if(fid==SC_FILE_NONE){
            sc_diag_error(&diag,"SC0005",sc_span_make(SC_FILE_NONE,0,0),
                          "bindgen failed to open header file"); goto done;}
        if(!sc_preprocess_file(&arena,&srcmgr,&intern,&diag,fid,nullptr,&tokens)){goto done;});
    unit=unit22("build/gd20/common/diag.i");
    p=locate(unit,"static uintptr_t sc_recursion_stack_floor(void) {",1);
    EXPECT(static uintptr_t sc_recursion_stack_floor(void){
        pthread_attr_t attr;if(pthread_getattr_np(pthread_self(),&attr)!=0)return 0;
        void *base=nullptr;size_t size=0;int rc=pthread_attr_getstack(&attr,&base,&size);
        pthread_attr_destroy(&attr);if(rc!=0||base==nullptr)return 0;
        static constexpr size_t reserve=256*1024;
        return(uintptr_t)base+(size<reserve?size:reserve);}
        void sc_diag_init(ScDiagEngine *diag,const ScSourceManager *srcmgr,FILE *out){
            diag->srcmgr=srcmgr;diag->out=out!=nullptr?out:stderr;
            diag->error_count=0;diag->warning_count=0;diag->warnings_as_errors=false;
            diag->has_safety_error=false;diag->offer_edit=nullptr;diag->edit_context=nullptr;
            diag->recursion_limit=SC_DEFAULT_RECURSION_LIMIT;diag->recursion_depth=0;
            diag->recursion_stack_floor=0;diag->recursion_stack_floor=sc_recursion_stack_floor();
            diag->recursion_limit_exceeded=false;});
    p=locate(unit22("build/gd20/front/lex.i"),"void sc_tokvec_init(ScTokenVec *v) {",1);
    EXPECT(void sc_tokvec_init(ScTokenVec *v){v->data=nullptr;v->len=0;v->cap=0;});
    unit=unit22("build/gd20/common/span.i");
    p=locate(unit,"static void sc_span_oom(void) {",1);
    EXPECT(static void sc_span_oom(void){
        fputs("safec23: fatal: out of memory in source manager\n",stderr);abort();}
        void sc_srcmgr_init(ScSourceManager *sm){
        sm->count=0;sm->cap=8;sm->files=calloc(sm->cap,sizeof(ScSourceFile));
        if(sm->files==nullptr){sc_span_oom();}});
    p=locate(unit,"static void sc_build_line_index(ScSourceFile *f) {",1);
    EXPECT(static void sc_build_line_index(ScSourceFile *f){
        uint32_t lines=1;for(size_t i=0;i<f->len;++i){if(f->content[i]=='\n'){if(lines==(4294967295U))sc_span_oom();lines++;}}
        f->line_starts=malloc(lines*sizeof(uint32_t));if(f->line_starts==nullptr){sc_span_oom();}
        uint32_t idx=0;f->line_starts[idx++]=0;
        for(size_t i=0;i<f->len;++i){if(f->content[i]=='\n'){
            f->line_starts[idx++]=(uint32_t)(i+1);}}f->line_count=lines;});
    /* Registration and all its stores are decoded in gd23_origin. */
    p=locate(unit,"FILE *fp = fopen(path, \"rb\");",1);
    EXPECT(FILE *fp=fopen(path,"rb"); if(fp==nullptr){return SC_FILE_NONE;}
        if(fseek(fp,0,2)!=0){fclose(fp);return SC_FILE_NONE;}
        long sz=ftell(fp); if(sz<0){fclose(fp);return SC_FILE_NONE;}
        rewind(fp);size_t len=(size_t)sz;char *buf=malloc(len+1);
        if(buf==nullptr){fclose(fp);sc_span_oom();}
        size_t nread=len>0?fread(buf,1,len,fp):0;fclose(fp);buf[nread]='\0';
        for(ScFileId id=1;id<=sm->count;++id){const ScSourceFile *file=&sm->files[id];
        if(file->len==nread&&strcmp(file->path,path)==0&&memcmp(file->content,buf,nread)==0){
            free(buf);return id;}}
        ScFileId id=sc_srcmgr_add_buffer(sm,path,buf,nread);free(buf);return id;}
        const ScSourceFile *sc_srcmgr_get(const ScSourceManager *sm,ScFileId id){
        if(id==SC_FILE_NONE||id>sm->count){return nullptr;}return &sm->files[id];});
    unit=unit22("build/gd20/front/pp.i");
    p=locate(unit,"ScPpState pp = {",1);
    EXPECT(ScPpState pp={.arena=arena,.srcmgr=srcmgr,.intern=intern,.diag=diag,.opts=opts,);
    const char *names[]={".defined",".va_args",".va_opt"};
    for(unsigned i=0;i<3;i++){
        match(&p,names[i]); match(&p,"=sc_intern(intern,");
        p+=strspn(p," \t\n");
        if(*p++!='"')exit(3);
        size_t n=strspn(p,"_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
        if(!n||n>=32||p[n]!='"')exit(3);
        s->keys[i]=n;
        p+=n+1;match(&p,"),");
    }
    EXPECT(};sc_pp_define_int(&pp,"__SAFEC23__",1););
}

static void arena24(void) {
    const char *unit=unit22("build/gd20/common/arena.i");
    const char *p=locate(unit,"static void sc_arena_oom(void) {",1);
    EXPECT(static void sc_arena_oom(void){
        fputs("safec23: fatal: out of memory in arena allocator\n",stderr);abort();}
        static size_t sc_align_up(size_t value,size_t align){if(align<=1){return value;});
    p=locate(unit,"static ScArenaChunk *sc_arena_new_chunk(size_t cap) {",1);
    EXPECT(static ScArenaChunk *sc_arena_new_chunk(size_t cap){
        ScArenaChunk *chunk=malloc(sizeof(ScArenaChunk));if(chunk==nullptr){sc_arena_oom();}
        chunk->data=malloc(cap);if(chunk->data==nullptr){free(chunk);sc_arena_oom();}
        chunk->next=nullptr;chunk->cap=cap;chunk->used=0;return chunk;}
        void sc_arena_init(ScArena *arena,size_t default_chunk_size){
            arena->head=nullptr;arena->default_chunk_size=default_chunk_size>=SC_ARENA_MIN_CHUNK?
            default_chunk_size:SC_ARENA_MIN_CHUNK;arena->total_allocated=0;});
    p=locate(unit,"void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align) {",1);
    EXPECT(void *sc_arena_alloc_aligned(ScArena *arena,size_t size,size_t align){
        if(align==0){align=alignof(max_align_t);}if(size==0){size=1;}
        if(arena->head!=nullptr){
            size_t aligned=sc_align_up(arena->head->used,align);size_t end=0;
            if(!__builtin_add_overflow((aligned),(size),(&end))&&end<=arena->head->cap){
                arena->head->used=end;arena->total_allocated+=size;return arena->head->data+aligned;}}
        size_t chunk_cap=arena->default_chunk_size;
        if(chunk_cap<size){chunk_cap=size;}ScArenaChunk *chunk=sc_arena_new_chunk(chunk_cap);
        chunk->next=arena->head;arena->head=chunk;chunk->used=size;
        arena->total_allocated+=size;return chunk->data;});
}

bool history24(Subject24 *s,const Octet *history,size_t n){
    Transfer op={};
    imports22();decode22(&op);callers22();
    if(!proof22(history,n,op,false)||!remove_last(1)||remove_last(0)||remove_last(2)||
       !paths(false)||paths(true))return false;
    *s=(Subject24){.load=op.numerator,.scale=op.denominator,.step=op.stride,
                    .double_b=op.bucket_factor,.double_e=op.entry_factor};
    private_route(s);arena24();
    const char *unit=unit22("build/gd20/front/pp.i");
    const char *p=locate(unit,"static const char *sc_pp_text(",1);
    EXPECT(static const char *sc_pp_text(ScPpState *pp,const ScPpToken *token,size_t *len){
        if(token->generated_spelling!=SC_SYM_NONE){
            *len=sc_intern_len(pp->intern,token->generated_spelling);
            return sc_intern_str(pp->intern,token->generated_spelling);}
        const ScSourceFile *file=sc_srcmgr_get(pp->srcmgr,token->spelling.file_id);
        if(file!=nullptr){*len=((size_t)token->token.spelling_len_hi<<32)|token->spelling.len;
            return file->content+(((size_t)token->token.spelling_offset_hi<<32)|token->spelling.offset);}
        char number[);
    s->fmt_capacity=choice(&p,"32","16")?32:16;
    match(&p,"];");
    EXPECT(*len=(size_t)snprintf(number,sizeof(number),"%llu",(unsigned long long)token->token.int_val);
        return sc_intern_str(pp->intern,sc_intern_n(pp->intern,number,*len));});
    p=locate(unit,"static const ScPpToken *sc_pp_arg_tokens(",1);
    EXPECT(static const ScPpToken *sc_pp_arg_tokens(const ScPpTokens *raw,ScMacroArg arg){
        return arg.count!=0?raw->data+arg.start:nullptr;}
        static bool sc_pp_expand_arg(ScPpState *pp,ScSpan span,const ScPpTokens *raw,ScMacroArg *arg){
        if(arg->expanded)return true;if(!sc_recursion_enter(pp->diag,span))return false;
        bool ok=sc_pp_expand(pp,sc_pp_arg_tokens(raw,*arg),arg->count,&arg->expansion);
        sc_recursion_leave(pp->diag);arg->expanded=true;return ok;});
    p=locate(unit,"size_t index = 0, depth = 0;",1);
    EXPECT(size_t index=0,depth=0;while(input->len>0){
        ScPpToken current=input->data[--input->len];ScTokKind kind=current.token.kind;
        if(depth==0&&kind==SC_TOK_RPAREN){
            *closing_hide=current.hide;
            if((!m->variadic&&m->param_count==0&&raw->len!=0)||
                (m->param_count!=0&&index+1<m->param_count)){
                return sc_pp_macro_error(pp,span,"wrong number of macro arguments");}
            return true;}
        if(depth==0&&kind==SC_TOK_COMMA&&(!m->variadic||index<m->param_count)){
            ++index;if(!m->variadic&&index>=m->param_count){
                return sc_pp_macro_error(pp,span,"wrong number of macro arguments");}
            args[index].start=raw->len;
        }else{
            if(kind==SC_TOK_LPAREN)++depth;if(kind==SC_TOK_RPAREN)--depth;
            if(args!=nullptr)++args[index].count;sc_pp_push(raw,current);}}
        return sc_pp_macro_error(pp,span,"unterminated function-like macro invocation");});
    locate(unit,"ScMacroArg *args = count != 0 ? calloc(count, sizeof(*args)) : nullptr;",1);
    locate(unit,"ScPpTokens raw = {}, body = {};",1);
    locate(unit,"for (size_t i = used; i > 0; --i) sc_pp_push(input, body.data[i - 1]);",1);
    locate(unit,"if (!sc_pp_expand_arg(pp, call, raw, arg)) return false;",1);
    return s->step==1;
}
