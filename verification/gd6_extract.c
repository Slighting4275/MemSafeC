#include <stddef.h>
#include "driver/frontend.h"
#include "backend/lir.h"
#include "sema/exits.h"
#include "check/moveck.c"
#include "check/borrowck.c"
#include "gd6_format.h"
#include <string.h>
#include <stdlib.h>
#define require(x) do { if(!(x)){fprintf(stderr,"GD6 unsupported %d\n",__LINE__);exit(2);} }while(0)
static ScFrontend fe;
static Header h={.version=6};
static Block graph[3][MAXB];
static const ScExpr *lhs,*rhs,*expr;
static unsigned l,r,d,sites;
static const char *name(ScSymId id){return id?sc_intern_str(&fe.intern,id):"-";}
static bool carry(ScSymId id){return !strcmp(name(id),"carry");}
void sc_verify_expression(const ScMirFunc *f,unsigned b,const ScExpr *e,unsigned result){
    (void)b;
    if(!carry(f->name))return;
    lhs=rhs;rhs=expr;expr=e;l=r;r=d;d=result;
}
void sc_verify_condition(const ScMirFunc *f,unsigned b,const ScExpr *e,unsigned yes,unsigned no){
    if(!carry(f->name))return;
    require(sites<4&&expr==e&&e->kind==SC_EXPR_BINARY&&lhs==e->binary.lhs&&rhs==e->binary.rhs);
    h.guard[sites++]=(Guard){e->span.offset,e->binary.op,l,r,b,yes,no};
}
static W bits(ScBitSet s){return s.words?s.words[0]:0;}
static const ScStmt *arena;
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *out,ScBorrowState *tmp){
    (void)maps;(void)tmp;(void)in;
    if(!carry(f->name))return;
    require(n<=8&&f->block_count<=MAXB&&f->local_count<=64);
    h.loans=n;
    for(unsigned j=0;j<n;j++){
        ScLoan v=loans[j];ScMirPlace p=v.place;
        if(v.arena_region)arena=v.arena_region;
        require(p.field_depth<=2);
        h.loan[j]=(Loan){p.local,p.field_depth,p.field_depth?p.fields[0]:0,p.field_depth>1?p.fields[1]:0,
            p.has_deref,v.is_mut,bits(v.parents),bits(v.ancestors),!!v.arena_region};
    }
    for(unsigned i=0;i<f->block_count;i++){
        Block *q=&graph[0][i];
        for(unsigned j=0;j<f->local_count;j++){
            const char *s=name(f->locals[j].name);
            if(!strcmp(s,"p"))q->parent=bits(out[i].loans[j]);
            if(!strcmp(s,"c"))q->child=bits(out[i].loans[j]);
            if(out[i].invalid[j])q->invalid|=1UL<<j;
        }
    }
}
static void observe(ScMirFunc *f){
    unsigned n=f->local_count;
    require(n<=64&&f->block_count<=MAXB&&sites==4&&arena);
    h.locals=n;h.blocks[0]=f->block_count;
    for(unsigned k=0;k<2;k++){
        ScMoveState in[64*MAXB]={},out[64*MAXB]={},tmp[64];
        sc_moves_fixpoint(f,k?sc_mv_join_may:sc_mv_join,in,out,tmp);
        for(unsigned i=0;i<f->block_count;i++){
            Block *q=&graph[0][i];
            for(unsigned j=0;j<n;j++)if(out[n*i+j]==SC_MV_INIT)
                *(k?&q->may:&q->must)|=1UL<<j;
        }
    }
    for(unsigned i=0;i<f->block_count;i++){
        ScMirBlock b=f->blocks[i];Block *q=&graph[0][i];
        require(b.stmt_count<=MAXI);
        q->count=b.stmt_count;q->end=b.term.kind;q->yes=b.term.target;q->no=b.term.false_target;
        for(unsigned j=0;j<b.stmt_count;j++){
            ScMirStmt s=b.stmts[j];ScMirPlace p=s.src;
            Step *u=&q->row[j];
            *u=(Step){s.kind,s.dst.local,p.local,p.field_depth,s.span.offset,
                p.field_depth?p.fields[0]:0,p.field_depth>1?p.fields[1]:0,s.arena_region==arena};
            if(s.kind==SC_MIR_CALL){
                require(s.call_arg_count==1);
                u->arg=s.call_args[0];u->width=!strcmp(name(s.callee_name),"transfer")?1:2;
                require(u->width==1||!strcmp(name(s.callee_name),"sink"));
            }
            if(s.kind==SC_MIR_DROP&&s.exit_action)u->arg=sc_exit_drop_plan(s.exit_action).guard;
        }
    }
}
static void native(ScLirFunc *f,unsigned k){
    require(f->block_count<=MAXB);h.blocks[k]=f->block_count;
    for(unsigned i=0;i<f->block_count;i++){
        ScLirBlock b=f->blocks[i];Block *q=&graph[k][i];
        require(b.inst_count<=MAXI);
        *q=(Block){.count=b.inst_count,.end=b.term.kind,.test=b.term.cond,.yes=b.term.target,.no=b.term.false_target,.ret=b.term.ret_val};
        for(unsigned j=0;j<b.inst_count;j++){
            ScLirInst s=b.insts[j];
            Step *u=&q->row[j];*u=(Step){s.op,s.dst,s.a,s.b,s.imm,s.size_bytes,0,s.is_unsigned};
            if(s.op==LIR_ARG)u->k=s.loc.reg;
            if(s.op==LIR_CALL){
                require(s.arg_count==1||s.arg_count==2);u->arg=s.args[0];u->extra=s.arg_count==2?s.args[1]:UINT32_MAX;
                const char *calls[]={"transfer","sink","show","_sc_drop_temporary_0"};
                unsigned z=0;while(z<4&&strcmp(name(s.callee),calls[z]))z++;
                require(z<4);u->k=z;
            }
        }
    }
}
int main(int argc,char **argv){
    if(argc!=3)return 4;
    ScTargetInfo t;
    require(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path=argv[1]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    require(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    for(unsigned i=0;i<fe.mir.func_count;i++)if(carry(fe.mir.funcs[i].name))observe(fe.mir.funcs+i);
    ScLirProgram l={};
    require(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned k=1;k<=2;k++){
        if(k==2)sc_lir_optimize(&fe.arena,&l,&t);
        for(unsigned i=0;i<l.func_count;i++)if(carry(l.funcs[i].name))native(l.funcs+i,k);
    }
    sc_frontend_destroy(&fe);
    FILE *out=fopen(argv[2],"wb");
    require(out&&fwrite(&h,sizeof h,1,out)==1);
    for(unsigned k=0;k<3;k++)for(unsigned i=0;i<h.blocks[k];i++){
        Block *b=&graph[k][i];
        require(fwrite(b,offsetof(Block,row)+b->count*sizeof(Step),1,out)==1);
    }
    for(unsigned bits=0;bits<16;bits++)for(unsigned phase=0;phase<7;phase++){
        W n=phase?2+(phase-1)%3:0,box=phase>=4?5:9;
        bool body=bits&1,move=body&&(bits&2),leave=!body||(bits&4);
        W route=!body?0:leave?1:(bits&8)?2:3;
        Edge w={0,0,bits,n,box,8,1,2,0,0,move,move+leave,
            !body?n:route==3?3:move?2:4,leave?0:move?5:box,
            leave?2:move,leave?0:3,leave?2:1,route};
        require(fwrite(&w,sizeof w,1,out)==1);
    }
    return fclose(out)?4:0;
}
