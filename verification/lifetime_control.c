/* Instance validation of separate checked-AST/safety-MIR and native-LIR
 * projections. The two observed functions use a restricted scalar domain. */
#include "driver/frontend.h"
#include "backend/native.h"
#include "test_process.h"

#include <stdlib.h>
#include <string.h>
#include "lifetime_ast.h"

typedef struct Route {
    ScSpan branches[128];
    bool taken[128];
    size_t count;
    unsigned cleanups[16], cleanup_count;
    uint64_t value;
} Route;

static void branch(Route *r,const ScExpr *expr,bool taken) {
    REQUIRE(expr && r->count<128);
    r->branches[r->count]=expr->span;
    r->taken[r->count++]=taken;
}

static bool conjunction(Route *r,const ScExpr *expr,bool left,bool right) {
    REQUIRE(expr->kind==SC_EXPR_BINARY && expr->binary.op==SC_TOK_AMPAMP);
    branch(r,expr->binary.lhs,left);
    branch(r,expr,left&&right);
    return left&&right;
}

static const ScStmt *child(const ScStmt *block,unsigned index,ScStmtKind kind) {
    REQUIRE(block->kind==SC_STMT_BLOCK && index<block->block.count);
    const ScStmt *s=block->block.stmts[index];
    REQUIRE(s->kind==kind);
    return s;
}

static void defer_plan(const ScStmt *exit,const ScStmt *defer) {
    REQUIRE(exit->exit.count==1 && exit->exit.actions[0].kind==SC_EXIT_DEFER &&
            exit->exit.actions[0].stmt==defer->defer_s.body);
}

static Route source_route(const ScStmt *body,unsigned n,ScSpan cleanup[2]) {
    REQUIRE(body->block.count==8);
    const ScStmt *loop=child(body,2,SC_STMT_WHILE);
    const ScStmt *defer=child(loop->while_s.body,0,SC_STMT_DEFER);
    const ScStmt *skip=child(loop->while_s.body,2,SC_STMT_IF);
    const ScStmt *stop=child(loop->while_s.body,4,SC_STMT_IF);
    REQUIRE(skip->if_s.then_br->kind==SC_STMT_CONTINUE && stop->if_s.then_br->kind==SC_STMT_BREAK);
    defer_plan(skip->if_s.then_br,defer);
    defer_plan(stop->if_s.then_br,defer);
    defer_plan(loop->while_s.body,defer);
    cleanup[0]=child(defer->defer_s.body,0,SC_STMT_EXPR)->expr.expr->span;
    const ScStmt *post=child(body,3,SC_STMT_DO_WHILE);
    const ScStmt *for_loop=child(body,4,SC_STMT_FOR);
    const ScStmt *for_stop=child(for_loop->for_s.body,0,SC_STMT_IF);
    const ScStmt *dispatch=child(body,5,SC_STMT_SWITCH);
    REQUIRE(dispatch->switch_s.case_count==4 && dispatch->switch_s.cases[0].fallthrough);
    const ScStmt *scope=child(body,6,SC_STMT_BLOCK);
    const ScStmt *last=child(scope,0,SC_STMT_DEFER);
    const ScStmt *jump=child(scope,1,SC_STMT_IF);
    REQUIRE(jump->if_s.then_br->kind==SC_STMT_GOTO);
    defer_plan(jump->if_s.then_br,last);
    defer_plan(scope,last);
    cleanup[1]=child(last->defer_s.body,0,SC_STMT_EXPR)->expr.expr->span;
    const ScStmt *label=child(body,7,SC_STMT_LABEL);
    REQUIRE(label->label_s.stmt->kind==SC_STMT_RETURN &&
            jump->if_s.then_br->goto_s.label==label->label_s.label);
    const ScExpr *returned=label->label_s.stmt->ret.expr;
    REQUIRE(returned->kind==SC_EXPR_TERNARY);

    Route r={};
    uint64_t x=1, i=0;
    for (;;) {
        branch(&r,loop->while_s.cond,i<3);
        if (i==3) break;
        ++i;
        bool continued=conjunction(&r,skip->if_s.cond,(n&1)!=0,i==1);
        bool broken=false;
        if (!continued) {
            x+=i;
            broken=conjunction(&r,stop->if_s.cond,(n&2)!=0,i==2);
        }
        x=x*2+1;
        r.cleanups[r.cleanup_count++]=0;
        if (broken) break;
    }
    do {
        x+=3;
        --i;
        branch(&r,post->while_s.cond,i>0);
    } while (i>0);
    for (unsigned j=0;;++j) {
        branch(&r,for_loop->for_s.cond,j<2);
        if (j==2) break;
        if (conjunction(&r,for_stop->if_s.cond,(n&4)!=0,j==1)) break;
        x+=j+1;
    }
    for (unsigned c=0;c<3;++c) {
        const ScSwitchCase *k=&dispatch->switch_s.cases[c];
        REQUIRE(k->valid_value && k->value==(int64_t)c && r.count<128);
        r.branches[r.count]=k->span;
        r.taken[r.count++]=(n&3)==c;
        if ((n&3)==c) break;
    }
    if ((n&3)==0) x+=11;
    else if ((n&3)==1) x+=7;
    else if ((n&3)==2) x+=10;
    else x+=13;
    branch(&r,jump->if_s.cond,(n&8)!=0);
    if (!(n&8)) x+=9;
    x+=5;
    r.cleanups[r.cleanup_count++]=1;
    branch(&r,returned->ternary.cond,(n&16)!=0);
    r.value=x+((n&16)?2u:1u);
    return r;
}

