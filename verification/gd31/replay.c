/* Independent semantics for the pinned nested example only. Neither
   the production scanner, parser, preprocessor nor their observer is
   linked. Read the fixture again and derive the expected physical
   word at every cut, including the old cells in the discarded gap. */
#include "resource.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"replay rule %d, record %u\n",__LINE__,row);exit(1);}}while(0)
typedef struct {char text[64];unsigned start,n,id,hide;} Token;
static FILE *trace;
static unsigned row,states,scans,joins,folds,pops;
static unsigned bucket[512],count;
static char words[32][64];
static Token raw[64];
static void expect(const char *fmt,...){
    char line[512],actual[512];
    va_list ap;va_start(ap,fmt);
    int n=vsnprintf(line,sizeof line,fmt,ap);
    va_end(ap);
    row++;
    REQUIRE(n>0&&n<=(int)sizeof line-1&&fgets(actual,sizeof actual,trace));
    if(strcmp(line,actual)){
        fprintf(stderr,"record %u wanted %sreceived %s",row,line,actual);exit(1);
    }
}
static unsigned intern(const char *s){
    for(unsigned i=1;i<=count;i++)if(!strcmp(words[i],s))return i;
    REQUIRE(count+1<32&&strlen(s)<64);
    uint64_t hash=UINT64_C(14695981039346656037);
    for(const char *p=s;*p;p++)hash=(hash^(unsigned char)*p)*UINT64_C(1099511628211);
    unsigned j=hash%512;
    while(bucket[j])j=(j+1)%512;
    bucket[j]=++count;
    strcpy(words[count],s);
    return count;
}
static void state(char op,unsigned used,unsigned cursor,Token *v,unsigned n,unsigned cap){
    REQUIRE(n<=cap&&used<=cursor&&cursor<=n);
    expect("state %c %u %u %u %u %u\n",op,used,cursor,n,cap,count);
    for(unsigned j=0;j<512;j++)if(bucket[j]){
        unsigned id=bucket[j];const char *s=words[id];
        expect("slot %u %u %zu %s\n",j,id,strlen(s),s);
    }
    for(unsigned j=0;j<n;j++){
        Token t=v[j];
        REQUIRE(!t.id||(t.id<=count&&!strcmp(t.text,words[t.id])));
        expect("cell %d %u %u 1 %u %u %s\n",!strcmp(t.text,"##"),t.id,t.hide,t.start,t.n,t.text);
    }
    states++;
}
/* The input is fixed. Limitations of this separate lexer concern only
   this finite regression. All other byte strings fail this binding. */
