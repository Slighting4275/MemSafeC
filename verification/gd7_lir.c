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
#include "gd7_format.h"
static Certificate cert;
typedef uint64_t W;
enum { Heap=32768, Limit=Heap+32, Regs=256 };
static W mem[Limit];
static unsigned tag[Limit];
static unsigned paths,steps,reused;
static void run(ScLirFunc *fn,bool opt,unsigned end,unsigned cut,unsigned mask,bool reuse){
    W v[Regs]={},args[]={23,mask&1?80000:0,mask&2?90000:0,0,end,cut};
    unsigned age[Regs]={},iter=0,pc=0,moves=0,writes=0,loads=0,epoch=0;
    bool defined[Regs]={},mapped=false;
    memset(mem,0,sizeof mem);memset(tag,0,sizeof tag);
    W arena=0;
    for(unsigned fuel=0;fuel<200;fuel++){
        require(pc<fn->block_count);
        ScLirBlock *b=fn->blocks+pc;
        if(pc==2||pc==3){
            unsigned phase=iter>1?2:iter;
            const uint32_t *w=cert.edge[12*phase+3*mask+(pc==3?0:iter<cut?2:1)];
            require(w[2]==phase&&w[3]==mask&&w[4]==(iter==end?0:iter<cut?2:1));
            require(iter<=end&&!mapped&&epoch==iter&&writes==iter&&moves==2*(iter<cut?iter:cut));
            require(mem[v[6]+8]==args[1]&&mem[v[6]+16]==args[2]);
            for(unsigned k=0;k<2;k++){
                W addr=opt?v[141+k]:mem[v[15]+8*k];
                unsigned born=opt?age[141+k]:tag[v[15]+8*k];
                require(addr==v[6]&&born==iter+1+k&&w[5+k]==(born>2?8:1u<<born));
            }
        }
        for(unsigned i=0;i<b->inst_count;i++){
            ScLirInst s=b->insts[i];
            steps++;
            require(s.a==UINT32_MAX||(s.a<Regs&&defined[s.a]));
            require(s.b==UINT32_MAX||(s.b<Regs&&defined[s.b]));
            W a=s.a<Regs?v[s.a]:0,t=s.b<Regs?v[s.b]:0,z=0;
            unsigned born=0;
            switch(s.op){
            case LIR_CONST:z=s.imm;break;
            case LIR_ARG:require(s.dst<6);z=args[s.dst];break;
            case LIR_COPY:z=a;born=age[s.a];break;
            case LIR_EXTEND:require(s.size_bytes==4&&a==23);z=a;break;
            case LIR_ADD:z=a+t;break;
            case LIR_SUB:z=a-t;break;
            case LIR_AND:z=a&t;break;
            case LIR_OR:z=a|t;break;
            case LIR_CMP_EQ:z=a==t;break;
            case LIR_CMP_NE:z=a!=t;break;
            case LIR_UCMP_LT:z=a<t;break;
            case LIR_UCMP_LE:z=a<=t;break;
            case LIR_UCMP_GT:z=a>t;break;
            case LIR_ALLOCA:require(s.dst<Regs&&s.imm<=64);z=512+64*s.dst;break;
            case LIR_SYSCALL_MMAP:
                require(!mapped&&a==65536);
                arena=reuse?Heap:Heap+4096u*epoch;
                if(epoch&&reuse)reused++;
                epoch++;mapped=true;z=arena;
                memset(mem+Heap,0,32*sizeof *mem);
                break;
            case LIR_SYSCALL_MUNMAP:
                require(mapped&&a==arena&&t==65536&&mem[Heap+16]==23);
                mapped=false;break;
            case LIR_LOAD:case LIR_STORE:{
                require(s.size_bytes==4||s.size_bytes==8);
                if(a>=Heap){require(mapped&&a>=arena&&a-arena<32);a=Heap+a-arena;}
                require(a<Limit&&a>=512);
                if(s.op==LIR_LOAD){
                    z=mem[a];born=tag[a];
                    if(a==v[6]&&s.size_bytes==4){
                        require(z==23&&age[s.a]==(pc==7?iter+3:iter+1+loads));
                        if(pc==3)loads++;
                    }
                    break;
                }
                if(a==v[6]+8&&pc==20){
                    require(t==(moves%2?args[1]:0));moves++;
                }
                if(a==Heap+16){require(t==23);writes++;}
                mem[a]=t;tag[a]=age[s.b];
                if(!opt&&a==v[15]&&pc==0)tag[a]=1;
                if(!opt&&a==v[15]+8)tag[a]=pc==0?2:iter+3;
                continue;
            }
            default:require(false);
            }
            require(s.dst<Regs);
            if(opt&&s.dst==141&&pc==0)born=1;
            if(opt&&s.dst==142)born=pc==0?2:iter+3;
            defined[s.dst]=true;v[s.dst]=z;age[s.dst]=born;
        }
        if(pc==22)iter++;
        if(b->term.kind==3){
            require(loads==2&&iter==end&&v[b->term.ret_val]==23&&mem[v[6]]==23);
            paths++;return;
        }
        require(b->term.kind==1||b->term.kind==2);
        pc=b->term.kind==1||v[b->term.cond]?b->term.target:b->term.false_target;
    }
    require(false);
}
int main(void){
    FILE *input7=fopen("build/tests/gd7.cert","rb");
    require(input7&&fread(&cert,sizeof cert,1,input7)==1&&!fclose(input7));
    ScTargetInfo t;
    require(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path="verification/gd7.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    require(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    require(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned k=1;k<=2;k++){
        if(k==2)sc_lir_optimize(&fe.arena,&l,&t);
        for(unsigned e=0;e<=6;e++)for(unsigned c=0;c<=7;c++)for(unsigned m=0;m<4;m++)for(unsigned r=0;r<2;r++)run(lookup("collect"),k==2,e,c,m,r);
    }
    printf("PASS %u LIR paths %u steps %u modeled address reuses\n",paths,steps,reused);
    sc_frontend_destroy(&fe);
}
