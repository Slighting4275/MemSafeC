/* Re-establish the GD25 supplemental variadic family with the actual GD26 inputs. */
#include <ctype.h>
#define CHECK25(e) do { if(!(e)){fprintf(stderr,"consumer premise %d\n",__LINE__);return false;} }while(0)
static const char *const spell[]={"defined","__VA_ARGS__","__VA_OPT__","__SAFEC23__","__STDC_VERSION__","define","X"};
bool cuts25(void);
/* Cursor rules use free i,F. The skip relation includes all whitespace,
   line splices, closed comments and the prefix before SC0101. For a
   k-byte operation, i+k-1<F entails i+k<=F and positive progress.
   The body of a comment either returns, consumes 1 or consumes 2. */
static bool cursors25(unsigned bias){
    if(SIZE_MAX-LONG_MAX<3)return false;
    for(int k=1;k<=3;k++){
        Form guard=F(-k,-1,1);
        if(!consequence(F(-k-(int)bias,-1,1),(Form[]){guard},(unsigned[]){1},1))return false;
        if(!consequence(F(0,-1,1),(Form[]){guard,F(k)},(unsigned[]){1,1},2))return false;
    }
    return lex25(0);
}
/* Exact scalar state between source tokens. The byte arrays for the
   first five symbols are imported by ID. No entry address is retained. */
typedef struct {
    unsigned c,slots[512],id[7],used;
    unsigned char copy[256];
    unsigned off[8],len[8];
} Table;
static bool query25(const Proof25 *p,Table *t,const char *q,size_t n,unsigned key){
    CHECK25(key<7&&n==strlen(spell[key])&&!memcmp(q,spell[key],n));
    CHECK25(t->c<=7 && 10*(t->c+1)<512*7 && t->c+1<256);
    CHECK25(splice24(p->parent.arms,&p->parent.lemma->after));
    uint64_t h=fold25((const unsigned char*)q,n);
    unsigned x=h&511;
    for(unsigned j=0;j<=t->c;j++,x=(x+1)&511){
        unsigned id=t->slots[x],bits=0;
        CHECK25(id<=t->c);
        if(id){
            const unsigned char *r=t->copy+t->off[id];
            bits=1;
            if(fold25(r,t->len[id])==h){
                bits|=2;
                if(t->len[id]==n){bits|=4;if(!memcmp(r,q,n))bits|=16;}
            }
        }
        unsigned res=p->join.outcomes[bits][1];
        if(res==2){CHECK25(id);continue;}
        CHECK25(res==!!id && continuation24(p->parent.arms,p->parent.lemma,p->join.continuation[0][!id],!id,res));
        if(id)return id==t->id[key];
        CHECK25(!t->id[key]&&t->c<7&&t->used+n+1<=sizeof t->copy);
        id=++t->c;
        t->off[id]=t->used;
        memcpy(t->copy+t->used,q,n);
        t->used+=n;
        t->copy[t->used++]=0;
        t->len[id]=(unsigned)n;
        t->slots[x]=id;
        t->id[key]=id;
        return true;
    }
    return false;
}
typedef struct {ScTokKind k;unsigned id;bool bol,space;} Tok;
static const char pattern[]="#define X(...) __VA_OPT__(__VA_ARGS__)\n";
static bool line25(const Proof25 *p,Table *t,Tok out[10],bool initial){
    size_t i=0,n=sizeof pattern-1;
    unsigned w=0,top=0;
    bool bol=true,space=!initial;
    unsigned keys[]={5,6,2,1};
    while(i<n){
        unsigned char c=pattern[i++];
        if(c==' '||c=='\n'){space=true;if(c=='\n')bol=true;continue;}
        CHECK25(top<10);
        Tok v={.bol=bol,.space=space};
        if(isalpha(c)||c=='_'){
            size_t a=i-1;
            while(i<n&&(isalnum((unsigned char)pattern[i])||pattern[i]=='_'))i++;
            CHECK25(w<4&&query25(p,t,pattern+a,i-a,keys[w]));
            v.k=SC_TOK_IDENT;v.id=t->id[keys[w++]];
        }else if(c=='#'&&i<n&&pattern[i]!='#')v.k=SC_TOK_HASH;
        else if(c=='(')v.k=SC_TOK_LPAREN;
        else if(c==')')v.k=SC_TOK_RPAREN;
        else{
            CHECK25(c=='.'&&i+1<n&&pattern[i]=='.'&&pattern[i+1]=='.');
            i+=2;v.k=SC_TOK_ELLIPSIS;
        }
        out[top++]=v;bol=space=false;
    }
    return i==n&&bol&&space&&top==10&&w==4;
}
/* The raw producer runs to completion before the directive loop.
   Ranges use arbitrary line index j < N, never a sample N. */