static unsigned lex(void){
    FILE *f=fopen("verification/gd31/example.h","rb");REQUIRE(f);
    char buf[256]={};size_t n=fread(buf,1,sizeof buf,f);
    REQUIRE(n<sizeof buf&&feof(f)&&!ferror(f)&&!fclose(f)&&n==strlen(buf));
    REQUIRE(!strcmp(buf,"#define J(...) __VA_OPT__(wi ## d) ## ge ## t\nint J(x)(void);\nint J()(void);\n"));
    unsigned k=0,i=0;
    while(i<n){
        if(isspace((unsigned char)buf[i])){i++;continue;}
        unsigned start=i;
        bool word=isalpha((unsigned char)buf[i])||buf[i]=='_';
        if(word)while(isalnum((unsigned char)buf[i])||buf[i]=='_')i++;
        else if(!strncmp(buf+i,"...",3))i+=3;
        else if(!strncmp(buf+i,"##",2))i+=2;
        else i++;
        REQUIRE(k<64&&i-start<64);
        raw[k]=(Token){.start=start,.n=i-start};
        memcpy(raw[k].text,buf+start,i-start);
        if(word)intern(raw[k].text);
        k++;
    }
    return k;
}
static Token reduce(Token *v,unsigned n,size_t owner){
    Object31 storage={owner,owner,16*88,0,88,8,Token31};
    for(unsigned j=0;j<n;j++){
        View31 next={{owner,owner,j*88,88},{j+1,2}};
        REQUIRE(access31(storage,next,false)==Uninit31&&!access31(storage,next,true));
        storage.initialized+=88;
        state('A',0,0,v,j+1,16);
    }
    state('F',0,0,v,n,16);folds++;
    /* Grammar is operand (## operand)* on this subject. Independent
       left reduction, without reading the instrumented result. */
    REQUIRE(n%2==1);
    state('I',0,0,v,n,16);
    Token acc=v[0];
    for(unsigned j=1;j<n;j+=2){
        REQUIRE(!strcmp(v[j].text,"##")&&strcmp(v[j+1].text,"##"));
        state('I',1,j,v,n,16);
        Ref31 left={owner,owner,0,88},right={owner,owner,(j+1)*88,88};
        View31 read[]={{left,{1,1}},{left,{1,1}},{right,{2,2}}};
        REQUIRE(!combine31(storage,read,3));
        state('P',1,j,v,n,16);
        Token r=v[j+1];joins++;
        if(!strcmp(acc.text,"_"))acc=r;
        else if(strcmp(r.text,"_")){
            unsigned prior=count;
            REQUIRE(strlen(acc.text)+strlen(r.text)<64);
            strcat(acc.text,r.text);
            acc.start=v[j].start;acc.n=v[j].n;
            acc.hide&=r.hide;
            acc.id=intern(acc.text);
            expect("scan\t%u\t%u\t512\t1\t%zu\n",prior,count,strlen(acc.text));
            scans++;
        }
        Cell31 full;
        REQUIRE(join31(read[0].cell,read[1].cell,&full)&&
                !access31(storage,(View31){left,full},true));
        v[0]=acc;
    }
    state('E',1,n,v,n,16);
    REQUIRE(!release31(storage,true,(View31){{owner,owner,0,16*88},{0,2}},nullptr,0));
    return acc;
}
static void execute(unsigned order){
    const char *initial[]={"defined","__VA_ARGS__","__VA_OPT__"};
    const char *perm[]={"012","021","102","120","201","210"};
    memset(bucket,0,sizeof bucket);count=0;
    for(unsigned i=0;i<3;i++)intern(initial[perm[order][i]-'0']);
    intern("__SAFEC23__");intern("__STDC_VERSION__");
    unsigned n=lex();
    REQUIRE(count==14&&n<64&&!strcmp(raw[6].text,"__VA_OPT__")&&!strcmp(raw[15].text,"t"));
    unsigned j=16;
    for(unsigned call=0;call<2;call++){
        REQUIRE(!strcmp(raw[j].text,"int")&&!strcmp(raw[j+1].text,"J")&&!strcmp(raw[j+2].text,"("));
        j+=3;
        Token first=raw[6];
        if(strcmp(raw[j].text,")")){
            REQUIRE(!strcmp(raw[j].text,"x"));j++;
            Token inner[]={raw[8],raw[9],raw[10]};
            first=reduce(inner,3,1);
        }else strcpy(first.text,"_");
        REQUIRE(!strcmp(raw[j].text,")"));j++;
        Token body[]={first,raw[12],raw[13],raw[14],raw[15]};
        Token result=reduce(body,5,call+2);
        result.hide|=1u<<intern("J");
        Token stack[64];
        for(unsigned k=0;k<n-j;k++)stack[k]=raw[n-1-k];
        stack[n-j]=result;
        state('R',0,n-j,stack,n-j+1,16);
        state('U',0,0,&result,1,1);pops++;
        REQUIRE(!strcmp(result.text,call?"get":"widget"));
        j+=4;
    }
    REQUIRE(j==n);
}
int main(void){
    trace=fopen("build/gd31/observe.tsv","rb");REQUIRE(trace);
    for(unsigned i=0;i<6;i++){
        expect("order %u\n",i);execute(i);
        expect("emit int32_t widget\n");expect("emit int32_t get\n");expect("done\n");
    }
    expect("native\n");
    /* Recover the installed evaluation permutation from its first
       table, then validate every occupied position in the usual way. */
    fpos_t pos;REQUIRE(!fgetpos(trace,&pos));
    char line[256],perm[4]={};
    REQUIRE(fgets(line,sizeof line,trace));
    for(unsigned j=0;j<14;j++){
        unsigned slot,id,len;char s[64];
        REQUIRE(fgets(line,sizeof line,trace)&&sscanf(line,"slot %3u%2u%2u%63s",&slot,&id,&len,s)==4);
        if(id&&id<=3)perm[id-1]=!strcmp(s,"defined")?'0':!strcmp(s,"__VA_ARGS__")?'1':'2';
    }
    const char *p[]={"012","021","102","120","201","210"};unsigned order=0;
    while(order<6&&strcmp(perm,p[order]))order++;
    REQUIRE(order<6&&!fsetpos(trace,&pos));execute(order);
    expect("draft\n");
    expect("/* Draft Safe C23 FFI contracts generated by `safec23 bindgen` from verification/gd31/example.h */\n");
    expect("/* Review every _Nullable, _Owned, and bounds contract before removing __unsafe. */\n");
    expect("\n");
    for(int i=0;i<2;i++){
        expect("[[sc::ffi_contract(\"draft_review_required\")]]\n");
        expect("__unsafe extern int32_t %s(void);\n",i?"get":"widget");
        expect("\n");
    }
    REQUIRE(fgetc(trace)==EOF&&!ferror(trace)&&!fclose(trace));
    REQUIRE(folds==21&&joins==35&&scans==28&&pops==14);
    printf("finite\torders=6+native\tstates=%u\tfolds=%u\tpastes=%u\tscans=%u\tpops=%u\trecords=%u\n",
           states,folds,joins,scans,pops,row);
    return ferror(stdout);
}
