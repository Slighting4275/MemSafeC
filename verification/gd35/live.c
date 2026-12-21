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
enum {OwnerLimit=1024, TokenBytes=88, ArgumentBytes=48, DescriptorBytes=24};
static bool claimed[OwnerLimit]; /* Includes expired labels, never physical addresses. */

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
static size_t unique(size_t owner){
    require(owner && owner<OwnerLimit && !claimed[owner]);
    claimed[owner]=true;
    return owner;
}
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

typedef struct {
    size_t id,parent,key,offset,length;
    const char *text;
} Token;
typedef struct {
    size_t owner,len;
    Token cells[7]; /* longest body in the selected fixture */
} Word;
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
static void descriptor(const Graph34 *g,Ref31 r){
    size_t hits=0;
    for(size_t i=0;i<g->n;i++)if(!g->e[i].from && same34(g->e[i].to,r))hits++;
    require(hits==1);
}
typedef struct {size_t owner,tokens;} Prefix;
typedef struct {
    Prefix source,outer_raw,inner_raw;
    const Word *outer_body;
    Activation child;
} Line;

/* The source and raw vectors have no explicit allocation row. Identify
   them by unique unclaimed full-prefix roots, before reading any raw drop.
   The registry roots each once and each open raw scope adds a second root. */
static void bind_prefix(const Graph34 *g,Prefix *p){
    if(p->owner || !p->tokens)return;
    size_t candidate=0;
    for(size_t i=0;i<g->n;i++){
        Edge34 e=g->e[i];
        if(e.from || e.to.start || e.to.bytes!=p->tokens*TokenBytes || claimed[e.to.owner])continue;
        require(!candidate || candidate==e.to.owner);
        candidate=e.to.owner;
    }
    p->owner=unique(candidate);
}

/* Every edge to a persistent object has a known role. The graph can
   report multiple roots of one allocation, never extra disposal rights. */
