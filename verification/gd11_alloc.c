#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* Little-endian bit induction. In each column carry and borrow are
 * exactly the quotient and deficit of the low prefix respectively.
 * The 64-bit paths therefore require no enumeration of object sizes. */
static unsigned add(unsigned x,unsigned y,unsigned *c){
    unsigned sum=x+y+*c;
    *c=sum>>1;
    return sum&1;
}
static unsigned sub(unsigned x,unsigned y,unsigned *b){
    unsigned t=y+*b;
    *b=x<t;
    return (x-t)&1;
}
static unsigned step(unsigned state,unsigned word,bool grow){
    unsigned x=word&1,y=(word>>1)&1,z=(word>>2)&1,w=word>>3;
    unsigned a=state&1,b=(state>>1)&1,c=(state>>2)&1,d=(state>>3)&1,
             e=(state>>4)&1,f=(state>>5)&1;
    if(!grow){
        /* x=capacity y=used z=padding w=size */
        unsigned rem=sub(x,y,&a);
        unsigned free_space=sub(rem,z,&b);
        sub(free_space,w,&c);
        unsigned offset=add(y,z,&d);
        unsigned end=add(offset,w,&e);
        sub(x,end,&f);
    }else{
        /* x=cap y=slack z=offset w=size */
        sub(x,w,&a);
        sub(y,z,&b);
        sub(1-x,y,&c);
        unsigned capacity=add(x,y,&d);
        unsigned end=add(z,w,&e);
        sub(capacity,end,&f);
    }
    return a+2*b+4*c+8*d+16*e+32*f;
}
static bool induction(bool grow,unsigned guards,unsigned *total){
    bool reachable[64]={true};
    bool change;
    do{
        change=false;
        for(unsigned i=0;i<64;i++)if(reachable[i]){
            if(!(i&guards)&&(i&56))return false;
            for(unsigned w=0;w<16;w++){
                unsigned j=step(i,w,grow);
                if(!reachable[j]){reachable[j]=true;change=true;}
            }
        }
    }while(change);
    for(unsigned i=0;i<64;i++)*total+=reachable[i];
    return true;
}
typedef enum {Clear,Commit,Return,Bad} Op;
typedef struct {Op fast[3],slow[3];bool guard,header,backing,release,terminal;} Code;
static bool take(const char **s,const char *text){
    if(strncmp(*s,text,strlen(text)))return false;
    *s+=strlen(text);return true;
}
static bool take_u64_max(const char **s){
    const char *p=*s;
    bool paren=*p=='(';
    if(paren)p++;
    char *end=nullptr;
    unsigned long long v=strtoull(p,&end,0);
    if(end==p||v!=UINT64_MAX)return false;
    while(*end=='u'||*end=='U'||*end=='l'||*end=='L')end++;
    if(paren){if(*end!=')')return false;end++;}
    *s=end;
    return true;
}
static bool take_guard(const char **s){
    const char *save=*s;
    if(take(s,"    if (slack > ")&&take_u64_max(s)&&take(s," - cap) abort();\n"))return true;
    *s=save;
    return false;
}
static bool tail(const char **s,Op *ops,bool fresh){
    const char *indent=fresh?"    ":"            ";
    for(unsigned i=0;i<3;i++){
        if(!take(s,indent))return false;
        if(take(s,"memset(p, 0, size);\n"))ops[i]=Clear;
        else if(take(s,fresh?"a->head = c;\n":"head->used = off + size;\n"))ops[i]=Commit;
        else if(take(s,"return p;\n"))ops[i]=Return;
        else return false;
    }
    return true;
}
static bool decode(const char *s,Code *r){
    if(!take(&s,"static inline void *sc_rt_arena_alloc(ScRtArena *a, size_t size, size_t align) {\n"
               "    if (a == nullptr) abort();\n"
               "    if (align == 0) align = alignof(max_align_t);\n"
               "    if (size == 0) size = 1;\n"
               "    if ((align & (align - 1)) != 0) abort();\n"
               "    ScRtArenaChunk *head = a->head;\n"
               "    if (head != nullptr) {\n"
               "        size_t pad = sc_rt_arena_padding(head->data, head->used, align);\n"
               "        size_t remaining = head->cap - head->used;\n"
               "        if (pad <= remaining && size <= remaining - pad) {\n"
               "            size_t off = head->used + pad;\n"
               "            void *p = head->data + off;\n")||!tail(&s,r->fast,false))return false;
    if(!take(&s,"        }\n    }\n"
               "    size_t cap = a->chunk_size >= size ? a->chunk_size : size;\n"
               "    const size_t slack = align > alignof(max_align_t) ? align - 1 : 0;\n"))return false;
    r->guard=take_guard(&s);
    if(!take(&s,"    cap += slack;\n    ScRtArenaChunk *c = malloc(sizeof(ScRtArenaChunk));\n"))return false;
    r->header=take(&s,"    if (c == nullptr) abort();\n");
    if(!take(&s,"    c->data = malloc(cap);\n"))return false;
    r->backing=take(&s,"    if (c->data == nullptr) {\n");
    if(r->backing){
        r->release=take(&s,"        free(c);\n");
        r->terminal=take(&s,"        abort();\n");
        if(!take(&s,"    }\n"))return false;
    }
    return take(&s,"    const size_t off = sc_rt_arena_padding(c->data, 0, align);\n"
                   "    if (off > cap || size > cap - off) {\n"
                   "        free(c->data);\n"
                   "        free(c);\n"
                   "        abort();\n"
                   "    }\n"
                   "    c->next = a->head;\n    c->cap = cap;\n    c->used = off + size;\n"
                   "    void *p = c->data + off;\n")&&tail(&s,r->slow,true)&&take(&s,"}\n");
}
static bool initialized(const Op *ops){
    bool zero=false,published=false;
    for(unsigned i=0;i<3;i++)switch(ops[i]){
        case Clear:zero=true;break;
        case Commit:if(!zero)return false;published=true;break;
        case Return:return published&&i==2;
        default:return false;
    }
    return false;
}
static bool safe(Code r){
    for(unsigned k=0;k<32;k++){
        bool aligned=k&1,space=k&2,overflow=k&4,header=k&8,data=k&16;
        if(!aligned)continue; /* fixed abort in grammar */
        if(space){if(!initialized(r.fast))return false;continue;}
        if(overflow){if(!r.guard)return false;continue;}
        if(!header){if(!r.header)return false;continue;}
        if(!data){if(!r.backing||!r.release||!r.terminal)return false;continue;}
        if(!initialized(r.slow))return false;
    }
    return true;
}
int main(int argc,char **argv){
    static char input[1048576];
    if(argc!=2)return 4;
    FILE *file=fopen(argv[1],"rb");
    if(!file)return 4;
    size_t n=fread(input,1,sizeof input,file);
    if(ferror(file)||fclose(file))return 4;
    if(n>=sizeof input)return 3;
    const char *name="static inline void *sc_rt_arena_alloc(";
    const char *s=strstr(input,name);
    Code rule={};
    if(memchr(input,0,n)||!s||strstr(s+1,name)||!decode(s,&rule)||!safe(rule))return 1;
    for(unsigned g=0;g<2;g++){
        unsigned states=0;
        if(!induction(g,7,&states))return 1;
        printf("growth %u reached %u arithmetic states\n",g,states);
        for(unsigned bit=1;bit<=4;bit*=2)
            if(induction(g,7^bit,&states))return 1;
    }
    unsigned passed=0;
    for(unsigned i=0;i<729;i++)for(unsigned j=0;j<32;j++){
        Code m={.guard=j&1,.header=j&2,.backing=j&4,.release=j&8,.terminal=j&16};
        unsigned k=i;
        for(unsigned r=0;r<3;r++){m.fast[r]=k%3;k/=3;m.slow[r]=k%3;k/=3;}
        passed+=safe(m);
    }
    if(passed!=1)return 1;
    puts("one safe schedule, 23327 unsafe schedules refused, six missing arithmetic guards refused");
    return 0;
}
