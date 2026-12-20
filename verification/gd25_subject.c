/* The entry path, arena, fnv, publication and the complete origin grammars
   are imported by history24 and origin23. Decode the other cuts here. */
#define GD23_ORIGIN_DRIVER origin23
#include "gd23_origin.c"
#include "gd25_subject.h"

static void literal25(Subject25 *s,unsigned k,const char **cursor) {
    const char *p=*cursor;
    match(&p,"\"");
    size_t n=strspn(p,"_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    if(!n || n>=sizeof s->spelling[k] || p[n]!='"')exit(3);
    memcpy(s->spelling[k],p,n);
    s->spelling[k][n]=0;
    s->length[k]=n;
    *cursor=p+n+1;
}
static unsigned integer25(const char **cursor) {
    char *end;
    unsigned long v=strtoul(*cursor,&end,10);
    if(end==*cursor || v>UINT32_MAX)exit(3);
    *cursor=end;
    return (unsigned)v;
}
static void consumers25(Subject25 *s) {
    /* Every use of the actual FieldDecl must be a read under ==.
       Distinguish the spelling from the symbol of the compared token. */
    FILE *f=fopen("build/gd20/front/pp.ast","r");
    if(!f)exit(4);
    char row[8192],fields[3][40]={};
    unsigned found=0,reads=0,literals=0;
    const char *member[]={"defined","va_args","va_opt"};
    unsigned compare=0,cast=0;
    while(fgets(row,sizeof row,f)){
        if(!strchr(row,'\n'))exit(3);
        unsigned depth=strspn(row," |-`");
        char *op=row+depth;
        if(depth<=compare)compare=0;
        if(strstr(op,"BinaryOperator ") && strstr(op," '=='"))compare=depth;
        if(strstr(op,"FieldDecl ") && found<3){
            char pat[80];
            snprintf(pat,sizeof pat," %s 'ScSymId'",member[found]);
            if(strstr(op,pat)){
                if(sscanf(op,"FieldDecl %39s",fields[found])!=1)exit(3);
                found++;
            }
        }
        if(!strncmp(op,"MemberExpr ",11)) {
            char *id=strrchr(op,' ');
            if(!id)exit(3);
            id[strcspn(id,"\r\n")]=0;
            for(unsigned k=0;k<found;++k)if(!strcmp(id+1,fields[k])){
                if(!compare || !cast || cast+2!=depth || reads>=10)exit(3);
                s->use[reads++]=k;
            }
        }
        cast=strstr(op,"ImplicitCastExpr ") && strstr(op,"<LValueToRValue>") ? depth : 0;
        if(strstr(op,"StringLiteral ")){
            for(unsigned k=0;k<5;k++){
                char pat[96];
                snprintf(pat,sizeof pat,"'char[%zu]' lvalue \"%s\"\n",s->length[k]+1,s->spelling[k]);
                if(strstr(op,pat))literals|=1u<<k;
            }
        }
    }
    if(ferror(f)||fclose(f)||found!=3||reads!=10||literals!=31)exit(3);
}
static void builtins25(Subject25 *s,const char *unit){
    const char *p=locate(unit,"static ScMacro *sc_pp_find_macro(",1);
    EXPECT(static ScMacro *sc_pp_find_macro(ScPpState *pp,ScSymId name){
        for(size_t i=0;i<pp->macro_count;++i){if(pp->macros[i].name==name){
            return &pp->macros[i];}}return nullptr;}
        static void sc_pp_define(ScPpState *pp,ScMacro macro){
        if(macro.body_len>0){
            ScToken *copy=((ScToken *)sc_arena_calloc_aligned((pp->arena),(macro.body_len),
                    sizeof(ScToken),alignof(ScToken)));
            memcpy(copy,macro.body,macro.body_len*sizeof(*copy));macro.body=copy;
        }else{macro.body=nullptr;}
        ScMacro *existing=sc_pp_find_macro(pp,macro.name);
        if(existing!=nullptr){*existing=macro;return;}
        if(pp->macro_count>=pp->macro_cap){
            size_t new_cap=pp->macro_cap==0 ?);
    s->macro_cap=integer25(&p);
    EXPECT(:pp->macro_cap*2;ScMacro *nm=realloc(pp->macros,new_cap*sizeof(ScMacro));
        if(nm==nullptr){abort();}pp->macros=nm;pp->macro_cap=new_cap;}
        pp->macros[pp->macro_count++]=macro;});
    p=locate(unit,"static void sc_pp_define_int(",1);
    EXPECT(static void sc_pp_define_int(ScPpState *pp,const char *name,uint64_t val){
        ScToken tok={.kind=SC_TOK_INT_LIT,.span=sc_span_make(SC_FILE_NONE,0,0),.int_val=val,};
        sc_pp_define(pp,(ScMacro){.name=sc_intern(pp->intern,name),.body=&tok,.body_len=1});});
    p=locate(unit,"ScPpState pp = {",1);
    EXPECT(ScPpState pp={.arena=arena,.srcmgr=srcmgr,.intern=intern,.diag=diag,.opts=opts,);
    const char *const field[]={".defined",".va_args",".va_opt"};
    for(unsigned k=0;k<3;k++){
        match(&p,field[k]);
        match(&p,"=sc_intern(intern,");
        literal25(s,k,&p);
        match(&p,"),");
    }
    EXPECT(};);
    match(&p,"sc_pp_define_int(&pp,");
    literal25(s,3,&p);
    match(&p,",1);sc_pp_define_int(&pp,");
    literal25(s,4,&p);
    match(&p,",202311);");
    EXPECT(bool ok=sc_pp_process_file(&pp,root_file,out_tokens);free(pp.macros);
        if(ok){ScToken eof={.kind=SC_TOK_EOF,.span=sc_span_make(root_file,0,0),};
            sc_tokvec_push(out_tokens,eof);}return ok;});
    p=locate(unit,"static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out) {",1);
    EXPECT(static bool sc_pp_process_file(ScPpState *pp,ScFileId file_id,ScTokenVec *out){
        if(pp->include_depth>=SC_PP_MAX_INCLUDE_DEPTH){
            sc_diag_error(pp->diag,"SC0020",sc_span_make(file_id,0,1),"#include nesting depth exceeded");
            return false;}
        ScTokenVec raw={};sc_tokvec_init(&raw);
        if(!sc_lex_file(pp->srcmgr,pp->intern,pp->diag,file_id,&raw)){
            sc_tokvec_destroy(&raw);return false;});
}
static void lifetime25(void){
    const char *unit=subject22("build/gd20/common/arena.i");
    locate(unit,"static constexpr size_t SC_ARENA_MIN_CHUNK = 4096;",1);
    const char *p=locate(unit,"void sc_arena_destroy(ScArena *arena) {",1);
    EXPECT(void sc_arena_destroy(ScArena *arena){
        ScArenaChunk *cur=arena->head;
        while(cur!=nullptr){ScArenaChunk *next=cur->next;free(cur->data);free(cur);cur=next;}
        arena->head=nullptr;arena->total_allocated=0;});
    p=locate(unit,"static size_t sc_align_up(",1);
    EXPECT(static size_t sc_align_up(size_t value,size_t align){
        if(align<=1){return value;}size_t rem=value%align;if(rem==0){return value;}
        size_t add=align-rem;size_t out=0;
        if(__builtin_add_overflow((value),(add),(&out))){sc_arena_oom();}return out;});
    p=locate(unit,"void *sc_arena_calloc_aligned(ScArena *arena, size_t count, size_t size, size_t align) {",1);
    EXPECT(void *sc_arena_calloc_aligned(ScArena *arena,size_t count,size_t size,size_t align){
        size_t total=0;if(__builtin_mul_overflow((count),(size),(&total))){sc_arena_oom();}
        void *ptr=sc_arena_alloc_aligned(arena,total,align);
        if(total>0){memset(ptr,0,total);}return ptr;});
    p=locate(subject22("build/gd20/front/lex.i"),"void sc_tokvec_destroy(ScTokenVec *v) {",1);
    EXPECT(void sc_tokvec_destroy(ScTokenVec *v){free(v->data);v->data=nullptr;v->len=0;v->cap=0;});
    p=locate(subject22("build/gd20/tools/bindgen.i"),"ScTranslationUnit tu = {};",1);
    EXPECT(ScTranslationUnit tu={};if(!sc_parse(&arena,&intern,&diag,&tokens,&tu)){goto done;}
        fprintf(out,"/* Draft Safe C23 FFI contracts generated by `safec23 bindgen` from %s */\n",header_path);
        fputs("/* Review every _Nullable, _Owned, and bounds contract before removing __unsafe. */\n\n",out);
        for(size_t i=0;i<tu.decl_count;++i){
        const ScDecl *d=tu.decls[i];if(d->kind!=SC_DECL_FUNC)continue;
        fputs("[[sc::ffi_contract(\"draft_review_required\")]]\n",out);
        fputs("__unsafe extern ",out);
        sc_bindgen_emit_type(&intern,d->func.ret_type,out);
        fprintf(out," %s(",sc_intern_str(&intern,d->name));
        if(d->func.param_count==0&&!d->func.is_variadic){fputs("void",out);}else{
            for(size_t p=0;p<d->func.param_count;++p){
                if(p>0)fputs(", ",out);
                sc_bindgen_emit_type(&intern,d->func.params[p].type,out);
                if(d->func.params[p].name!=SC_SYM_NONE){
                    fprintf(out," %s",sc_intern_str(&intern,d->func.params[p].name));}}
            if(d->func.is_variadic){if(d->func.param_count>0)fputs(", ",out);fputs("...",out);}}
        fputs(");\n\n",out);}ok=true;
        done:sc_tokvec_destroy(&tokens);sc_srcmgr_destroy(&srcmgr);
        sc_intern_destroy(&intern);sc_arena_destroy(&arena);return ok;});
}
#include "gd25_walk.h"
void decode25(Subject25 *s){
    if(origin23())exit(2);
    const char *unit=subject22("build/gd20/tools/bindgen.i");
    const char *p=locate(unit,"ScArena arena = {};",1);
    match(&p,"ScArena arena={};sc_arena_init(&arena,");
    unsigned left=integer25(&p);
    match(&p,"*");
    unsigned right=integer25(&p);
    if(!right || left>INT32_MAX/right)exit(3);
    s->arena=left*right;
    match(&p,");ScInterner intern={};sc_intern_init(&intern,&arena,");
    s->request=integer25(&p);
    match(&p,");");
    unit=subject22("build/gd20/common/span.i");
    p=locate(unit,"if (lines == (",1);
    match(&p,"if(lines==(");
    s->guard=integer25(&p);
    match(&p,"U))sc_span_oom();lines++;");
    unit=subject22("build/gd20/common/diag.i");
    locate(unit,"sc_diag_emit(diag, SC_DIAG_ERROR, code, span, message, nullptr, 0, nullptr, nullptr);",1);
    locate(unit,"if (primary_span.file_id != SC_FILE_NONE)",1);
    locate(unit,"if (diag->offer_edit != nullptr && span.file_id != SC_FILE_NONE && span.macro_origin == 0)",1);
    if(strstr(unit,"\"SC0005\""))exit(3);
    builtins25(s,subject22("build/gd20/front/pp.i"));
    consumers25(s);
    lifetime25();
    walk25();
}
