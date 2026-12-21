/* Reference reduction uses the two immutable token streams and the
   definitions in selected.h and partial.h. No observer code is linked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define MUST(x) do{if(!(x)){fprintf(stderr,"replay assertion %d, event %zu\n",__LINE__,n);exit(1);}}while(0)
typedef struct {char op;size_t id,event,len,cap,arg,origin,hide,key;char text[32];} Row;
static Row actual[256],expected[256];
static size_t n,rows,frame,origin;
/* Anchor each GD32 observation to the number of GD33 events that
   precede it in the independent reduction of these two headers. */
static struct { size_t at; const char *tag; } prior[256];
static size_t anchors;
static void observe(const char *tag){
    MUST(anchors<sizeof prior/sizeof *prior);
    prior[anchors].at=n;
    prior[anchors++].tag=tag;
}
typedef struct {const char *text;size_t id,hide,key;} Token;
typedef struct {size_t id,epoch,len,cap;} Vec;
typedef struct {Vec output;Token value;bool ok;} Return;
static void expect(char op,Vec v,size_t extra,Token t){
    MUST(n<256);
    Row *r=expected+n++;
    *r=(Row){op,v.id,v.epoch,v.len,v.cap,extra,t.id,t.hide,t.key,{}};
    const char *s=t.text?t.text:"-";
    MUST(strlen(s)<sizeof r->text);strcpy(r->text,s);
}
static void push(Vec *v,char op,Token t){
    if(v->len==v->cap){v->cap=v->cap?2*v->cap:16;v->epoch++;}
    v->len++;expect(op,*v,0,t);
}
/* Interpret this fixture grammar in logical left-to-right order.
   M consumes a balanced call. Its argument pre-expansion has a different
   output owner. Both D uses reference the same returned cache occurrence. */