static void check_mir(const ScMirFunc *fn,const Route *r,const ScSpan cleanup[2]) {
    unsigned block=0, cleanup_at=0, branch_at=0, return_count=0;
    for (unsigned fuel=0;fuel<256;++fuel) {
        REQUIRE(block<fn->block_count);
        const ScMirBlock *b=&fn->blocks[block];
        for (size_t j=0;j<b->stmt_count;++j) {
            const ScMirStmt *s=&b->stmts[j];
            if (s->kind==SC_MIR_RETURN_VAL) ++return_count;
            if (s->kind!=SC_MIR_WRITE_PLACE) continue;
            for (unsigned c=0;c<2;++c) if (s->span.offset==cleanup[c].offset) {
                REQUIRE(s->span.file_id==cleanup[c].file_id && cleanup_at<r->cleanup_count &&
                        r->cleanups[cleanup_at++]==c);
            }
        }
        if (b->term.kind==SC_TERM_RETURN) {
            REQUIRE(branch_at==r->count && cleanup_at==r->cleanup_count && return_count==1);
            return;
        }
        if (b->term.kind==SC_TERM_BRANCH) {
            REQUIRE(branch_at<r->count && b->term.span.offset==r->branches[branch_at].offset);
            block=r->taken[branch_at++]?b->term.target:b->term.false_target;
        } else {
            REQUIRE(b->term.kind==SC_TERM_GOTO);
            block=b->term.target;
        }
    }
    REQUIRE(false);
}

enum { MAX_REG=512, SLOT=128, MEMORY=(MAX_REG+1)*SLOT };
typedef struct ScalarMemory {
    unsigned char bytes[MEMORY], initialized[MEMORY], live[MEMORY];
    uint64_t values[MAX_REG];
    /* Each value is constant + slope * q for n = residue + 32*q. */
    uint64_t slope[MAX_REG], memory_slope[MEMORY/8], argument_slope;
    bool defined[MAX_REG];
    unsigned object_writes;
} ScalarMemory;

static uint64_t load_word(const ScalarMemory *m,uint64_t address,unsigned width) {
    REQUIRE(width>0 && width<=8 && address<=MEMORY-width);
    uint64_t value=0;
    for (unsigned k=0;k<width;++k) {
        REQUIRE(m->live[address+k] && m->initialized[address+k]);
        value|=(uint64_t)m->bytes[address+k]<<(8*k);
    }
    return value;
}
static void store_word(ScalarMemory *m,uint64_t address,unsigned width,uint64_t value) {
    REQUIRE(width>0 && width<=8 && address<=MEMORY-width);
    for (unsigned k=0;k<width;++k) {
        REQUIRE(m->live[address+k]);
        m->bytes[address+k]=(unsigned char)(value>>(8*k));
        m->initialized[address+k]=1;
    }
}
static uint64_t extend_word(uint64_t value,unsigned width,bool unsign) {
    REQUIRE(width==1||width==2||width==4||width==8);
    if (width==8) return value;
    uint64_t mask=(UINT64_C(1)<<(width*8))-1;
    value&=mask;
    if (!unsign&&(value>>(width*8-1))) value|=~mask;
    return value;
}

