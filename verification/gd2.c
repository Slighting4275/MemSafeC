#include "driver/frontend.h"
#include "check/moveck.c"
#include "check/borrowck.c"
#include "test_process.h"
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
static void failure(int code,int line){
    fprintf(stderr,"GD2 %s line %d\n",((const char *[]){"","rejected","unsupported","resource","internal"})[code],line);
    exit(code);
}
#define check(x) do {if(!(x))failure(1,__LINE__);} while(0)
#define admit(x) do {if(!(x))failure(2,__LINE__);} while(0)
#define room(x) do {if(!(x))failure(3,__LINE__);} while(0)
#define internal(x) do {if(!(x))failure(4,__LINE__);} while(0)
static char proof[1048576],supplied[sizeof proof];
static size_t used;
static void record(const char *fmt,...){
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(proof+used,sizeof proof-used,fmt,args);
    va_end(args);
    room(n>0&&(size_t)n<sizeof proof-used);
    used+=(size_t)n;
}
#include "gd2_syntax.h"
#include "gd2_machine.h"
static void load(const char *path){
    FILE *fp=fopen(path,"rb");
    internal(fp);
    size_t n=fread(source,1,sizeof source,fp);
    room(n<sizeof source);internal(feof(fp)&&!fclose(fp));
    admit(!memchr(source,0,n));source[n]=0;
    record("source %s %zu\n%s\n",path,n,source);
}
static void frontend(const char *path){
    ScTargetInfo target;
    internal(sc_target_parse("x86_64-linux-gnu",&target));
    ScFrontendSource input={.path=path};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&target,.diagnostics=stderr});
    check(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
}
#include "gd2_order.h"
static bool compare_execution;
/* Damage one production observation before matching, without changing the
 * reference syntax or consulting a certificate. */
static char fault;
static void damage(void){
    for(unsigned i=0;i<fe.mir.func_count;i++){
        ScMirFunc *f=fe.mir.funcs+i;
        for(unsigned j=0;j<f->block_count;j++){
            ScMirBlock *b=f->blocks+j;
            if(fault=='b'&&b->term.kind==SC_TERM_BRANCH){
                unsigned t=b->term.target;b->term.target=b->term.false_target;b->term.false_target=t;
                return;
            }
            for(unsigned k=0;k<b->stmt_count;k++){
                ScMirStmt *s=b->stmts+k;
                if(fault=='r'&&s->kind==SC_MIR_READ_PLACE&&f->local_count>1){s->src.local=1;return;}
                if(fault=='i'&&s->kind==SC_MIR_INIT){s->span.offset++;return;}
                if(fault=='d'&&s->kind==SC_MIR_READ_PLACE){s->src.has_index=true;return;}
                if(fault=='a'&&s->kind==SC_MIR_CALL&&s->call_arg_count==2){
                    s->call_args[0]=s->call_args[1];return;
                }
                if(fault=='c'&&s->kind==SC_MIR_RETURN_VAL){b->stmt_count=k;return;}
                if(fault=='w'&&s->kind==SC_MIR_WRITE_PLACE){s->kind=SC_MIR_READ_PLACE;return;}
            }
        }
    }
    internal(false);
}
static void subject(const char *path){
    load(path);
    Node *mainfn=parse();
    for(unsigned i=1;i<=count;i++){
        Node *n=nodes+i;
        record("syntax %u %c %u %u %u %u %u %u\n",i,n->rule,n->start.at,n->name.at,key(n->a),key(n->b),key(n->c),key(n->next));
    }
    frontend(path);
    check(nfunc==fe.mir.func_count);
    if(fault)damage();
    running=false;
    for(unsigned i=0;i<nfunc;i++){
        halted=false;
        invoke(functions[i],0,0);
        admit(!halted||functions[i]==mainfn);
    }
    running=true;halted=false;
    int result=invoke(mainfn,0,0);
    printf("%s source result %d terminal %u\n",path,halted?status:result,halted);
    if(compare_execution)backend(path,halted?status:result,"");
    sc_frontend_destroy(&fe);
}
#include "gd2_loan.h"
static bool matches(size_t n){return n==used&&!memcmp(supplied,proof,n);}
int main(int argc,char **argv){
    internal(argc==3);
    if(!strcmp(argv[1],"damage"))fault=argv[2][0];
    record("GD2 1 x86_64-linux-gnu\n");
    compare_execution=!strcmp(argv[1],"derive");
    subject("verification/gd2.sc");
    if(fault)return 0;
    subject("verification/primitive_stop.sc");
    bool run=!strcmp(argv[1],"derive");
    loan_subject();
    order("verification/primitive_order.sc",run);order("verification/general_order.sc",run);order("verification/gd2_order.sc",run);
    if(!strcmp(argv[1],"derive")){
        FILE *fp=fopen(argv[2],"wb");
        internal(fp&&fwrite(proof,1,used,fp)==used&&!fclose(fp));
    }else{
        FILE *fp=fopen(argv[2],"rb");internal(fp);
        size_t n=fread(supplied,1,sizeof supplied,fp);
        room(n<sizeof supplied);internal(feof(fp)&&!fclose(fp));
        check(matches(n));
        if(!strcmp(argv[1],"reject")){
            const char *tags[]={"GD2","source","syntax","frame","bind","scope","event","branch","write","cleanup","leave","outcome","loan","mark"};
            for(unsigned i=0;i<sizeof tags/sizeof *tags;i++){
                char *p=strstr(supplied,tags[i]);internal(p);
                p=strchr(p,'\n');internal(p);
                p[-1]^=1;check(!matches(n));p[-1]^=1;
            }
            check(!matches(n-1)&&!matches(n+1));
            for(const char *p="bridacw";*p;p++){
                char arg[]={*p,0};
                Result r=run_command((const char *[]){argv[0],"damage",arg,nullptr});
                check(r.status==1&&strstr(r.err.data,"GD2 rejected"));free_result(r);
            }
            puts("PASS GD2 rejection 16 malformed transcripts and 7 production mutations");
            return 0;
        }
        internal(!strcmp(argv[1],"replay"));
    }
    printf("PASS GD2 %s %zu bytes %u frames %u events %u branch visits %u cleanups\n",
           argv[1],used,serial,events,branches,cleanups);
}
