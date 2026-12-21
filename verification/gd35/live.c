/* Independent replay for the three pinned headers. No observer headers or
   heap addresses are inputs. The proof here is finite. The separate fold
   replay handles arbitrary lengths under its stated premises. */
#include <stdio.h>
#include <string.h>
#include "gd34/retain.h"

static FILE *stream;
static size_t line,epoch,frame_id,occurrence,cuts,resumes,pastes;
static const char *operation="fixture";
static const char *header;
static void require(bool ok){
    if(!ok){
        fprintf(stderr,"GD35 live rejected row %zu (%s)\n",line,operation);
        exit(84);
    }
}
static void literal(const char *s){
    while(*s)require(fgetc(stream)==(unsigned char)*s++);
}
static void begin(const char *name){
    line++;
    operation=name;
    literal(name);
}
static void finish(void){require(fgetc(stream)=='\n');}
static size_t number(void){
    require(fgetc(stream)==' ');
    int c=fgetc(stream);
    require(c>='0' && c<='9');
    size_t n=(size_t)(c-'0');
    while((c=fgetc(stream))>='0' && c<='9'){
        size_t digit=(size_t)(c-'0');
        require(n && n<=(SIZE_MAX-digit)/10);
        n=n*10+digit;
    }
    require(c!=EOF && ungetc(c,stream)!=EOF);
    return n;
}
static void expect(size_t n){require(number()==n);}
static void fixture(const char *path,const char *text){
    operation="fixture";
    FILE *f=fopen(path,"rb");
    require(f!=nullptr);
    header=text;
    while(*text)require(fgetc(f)==(unsigned char)*text++);
    require(fgetc(f)==EOF && !ferror(f) && !fclose(f));
    epoch++;
}

typedef struct {
    size_t id,input,family,slot,output,len,cap,event;
} Activation;
typedef struct {
    size_t id,parent,key,offset,length;
    const char *text;
} Token;
typedef struct {
    size_t owner,len;
    Token cells[7]; /* longest body in the selected fixture */
} Word;
#include "retirement.h"
static Activation enter(size_t count,size_t family_slots){
    Activation a={.id=++frame_id};
    frame_id++; /* GD33 numbers the input and output separately. */
    begin("enter");expect(epoch);expect(a.id);expect(count);
    if(family_slots){
        a.family=unique(number());
        a.slot=family_slots-1;
    }else expect(0);
    expect(a.slot);
    a.input=unique(number());
    finish();
    return a;
}
static void append(Activation *a){
    if(a->len==a->cap){
        a->cap=a->cap?2*a->cap:16;
        a->event++;
    }
    begin("append");expect(a->id);expect(++a->len);expect(a->cap);expect(a->event);
    if(!a->output)a->output=unique(number());
    else expect(a->output);
    finish();
}
static void leave(Activation a,bool ok){
    begin("leave");expect(a.id);expect(ok);finish();
}
static void resume(Activation *a,size_t n){
    require(n>0);
    begin("resume");expect(a->id);expect(n-1);finish();
    resumes++;
    for(size_t i=0;i<n;i++)append(a);
}

/* An actual publication appends. A successful paste replaces the first
   of three cells on these paths. Only the latter can produce a 508 source. */