static void scalar_step(ScalarMemory *m,const ScLirInst *ins,uint64_t arg) {
    REQUIRE(!ins->trap_ovf && !ins->vector_lanes && !ins->is_f32 && !ins->sel.form &&
            !ins->arg_count && ins->dst2==SC_VREG_NONE);
    uint64_t a=0,b=0,value=0;
    if (ins->a!=SC_VREG_NONE) { REQUIRE(ins->a<MAX_REG && m->defined[ins->a]); a=m->values[ins->a]; }
    if (ins->b!=SC_VREG_NONE) { REQUIRE(ins->b<MAX_REG && m->defined[ins->b]); b=m->values[ins->b]; }
    switch (ins->op) {
        case LIR_CONST: value=(uint64_t)ins->imm; break;
        case LIR_ARG:
            REQUIRE(ins->imm==0 && ins->loc.file==SC_ABI_GPR && ins->loc.width==8);
            value=arg; break;
        case LIR_COPY: value=a; break;
        case LIR_EXTEND: value=extend_word(a,ins->size_bytes,ins->is_unsigned); break;
        case LIR_ADD: value=a+b; break;
        case LIR_SUB: value=a-b; break;
        case LIR_MUL: value=a*b; break;
        case LIR_AND: value=a&b; break;
        case LIR_OR: value=a|b; break;
        case LIR_XOR: value=a^b; break;
        case LIR_SHL: REQUIRE(b<64); value=a<<b; break;
        case LIR_SHR: REQUIRE(b<64); value=a>>b; break;
        case LIR_NEG: value=0-a; break;
        case LIR_NOT: value=!a; break;
        case LIR_CMP_EQ: value=a==b; break;
        case LIR_CMP_NE: value=a!=b; break;
        case LIR_CMP_LT: value=(int64_t)a<(int64_t)b; break;
        case LIR_CMP_LE: value=(int64_t)a<=(int64_t)b; break;
        case LIR_CMP_GT: value=(int64_t)a>(int64_t)b; break;
        case LIR_CMP_GE: value=(int64_t)a>=(int64_t)b; break;
        case LIR_UCMP_LT: value=a<b; break;
        case LIR_UCMP_LE: value=a<=b; break;
        case LIR_UCMP_GT: value=a>b; break;
        case LIR_UCMP_GE: value=a>=b; break;
        case LIR_ALLOCA:
            REQUIRE(ins->dst<MAX_REG && ins->imm>0 && ins->imm<=SLOT && ins->stack_align<=SLOT);
            value=(ins->dst+1)*SLOT;
            memset(m->live+value,1,(size_t)ins->imm);
            memset(m->initialized+value,0,(size_t)ins->imm);
            break;
        case LIR_LOAD: value=extend_word(load_word(m,a,ins->size_bytes),ins->size_bytes,ins->is_unsigned); break;
        case LIR_STORE:
            if (a<SLOT) ++m->object_writes;
            store_word(m,a,ins->size_bytes,b);
            break;
        default: fprintf(stderr,"unsupported control LIR operation %s\n",sc_lir_op_name(ins->op)); REQUIRE(false);
    }
    uint64_t x=ins->a==SC_VREG_NONE?0:m->slope[ins->a];
    uint64_t y=ins->b==SC_VREG_NONE?0:m->slope[ins->b];
    uint64_t slope=0;
    switch (ins->op) {
        case LIR_ARG: slope=m->argument_slope; break;
        case LIR_COPY: slope=x; break;
        case LIR_LOAD:
            REQUIRE(!x && !(a%8) && ins->size_bytes==8);
            slope=m->memory_slope[a/8]; break;
        case LIR_STORE:
            REQUIRE(!x && !(a%8) && ins->size_bytes==8);
            m->memory_slope[a/8]=y; break;
        case LIR_ADD: slope=x+y; break;
        case LIR_SUB: slope=x-y; break;
        case LIR_MUL: REQUIRE(!x || !y); slope=x*b+y*a; break;
        case LIR_AND:
            REQUIRE((!x && !y) || (!y && b<32 && !(x%32)) || (!x && a<32 && !(y%32)));
            break;
        default: REQUIRE(!x && !y);
    }
    if (ins->dst!=SC_VREG_NONE) {
        REQUIRE(ins->dst<MAX_REG);
        m->slope[ins->dst]=slope;
        m->values[ins->dst]=value; m->defined[ins->dst]=true;
    }
}

