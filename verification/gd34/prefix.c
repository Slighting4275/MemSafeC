/* Independent supplemental check linked to the uninstrumented source. */
#include "front/pp.c"
#define NEED(q) do { if(!(q)){fprintf(stderr,"prefix check %d\n",__LINE__);exit(1);} }while(0)
static void check(const char *body,const char *call,const char *want,bool ok,unsigned base,bool old){
    ScArena arena={};sc_arena_init(&arena,65536);
    ScInterner in={};sc_intern_init(&in,&arena,256);
    ScSourceManager sm={};sc_srcmgr_init(&sm);
    ScDiagEngine diag={};sc_diag_init(&diag,&sm,nullptr);
    ScPpState p={.arena=&arena,.intern=&in,.srcmgr=&sm,.diag=&diag};
    p.defined=sc_intern(&in,"defined");
    p.va_args=sc_intern(&in,"__VA_ARGS__");
    p.va_opt=sc_intern(&in,"__VA_OPT__");
    ScSymId widget=old?sc_intern(&in,"widget"):0;
    char text[2048];int n=snprintf(text,sizeof text,"%s\n%s\n",body,call);
    NEED(n>0&&(size_t)n<sizeof text);
    ScFileId file=sc_srcmgr_add_buffer(&sm,"<prefix>",text,(size_t)n);
    ScTokenVec t={};sc_tokvec_init(&t);
    NEED(sc_lex_file(&sm,&in,&diag,file,&t)&&t.len>2);
    size_t a=0;
    while(a<t.len&&t.data[a].kind==SC_TOK_HASH){
        size_t b=a+2;
        while(b<t.len&&!t.data[b].at_bol&&t.data[b].kind!=SC_TOK_EOF)b++;
        NEED(sc_pp_parse_define(&p,t.data[a].span,t.data+a+2,b-a-2));
        a=b;
    }
    NEED(a<t.len-1);
    ScSymId d=sc_intern(&in,"D"),jkey=sc_intern(&in,"J");
    ScPpTokens out={};ScSymId prefix=sc_intern(&in,"prefix");
    for(unsigned i=0;i<16;i++)sc_pp_push(&out,(ScPpToken){.token={.kind=SC_TOK_IDENT,.sym=prefix},.generated_spelling=prefix});
    while(in.count<base){
        char s[64];snprintf(s,sizeof s,"padding%u",in.count);
        NEED(sc_intern(&in,s));
    }
    NEED(in.count==base&&in.bucket_cap==512);
    NEED(sc_pp_expand_line(&p,t.data+a,t.len-a-1,&out)==ok);
    sc_tokvec_destroy(&t);
    NEED(out.len>=16);
    for(size_t i=0;i<16;i++)NEED(out.data[i].generated_spelling==prefix&&out.data[i].token.sym==prefix);
    size_t length=0;char sequence[2048]={};
    for(size_t i=16;i<out.len;i++){
        ScPpToken token=out.data[i];size_t size;
        const char *s=sc_pp_text(&p,&token,&size);
        NEED(length+size+2<sizeof sequence);
        if(length)sequence[length++]=' ';
        memcpy(sequence+length,s,size);length+=size;
        if(size==6&&!memcmp(s,"widget",6)){
            NEED(token.generated_spelling&&token.generated_spelling==token.token.sym);
            if(old)NEED(token.generated_spelling==widget);
            NEED(sc_pp_hidden(token.hide,d)&&sc_pp_hidden(token.hide,jkey));
        }
    }
    NEED(!strcmp(sequence,want)&&!strcmp(sc_intern_str(&in,prefix),"prefix"));
    if(strstr(want,"widget"))NEED(in.count==base+2-old&&in.bucket_cap==(base==356&&old?512u:1024u)&&out.cap==32);
    printf("%s\t%u\t%u\t%u\t%d\t%zu\t%s\n",call,base,old,in.bucket_cap,ok,out.len,sequence);
    free(out.data);free(p.macros);sc_srcmgr_destroy(&sm);sc_intern_destroy(&in);sc_arena_destroy(&arena);
}
int main(void){
    const char *defs="#define J(a,...) __VA_OPT__(a ## __VA_ARGS__) ## t\n#define D(x) int x(int x);";
    for(unsigned i=356;i<=358;i++)for(int j=0;j<2;j++)
        check(defs,"D(J(wid,ge))","int widget ( int widget ) ;",true,i,j);
    check(defs,"start J(+,x)","start",false,358,false);
    check(defs,"D(start J(+,x))","",false,358,false);
    check("#define Q(...) __VA_OPT__(x) __VA_OPT__(__VA_ARGS__)","Q()","",true,358,false);
    check("#define Q(...) __VA_OPT__(x) __VA_OPT__(__VA_ARGS__)","Q(y,z)","x y , z",true,358,false);
    check("#define Q(x) #x","Q(a + b)","\"a + b\"",true,358,false);
}
