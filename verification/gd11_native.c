#define _POSIX_C_SOURCE 200809L
#include <limits.h>
#include "backend/native.h"
#include "driver/frontend.h"
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/resource.h>

/* Verification build only. A selected length becomes zero at the Linux
 * service boundary. All other lengths, addresses and result guards survive. */
static unsigned rejected_extent;
static bool lower_probe(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                        const ScTargetInfo *target, const ScSemaContext *sema,
                        const ScTranslationUnit *tu, ScLirProgram *program) {
    if (!sc_lir_lower(arena, intern, diag, target, sema, tu, program)) return false;
    if (!rejected_extent) return true;
    unsigned sites = 0;
    for (size_t f = 0; f < program->func_count; ++f) {
        ScLirFunc *fn = &program->funcs[f];
        for (size_t b = 0; b < fn->block_count; ++b) {
            ScLirBlock *block = &fn->blocks[b];
            for (size_t i = 0; i < block->inst_count; ++i) {
                ScLirInst call = block->insts[i];
                if (call.op != LIR_SYSCALL_MUNMAP) continue;
                REQUIRE(block->inst_count < SIZE_MAX / sizeof call - 3);
                REQUIRE(fn->vreg_count < UINT32_MAX - 3);
                uint32_t k = fn->vreg_count;
                fn->vreg_count += 3;
                size_t n = block->inst_count + 3;
                ScLirInst *p = realloc(block->insts, n * sizeof call);
                REQUIRE(p);
                block->insts = p;
                memmove(p+i+3, p+i, (block->inst_count-i)*sizeof call);
                block->inst_cap = block->inst_count = n;
                p[i] = (ScLirInst){.op=LIR_CONST, .dst=k, .imm=rejected_extent};
                p[i+1] = (ScLirInst){.op=LIR_CMP_NE, .dst=k+1, .a=call.b, .b=k};
                p[i+2] = (ScLirInst){.op=LIR_MUL, .dst=k+2, .a=call.b, .b=k+1};
                p[i+3].b = k+2;
                i += 3;
                ++sites;
            }
        }
    }
    return sites != 0;
}
#define sc_lir_lower lower_probe
#include "backend/native.c"
#undef sc_lir_lower

/* Map order is outer, inner, two growth claims, then a fresh generation
 * after reset. Compare only live mappings. The same address may recur. */
static void trace(char *log, bool early, unsigned fail) {
    const unsigned sizes[] = {65536,65536,73728,90112,65536,65536,65536,73728,90112};
    const char *order = fail ? "MMMMWUUU" : early ? "MMMMWUUUU" : "MMMMWUUUWMUWUWMMMMWUUUUW";
    unsigned long long base[9];
    unsigned stack[9], depth=0, count=0;
    bool trapped=false;
    for (char *line=strtok(log,"\n"); line; line=strtok(nullptr,"\n")) {
        if (trapped) {
            REQUIRE(!strncmp(line,"--- SIGTRAP",11) || strstr(line,target_trap_message(TEST_RUN_QEMU_A64)));
            continue;
        }
        if (!*order) {
            REQUIRE(strstr(line," exit_group(0)"));
            continue;
        }
        unsigned bytes;
        unsigned long long address;
        int result;
        switch (*order++) {
        case 'M':
            REQUIRE(count<9 && sscanf(line,"%*u mmap(NULL,%u,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0) = %llx",&bytes,&address)==2);
            REQUIRE(bytes==sizes[count] && address && address%4096==0 && address<=ULLONG_MAX-bytes);
            for (unsigned j=0;j<depth;++j) {
                unsigned id=stack[j];
                REQUIRE(base[id]+sizes[id]<=address || address+bytes<=base[id]);
            }
            base[count]=address;
            stack[depth++]=count++;
            break;
        case 'U': {
            REQUIRE(depth && sscanf(line,"%*u munmap(%llx,%u) = %d",&address,&bytes,&result)==3);
            unsigned id=stack[depth-1];
            REQUIRE(address==base[id]);
            if (sizes[id]==fail) {
                REQUIRE(!bytes && result==-1 && strstr(line,"errno=22 "));
                trapped=true;
            } else {
                REQUIRE(bytes==sizes[id] && !result);
                --depth;
            }
            break;
        }
        case 'W':
            REQUIRE(strstr(line," write(1,") && strstr(line,",1) = 1"));
            break;
        default: abort();
        }
    }
    REQUIRE(fail ? trapped : !depth && !*order);
}

int main(int argc, char **argv) {
    REQUIRE(argc==1 || (argc==2 && !strcmp(argv[1],"arm")));
    TestRunner runner = argc==1 ? TEST_RUN_DIRECT : TEST_RUN_QEMU_A64;
    REQUIRE(!setrlimit(RLIMIT_CORE, &(struct rlimit){0,0}));
    char dir[] = "build/drain.XXXXXX";
    REQUIRE(mkdtemp(dir));
    const unsigned extents[] = {0,90112,73728,65536};
    ScTargetInfo target;
    REQUIRE(sc_target_parse(argc==1?"x86_64-linux-gnu":"aarch64-linux-gnu", &target));
    ScFrontendSource source = {.path="verification/gd11.sc"};
    ScFrontend fe;
    sc_frontend_init(&fe, &(ScFrontendOptions){.sources=&source, .source_count=1,
                     .target=&target, .diagnostics=stderr});
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    for (unsigned mode=0; mode<2; ++mode) {
        for (unsigned i=0; i<4; ++i) {
            rejected_extent = extents[i];
            char path[128], error[256];
            snprintf(path, sizeof path, "%s/probe-%u-%u", dir, mode, i);
            ScNativeImage image;
            REQUIRE(sc_native_compile(&fe.arena,&fe.intern,&fe.diag,&fe.sema,&fe.tu,
                &(ScNativeOptions){.skip_optimizer=mode},&image,error,sizeof error)==SC_NATIVE_OK);
            REQUIRE(sc_native_write_executable(&image,&target,&fe.intern,&fe.sources,false,path));
            sc_native_image_destroy(&image);
            for (unsigned early=0; early<2; ++early) {
                Result result = runner==TEST_RUN_DIRECT ?
                    run_command_timeout((const char *[]){path,early?"early":nullptr,nullptr},30) :
                    run_command_timeout((const char *[]){"qemu-aarch64","-strace",path,early?"early":nullptr,nullptr},30);
                printf("native %u %u %u %d %s\n",mode,early,rejected_extent,result.status,result.out.data);
                REQUIRE(result.status==(i?target_trap_status(runner):0));
                if (runner==TEST_RUN_DIRECT) REQUIRE(!result.err.size);
                else trace(result.err.data,early,rejected_extent);
                REQUIRE(!strcmp(result.out.data, i||early?"D":"DRONDE"));
                free_result(result);
            }
        }
    }
    sc_frontend_destroy(&fe);
}