typedef enum {ServiceLinks,FamilyLinks,NoLinks} Outgoing;
typedef struct {
    size_t bytes,roots,via;
    Outgoing outgoing;
} Demand;
static void need(Demand *d,size_t id,size_t bytes,size_t roots,size_t via,Outgoing outgoing){
    require(id && claimed[id] && !d[id].roots);
    d[id]=(Demand){bytes,roots,via,outgoing};
}
static void vector(Demand *d,size_t id,size_t tokens,size_t roots,size_t via){
    need(d,id,tokens*TokenBytes,roots,via,tokens?ServiceLinks:NoLinks);
}
static void roots(const Graph34 *g,Demand *d,Activation a,size_t pending){
    begin("out");expect(a.id);
    size_t desc=number();
    if(a.family){
        require(desc==a.family && a.slot==0);
        expect(ArgumentBytes);expect(a.slot*ArgumentBytes+16);
        descriptor(g,(Ref31){a.family,1,0,ArgumentBytes});
        need(d,desc,ArgumentBytes,1,0,FamilyLinks);
    }else{
        unique(desc);expect(DescriptorBytes);expect(0);
        descriptor(g,(Ref31){desc,1,0,DescriptorBytes});
        need(d,desc,DescriptorBytes,1,0,NoLinks);
    }
    expect(a.output);expect(a.event);expect(a.len);expect(a.cap);finish();
    if(a.output)vector(d,a.output,a.len,2,a.family);
    begin("in");expect(a.id);
    size_t id=unique(number());
    descriptor(g,(Ref31){id,1,0,DescriptorBytes});
    need(d,id,DescriptorBytes,1,0,NoLinks);
    expect(a.input);expect(1);expect(pending);expect(16);finish();
    vector(d,a.input,pending,2,0);
}
static void lifetime(const Graph34 *g,Demand *d,const Ref31 *refs,size_t count){
    bool reached[OwnerLimit]={true}; /* environment */
    for(size_t i=0;i<count;i++)reached[refs[i].owner]=true;
    for(size_t i=0;i<g->n;i++){
        Edge34 e=g->e[i];
        require(reached[e.from]);
        if(!claimed[e.to.owner]){
            /* Only environment, services and populated token vectors
               can supply payloads. A family has just its typed links. */
            require(d[e.from].outgoing==ServiceLinks);
            continue;
        }
        Demand *p=&d[e.to.owner];
        require(!e.to.start && e.to.bytes==p->bytes);
        if(e.from){
            require(d[e.from].outgoing==FamilyLinks && p->via==e.from);
            p->via=0;
        }else{
            require(p->roots);
            p->roots--;
        }
    }
    for(size_t id=1;id<OwnerLimit;id++){
        require(!d[id].roots && !d[id].via);
        if(reached[id])claimed[id]=true;
    }
}
static void cut(Line *state,size_t site,Activation a,const Activation *parent,
                const Word *body,size_t pending,
                size_t retiring,size_t length){
    begin("cut");expect(site);
    size_t edges=number();
    size_t count=number();
    require(edges>0 && edges<=256 && count>0 && count<=edges);
    if(parent && epoch==1)require(count==65-(site-581));
    if(!parent && a.id==1 && site==584 && pending==1)require(edges==43);
    size_t owner=number();
    require(retiring && owner==retiring);
    size_t stride=site==582?ArgumentBytes:TokenBytes;
    size_t extent=site==582?length*stride:16*stride;
    expect(1);expect(extent);expect(length*stride);expect(stride);finish();
    Graph34 g={};
    for(size_t i=0;i<edges;i++){
        begin("edge");
        size_t from=number();
        require(from<OwnerLimit);
        Ref31 r=reference();
        edge34(&g,from,r);
        finish();
    }
    Ref31 refs[256];
    for(size_t i=0;i<count;i++){
        begin("keep");refs[i]=reference();finish();
        for(size_t k=0;k<i;k++)require(!same34(refs[k],refs[i]));
    }
    Demand d[OwnerLimit]={};
    roots(&g,d,a,pending);
    if(parent)roots(&g,d,*parent,0);
    Object31 o={owner,1,extent,length*stride,stride,8,site==582?Descriptor31:Token31};
    Action31 drop={.op=Drop31,.operand={{owner,1,0,extent},{0,2}},.authority=true};
    Object31 check=o;
    operation="closure";
    require(checked34(&check,drop,&g,refs,count)==Good31 && !check.owner);
    require(effect34(&o,drop,&g)==Good31 && !o.owner);
    operation="lifetime";
    bind_prefix(&g,&state->source);
    vector(d,state->source.owner,state->source.tokens,1,0);
    if(site==581)need(d,state->child.family,(state->child.slot+1)*ArgumentBytes,1,0,NoLinks);
    if(parent){
        bind_prefix(&g,&state->outer_raw);
        vector(d,state->outer_raw.owner,state->outer_raw.tokens,2,a.family);
        vector(d,state->outer_body->owner,state->outer_body->len,2,0);
    }
    if(site<583){
        Prefix *raw=parent?&state->inner_raw:&state->outer_raw;
        bind_prefix(&g,raw);
        vector(d,raw->owner,raw->tokens,2,0);
    }
    if(site<584 && body->owner)vector(d,body->owner,body->len,2,0);
    lifetime(&g,d,refs,count);
    free(g.e);
    cuts++;
}
static void cleanup(Line *state,Activation a,const Activation *parent,Activation child,
                    size_t pending,const Word *body){
    Prefix *raw=parent?&state->inner_raw:&state->outer_raw;
    state->child=child;
    cut(state,581,a,parent,body,pending,child.output,child.len);
    cut(state,582,a,parent,body,pending,child.family,child.slot+1);
    cut(state,583,a,parent,body,pending,raw->owner,raw->tokens);
    if(body->owner)cut(state,584,a,parent,body,pending,body->owner,body->len);
}
static void minimal(void){
    fixture("verification/gd35/min.h","#define D ;\nint x D\n");
    Activation a=enter(1,0);
    Word body={};
    publish(a,&body,546,";",10,0,0);
    Line state={.source.tokens=1};
    cut(&state,584,a,nullptr,&body,body.len,body.owner,body.len);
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
