#include "gd31/source.c"
bool placement_source(void){
    if(!source31())return false;
    const char *s=read_unit25("build/gd20/common/intern.i");
    const char *p=locate(s,"static void sc_intern_rehash(",1);
    EXPECT(static void sc_intern_rehash(ScInterner *intern,uint32_t new_bucket_cap){
        ScSymId *new_buckets=calloc(new_bucket_cap,sizeof(ScSymId));
        if(new_buckets==nullptr){sc_intern_oom();}
        uint32_t mask=new_bucket_cap-1;
        for(uint32_t id=1;id<=intern->count;++id){
            uint32_t slot=(uint32_t)intern->entries[id].hash&mask;
            while(new_buckets[slot]!=SC_SYM_NONE){slot=(slot+1)&mask;}
            new_buckets[slot]=id;}
        free(intern->buckets);
        intern->buckets=new_buckets;intern->bucket_cap=new_bucket_cap;});
    p=locate(s,"ScSymId sc_intern_n(ScInterner *intern, const char *s, size_t len) {",1);
    EXPECT(ScSymId sc_intern_n(ScInterner *intern,const char *s,size_t len){
        uint64_t h=sc_fnv1a(s,len);
        if((uint64_t)(intern->count+1)*10>=(uint64_t)intern->bucket_cap*7){
            if(intern->bucket_cap>(4294967295U)/2)sc_intern_oom();
            sc_intern_rehash(intern,intern->bucket_cap*2);}
        uint32_t mask=intern->bucket_cap-1;
        uint32_t slot=(uint32_t)h&mask;
        while(intern->buckets[slot]!=SC_SYM_NONE){
            ScSymId existing=intern->buckets[slot];
            const ScInternEntry *e=&intern->entries[existing];
            if(e->hash==h&&e->len==len&&(len==0||memcmp(e->str,s,len)==0)){return existing;}
            slot=(slot+1)&mask;}
        if(intern->count+1>=intern->entry_cap){
            uint32_t new_cap=intern->entry_cap*2;
            ScInternEntry *new_entries=realloc(intern->entries,new_cap*sizeof(ScInternEntry));
            if(new_entries==nullptr){sc_intern_oom();}
            intern->entries=new_entries;intern->entry_cap=new_cap;}
        ScSymId id=++intern->count;
        char *copy=sc_arena_strndup(intern->arena,s,len);
        intern->entries[id]=(ScInternEntry){.str=copy,.len=len,.hash=h,};
        intern->buckets[slot]=id;return id;});
    return true;
}
/* Enumerate the boundary calls independently of the row dependency graph.
   Count declarations too. All other calls are internal to the recursion. */
static bool occurrences32(const char *unit,const char *word,size_t count){
    for(const char *p=unit;(p=strstr(p,word));p+=strlen(word)){
        if(!count)return false;
        --count;
    }
    return !count;
}
bool boundary32(void){
    if(!placement_source())return false;
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"typedef struct ScSpan {",1);
    EXPECT(typedef struct ScSpan{ScFileId file_id;uint32_t offset;uint32_t len;
           uint32_t macro_origin;}ScSpan;);
    p=locate(s,"typedef struct ScToken {",1);
    EXPECT(typedef struct ScToken{
        ScTokKind kind;ScSpan span;ScSymId sym;union{uint64_t int_val;double float_val;};
        uint32_t spelling_offset_hi;uint32_t spelling_len_hi;bool float_is_f32;
        bool int_is_unsigned;uint8_t int_long_count;bool int_is_decimal;
        bool at_bol;bool has_leading_space;}ScToken;);
    p=locate(s,"static const ScPpToken *sc_pp_arg_tokens(",1);
    EXPECT(static const ScPpToken *sc_pp_arg_tokens(const ScPpTokens *raw,ScMacroArg arg){
        return arg.count!=0?raw->data+arg.start:nullptr;});
    p=locate(s,"static bool sc_pp_expand_line(",1);
    EXPECT(static bool sc_pp_expand_line(ScPpState *pp,const ScToken *raw,size_t count,ScPpTokens *out){
        ScPpTokens source={};
        for(size_t i=0;i<count;++i){
            sc_pp_push(&source,(ScPpToken){.token=raw[i],.spelling=raw[i].span});}
        bool ok=sc_pp_expand(pp,source.data,source.len,out);
        free(source.data);return ok;});
    p=locate(s,"bool literal = count != 0",1);
    EXPECT(bool literal=count!=0&&(line[0].kind==SC_TOK_STR_LIT||line[0].kind==SC_TOK_LT);
        bool ok=true;
        if(literal){for(size_t i=0;i<count;++i){
            sc_pp_push(&expanded,(ScPpToken){.token=line[i],.spelling=line[i].span});}
        }else{ok=sc_pp_expand_line(pp,line,count,&expanded);});
    p=locate(s,"if (ok) ok = sc_pp_eval_integer_expr(",1);
    EXPECT(if(ok)ok=sc_pp_eval_integer_expr(pp,span,prepared.data,prepared.len,&value););
    p=locate(s,"if (!sc_pp_eval_integer_expr(",1);
    EXPECT(if(!sc_pp_eval_integer_expr(pp,line[0].span,line+2,end-2,&value))return false;);
    p=locate(s,"static constexpr size_t SC_PP_MAX_EXPANSION_WORK",1);
    EXPECT(static constexpr size_t SC_PP_MAX_EXPANSION_WORK=1000000;);
    return occurrences32(s,"expansion_work",3)&&occurrences32(s,"sc_pp_expand_line(",4)&&occurrences32(s,"sc_pp_expand(",4)&&
        occurrences32(s,"sc_pp_eval_integer_expr(",3)&&occurrences32(s,"sc_pp_substitute(",4)&&
        occurrences32(s,"sc_pp_expand_macro(",2)&&occurrences32(s,"sc_pp_expand_arg(",3)&&
        occurrences32(s,"sc_pp_add_replacement(",4)&&occurrences32(s,"sc_pp_finish_pastes(",3);
}
