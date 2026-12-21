/* Independent, finite recognizer. No compiler, production hooks or proposer
 * linked. The small grammar below applies only to the four exact sources. */
#include "gd31/resource.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *proof;
static unsigned row;
static void reject(const char *rule) {
    if (ferror(proof)) exit(2);
    fprintf(stderr,"reject\t%u\t%s\n",row,rule);
    exit(1);
}

static void expect(const char *rule,const char *fmt,...) {
    char expected[192],actual[192];
    va_list ap;
    va_start(ap,fmt);
    int n=vsnprintf(expected,sizeof expected,fmt,ap);
    va_end(ap);
    row++;
    if (n<=0 || (size_t)n>=sizeof expected || fread(actual,1,n,proof)!=(size_t)n ||
        memcmp(actual,expected,n)) reject(rule);
}

typedef struct {
    Object31 file;
    size_t start;
    unsigned symbol;
} Seed;

/* Decode untrusted decimal coordinates without accepting signs, overflow
 * or noncanonical spellings. High and low words are independently bound. */
static uint32_t coordinate(void) {
    int c=fgetc(proof);
    if (c<'0' || c>'9') reject("coordinate");
    uint32_t x=c-'0';
    while ((c=fgetc(proof))!=' ') {
        if (!x || c<'0' || c>'9' || x>(UINT32_MAX-(unsigned)(c-'0'))/10) reject("coordinate");
        x=x*10+(unsigned)(c-'0');
    }
    return x;
}

static size_t full_word(void) {
    static_assert(sizeof(size_t)==8);
    size_t hi=coordinate();
    return (hi<<32)|coordinate();
}

static void view(Seed s,unsigned site,size_t index,size_t limit) {
    /* The file owns one two-share cell at each initialized byte. The
     * suspended and active reads share one value. Copies borrow this
     * same active view, never a new share for every token descriptor. */
    expect("occurrence","view %u %zu %zu ",site,index,limit);
    Ref31 bytes={};
    bytes.event=coordinate();
    bytes.owner=coordinate();
    bytes.start=full_word();
    bytes.bytes=full_word();
    View31 reads[]={{bytes,{s.symbol,1}},{bytes,{s.symbol,1}}};
    enum Error31 result=access31(s.file,reads[0],false);
    if (result==Stale31) reject("event");
    if (result!=Good31 || bytes.start!=s.start || bytes.bytes!=3) reject("interval");
    Cell31 whole;
    if (combine31(s.file,reads,2)!=Good31 || access31(s.file,reads[1],true)!=NoWrite31 ||
        !join31(reads[0].cell,reads[1].cell,&whole) || whole.share!=2) reject("shares");
    expect("referent","%u 0 0\n",s.symbol);
    uint64_t hash=UINT64_C(14695981039346656037);
    for (const char *p="wid";*p;p++) hash=(hash^(unsigned char)*p)*UINT64_C(1099511628211);
    expect("inverse","inverse 512 %llu 3 wid %u\n",(unsigned long long)hash,s.symbol);
}

/* Count lexical positions and unique identifier spellings independently.
 * Five startup symbols precede lexing in every permitted initializer order. */
static Seed lex(const char *text,unsigned event) {
    size_t n=strlen(text),words=0,total=0,pos=0;
    char names[32][24]={};
    Seed s={.file={1,event,n+1,n+1,1,1,Bytes31}};
    expect("registration","load %u 1 %zu\n%s",event,n,text);
    for (size_t i=0;i<n;) {
        if (isspace((unsigned char)text[i])) { ++i; continue; }
        size_t begin=i++;
        if (isalpha((unsigned char)text[begin])) {
            while (isalpha((unsigned char)text[i])) ++i;
            size_t len=i-begin,j=0;
            if (len>=sizeof names[0]) reject("word");
            while (j<words && (strlen(names[j])!=len || memcmp(names[j],text+begin,len))) ++j;
            if (j==words) {
                if (words==32) reject("word");
                memcpy(names[words++],text+begin,len);
            }
            if (!strcmp(names[j],"wid")) {
                s.start=begin;
                pos=total;
                s.symbol=6+j;
            }
        } else if (text[begin]=='#' && text[i]=='#') ++i;
        total++;
    }
    if (!s.symbol || n<3 || s.start>n-3) reject("lexeme");
    expect("lexical","lex %zu %zu %u\n",pos,total+1,s.symbol);
    return s;
}

static void replay(unsigned event,bool child,bool success) {
    char text[128];
    int n=snprintf(text,sizeof text,"%s#define K(x) x ## %c\n%s\n",
        child?"#define F(x) x\n":"",success?'z':'+',
        child?"F(int K(* wid)(void));":"int K(* wid)(void);");
    if (n<0 || (size_t)n>=sizeof text) reject("source");
    Seed s=lex(text,event);
    /* The ordinary prefix consumes 'int' on the direct route. In the
     * child route it is part of F's argument and goes to the cache. */
    size_t count=child?13:9, source=child?6:3;
    view(s,610,source,count);
    expect("entry","entry %zu\n",count);
    view(s,590,count-1-source,count);
    const char *call=strrchr(text,'K');
    if (child) {
        expect("parent-pop","pop %zu %zu\n",count-1,(size_t)(strrchr(text,'F')-text));
        view(s,425,count-1-source,1);
        size_t arg=source-2, length=count-4; /* exclude F, (, ), ; */
        view(s,445,arg,arg+1);
        expect("loan","lend %zu %zu\n",arg,length);
        view(s,590,length-1-arg,length);
        expect("earlier","pop %zu %zu\n",length-1,(size_t)(strstr(text,"int")-text));
    }
    size_t left=child?7:8;
    expect("macro-pop","pop %zu %zu\n",left,(size_t)(call-text));
    /* Consume '(' and '*', then the watched token. Only '*' precedes
     * it in K's raw slice. Adjacent paste selects the raw arm. */
    view(s,425,left-3,0);
    view(s,445,1,2);
    view(s,534,1,2);
    view(s,536,1,2);
    view(s,313,s.start,3);
    size_t right=(size_t)(strstr(text,"## ")+3-text);
    View31 other={{1,event,right,1},{1,1}};
    if (access31(s.file,other,false)!=Good31 || right>=s.start) reject("operand");
    expect("operand","right %u 1 %zu 1 %c\n",event,right,text[right]);
    expect("copy","copied 4 wid%c\n",text[right]);
    expect("inner-exit","cleanup %d 2\n",success);
    if (child) {
        expect("restore","restore 4 9 %d 1 %d\n",success,success?6:1);
        expect("payload","cache int%s\n",success?" * widz ( void )":"");
        expect("outer-exit","cleanup %d 9\n",success);
    }
    expect("outcome","exit %d\n",success);
}

int main(int argc,char **argv) {
    if (argc!=2 || !(proof=fopen(argv[1],"rb"))) return 2;
    replay(1,false,true);
    replay(2,false,false);
    replay(3,true,true);
    replay(4,true,false);
    if (fgetc(proof)!=EOF) reject("trailing");
    if (ferror(proof) || fclose(proof)) return 2;
    puts("finite\tlexical seed to paste\tdirect and suspended, success and failure");
    puts("open\t03a 03b 03c P03 12b\tgeneral referent preservation");
    return fflush(stdout)!=0;
}
