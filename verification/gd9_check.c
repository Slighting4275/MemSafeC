/* Standalone translation validator for a closed source grammar. No compiler headers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

static const char source[]={
#embed "gd9.sc"
,0};
static char expected[8192];
static size_t used,pos;
static unsigned add(unsigned a,unsigned b) {
    if(b>UINT32_MAX-a) exit(3);
    return a+b;
}
static void emit(const char *fmt,...) {
    va_list ap;
    va_start(ap,fmt);
    int n=vsnprintf(expected+used,sizeof expected-used,fmt,ap);
    va_end(ap);
    if(n<0) exit(4);
    if((size_t)n>=sizeof expected-used) exit(3);
    used+=(size_t)n;
}
static void space(void) {
    while(source[pos]&&strchr(" \t\n",source[pos])) pos++;
}
static unsigned take(const char *s) {
    space();
    size_t start=pos,len=strlen(s);
    if(strncmp(source+pos,s,len)) exit(2);
    pos+=len;
    if(start>UINT32_MAX) exit(3);
    return (unsigned)start;
}
typedef struct Type Type;
struct Type {
    unsigned kind,width,count;
    const Type *child[8];
    char name[8][32];
    bool writable;
};
static const Type integer={.kind=1},mut={.kind=4,.width=1,.writable=true},shared={.kind=4,.width=1};
static Type pair,job;
static void record(Type *t) {
    take("{");
    t->kind=2;
    for(;;) {
        space();
        if(source[pos]=='}') break;
        if(t->count==8) exit(3);
        const Type *field=&integer;
        if(source[pos]=='s'&&t==&job) {
            take("struct Pair ");
            field=&pair;
        } else if(source[pos]=='c') {
            take("const int *");
            field=&shared;
        } else {
            take("int ");
            if(source[pos]=='*') { take("*"); field=&mut; }
        }
        size_t n=strspn(source+pos,"abcdefghijklmnopqrstuvwxyz");
        if(!n||n>=sizeof t->name[0]) exit(2);
        memcpy(t->name[t->count],source+pos,n);
        for(unsigned i=0;i<t->count;i++)if(!strcmp(t->name[i],t->name[t->count]))exit(2);
        pos+=n;
        take(";");
        t->width=add(t->width,field->width);
        t->child[t->count++]=field;
    }
    take("};");
}
static const Type *project(const Type *t,const char *name,unsigned *rank) {
    for(unsigned i=0;i<t->count;i++) {
        if(!strcmp(name,t->name[i])) return t->child[i];
        *rank=add(*rank,t->child[i]->width);
    }
    exit(2);
}
static unsigned through(bool write) {
    unsigned rank=0;
    take("*j->data.");
    const Type *base=project(&job,"data",&rank);
    size_t n=strspn(source+pos,"abcdefghijklmnopqrstuvwxyz");
    char name[32]={};
    if(!n||n>=sizeof name) exit(2);
    memcpy(name,source+pos,n);
    pos+=n;
    const Type *leaf=project(base,name,&rank);
    if(leaf->kind!=4||leaf->writable!=write||rank>=job.width) exit(2);
    return rank;
}
static struct {const Type *type; unsigned offset,base; bool temp;} locals[64];
static unsigned count,cursor=1,extra;
static unsigned bind(const Type *t,unsigned offset,bool temp) {
    if(count>=64) exit(3);
    locals[count].type=t;
    locals[count].offset=offset;
    locals[count].base=cursor;
    locals[count].temp=temp;
    cursor=add(cursor,t->width);
    if(t->kind==2) extra=add(extra,t->width);
    return count++;
}
static unsigned tree(const Type *t,unsigned slot) {
    emit("T %u %u %u %u\n",t->kind,slot,t->width,t->count);
    unsigned end=add(slot,t->width);
    for(unsigned i=0;i<t->count;i++)slot=tree(t->child[i],slot);
    if(t->count&&slot!=end)exit(4);
    return end;
}
static void derive(void) {
    take("struct Pair "); record(&pair);
    take("[[sc::drop(commit)]] struct Job "); record(&job);
    unsigned off=0;
    if(project(&job,"enabled",&off)!=&integer||job.count!=2||pair.count!=2||
        job.child[0]!=&integer||pair.child[0]!=&mut||pair.child[1]!=&shared) exit(2);
    take("void commit(struct Job *j) {");
    take("if (j->enabled) {");
    unsigned write=through(true);
    take("=");
    unsigned read=through(false);
    take("; }"); take("}");
    take("int run(");
    bind(&integer,take("int choose, "),false);
    bind(&integer,take("int enabled) {"),false);
    unsigned roots[3];
    const char *names[]={"int x = ","int y = ","int z = "};
    unsigned values[3];
    for(unsigned i=0;i<3;i++) {
        roots[i]=bind(&integer,take(names[i]),false);
        if(source[pos]<'0'||source[pos]>'9')exit(2);
        values[i]=source[pos]-'0';
        bind(&integer,(unsigned)pos++,true);
        take(";");
    }
    unsigned scope=take("{");
    bind(&mut,take("int *dest = "),false);
    bind(&mut,take("&x;"),true);
    take("if (choose) { dest = ");
    bind(&mut,take("&y; }"),true);
    unsigned task=bind(&job,take("struct Job task = "),false);
    bind(&job,take("{enabled, "),true);
    bind(&pair,take("{dest, "),true);
    bind(&shared,take("&z}};"),true);
    take("}");
    take("return ");
    unsigned expr=take("x * ");
    bind(&integer,take("10 + y;"),true);
    bind(&integer,expr,true);
    bind(&integer,expr,true);
    take("}"); take("int main(void) { return run(1,1); }"); space();
    if(source[pos])exit(2);

    emit("GD9 %u %u %u\n",count,cursor,extra);
    unsigned holders[128]={},next=count;
    if(cursor>128) exit(3);
    for(unsigned i=0;i<count;i++) {
        unsigned base=locals[i].base;
        emit("L %u %u %u %u\n",i,locals[i].offset,(unsigned)locals[i].temp,base);
        unsigned end=tree(locals[i].type,base);
        for(unsigned j=base;j<end;j++)holders[j]=locals[i].type->kind==4?i:next++;
    }
    if(next!=add(count,extra))exit(4);
    for(unsigned j=1;j<cursor;j++)emit("H %u %u\n",j,holders[j]);
    for(unsigned i=0;i<3;i++)emit("B %u %u %u\n",i,roots[i],(unsigned)(i!=2));
    /* Entry, two arms, shared continuation. Enumerate both truth partitions
       independently. Conditional demand joins by union across continuations. */
    unsigned origins[2]={},uses[2]={},writes[2]={};
    if(read>=2||write>=2||read==write)exit(2);
    for(unsigned choose=0;choose<2;choose++)for(unsigned enabled=0;enabled<2;enabled++){
        unsigned cell[]={values[0],values[1],values[2]};
        unsigned binding[]={choose,2};
        for(unsigned i=0;i<2;i++)origins[i]|=1u<<binding[i];
        if(enabled) {
            uses[read]=uses[write]=writes[write]=1;
            cell[binding[write]]=cell[binding[read]];
        }
        if(cell[0]*10+cell[1]!=(enabled?(choose?37u:75u):35u))exit(1);
    }
    emit("D 3 %u %u\n",task,scope);
    for(unsigned k=2;k-->0;)if(uses[k])
        emit("U %u 1 0 %u 0 %u 0\n",holders[locals[task].base+k],writes[k],origins[k]);
}
static int compare(const char *data,size_t n) {
    if(n>=4&&!memcmp(data,"GD",2)&&data[2]!='9')return 2;
    if(n>=sizeof expected)return 3;
    return n!=used||memcmp(data,expected,n)!=0;
}
int main(int argc,char **argv) {
    if(argc!=3)return 4;
    derive();
    char data[sizeof expected];
    for(int i=2;i>=1;i--) {
        FILE *f=fopen(argv[i],"rb");
        if(!f)return 4;
        size_t n=fread(data,1,sizeof data,f);
        if(ferror(f)||fclose(f))return 4;
        if(i==2) {
            if(n!=sizeof source-1||memcmp(data,source,n))return 2;
        } else {
            int result=compare(data,n);
            if(result)return result;
        }
    }
    for(size_t i=0;i<used;i++) {
        data[i]^=1;
        if(!compare(data,used))return 1;
        data[i]^=1;
        if(!compare(data,i))return 1;
    }
    if(compare("GD8 ",4)!=2||compare(data,sizeof data)!=3)return 1;
    printf("GD9 %zu bytes, %zu byte mutations and truncations refused, four cleanup paths\n",used,2*used);
}
