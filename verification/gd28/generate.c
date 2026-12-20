/* Untrusted proposals. Observe the byte transducer on the real routine.
   No concrete result is assumed by the induction checker. */
#include "../../src/front/pp.c"
#include "backend/sha256.h"
#include "wire.h"
int main(void){
    Proof27 p;
    FILE *f=fopen("build/tests/gd27_child.cert","rb");
    if(!f||fread(&p,1,sizeof p,f)!=sizeof p||fgetc(f)!=EOF||ferror(f)||fclose(f))return 4;
    Witness28 w={.paste={{1,0},{2,1}},.scan={1,0,1,1,2,3},
        .rank={2,1,4,3},.exits={1,2,3,4,5,6},.classes={1,0,0}};
    sc_sha256((const U25*)&p,sizeof p,w.parent);
    memcpy(w.fields,p.fields,sizeof w.fields);
    for(int i=0;i<5;i++){
        Return27 a=p.path[i];
        w.append[i]=a.resume?1:a.returned?2:a.entered?3:0;
    }
    ScArena arena={};ScInterner in={};ScSourceManager m={};ScDiagEngine d={};
    sc_arena_init(&arena,65536);sc_intern_init(&in,&arena,256);
    sc_srcmgr_init(&m);sc_diag_init(&d,&m,nullptr);d.out=nullptr;
    ScPpState pp={.arena=&arena,.intern=&in,.srcmgr=&m,.diag=&d};
    char data[256];
    for(int k=0;k<256;k++)data[k]=(char)k;
    ScFileId id=sc_srcmgr_add_buffer(&m,"bytes",data,sizeof data);
    for(unsigned k=0;k<256;k++){
        ScPpToken tok={.token.kind=SC_TOK_IDENT,.spelling=sc_span_make(id,k,1)},out={};
        if(!sc_pp_stringize(&pp,(ScToken){},&tok,1,&out))return 1;
        size_t n=sc_intern_len(&in,out.generated_spelling);
        const char *q=sc_intern_str(&in,out.generated_spelling);
        if((n!=3&&n!=4)||q[0]!='"'||q[n-1]!='"'||q[n]||sc_intern_len(&in,out.token.sym)!=1)return 1;
        w.emitted[k][0]=(U25)*sc_intern_str(&in,out.token.sym);
        w.emitted[k][1]=(U25)(n-2);
        w.emitted[k][2]=(U25)q[1];w.emitted[k][3]=(U25)q[n-2];
    }
    for(unsigned b=0;b<16;b++){
        bool space=(b&2)!=0;
        space|=(b&4)!=0;
        if(!(b&8)){w.gap[b][0]=(b&1)&&space;space=false;}
        w.gap[b][1]=space;
    }
    for(unsigned j=0;j<2;j++){
        ScPpToken tok={.token.int_val=j?202311:1};size_t len;
        const char *s=sc_pp_text(&pp,&tok,&len);
        if(len>=sizeof w.decimal[j]||s[len])return 2;
        memcpy(w.decimal[j],s,len+1);
    }
    sc_srcmgr_destroy(&m);sc_intern_destroy(&in);sc_arena_destroy(&arena);
    return fwrite(&w,1,sizeof w,stdout)!=sizeof w||fflush(stdout);
}
