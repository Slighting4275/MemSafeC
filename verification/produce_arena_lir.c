#define _POSIX_C_SOURCE 200809L
#include "backend/native.h"
#include "driver/frontend.h"
#include "evidence.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "arena_frontend_paths.h"

typedef struct Capture {
    const char *dir;
    const ScInterner *intern;
    unsigned observed;
    unsigned passes;
} Capture;

static void path_in(char path[EVIDENCE_PATH_CAPACITY], const char *dir, const char *name) {
    REQUIRE(evidence_path(path, EVIDENCE_PATH_CAPACITY, dir, name));
}

static FILE *open_output(const char *dir, const char *name) {
    char path[EVIDENCE_PATH_CAPACITY];
    path_in(path, dir, name);
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr);
    return file;
}

static bool supported_instruction(const ScLirInst *i) {
    if (i->dst2 != SC_VREG_NONE || i->trap_ovf || i->vector_lanes || i->vector_float ||
        i->lane_bytes || i->is_f32 || i->sel.form || i->sel.flags_only || i->sel.reads_index ||
        i->arg_count || i->ret_count || i->slice_descriptor) return false;
    switch (i->op) {
        case LIR_CONST: case LIR_COPY: case LIR_EXTEND:
        case LIR_ADD: case LIR_SUB: case LIR_MUL:
        case LIR_AND: case LIR_OR: case LIR_XOR:
        case LIR_SHL: case LIR_SHR: case LIR_SAR: case LIR_NEG: case LIR_NOT:
        case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT: case LIR_CMP_LE: case LIR_CMP_GT: case LIR_CMP_GE:
        case LIR_UCMP_LT: case LIR_UCMP_LE: case LIR_UCMP_GT: case LIR_UCMP_GE:
        case LIR_ALLOCA: case LIR_LOAD: case LIR_STORE:
        case LIR_SYSCALL_MMAP: case LIR_SYSCALL_MUNMAP: case LIR_TRAP:
            return true;
        default: return false;
    }
}

static bool write_function(FILE *file, const ScLirFunc *fn) {
    if (fn->param_count != 0 || sc_lir_has(fn, SC_LIR_VOLATILE_ACCESS)) return false;
    fprintf(file, "arena-lir-v1 %u %u\n",fn->vreg_count,fn->block_count);
    for (uint32_t b=0; b<fn->block_count; ++b) {
        const ScLirBlock *block=&fn->blocks[b];
        if (block->id != b || block->simd_tail_plus_one != 0) return false;
        fprintf(file,"BLOCK %zu\n",block->inst_count);
        for (size_t k=0; k<block->inst_count; ++k) {
            const ScLirInst *i=&block->insts[k];
            if (!supported_instruction(i)) {
                fprintf(stderr,"unsupported arena instruction %s, block %u, position %zu\n",sc_lir_op_name(i->op),b,k);
                return false;
            }
            unsigned flags=(i->is_unsigned?1u:0u)|(i->narrow_slot?2u:0u)|(i->mutable_def?4u:0u)|(i->keep_copy?8u:0u);
            fprintf(file,"%s %u %u %u %" PRIu64 "\nMETA %u %u %u %u\n",sc_lir_op_name(i->op),
                    i->dst,i->a,i->b,(uint64_t)i->imm,i->size_bytes,i->stack_align,flags,i->is_dead);
        }
        const ScLirTerm *t=&block->term;
        switch (t->kind) {
            case LIR_TERM_NONE: fputs("NONE\n",file); break;
            case LIR_TERM_JMP: fprintf(file,"JUMP %u\n",t->target); break;
            case LIR_TERM_JNZ: fprintf(file,"BRANCH %u %u %u\n",t->cond,t->target,t->false_target); break;
            case LIR_TERM_RET:
                if (t->ret_val2 != SC_VREG_NONE || t->ret_loc_count != 1 ||
                    t->ret_locs[0].file != SC_ABI_GPR || t->ret_locs[0].reg != 0 ||
                    t->ret_locs[0].from_mem || t->ret_locs[0].stack_off || t->ret_locs[0].mem_off) return false;
                fprintf(file,"RETURN %u %u\n",t->ret_val,t->ret_locs[0].width);
                break;
        }
    }
    return true;
}

static void capture(const ScLirFunc *fn, size_t index, bool after, void *context) {
    Capture *c=context;
    if (strcmp(sc_intern_str(c->intern,fn->name),"main") != 0) return;
    REQUIRE(index==0 && ((c->observed & (1u<<after))==0));
    c->observed |= 1u<<after;
    FILE *file=open_output(c->dir,after?"after.lir":"before.lir");
    REQUIRE(write_function(file,fn) && !ferror(file) && fclose(file)==0);
}