static bool ranges25(void){
    uint64_t m=UINT32_MAX-1u, tokens=10*m+1;
    CHECK25(m<=LONG_MAX/(sizeof pattern-1));
    for(uint64_t cap=128;;cap*=2){
        CHECK25(cap<=SIZE_MAX/sizeof(ScToken));
        if(cap>=tokens)break;
        CHECK25(cap<=SIZE_MAX/2);
    }
    for(unsigned j=0;j<10;j++){
        /* 10*N-10*i-j-1 >= 0, from i < N. */
        CHECK25(consequence(F(-1-(int)j,-10,10),(Form[]){F(-1,-1,1),F(9-j)},(unsigned[]){10,1},2));
    }
    /* Each aligned use consumes prefix plus at most alignment-1 bytes.
       New chunks are linked, no reset. Both allocation failures stop.
       raw realloc returns fresh storage transporting all live elements
       or aborts. The directive never retains a raw pointer beyond copy. */
    uint64_t step=7*sizeof(ScSymId)+4*sizeof(ScToken)+alignof(ScSymId)+alignof(ScToken);
    CHECK25(step<65536&&m<=(SIZE_MAX-256)/step&&reservation24());
    return true;
}
static bool consume25(const State25 *t,const Table *map,const Tok *r,unsigned changed){
    if(r[0].k!=SC_TOK_HASH||!r[0].bol||r[1].k!=SC_TOK_IDENT||r[1].id!=map->id[5])return false;
    for(unsigned i=1;i<10;i++)if(r[i].bol||r[i].k==SC_TOK_EOF)return false;
    const Tok *line=r+2;
    unsigned count=8;
    if(line[0].k!=SC_TOK_IDENT||line[0].id==t->fields[0]||line[0].id!=map->id[6])return false;
    unsigned pos=1,read=1;
    if(line[pos].k!=SC_TOK_LPAREN||line[pos].space)return false;
    ++pos;
    bool variadic=line[pos].k==SC_TOK_ELLIPSIS;
    if(!variadic||line[++pos].k!=SC_TOK_RPAREN)return false;
    ++pos;
    if(count-pos!=4||line[pos].k==SC_TOK_HASH2||line[count-1].k==SC_TOK_HASH2)return false;
    for(;pos<count;pos++){
        if(line[pos].k==SC_TOK_IDENT){
            unsigned x=line[pos].id;
            read|=2;
            bool first=x==t->fields[1+changed],second=false;
            if(!first){read|=4;second=x==t->fields[2-changed];}
            if(first!=(pos==6)||second!=(pos==4)||((first||second)&&!variadic))return false;
        }else if(line[pos].k!=(pos==5?SC_TOK_LPAREN:SC_TOK_RPAREN))return false;
    }
    /* First define appends one macro, later definitions replace it.
       Copy the four tokens before publishing. */
    unsigned name[3]={t->fields[3],t->fields[4],0};
    unsigned live=2;
    for(unsigned phase=0;phase<2;phase++){
        unsigned at=0;
        while(at<live&&name[at]!=line[0].id)at++;
        if(at!=2||live>=32)return false;
        if(at==live)live++;
        name[at]=line[0].id;
        if(live!=3||name[0]!=4||name[1]!=5||name[2]!=7)return false;
    }
    return read==7;
}
static bool apply25(const Proof25 *p,const Lifetime25 *b,unsigned i,State25 t){
    const Suffix25 *s=b->order+i;
    CHECK25(boundary25(&t,&s->entry));
    for(unsigned k=3;k<5;k++)CHECK25(builtin25(p,&t,s->builtin+k-3,k));
    Table a={.c=t.count,.used=t.cursor};
    CHECK25(a.used==168&&t.count==5&&t.bc==512&&t.ec==256&&t.capacity==65536);
    memcpy(a.slots,t.occupied,sizeof a.slots);
    memcpy(a.copy,t.data,a.used);
    for(unsigned k=0;k<5;k++){
        unsigned id=a.id[k]=t.fields[k];
        CHECK25(id&&id<=5&&!strcmp(spell[k],p->source.spelling[k]));
        a.off[id]=t.entries[id].begin;a.len[id]=(unsigned)t.entries[id].n;
        CHECK25(t.entries[id].hash==fold25(a.copy+a.off[id],a.len[id]));
    }
    Tok initial[10],next[10];
    CHECK25(line25(p,&a,initial,true)&&a.c==7&&a.used==177);
    Table fixed=a;
    CHECK25(line25(p,&fixed,next,false)&&!memcmp(&fixed,&a,sizeof a));
    CHECK25(consume25(&t,&a,initial,0)&&consume25(&t,&a,next,0)&&!consume25(&t,&a,next,1));
    for(unsigned k=0;k<3;k++){
        unsigned id=a.id[k];
        CHECK25(id==t.fields[k]&&!strcmp((char*)a.copy+a.off[id],spell[k]));
    }
    /* Quotient at empty output: raw is retired, macro table contains
       only arena references, no parsing reads of these symbols.
       Raw and macro frees commute with expiration of the local pp.
       Teardown of any further chunks is by final25's list rule. */
    CHECK25(final25(b)&&whitespace25(p,t,b));
    printf("consumer25\t%u\tdefined=%u\targs=%u\topt=%u\tdefine=6\tX=7\treads=106,150,150\tmacro=3\n",
        i,t.fields[0],t.fields[1],t.fields[2]);
    return true;
}
static int consumer26(const Proof25 *prior){
    Proof25 p=*prior;
    if(!cuts25()||!cursors25(0)||cursors25(1)||!ranges25())return 1;
    Prefix25 a;Lifetime25 b;State25 states[6];
    binary24("build/tests/gd25_prefix.cert",&a,sizeof a);
    binary24("build/tests/gd25_lifetime.cert",&b,sizeof b);
    sc_sha256((U25*)&a,sizeof a,p.left);
    if(!orders25(&p,&a,states,false)||!lifetime_proof25(&p,states,&b,false))return 1;
    for(unsigned i=0;i<6;i++)if(!apply25(&p,&b,i,states[i]))return 1;
    puts("family25\tsource=pattern^N\t1<=N<UINT32_MAX\tconsumer-substitution-only\tB-open");
    return ferror(stdout)?4:0;
}
