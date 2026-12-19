#include "driver/frontend.h"
#include "backend/lir.h"
#include <string.h>
#include <stdlib.h>
#define require(x) do { if(!(x)){fprintf(stderr,"failure %d\n",__LINE__);exit(2);} }while(0)
static ScFrontend fe;
static const char *name(ScSymId id){return id?sc_intern_str(&fe.intern,id):"-";}
static ScLirProgram l;
static ScLirFunc *lookup(const char *fn){
    for(unsigned i=0;i<l.func_count;i++)if(!strcmp(name(l.funcs[i].name),fn))return l.funcs+i;
    exit(3);
}
typedef uint64_t W;
enum { Regs=640, Heap=131072 };
static unsigned char bytes[Heap+64],init[Heap+64];
static unsigned steps,epoch,used,paths,reuses;
static W arena;
static bool mapped,reuse;
static bool gd9;
static char trace[64];
static unsigned location(W addr,unsigned size){
    if(addr>=Heap){
        require(mapped&&addr>=arena&&addr-arena<=64-size);
        addr=Heap+addr-arena;
    }else require(addr>=512&&addr<=Heap-size);
    return addr;
}
static W eval(ScLirFunc *fn,W *args,unsigned count,unsigned depth){
    W v[Regs]={};
    bool defined[Regs]={};
    unsigned pc=0;
    for(unsigned fuel=0;fuel<1024;fuel++){
        require(pc<fn->block_count);
        ScLirBlock *b=fn->blocks+pc;
        for(unsigned i=0;i<b->inst_count;i++){
            ScLirInst s=b->insts[i];
            steps++;
            require(s.a==UINT32_MAX||(s.a<Regs&&defined[s.a]));
            require(s.b==UINT32_MAX||(s.b<Regs&&defined[s.b]));
            W a=s.a<Regs?v[s.a]:0,t=s.b<Regs?v[s.b]:0,z=0;
            switch(s.op){
            case LIR_CONST:z=s.imm;break;
            case LIR_ARG:require(s.dst<count);z=args[s.dst];break;
            case LIR_COPY:z=a;break;
            case LIR_EXTEND:require(s.size_bytes==4&&a<=(gd9?75u:7u));z=a;break;
            case LIR_ADD:z=a+t;break;
            case LIR_MUL:require(gd9&&a<=10&&t<=10);z=a*t;break;
            case LIR_SUB:z=a-t;break;
            case LIR_AND:z=a&t;break;
            case LIR_OR:z=a|t;break;
            case LIR_NEG:z=0-a;break;
            case LIR_SHL:require(t<64);z=a<<t;break;
            case LIR_SAR:require(gd9&&t<64&&a<=INT64_MAX);z=a>>t;break;
            case LIR_UDIV:require(t);z=a/t;break;
            case LIR_UREM:require(t);z=a%t;break;
            case LIR_CMP_EQ:z=a==t;break;
            case LIR_CMP_NE:z=a!=t;break;
            case LIR_CMP_LT:z=(int64_t)a<(int64_t)t;break;
            case LIR_UCMP_LT:z=a<t;break;
            case LIR_UCMP_LE:z=a<=t;break;
            case LIR_UCMP_GT:z=a>t;break;
            case LIR_ALLOCA:
                require(s.dst<Regs&&s.imm>0&&s.imm<=64);
                z=512+depth*45000+64*s.dst;
                memset(init+z,0,64);
                break;
            case LIR_SYSCALL_MMAP:
                require(!mapped&&a==65536);
                arena=reuse?Heap:Heap+65536u*epoch;
                if(epoch&&reuse)reuses++;
                epoch++;mapped=true;z=arena;
                memset(init+Heap,1,64);memset(bytes+Heap,0,64);
                break;
            case LIR_SYSCALL_MUNMAP:
                require(mapped&&a==arena&&t==65536&&used==epoch*3-2);
                mapped=false;break;
            case LIR_SYSCALL_WRITE:{
                require(s.imm==1&&t==1&&used<sizeof trace);
                unsigned p=location(a,1);
                require(init[p]);trace[used++]=bytes[p];z=1;
                break;
            }
            case LIR_CALL:{
                const char *callee=gd9?"commit":"observe";
                require(!depth&&!strcmp(name(s.callee),callee)&&s.arg_count==1);
                unsigned r=s.args[0];
                require(r<Regs&&defined[r]);
                z=eval(lookup(callee),v+r,1,1);
                break;
            }
            case LIR_LOAD:case LIR_STORE:{
                unsigned size=s.size_bytes;
                require(size==1||size==4||size==8);
                unsigned p=location(a,size);
                for(unsigned j=0;j<size;j++){
                    if(s.op==LIR_LOAD){require(init[p+j]);z|=(W)bytes[p+j]<<(8*j);}
                    else {bytes[p+j]=t>>(8*j);init[p+j]=1;}
                }
                if(s.op==LIR_STORE)continue;
                break;
            }
            default:fprintf(stderr,"unsupported %u\n",s.op);exit(2);
            }
            require(s.dst<Regs);
            defined[s.dst]=true;v[s.dst]=z;
        }
        if(b->term.kind==3){
            if(b->term.ret_val==UINT32_MAX&&depth)return 0;
            require(b->term.ret_val<Regs&&defined[b->term.ret_val]);
            return v[b->term.ret_val];
        }
        require(b->term.kind==1||(b->term.kind==2&&b->term.cond<Regs&&defined[b->term.cond]));
        pc=b->term.kind==1||v[b->term.cond]?b->term.target:b->term.false_target;
    }
    exit(3);
}
static void run(unsigned n,unsigned cut,unsigned mask){
    memset(init,0,sizeof init);
    W args[]={mask&1?80000:0,mask&2?90000:0,n,cut};
    epoch=used=0;
    W result=eval(lookup("visit"),args,4,0);
    require(!mapped&&result==(n>=2&&cut>2?7:3));
    unsigned pos=0;
    for(unsigned k=n;k;k--){
        char digit=k<cut&&k!=2?'7':'3';
        require(pos+3<=used&&trace[pos]==digit&&trace[pos+1]==digit&&trace[pos+2]=='3');
        pos+=3;
        if(k==2)break;
    }
    require(used==pos&&epoch==pos/3);
    paths++;
}
int main(int argc,char **argv){
    gd9=argc==2&&!strcmp(argv[1],"--gd9");
    require(argc==1||gd9);
    ScTargetInfo t;
    require(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path=gd9?"verification/gd9.sc":"verification/gd8.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    require(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    require(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned k=1;k<=2;k++){
        if(k==2)sc_lir_optimize(&fe.arena,&l,&t);
        if(gd9){
            for(unsigned c=0;c<2;c++)for(unsigned e=0;e<2;e++){
                memset(init,0,sizeof init);
                W args[]={c,e};
                require(eval(lookup("run"),args,2,0)==(e?(c?37u:75u):35u));
                paths++;
            }
            continue;
        }
        for(unsigned n=0;n<=8;n++)for(unsigned c=0;c<=9;c++)
        for(unsigned m=0;m<4;m++)for(unsigned r=0;r<2;r++){
            reuse=r;
            run(n,c,m);
        }
    }
    printf("PASS GD%u %u LIR paths %u steps %u modeled reuses\n",gd9?9u:8u,paths,steps,reuses);
    sc_frontend_destroy(&fe);
}