static void capture_pass(const ScLirFunc *fn,size_t index,ScLirPassKind pass,void *context) {
    static const char *const names[]={
        [SC_LIR_FIRST_FOLD]="pass-fold.lir",[SC_LIR_PROMOTE_STACK]="pass-promote.lir",
        [SC_LIR_FOLD_PROMOTED]="pass-refold.lir",[SC_LIR_INLINE_PASS]="pass-inline.lir",
        [SC_LIR_FOLD_INLINED]="pass-inline-fold.lir",[SC_LIR_PROMOTE_INLINED]="pass-inline-promote.lir",
        [SC_LIR_FOLD_REPROMOTED]="pass-inline-refold.lir",[SC_LIR_HOIST]="pass-hoist.lir",
        [SC_LIR_FOLD_HOISTED]="pass-hoist-fold.lir",[SC_LIR_ROTATE]="pass-rotate.lir"
    };
    Capture *c=context;
    REQUIRE(index==0 && strcmp(sc_intern_str(c->intern,fn->name),"main")==0 &&
            (unsigned)pass<sizeof names/sizeof names[0] && !(c->passes&(1u<<pass)));
    c->passes|=1u<<pass;
    FILE *file=open_output(c->dir,names[pass]);
    REQUIRE(write_function(file,fn) && !ferror(file) && fclose(file)==0);
}

static void expect(const char *const cmd[], int status) {
    Result r=run_command_timeout(cmd,30);
    if (r.status!=status) fprintf(stderr,"%s\n%s",r.out.data,r.err.data);
    REQUIRE(r.status==status);
    if (r.out.size) fputs(r.out.data,stdout);
    free_result(r);
}

static void copy_fixture(const char *source,const char *dir) {
    Blob b=read_file(source);
    FILE *out=open_output(dir,"source.sc");
    REQUIRE(fwrite(b.data,1,b.size,out)==b.size && fclose(out)==0);
    free(b.data);
}
static void mutate(const char *dir,const char *filename,const char *old,const char *replacement) {
    char path[EVIDENCE_PATH_CAPACITY], saved[EVIDENCE_PATH_CAPACITY];
    path_in(path,dir,filename);
    size_t n=strlen(path);
    REQUIRE(n+5<sizeof saved);
    memcpy(saved,path,n);
    memcpy(saved+n,".save",6);
    REQUIRE(rename(path,saved)==0);
    FILE *in=fopen(saved,"rb"), *out=fopen(path,"wb");
    REQUIRE(in!=nullptr && out!=nullptr);
    char line[256];
    unsigned changed=0;
    while (fgets(line,sizeof line,in)!=nullptr) {
        if (strcmp(line,old)==0) { REQUIRE(fputs(replacement,out)>=0); ++changed; }
        else REQUIRE(fputs(line,out)>=0);
    }
    REQUIRE(changed==1 && feof(in) && !ferror(in) && fclose(in)==0 && fclose(out)==0);
}
static void restore(const char *dir,const char *filename) {
    char path[EVIDENCE_PATH_CAPACITY], backup[EVIDENCE_PATH_CAPACITY];
    path_in(path,dir,filename);
    REQUIRE(snprintf(backup,sizeof backup,"%s.save",path)>0 && strlen(path)+5<sizeof backup);
    REQUIRE(rename(backup,path)==0);
}
static void replay(const char *dir,char **argv,int wanted) {
    REQUIRE(arena_lir_evidence(dir,argv[2],argv[0],argv[3],true));
    if (strcmp(argv[3],"unbound")==0) expect((const char *const[]){argv[1],dir,nullptr},wanted);
    else expect((const char *const[]){argv[1],"--bundle",dir,argv[2],argv[0],argv[3],nullptr},wanted);
}