static Token publish(Activation a,Word *w,size_t site,const char *text,size_t off,
                     size_t key,size_t parent){
    size_t i=0;
    if(site==462)require(w->len==3);
    else i=w->len++;
    require(w->len<=7);
    Token t={++occurrence,parent,key,off,strlen(text),text};
    if(!key){
        size_t n=strlen(header);
        require(off<=n && t.length<=n-off && !memcmp(header+off,text,t.length));
    }
    begin("slot");expect(a.id);
    if(!w->owner)w->owner=unique(number());
    else expect(w->owner);
    /* These words never grow beyond the initial 16 slots. */
    expect(1);expect(16);expect(w->len);expect(i);expect(site);expect(t.id);expect(parent);
    expect(epoch);expect(key!=0);expect(key?key:1);expect(off);expect(t.length);finish();
    begin("text");literal(" ");literal(text);finish();
    w->cells[i]=t;
    if(site==462)w->len=1;
    return t;
}
static void copy_optional(Activation a,Word *out,const Word *src){
    require(src->len==1);
    Token t=src->cells[0];
    begin("source");expect(src->owner);expect(1);expect(src->len);expect(0);
    expect(t.id);expect(epoch);finish();
    publish(a,out,508,t.text,t.offset,t.key,t.id);
}
static View31 cell(size_t owner,size_t start,size_t bytes,size_t share){
    require(share>0 && share<=2);
    return (View31){{owner,1,start,bytes},{0,(unsigned)share}};
}
static Token paste(Activation a,Word *w,bool success,size_t key){
    require(w->len==3 && !strcmp(w->cells[1].text,"##"));
    Token x=w->cells[0],y=w->cells[2];
    Object31 o={w->owner,1,16*TokenBytes,w->len*TokenBytes,TokenBytes,8,Token31};
    begin("store");expect(o.owner);expect(o.event);
    expect(x.id);expect(w->cells[1].id);expect(y.id);expect(x.parent);
    size_t left=number();
    size_t right=number();
    require(left==0 && right==2*o.stride);
    View31 dst=cell(o.owner,left,o.stride,number());
    View31 rhs=cell(o.owner,right,o.stride,number());
    require(!access31(o,dst,false) && !access31(o,rhs,false) && rhs.cell.share==2);
    require(!access31(o,dst,true));
    expect(w->len-1);expect(0);finish(); /* no outstanding interior in this model */
    View31 rest[2];
    for(size_t j=0;j<2;j++){
        begin("residual");
        size_t start=number();
        size_t bytes=number();
        rest[j]=cell(o.owner,start,bytes,number());
        require(start==(j+1)*o.stride && bytes==o.stride && rest[j].cell.share==2);
        finish();
    }
    require(apply31(&o,(Action31){.op=Store31,.operand=dst},rest,2,nullptr,0)==Good31);
    begin("query");expect(left/o.stride);
    expect(epoch);expect(x.offset);expect(x.length);
    expect(epoch);expect(y.offset);expect(y.length);finish();
    begin("result");expect(o.owner);expect(o.event);expect(success);finish();
    pastes++;
    if(!success){
        require(!strcmp(x.text,"+") && !strcmp(y.text,"x"));
        return (Token){};
    }
    const char *result=key==15?"widge":"widget";
    require(x.length+y.length==strlen(result) && !memcmp(result,x.text,x.length)
            && !strcmp(result+x.length,y.text));
    return publish(a,w,462,result,0,key,0);
}

/* All represented allocations in these three headers fit the initial
   capacity. Service and automatic descriptor labels are fresh per cut.
   This is deliberately stronger than unrestricted GD34 reachability. */
static Ref31 reference(void){
    Ref31 r;
    r.owner=number();r.event=number();r.start=number();r.bytes=number();
    require(r.owner && r.owner<OwnerLimit && r.event==1 && r.bytes<=SIZE_MAX-r.start);
    return r;
}
static void roots(const Graph34 *g,Demand *d,Activation a,size_t pending){
    begin("out");expect(a.id);
    Descriptor desc;
    desc.owner=number();
    desc.bytes=number();
    desc.offset=number();
    output_root(g,d,a,desc);
    expect(a.output);expect(a.event);expect(a.len);expect(a.cap);finish();
    begin("in");expect(a.id);
    input_root(g,d,a,number(),pending);
    expect(a.input);expect(1);expect(pending);expect(16);finish();
}

