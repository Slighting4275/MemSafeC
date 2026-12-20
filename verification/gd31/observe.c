#include "subject.inc"
#include "tools/bindgen.c"
#define SAMPLE31 "verification/gd31/example.h"
/* Record every physical slot including the discarded gap. Emit the
   actual inverse, not a table calculated from the token text. */
static void record31(ScPpState *p,char event,const ScPpTokens *v,size_t u,size_t i){
    ScInterner *in=p->intern;
    CHECK(v->len<=v->cap&&v->data&&in->bucket_cap==512);
    printf("state %c %zu %zu %zu %zu %u\n",event,u,i,v->len,v->cap,in->count);
    for(unsigned j=0;j<in->bucket_cap;j++)if(in->buckets[j]){
        ScSymId id=in->buckets[j];
        CHECK(id<=in->count);
        const ScInternEntry *e=&in->entries[id];
        CHECK(strlen(e->str)==e->len);
        printf("slot %u %u %zu %s\n",j,id,e->len,e->str);
    }
    for(size_t j=0;j<v->len;j++){
        ScPpToken t=v->data[j];
        unsigned mask=0;
        for(const ScPpHide *h=t.hide;h;h=h->next){
            CHECK(h->name&&h->name<=in->count&&h->name<32);
            mask|=1u<<h->name;
        }
        bool empty=t.token.kind==SC_TOK_EOF;
        Bytes30 s=empty?(Bytes30){}:spelling30(p,t);
        if(!empty)CHECK(s.n&&s.n==strlen(s.s));
        printf("cell %d %u %u %u %u %u %s\n",t.paste_operator,t.generated_spelling,
            mask,t.spelling.file_id,t.spelling.offset,t.spelling.len,empty?"_":s.s);
        free(s.s);
    }
}
static void ordered31(unsigned order){
    static const unsigned perm[][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
    const char *keys[]={"defined","__VA_ARGS__","__VA_OPT__"};
    ScArena a={};ScInterner in={};ScSourceManager m={};ScDiagEngine d={};ScTokenVec v={};
    sc_arena_init(&a,64*1024);sc_intern_init(&in,&a,256);sc_srcmgr_init(&m);sc_diag_init(&d,&m,stderr);
    ScPpState p={.arena=&a,.srcmgr=&m,.intern=&in,.diag=&d};
    CHECK(sc_srcmgr_load_file(&m,SAMPLE31)==1);
    ScSymId *ids[]={&p.defined,&p.va_args,&p.va_opt};
    for(unsigned i=0;i<3;i++){
        unsigned k=perm[order][i];*ids[k]=sc_intern(&in,keys[k]);
    }
    sc_pp_define_int(&p,"__SAFEC23__",1);sc_pp_define_int(&p,"__STDC_VERSION__",202311);
    printf("order %u\n",order);
    CHECK(sc_pp_process_file(&p,1,&v)&&!d.error_count&&!pending30&&!top30);
    free(p.macros);
    sc_tokvec_push(&v,(ScToken){.kind=SC_TOK_EOF,.span=sc_span_make(1,0,0)});
    ScTranslationUnit tu={};
    CHECK(sc_parse(&a,&in,&d,&v,&tu)&&tu.decl_count==2);
    for(size_t i=0;i<2;i++){
        ScDecl *q=tu.decls[i];
        CHECK(q->kind==SC_DECL_FUNC&&q->func.param_count==0);
        FILE *f=tmpfile();CHECK(f);
        sc_bindgen_emit_type(&in,q->func.ret_type,f);
        char name[64]={};
        CHECK(!fflush(f)&&!fseek(f,0,SEEK_SET)&&fread(name,1,63,f)==7&&feof(f)&&!fclose(f));
        printf("emit %s %s\n",name,sc_intern_str(&in,q->name));
    }
    sc_tokvec_destroy(&v);sc_srcmgr_destroy(&m);sc_intern_destroy(&in);sc_arena_destroy(&a);
    puts("done");
}
int main(void){
    for(unsigned i=0;i<6;i++)ordered31(i);
    puts("native");
    FILE *f=tmpfile();CHECK(f&&sc_run_bindgen(SAMPLE31,f)&&!fflush(f)&&!fseek(f,0,SEEK_SET));
    char s[4096]={};
    CHECK(fread(s,1,sizeof s-1,f)>0&&feof(f)&&!ferror(f)&&!fclose(f));
    printf("draft\n%s",s);
    return ferror(stdout);
}