static uint64_t check_lir(const ScLirFunc *fn,unsigned n,bool destructor) {
    REQUIRE(fn->vreg_count<MAX_REG && fn->param_count==1);
    ScalarMemory *m=calloc(1,sizeof *m);
    REQUIRE(m);
    uint64_t arg=n;
    m->argument_slope=destructor?0:32;
    if (destructor) {
        arg=8;
        memset(m->live+arg,1,8);
        store_word(m,arg,8,n);
        m->memory_slope[arg/8]=32;
    }
    unsigned b=0;
    uint64_t observed=0;
    bool returned=false;
    for (unsigned fuel=0;fuel<512;++fuel) {
        REQUIRE(b<fn->block_count);
        const ScLirBlock *block=&fn->blocks[b];
        for (size_t k=0;k<block->inst_count;++k)
            if (!block->insts[k].is_dead) scalar_step(m,&block->insts[k],arg);
        ScLirTerm term=block->term;
        if (term.kind==LIR_TERM_JMP) { b=term.target; continue; }
        if (term.kind==LIR_TERM_JNZ) {
            REQUIRE(term.cond<MAX_REG && m->defined[term.cond]);
            REQUIRE(!m->slope[term.cond]);
            b=m->values[term.cond]?term.target:term.false_target;
            continue;
        }
        REQUIRE(term.kind==LIR_TERM_RET);
        if (destructor) {
            REQUIRE(term.ret_val==SC_VREG_NONE && m->object_writes==1);
            observed=load_word(m,arg,8);
            REQUIRE(m->memory_slope[arg/8]==(n&1?96u:32u));
        } else {
            REQUIRE(term.ret_val<MAX_REG && m->defined[term.ret_val] && m->object_writes==0);
            REQUIRE(!m->slope[term.ret_val]);
            observed=m->values[term.ret_val];
        }
        returned=true;
        break;
    }
    REQUIRE(returned);
    free(m);
    return observed;
}

typedef struct Observation {
    const ScInterner *intern;
    Route routes[32];
    unsigned seen[2];
    FILE *artifact;
} Observation;

static void observe(const ScLirFunc *fn,Observation *context,bool after) {
    const char *name=sc_intern_str(context->intern,fn->name);
    bool destructor=!strcmp(name,"clean");
    if (!destructor && strcmp(name,"control")) return;
    REQUIRE(!(context->seen[destructor]&(1u<<after)));
    context->seen[destructor]|=1u<<after;
    fprintf(context->artifact,"%s %d %u %u\n",name,after,fn->vreg_count,fn->block_count);
    for (unsigned b=0;b<fn->block_count;++b) {
        const ScLirBlock *block=&fn->blocks[b];
        fprintf(context->artifact,"block %u\n",b);
        for (size_t i=0;i<block->inst_count;++i) {
            const ScLirInst *s=&block->insts[i];
            fprintf(context->artifact,"%s %u %u %u %lld %u %u %d %d %u\n",sc_lir_op_name(s->op),
                s->dst,s->a,s->b,(long long)s->imm,s->size_bytes,s->stack_align,s->is_unsigned,s->is_dead,s->location.span.offset);
        }
        fprintf(context->artifact,"term %u %u %u %u %u\n",(unsigned)block->term.kind,block->term.cond,
            block->term.target,block->term.false_target,block->term.ret_val);
    }
    for (unsigned n=0;n<32;++n) {
        uint64_t expected=destructor?(n&1?n*3+1:n+2):context->routes[n].value;
        uint64_t actual=check_lir(fn,n,destructor);
        if (actual!=expected) fprintf(stderr,"%s phase %d input %u observed %llu expected %llu\n",name,after,n,
            (unsigned long long)actual,(unsigned long long)expected);
        REQUIRE(actual==expected);
    }
}
static void before_fold(const ScLirFunc *fn,size_t index,bool after,void *context) {
    (void)index;
    if (!after) observe(fn,context,false);
}
static void final_pass(const ScLirFunc *fn,size_t index,ScLirPassKind pass,void *context) {
    (void)index;
    if (pass==SC_LIR_ROTATE) observe(fn,context,true);
}

