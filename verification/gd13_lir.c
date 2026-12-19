#include "driver/frontend.h"
#include "backend/lir.h"
#include <string.h>
#include <stdlib.h>
#define require(x) do { if(!(x)){fprintf(stderr,"failure %d\n",__LINE__);exit(2);} }while(0)
static ScFrontend fe;
static ScLirProgram l;
typedef uint64_t W;
enum { V=1024, H=65536, STRIDE=131072, SIZE=H+5*STRIDE };
static unsigned char mem[SIZE],stamp[SIZE],init[H],reserved[H];
static unsigned steps,normal,terminal,reused;
static ScLirFunc *show;
static unsigned calls;
static void path(ScLirFunc *fn,unsigned page,bool early,unsigned fail,unsigned style,bool reuse) {
    W r[V]={};
    ScLirFunc *caller=fn;
    W saved[V],watch=0;
    unsigned tags[V],resume=0,prints=0;
    size_t offset=0;
    bool defined[V]={};
    unsigned g[V]={},base[6]={},extent[6]={},stack[6]={};
    bool valid[V]={},live[6]={},failed=false;
    memset(reserved,0,sizeof reserved);
    unsigned pc=0,service=0,depth=0,serial=0,writes=0,reads=0;
    const char *order=early?"MU":"M11U9M22U9M33U9";
    for(unsigned fuel=0;fuel<2048;fuel++) {
        require(pc<fn->block_count);
        ScLirBlock *block=fn->blocks+pc;
        size_t start=fn==show?0:offset; if(fn==caller) offset=0;
        bool enter=false;
        for(size_t k=start;k<block->inst_count;k++) {
            ScLirInst x=block->insts[k];
            if (x.is_dead) continue;
            steps++;
            if(x.a<V&&!valid[x.a])fprintf(stderr,"show %d pc %u k %zu op %s arg %u dst %u\n",fn==show,pc,k,sc_lir_op_name(x.op),x.a,x.dst);
            require(x.a==UINT32_MAX||(x.a<V&&valid[x.a]));
            require(x.b==UINT32_MAX||(x.b<V&&valid[x.b]));
            W a=x.a<V?r[x.a]:0,b=x.b<V?r[x.b]:0,z=0;
            unsigned ga=x.a<V?g[x.a]:0,gb=x.b<V?g[x.b]:0,gz=0;
            switch (x.op) {
            case LIR_UREM:require(b);z=a%b;break;
            case LIR_UDIV:require(b);z=a/b;break;
            case LIR_ARG:require(x.dst==0 && x.imm==0);z=fn==show?watch:(early?0:3);break;
            case LIR_CMP_LT:require(a<=INT32_MAX&&b<=INT32_MAX);z=a<b;break;
            case LIR_CALL:{
                require(!failed&&!strcmp(sc_intern_str(&fe.intern,x.callee),"show")&&x.arg_count==1);
                unsigned arg=x.args[0];
                require(arg<V&&valid[arg]&&!g[arg]&&r[arg]<=H/2-8&&serial&&live[serial]);
                require(fn==caller && writes==serial && reads==1);
                watch=r[arg]; resume=pc; offset=k+1;
                memcpy(saved,r,sizeof r); memcpy(tags,g,sizeof g);
                memcpy(defined,valid,sizeof valid); memset(valid,0,sizeof valid);
                memset(reserved+H/2,0,H/2); prints=0;
                fn=show; pc=0; enter=true; break;
            }
            case LIR_CONST:z=x.imm;break;
            case LIR_COPY:z=a;gz=ga;break;
            case LIR_EXTEND:require(x.size_bytes==4&&a<=INT32_MAX&&!ga);z=a;break;
            case LIR_ADD:require(!(ga&&gb)&&a<=UINT64_MAX-b);z=a+b;gz=ga?ga:gb;break;
            case LIR_SUB:z=a-b;break;
            case LIR_AND:z=a&b;break;
            case LIR_OR:z=a|b;break;
            case LIR_CMP_EQ:z=a==b;break;
            case LIR_CMP_NE:z=a!=b;break;
            case LIR_UCMP_LE:z=a<=b;break;
            case LIR_UCMP_GT:z=a>b;break;
            case LIR_SHL:require(b<64);z=a<<b;break;
            case LIR_SAR:require(a<=INT64_MAX&&b<64);z=a>>b;break;
            case LIR_SHR:require(b<64);z=a>>b;break;
            case LIR_ALLOCA:
                require(!failed&&x.dst<V&&x.imm>0&&x.imm<=64);
                require(x.dst<H/128);
                z=64*x.dst+(fn==show?H/2:0);
                memset(reserved+z,1,(size_t)x.imm);
                memset(init+z,0,64);
                break;
            case LIR_LOAD:case LIR_STORE:{
                unsigned n=x.size_bytes;
                if(fn==caller && a<H) require(a<=H/2-n);
                if(fn==show && a<H/2) require(x.op==LIR_LOAD && a==watch && n==8);
                if(fn==show && a>=H) require(x.op==LIR_LOAD && a==base[serial]+16 && ga==serial && n==4);
                require(!failed&&(n==1||n==4||n==8));
                if (a>=H) require(ga&&ga<=serial&&live[ga]&&a>=base[ga]&&a-base[ga]<=extent[ga]-n);
                else require(!ga&&a<=H-n);
                if(a>=H && a-base[ga]>=16){
                    require(a==base[serial]+16&&ga==serial&&n==4&&a%4==0);
                    if(x.op==LIR_STORE){
                        require(++writes==serial&&b==serial&&!gb);
                        for(unsigned i=0;i<4;i++)require(!mem[a+i]);
                    }else{
                        require(writes==serial);
                        reads++;
                    }
                }
                for(unsigned i=0;i<n;i++){
                    unsigned p=(unsigned)a+i;
                    require(p>=H||reserved[p]);
                    if(x.op==LIR_STORE){
                        mem[p]=(unsigned char)(b>>(8*i));
                        stamp[p]=gb;
                        if(p<H)init[p]=1;
                    } else {
                        require((p>=H||init[p])&&stamp[p]==stamp[a]);
                        z|=(W)mem[p]<<(8*i);
                        gz=stamp[p];
                    }
                }
                if (x.op==LIR_STORE) continue;
                break;
            }
            case LIR_STR_ADDR:require(x.imm>=0&&(W)x.imm<l.rodata_len);z=x.imm;break;
            case LIR_SYSCALL_WRITE:
                if(fn==show) require(a>=H/2 && ++prints==1 && reads==2);
                require(!failed&&x.imm==1&&b==1&&a<H&&reserved[a]&&init[a]&&*order&&*order++==mem[a]);
                z=1;break;
            case LIR_SYSCALL_MMAP:{
                require(fn==caller);
                if (*order!='M'||failed) fprintf(stderr,"early %d serial %u service %u fail %u remaining [%s]\n",early,serial,service,fail,order);
                require(!failed&&*order++=='M'&&serial<5);
                unsigned id=serial+1;
                unsigned bytes=65536;
                require(!ga&&a==bytes);
                if(++service==fail) {
                    failed=true;
                    z=style==0?0:style==1?UINT64_MAX-11:style==2?H+3:UINT64_MAX-page+1;
                    break;
                }
                z=H+(reuse?depth:serial)*STRIDE;
                require(!(z%page)&&z<=SIZE-bytes);
                for(unsigned i=1;i<=serial;i++) {
                    if(live[i]) require(z+bytes<=base[i]||base[i]+extent[i]<=z);
                    else if(z==base[i]) reused++;
                }
                serial=gz=id;
                reads=0;
                base[id]=z;extent[id]=bytes;live[id]=true;
                memset(mem+z,0,bytes);
                memset(stamp+z,0,bytes);
                stack[depth++]=id;
                break;
            }
            case LIR_SYSCALL_MUNMAP:{
                require(fn==caller);
                require(!failed&&*order++=='U'&&depth);
                unsigned id=stack[depth-1];
                require(ga==id&&live[id]&&a==base[id]&&b==extent[id]&&!gb);
                require(depth==1 && id==serial);
                require(early?(!reads&&!writes):(writes==id&&reads==2));
                unsigned next=0;
                require(!next || (depth>1&&stack[depth-2]==next&&live[next]));
                for(unsigned j=0;j<8;j++) {
                    require(mem[a+j]==(uint8_t)((W)base[next]>>(8*j)));
                    require(stamp[a+j]==next);
                    require(mem[a+8+j]==(uint8_t)(b>>(8*j))&&!stamp[a+8+j]);
                }
                if(++service==fail) {
                    failed=true;
                    z=style==0?UINT64_MAX:style==1?1:style==2?UINT64_MAX-21:UINT64_C(1)<<63;
                } else {
                    live[id]=false;
                    depth--;
                }
                break;
            }
            case LIR_TRAP:require(failed&&service==fail);terminal++;return;
            default:fprintf(stderr,"unsupported %s\n",sc_lir_op_name(x.op));exit(3);
            }
            if(enter) break;
            require(x.dst<V);
            r[x.dst]=z;valid[x.dst]=true;g[x.dst]=gz;
        }
        if(enter) continue;
        ScLirTerm t=block->term;
        if(t.kind==3) {
            if(fn==show){
                require(prints==1 && reads==2); calls++;
                memcpy(r,saved,sizeof r); memcpy(g,tags,sizeof g);
                memcpy(valid,defined,sizeof valid); fn=caller; pc=resume; continue;
            }
            require(!fail&&!failed&&!*order&&!depth&&t.ret_val<V&&valid[t.ret_val]&&r[t.ret_val]==(early?0:3));
            normal++;
            return;
        }
        require(t.kind==1||(t.kind==2&&t.cond<V&&valid[t.cond]));
        pc=t.kind==1||r[t.cond]?t.target:t.false_target;
    }
    exit(3);
}
static void execute(ScLirFunc *fn,unsigned mode,unsigned page) {
    steps=normal=terminal=reused=0;
    for(unsigned e=0;e<2;e++) for(unsigned reuse=0;reuse<2;reuse++) {
        path(fn,page,e,0,0,reuse);
        for(unsigned i=1;i<=(e?2u:6u);i++) for(unsigned style=0;style<4;style++)
            path(fn,page,e,i,style,reuse);
    }
    require(normal==4&&terminal==64&&reused);
    printf("phase %u page %u normal %u terminal %u steps %u reuse %u\n",mode,page,normal,terminal,steps,reused);
}
int main(int argc,char **argv) {
    ScTargetInfo t;
    require(argc==2 && sc_target_parse(argv[1],&t));
    ScFrontendSource input={.path="verification/gd12.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    require(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    require(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned k=0;k<2;k++){
        if(k)sc_lir_optimize(&fe.arena,&l,&t);
        unsigned hits=0;
        show=nullptr; calls=0;
        for(unsigned i=0;i<l.func_count;i++) if(!strcmp(sc_intern_str(&fe.intern,l.funcs[i].name),"show")) {
            require(!show); show=l.funcs+i;
        }
        require(show);
        for(unsigned i=0;i<l.func_count;i++) if(!strcmp(sc_intern_str(&fe.intern,l.funcs[i].name),"run")) {
            execute(l.funcs+i,k,t.page_size);
            hits++;
        }
        require(hits==1 && calls==(k?0u:78u));
        printf("GD13 %s phase %u destructor calls %u\n",argv[1],k,calls);
    }
    sc_frontend_destroy(&fe);
}