static Return reduce(const char **input,size_t count,bool child){
    Vec stack={.id=++frame},output={.id=++frame};
    Token word[32]={},last={};MUST(count<32);
    expect('B',stack,count,(Token){});
    for(size_t i=0;i<count;i++)word[i]=(Token){input[i],++origin,0,0};
    for(size_t i=count;i;i--)push(&stack,'S',word[i-1]);
    bool ok=true;
    for(size_t i=0;i<count&&ok;){
        Token t=word[i++];MUST(stack.len);stack.len--;expect('P',stack,0,t);
        bool d=!strcmp(t.text,"D"),j=!strcmp(t.text,"J");
        if(!d&&!j){last=t;push(&output,'E',t);continue;}
        expect('M',stack,0,t);
        MUST(i<count&&!strcmp(word[i].text,"("));
        size_t first=i+1,depth=0;
        do{
            MUST(i<count&&stack.len);
            Token x=word[i++];stack.len--;expect('P',stack,0,x);
            if(!strcmp(x.text,"("))depth++;
            if(!strcmp(x.text,")")){MUST(depth);depth--;}
        }while(depth);
        MUST(i==count);
        size_t argc=i-first-1;
        if(j)MUST(argc==3&&!strcmp(input[first+1],","));
        Return arg=reduce(input+first+(j?2:0),j?1:argc,true);
        ok=arg.ok;count=i=0;
        if(j){
            MUST(ok&&arg.output.len==1);
            bool bad=!strcmp(input[first],"+");
            observe(bad?"select raw 0 1 0 0 + 0 0\n":"select raw 0 1 0 0 wid 0 0\n");
            observe(bad?"select raw 1 1 0 2 x 0 0\n":"select raw 1 1 0 2 ge 0 0\n");
            observe(bad?"scan\t13\t13\t512\t0\t2\n":"scan\t14\t15\t512\t1\t5\n");
            /* Only the first concatenation can be invalid in these fixtures. */
            char paste[32];
            MUST(snprintf(paste,sizeof paste,"%s%s",input[first],input[first+2])>0);
            if(!strcmp(paste,"+x"))ok=false;
            else{
                MUST(!strcmp(paste,"widge")&&strlen(paste)+2<sizeof paste);
                strcat(paste,"t");MUST(!strcmp(paste,"widget"));
                observe("scan\t15\t16\t512\t1\t6\n");
                word[count++]=(Token){"widget",++origin,2,16};
            }
        }else if(ok){
            MUST(arg.output.len==1&&!strcmp(arg.value.text,"widget"));
            const char *body[]={"int","x","(","int","x",")",";"};
            for(size_t b=0;b<7;b++){
                Token item={.text=body[b]};
                if(!strcmp(body[b],"x")){
                    if(b!=1){expect('H',arg.output,0,(Token){});observe("hit 1\n");}
                    observe(b==1?"select cache 0 6 0 1 widget 1 1\n":"select cache 0 6 0 4 widget 1 1\n");
                    expect('U',arg.output,b,arg.value);item=arg.value;
                }
                item.id=++origin;item.hide|=1;word[count++]=item;
            }
        }
        for(size_t k=count;k;k--)push(&stack,'R',word[k-1]);
        observe(j?(ok?"dispose 1 2\n":"dispose 0 2\n"):(ok?"dispose 1 1\n":"dispose 0 1\n"));
        expect('F',arg.output,arg.ok,(Token){});
        expect('T',stack,ok,(Token){});
    }
    expect('X',output,ok,(Token){});
    if(child){expect('C',output,ok,(Token){});observe(ok?"child 1 1\n":"child 0 1\n");}
    return (Return){output,last,ok};
}
enum Fault {Good,Path,Owner,Generation,Prefix,Exit,Occurrence,Hide,Meaning,Bytes};
static enum Fault compare(const Row *x,const Row *y){
    if(x->op!=y->op)return Path;
    if(x->id!=y->id)return Owner;
    if(x->event!=y->event)return Generation;
    if(x->len!=y->len||x->cap!=y->cap)return Prefix;
    if(x->arg!=y->arg)return Exit;
    if(x->origin!=y->origin)return Occurrence;
    if(x->hide!=y->hide)return Hide;
    if(x->key!=y->key)return Meaning;
    return strcmp(x->text,y->text)?Bytes:Good;
}
static enum Fault replay(const Row *v,size_t length){
    if(length!=n)return Path;
    for(size_t i=0;i<n;i++){
        enum Fault why=compare(v+i,expected+i);
        if(why){if(v==actual)fprintf(stderr,"event %zu %c vs %c reason %d\n",i,v[i].op,expected[i].op,why);return why;}
    }
    return Good;
}
static size_t find(char op,size_t id,size_t index){
    for(size_t i=0;i<n;i++)if(actual[i].op==op&&actual[i].id==id&&!index--)return i;
    MUST(false);return 0;
}
static void alter(size_t i,Row x,enum Fault why,const char *label){
    Row copy[256];memcpy(copy,actual,sizeof copy);copy[i]=x;
    MUST(replay(copy,n)==why);printf("reject\t%s\t%d\n",label,why);
}
static void mutations(void){
    size_t k=find('E',2,1),b=find('E',2,4);Row x=actual[k];
    MUST(!strcmp(x.text,actual[b].text)&&x.origin!=actual[b].origin);
    x.origin=actual[b].origin;alter(k,x,Occurrence,"equal spelling different origin");
    x=actual[k];x.key++;alter(k,x,Meaning,"changed symbol");
    x=actual[k];x.hide=1;alter(k,x,Hide,"lost inner hide");
    x=actual[k];x.event--;alter(k,x,Generation,"stale generation");
    x=actual[k];x.id=1;alter(k,x,Owner,"duplicate owner");
    x=actual[k];x.text[0]='z';alter(k,x,Bytes,"changed spelling");
    k=find('P',1,0);x=actual[k];x.origin++;alter(k,x,Occurrence,"wrong pop");
    k=find('C',10,0);x=actual[k];x.len=0;alter(k,x,Prefix,"erased failure prefix");
    x=actual[k];x.arg=1;alter(k,x,Exit,"fabricated success");
    k=find('F',10,0);x=actual[k];x.op='H';alter(k,x,Path,"poisoned hit");
    k=find('H',4,0);x=actual[k];x.op='F';alter(k,x,Path,"premature free");
    k=find('U',4,1);x=actual[k];x.arg=1;alter(k,x,Exit,"duplicate publication");
    k=find('X',4,0);x=actual[k];x.id=2;alter(k,x,Owner,"unmatched return");
    MUST(replay(actual,n-1)==Path);puts("reject\tomitted exit");
}
#include "storage.h"
#include "controls.h"
void laws33(void);
int main(int argc,char **argv){
    MUST(argc<=2);
    const char *a[]={"D","(","J","(","wid",",","ge",")",")"};
    const char *b[]={"D","(","start","J","(","+",",","x",")",")"};
    Return first=reduce(a,9,false);
    observe("draft\n");
    /* Two comments, separator, attribute, declaration and blank line.
       The GD32 reference below checks the complete bytes. */
    for(size_t i=0;i<6;i++)observe("");
    Return second=reduce(b,10,false);
    observe("scans 3 accepted 2 invalid 1 returns 4 pops 2 exits 2 failure 2\n");
    MUST(first.ok&&first.output.len==7&&!second.ok&&!second.output.len);
    size_t seen=0;
    FILE *f=fopen(argc==2?argv[1]:"build/gd33/word.cert","r"),*old=fopen("build/gd32/observe.tsv","r");
    MUST(f&&old);char line[1024],ref[1024];
    while(fgets(line,sizeof line,f)){
        MUST(strchr(line,'\n'));
        if(!strchr("BSPMERTXCHUF",line[0])||line[1]!=' '){
            MUST(fgets(ref,sizeof ref,old)&&!strcmp(line,ref));
            MUST(seen<anchors);
            if(prior[seen].at!=rows){
                fprintf(stderr,"GD32 row %zu expected after %zu events, found after %zu\n",
                        seen+1,prior[seen].at,rows);
                return 1;
            }
            const char *tag=prior[seen++].tag;
            MUST(!strncmp(line,tag,strlen(tag)));
            continue;
        }
        MUST(rows<256);Row *x=actual+rows++;char tail;
        MUST(sscanf(line,"%c %9zu %9zu %9zu %9zu %9zu %9zu %9zu %9zu %31s%c",
            &x->op,&x->id,&x->event,&x->len,&x->cap,&x->arg,&x->origin,&x->hide,&x->key,x->text,&tail)==11&&tail=='\n');
    }
    MUST(feof(f)&&!ferror(f)&&!fclose(f)&&fgetc(old)==EOF&&!ferror(old)&&!fclose(old));
    MUST(seen==anchors);
    MUST(replay(actual,rows)==Good);
    printf("finite\t%zu events\t%zu frames\t%zu positions\n",n,frame/2,origin);
    storage();controls34();mutations();laws33();
    return ferror(stdout);
}