#include "authority_cases.h"
#include "storage_cases.h"
#include "origin_cases.h"
#include "root_cases.h"
#include "call_cases.h"
#include "destructor_cases.h"
#include "surviving_cases.h"
#include "frontend_model.h"
#include "expression_model.h"
#include "statement_model.h"
#include "simulation_model.h"
#include "primitive_cases.h"
#include "general.h"
int main(int argc,char **argv) {
    if(argc==4&&!strcmp(argv[1],"--general-replay")){gd_run(argv[2],argv[3],false);return 0;}
    if(argc==4&&!strcmp(argv[1],"--general-derive")){
        gd_run(argv[2],argv[3],true);
        gd_run(argv[2],argv[3],false);
        return 0;
    }
    if(argc==2&&!strcmp(argv[1],"--general")){pr_generate();gd_tests();return 0;}
    if(argc==2&&!strcmp(argv[1],"--primitive")){pr_tests();return 0;}
    if(argc==2&&!strcmp(argv[1],"--primitive-benchmark")){pr_run(nullptr,false,true);return 0;}
    if(argc==3&&!strcmp(argv[1],"--primitive-replay")){pr_run(argv[2],false,false);return 0;}
    REQUIRE(argc==1);
    frontend_preservation();
    expression_tests();
    statement_tests();
    simulation_tests();
    pr_tests();
    gd_tests();
    authority_cases();
    storage_cases();
    origin_cases();
    root_cases();
    call_cases();
    destructor_cases();
    destructor_execution();
    survivor_cases();
    survivor_trace();
    Result alias=run_command((const char *[]){"build/safec23","check","verification/summary_replacement.sc",nullptr});
    REQUIRE(alias.status==1 && strstr(alias.err.data,"error[SC0401]: cannot pass aliasing borrows"));
    free_result(alias);
    Result compiled=run_command((const char *[]){"build/safec23","build","--backend=native","--no-review",
        "verification/summary_replace_one.sc","-o","build/tests/summary-replacement",nullptr});
    REQUIRE(compiled.status==0);
    free_result(compiled);
    Result replaced=run_command((const char *[]){"build/tests/summary-replacement",nullptr});
    REQUIRE(replaced.status==2&&!replaced.out.size&&!replaced.err.size);
    free_result(replaced);
    puts("PASS summary replacement: alias rejected, single argument returned new binding, exit 2");
    static const char fixture[]="verification/lifetime_control.sc";
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    const ScFrontendSource source={.path=fixture};
    ScFrontend fe;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&source,.source_count=1,.target=&target,.diagnostics=stderr});
    REQUIRE(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    const ScDecl *control=nullptr,*clean=nullptr;
    const ScMirFunc *mir=nullptr;
    for (size_t i=0;i<fe.tu.decl_count;++i) {
        const ScDecl *decl=fe.tu.decls[i];
        if (decl->kind!=SC_DECL_FUNC || !decl->func.body) continue;
        const char *name=sc_intern_str(&fe.intern,decl->name);
        if (!strcmp(name,"control")) control=decl;
        if (!strcmp(name,"clean")) clean=decl;
    }
    for (size_t i=0;i<fe.mir.func_count;++i)
        if (!strcmp(sc_intern_str(&fe.intern,fe.mir.funcs[i].name),"control")) mir=&fe.mir.funcs[i];
    REQUIRE(control && clean && mir && control->func.param_count==1 && clean->func.param_count==1);
    const ScStmt *body=control->func.body;
    FILE *mir_file=fopen("build/tests/lifetime-control.mir","wb");
    REQUIRE(mir_file);
    for (unsigned b=0;b<mir->block_count;++b) {
        const ScMirBlock *block=&mir->blocks[b];
        fprintf(mir_file,"block %u\n",b);
        for (size_t j=0;j<block->stmt_count;++j) {
            const ScMirStmt *s=&block->stmts[j];
            fprintf(mir_file,"stmt %u %u %u %u %u %u\n",(unsigned)s->kind,s->span.offset,
                    s->src.local,s->dst.local,s->src.field_depth,s->dst.field_depth);
        }
        fprintf(mir_file,"term %u %u %u %u\n",(unsigned)block->term.kind,block->term.span.offset,
                block->term.target,block->term.false_target);
    }
    REQUIRE(fclose(mir_file)==0);
    FILE *traces=fopen("build/tests/lifetime-control.trace","wb");
    REQUIRE(traces);
    Observation context={.intern=&fe.intern,.artifact=fopen("build/tests/lifetime-control.lir","wb")};
    REQUIRE(context.artifact);
    for (unsigned n=0;n<32;++n) {
        ScSpan spans[2];
        context.routes[n]=source_route(body,n,spans);
        AstState state={.fuel=4096,.parameter=control->func.params[0].name};
        state.defer_bodies[0]=child(child(body,2,SC_STMT_WHILE)->while_s.body,0,SC_STMT_DEFER)->defer_s.body;
        state.defer_bodies[1]=child(child(body,6,SC_STMT_BLOCK),0,SC_STMT_DEFER)->defer_s.body;
        ast_declare(&state,control->func.params[0].name,n);
        REQUIRE(ast_statement(&state,body)==AstReturn && state.result==context.routes[n].value &&
                state.cleanup_count==context.routes[n].cleanup_count);
        for (unsigned i=0;i<state.cleanup_count;++i) REQUIRE(state.cleanups[i]==context.routes[n].cleanups[i]);
        AstState effect={.fuel=256,.destructor=true,.parameter=clean->func.params[0].name,
                         .member=sc_intern(&fe.intern,"value"),.object=n};
        ast_effect_partition(&effect,clean->func.body);
        REQUIRE(ast_statement(&effect,clean->func.body)==AstNormal && effect.object_writes==1 &&
                effect.object==(n&1?n*3+1:n+2));
        check_mir(mir,&context.routes[n],spans);
        fprintf(traces,"%u result=%llu destructor-field=%llu cleanup",n,
                (unsigned long long)state.result,(unsigned long long)effect.object);
        for (unsigned i=0;i<state.cleanup_count;++i) fprintf(traces," %u",state.cleanups[i]);
        fputs(" branches",traces);
        for (size_t i=0;i<context.routes[n].count;++i)
            fprintf(traces," %u:%d",context.routes[n].branches[i].offset,context.routes[n].taken[i]);
        fputc('\n',traces);
    }
    REQUIRE(fclose(traces)==0);
    ScNativeImage image;
    char error[256];
    ScNativeStatus status=sc_native_compile(&fe.arena,&fe.intern,&fe.diag,&fe.sema,&fe.tu,
        &(ScNativeOptions){.observe_first_fold=before_fold,.observe_optimization_pass=final_pass,
            .observation_context=&context},&image,error,sizeof error);
    if (status!=SC_NATIVE_OK) fprintf(stderr,"%s\n",error);
    REQUIRE(status==SC_NATIVE_OK && context.seen[0]==3 && context.seen[1]==3);
    REQUIRE(fclose(context.artifact)==0);
    const char *path="build/tests/lifetime-control";
    REQUIRE(sc_native_write_executable(&image,&target,&fe.intern,&fe.sources,false,path));
    Result run=run_command((const char *[]) {path,nullptr});
    char expected[1024]={};
    size_t length=0;
    for (unsigned n=0;n<32;++n) {
        int count=snprintf(expected+length,sizeof expected-length,"%llu\n",(unsigned long long)context.routes[n].value);
        REQUIRE(count>0 && (size_t)count<sizeof expected-length);
        length+=(size_t)count;
    }
    REQUIRE(run.status==0 && run.err.size==0 && run.out.size==length && !memcmp(expected,run.out.data,length));
    free_result(run);
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
    puts("PASS affine Word64 control and destructor LIR partitions");
    puts("PASS general control subject: 32 AST-MIR routes, 64 LIR control and 64 destructor observations, linked execution");
}