int main(int argc,char **argv) {
    REQUIRE(argc==5);
    static const char fixture[]="verification/arena_lifecycle.sc";
    char root[]="build/arena-lir.XXXXXX";
    REQUIRE(mkdtemp(root)!=nullptr);
    copy_fixture(fixture,root);
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    const ScFrontendSource source={.path=fixture};
    ScFrontend fe;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&source,.source_count=1,.target=&target,.diagnostics=stderr});
    REQUIRE(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    check_client_frontend(&fe);
    Capture context={.dir=root,.intern=&fe.intern};
    ScNativeImage image;
    char error[256];
    const ScNativeStatus status=sc_native_compile(&fe.arena,&fe.intern,&fe.diag,&fe.sema,&fe.tu,
        &(ScNativeOptions){.observe_first_fold=capture,.observation_context=&context,
                           .observe_optimization_pass=capture_pass},&image,error,sizeof error);
    if (status!=SC_NATIVE_OK) fputs(error,stderr);
    REQUIRE(status==SC_NATIVE_OK && context.observed==3);
    REQUIRE(context.passes==((1u<<SC_LIR_FIRST_FOLD)|(1u<<SC_LIR_PROMOTE_STACK)|(1u<<SC_LIR_FOLD_PROMOTED)|
                            (1u<<SC_LIR_INLINE_PASS)|(1u<<SC_LIR_HOIST)|(1u<<SC_LIR_FOLD_HOISTED)|(1u<<SC_LIR_ROTATE)));
    char native[EVIDENCE_PATH_CAPACITY], driver[EVIDENCE_PATH_CAPACITY];
    path_in(native,root,"native-image");
    path_in(driver,root,"driver-image");
    REQUIRE(sc_native_write_executable(&image,&target,&fe.intern,&fe.sources,false,native));
    expect((const char *const[]){argv[2],"build","--backend=native","--no-review","-o",driver,fixture,nullptr},0);
    REQUIRE(evidence_same_file(native,driver));
    REQUIRE(evidence_same_file(driver,argv[4]));
    puts("PASS arena optimized artifact image matches linked lifecycle subject");
    expect((const char *const[]){driver,nullptr},0);
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
    replay(root,argv,0);
    /* Wrong folded value in the actual optimized projection. */
    mutate(root,"after.lir","CONST 9 4294967295 4294967295 18446744073709486079\n",
           "CONST 9 4294967295 4294967295 18446744073709486078\n");
    replay(root,argv,1);
    restore(root,"after.lir");
    /* Both sides agree on a changed release publication. Equality alone
     * cannot demonstrate correspondence to the independently specified
     * lifecycle. The complete drain-loop check must reject this pair. */
    mutate(root,"before.lir","STORE 4294967295 15 159 0\n","STORE 4294967295 18 159 0\n");
    mutate(root,"after.lir","STORE 4294967295 15 159 0\n","STORE 4294967295 18 159 0\n");
    replay(root,argv,1);
    restore(root,"before.lir");
    restore(root,"after.lir");
    /* Both representations agree on an incorrect map status predicate. */
    mutate(root,"before.lir","CMP_NE 7 1 6 0\n","CMP_EQ 7 1 6 0\n");
    mutate(root,"after.lir","CMP_NE 7 1 6 0\n","CMP_EQ 7 1 6 0\n");
    replay(root,argv,1);
    restore(root,"before.lir");
    restore(root,"after.lir");
    /* Invalid promotion, constant value and rotated control edge. */
    mutate(root,"pass-promote.lir","COPY 365 1 4294967295 0\n","COPY 366 1 4294967295 0\n");
    replay(root,argv,1);
    restore(root,"pass-promote.lir");
    mutate(root,"pass-hoist.lir","CONST 154 4294967295 4294967295 1\n","CONST 154 4294967295 4294967295 2\n");
    replay(root,argv,1);
    restore(root,"pass-hoist.lir");
    mutate(root,"pass-rotate.lir","BRANCH 380 25 26\n","BRANCH 380 26 25\n");
    replay(root,argv,1);
    restore(root,"pass-rotate.lir");
    /* Both snapshots agree, but choose the wrong scope transition or
     * return an incorrect value on the first early exit. */
    static const char *const changes[][2]={
        {"BRANCH 153 21 22\n","BRANCH 153 22 21\n"},
        {"CONST 154 4294967295 4294967295 1\n","CONST 154 4294967295 4294967295 3\n"}
    };
    for (unsigned i=0;i<2;i++) {
        mutate(root,"before.lir",changes[i][0],changes[i][1]);
        mutate(root,"after.lir",changes[i][0],changes[i][1]);
        replay(root,argv,1);
        restore(root,"before.lir");
        restore(root,"after.lir");
    }
    puts("PASS arena client negative controls: 2 rejected");
    REQUIRE(arena_lir_evidence(root,argv[2],argv[0],argv[3],true));
    puts("PASS arena LIR composition negative controls: 6 rejected");
    printf("Production arena LIR artifacts in %s\n",root);
}