static void cut(Retirement *r){
    begin("cut");expect(r->site);
    size_t edges=number();
    size_t count=number();
    require(edges>0 && edges<=256 && count>0 && count<=edges);
    if(r->parent && epoch==1)require(count==65-(r->site-581));
    if(!r->parent && r->active.id==1 && r->site==584 && r->pending==1)require(edges==43);
    Object31 o=target(*r);
    expect(o.owner);expect(o.event);expect(o.extent);expect(o.initialized);expect(o.stride);finish();
    Graph34 g={};
    for(size_t i=0;i<edges;i++){
        begin("edge");
        size_t from=number();
        require(from<OwnerLimit);
        Ref31 to=reference();
        edge34(&g,from,to);
        finish();
    }
    Ref31 refs[256];
    for(size_t i=0;i<count;i++){
        begin("keep");refs[i]=reference();finish();
        for(size_t k=0;k<i;k++)require(!same34(refs[k],refs[i]));
    }
    Demand d[OwnerLimit]={};
    roots(&g,d,r->active,r->pending);
    if(r->parent)roots(&g,d,*r->parent,0);
    Retained kept={&g,refs,count};
    operation="closure";
    check_release(o,kept);
    operation="lifetime";
    survivors(r,kept,d);
    free(g.e);
    cuts++;
}
static void cleanup(Line *state,Activation a,const Activation *parent,Activation child,
                    size_t pending,const Word *body){
    Retirement r={state,a,child,parent,body,pending,child.family?581:584};
    while(r.site<=584)cut(&r);
}
static void minimal(void){
    fixture("verification/gd35/min.h","#define D ;\nint x D\n");
    Activation a=enter(1,0);
    Word body={};
    publish(a,&body,546,";",10,0,0);
    Line state={.source.tokens=1};
    cleanup(&state,a,nullptr,(Activation){},body.len,&body);
    resume(&a,body.len);
    leave(a,true);
}
static void paired(bool ok){
    const char *definitions="#define J(a,...) __VA_OPT__(a ## __VA_ARGS__) ## t\n#define D(x) int x(int x);\n";
    char source[128];
    int n=snprintf(source,sizeof source,"%s%s",definitions,ok?"D(J(wid,ge))\n":"D(start J(+,x))\n");
    require(n>0 && (size_t)n<sizeof source);
    fixture(ok?"verification/gd32/selected.h":"verification/gd32/partial.h",source);
    Activation outer=enter(ok?9:10,0);
    Word body={},optional={},inner={};
    publish(outer,&body,546,"int",64,0,0);
    Activation child=enter(ok?6:7,1);
    if(!ok)append(&child); /* partial prefix [start] */
    Activation variadic=enter(1,2);
    append(&variadic);
    leave(variadic,true);
    publish(child,&optional,536,ok?"wid":"+",ok?82:88,0,0);
    publish(child,&optional,546,"##",30,0,0);
    publish(child,&optional,536,ok?"ge":"x",ok?86:90,0,0);
    paste(child,&optional,ok,15);
    Token result={};
    if(ok){
        copy_optional(child,&inner,&optional);
        publish(child,&inner,546,"##",46,0,0);
        publish(child,&inner,546,"t",49,0,0);
        result=paste(child,&inner,true,16);
    }
    Line state={.source.tokens=ok?9:10,.outer_raw.tokens=ok?6:7,.inner_raw.tokens=2,.outer_body=&body};
    cleanup(&state,child,&outer,variadic,inner.len,&inner);
    if(ok)resume(&child,inner.len);
    leave(child,ok);
    if(ok){
        publish(outer,&body,536,result.text,0,result.key,0);
        publish(outer,&body,546,"(",69,0,0);
        publish(outer,&body,546,"int",70,0,0);
        publish(outer,&body,536,result.text,0,result.key,0);
        publish(outer,&body,546,")",75,0,0);
        publish(outer,&body,546,";",76,0,0);
    }
    cleanup(&state,outer,nullptr,child,ok?body.len:0,&body);
    if(ok)resume(&outer,body.len);
    leave(outer,ok);
    header=nullptr;
}
int live35(const char *mode,const char *path){
    bool small=!strcmp(mode,"min");
    require(small || !strcmp(mode,"pair"));
    stream=fopen(path,"rb");
    require(stream!=nullptr);
    if(small)minimal();
    else{paired(true);paired(false);}
    begin("end");expect(cuts);expect(resumes);expect(pastes);finish();
    require(fgetc(stream)==EOF && !ferror(stream) && !fclose(stream));
    printf("GD35 live %s: %zu cleanups, %zu occurrences, %zu pastes\n",mode,cuts,occurrence,pastes);
    return ferror(stdout);
}
