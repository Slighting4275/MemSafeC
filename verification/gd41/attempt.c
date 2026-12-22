/* Guarded local evidence. Index selects a fixed command. An inspection
 * row is an output, never an input. One private root per campaign. */
#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static const char *const gates[]={"verify-proofs","verify-invariants","verify-semantics",
    "verify-backends","verify-optimizations","verify-coverage","safety-test",
    "verify-vector-targets","verify-cross-targets"};
typedef struct {char s[1024];} Path;
static void require_evidence(bool ok,const char *why) {
    if (!ok) {
        fprintf(stderr,"GD41 evidence rejected %s\n",why);
        exit(65);
    }
}
static Path path(const char *dir,const char *leaf) {
    Path p;
    int n=snprintf(p.s,sizeof p.s,"%s/%s",dir,leaf);
    REQUIRE(n>0 && (size_t)n<sizeof p.s);
    return p;
}
static void write_new(const char *dir,const char *leaf,const char *text) {
    FILE *f=fopen(path(dir,leaf).s,"wx");
    REQUIRE(f && fputs(text,f)>=0 && !fflush(f) && !fsync(fileno(f)) && !fclose(f));
}
static void same(const char *dir,const char *leaf,const char *text) {
    Blob b=read_file(path(dir,leaf).s);
    require_evidence(b.size==strlen(text) && !memcmp(b.data,text,b.size),leaf);
    free(b.data);
}
static void integrity(const char *dir,bool create) {
    const char *files[]={"launch","start","result","guard","guard.pressure","guard.stdout","guard.stderr"};
    const char *cmd[10]={"sha256sum"};
    Path names[7];
    for (unsigned i=0;i<7;i++) {
        names[i]=path(dir,files[i]);
        struct stat s;
        REQUIRE(!lstat(names[i].s,&s) && S_ISREG(s.st_mode) && s.st_nlink==1);
        cmd[i+1]=names[i].s;
    }
    Result r=run_command(cmd);
    REQUIRE(!r.status && !r.err.size && r.out.size);
    if (create) write_new(dir,"hashes",r.out.data);
    else same(dir,"hashes",r.out.data);
    free_result(r);
}
static int invoke(char **command) {
    pid_t child=fork();
    REQUIRE(child>=0);
    if (!child) { execv(command[0],command); _exit(126); }
    int s;
    pid_t p;
    do p=waitpid(child,&s,0); while (p<0 && errno==EINTR);
    REQUIRE(p==child && WIFEXITED(s));
    return WEXITSTATUS(s);
}
static uint64_t stamp(void) {
    struct timespec t;
    REQUIRE(!clock_gettime(CLOCK_REALTIME,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static bool complete(const char *dir,int guard) {
    Blob b=read_file(path(dir,"guard").s);
    const char *p=strstr(b.data,"\nchild_exit=");
    const char *scratch=strstr(b.data,"\nscratch=");
    Path prefix=path(dir,"guard.scratch.");
    unsigned descendants=0,samples=0;
    uint64_t gap=0;
    bool ok=!guard && scratch && !strncmp(scratch+9,prefix.s,strlen(prefix.s)) &&
        !strstr(scratch+1,"\nscratch=") && p && !strstr(p+1,"\nchild_exit=") && !strstr(b.data,"guard stop") &&
        sscanf(p,"\nchild_exit=0 child_signal=0 stop=0 descendants=%u drained=1 samples=%u max_gap_ns=%"SCNu64,
               &descendants,&samples,&gap)==3 && samples && gap<=250000000 &&
        strstr(p,"\nphase_status=0 sampled_peak_delta=") && strstr(p,"\ncleanup=complete removed_file_allocations=");
    free(b.data);
    return ok;
}
static void validate(const char *dir) {
    integrity(dir,false);
    uint64_t start,end;
    FILE *f=fopen(path(dir,"start").s,"r");
    REQUIRE(f && fscanf(f,"%"SCNu64,&start)==1 && !fclose(f));
    f=fopen(path(dir,"result").s,"r");
    char tail;
    REQUIRE(f && fscanf(f,"end=%"SCNu64" guard=0 complete=1%c",&end,&tail)==2 &&
            tail=='\n' && fgetc(f)==EOF && !ferror(f) && !fclose(f) && start && end>=start);
    require_evidence(complete(dir,0),"guard");
}
static char *launch(const char *dir,char **args,const char *build,const char *rev,const char *dist,
                    const char *gate,unsigned number,bool limited) {
    char *text=nullptr,cwd[1024];
    size_t n=0;
    FILE *s=open_memstream(&text,&n);
    struct stat st;
    REQUIRE(s && getcwd(cwd,sizeof cwd) && !stat(".",&st));
    fprintf(s,"%s\n%s %s %s\n%s %ju %ju\n%s %u retry=%u seconds=%s\n",dir,build,rev,dist,cwd,
        (uintmax_t)st.st_dev,(uintmax_t)st.st_ino,gate,number,number-1,limited?"300":"external");
    const char *keys[]={"PATH","TMPDIR","MEMSAFEC_RESERVE_GIB","QEMU_LOG","GD40_CADENCE_LOG",
        "GD29_SOURCE","GD29_REVIEW","GD37_CORPORA","VERIFY_CROSS","FILCC","MAKEFLAGS","LANG","LC_ALL"};
    for (size_t i=0;i<sizeof keys/sizeof *keys;i++) {
        const char *v=getenv(keys[i]);
        fprintf(s,"%s=%s\n",keys[i],v?v:"<unset>");
    }
    fputs("/opt/fil/bin/filcc -std=c23 -O2 -g -fdebug-compilation-dir=. -Wall -Wextra -Werror\n",s);
    if (limited) {
        char base[1024],archive[96];
        strcpy(base,args[0]);
        char *slash=strrchr(base,'/');
        REQUIRE(slash);
        *slash=0;
        snprintf(archive,sizeof archive,"safec23-%s.tar.gz",rev);
        Path source=path(base,"source-files.sha256"),tar=path(base,archive);
        Result r=run_command((const char *[]){"sha256sum",tar.s,source.s,args[0],nullptr});
        require_evidence(!r.status && !r.err.size && !strncmp(r.out.data,dist,64),"distribution");
        fputs(r.out.data,s);
        free_result(r);
        r=run_command((const char *[]){"sha256sum","--quiet","-c",source.s,
            "docs/verification/gd35/runtime.sha256",nullptr});
        REQUIRE(!r.status && !r.err.size);
        free_result(r);
        REQUIRE(strrchr(cwd,'/') && !strcmp(strrchr(cwd,'/')+1,build));
    }
    for (unsigned i=0;args[i];i++) {
        REQUIRE(!strpbrk(args[i],"\r\n\t"));
        fprintf(s,"%zu %s\n",strlen(args[i]),args[i]);
    }
    REQUIRE(!ferror(s) && !fclose(s) && n);
    return text;
}
/* run|verify ROOT BUILD REV DIST_SHA INDEX [ATTEMPT]
 * support ROOT BUILD REV DIST_SHA NAME PROGRAM [ARG ...] */
int main(int argc,char **argv) {
    REQUIRE(argc>=7);
    bool verify=!strcmp(argv[1],"verify"),support=!strcmp(argv[1],"support");
    REQUIRE(verify?argc==8:support?argc>=8:(!strcmp(argv[1],"run") && argc==7));
    const char *root=argv[2],*build=argv[3],*rev=argv[4],*dist=argv[5],*gate=argv[6];
    const char *hex="0123456789abcdef";
    REQUIRE(*root=='/' && !strpbrk(root," \n\t") && strlen(root)<320);
    REQUIRE(strlen(build)==1 && strchr("ABCTDX",*build));
    REQUIRE(strlen(rev)==40 && strspn(rev,hex)==40 && strlen(dist)==64 && strspn(dist,hex)==64);
    REQUIRE(*gate && strlen(gate)<80 && strspn(gate,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_")==strlen(gate));
    char variable[80];
    snprintf(variable,sizeof variable,"TRANSLATION_REV=%s",rev);
    char *args[420]={};
    Path guard=path(root,"guard");
    args[0]=guard.s;
    args[1]="12";
    args[3]="--capture";
    if (support) {
        REQUIRE(argc<420);
        for (int i=7;i<argc;i++) args[i-3]=argv[i];
    } else {
        REQUIRE(strlen(gate)==1 && *gate>='1' && *gate<='9' && strchr("ABC",*build));
        const char *forbidden[]={"MAKEFLAGS","MFLAGS","GNUMAKEFLAGS","MAKEFILES","MAKE","MAKEOVERRIDES",
            "BUILD_DIR","FILCC","CC","CFLAGS","TRANSLATION_REV"};
        for (size_t i=0;i<sizeof forbidden/sizeof *forbidden;i++)
            require_evidence(!getenv(forbidden[i]),"environment");
        gate=gates[*gate-'1'];
        args[4]="timeout"; args[5]="--kill-after=2"; args[6]="300"; args[7]="make";
        args[8]=!strcmp(gate,"verify-cross-targets")?"-j3":*build=='A'?"-j6":"-j4";
        args[9]=variable; args[10]=(char *)gate;
    }
    unsigned num=0;
    Path dir;
    char leaf[160];
    if (!verify) {
        snprintf(leaf,sizeof leaf,"%s-%s-XXXXXX",build,gate);
        dir=path(root,leaf);
        REQUIRE(mkdtemp(dir.s));
        /* Exclusive reservation survives a crash. Never relocate a transcript. */
        for (;;) {
            REQUIRE(++num<10000);
            snprintf(leaf,sizeof leaf,"%s-%s-%u",build,gate,num);
            if (!symlink(dir.s,path(root,leaf).s)) break;
            REQUIRE(errno==EEXIST);
        }
    } else {
        REQUIRE(strlen(argv[7])<=4 && strspn(argv[7],"0123456789")==strlen(argv[7]));
        num=(unsigned)strtoul(argv[7],nullptr,10);
        snprintf(leaf,sizeof leaf,"%s-%s-%u",build,gate,num);
        ssize_t n=readlink(path(root,leaf).s,dir.s,sizeof dir.s);
        require_evidence(num && n>0 && (size_t)n<sizeof dir.s,"reservation");
        dir.s[n]=0;
        snprintf(leaf,sizeof leaf,"%s-%s-",build,gate);
        Path prefix=path(root,leaf);
        size_t len=strlen(prefix.s);
        require_evidence((size_t)n==len+6 && !strncmp(dir.s,prefix.s,len) &&
            strspn(dir.s+len,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")==6,"location");
    }
    Path log=path(dir.s,"guard");
    args[2]=log.s;
    char *metadata=launch(dir.s,args,build,rev,dist,gate,num,!support);
    if (verify) {
        same(dir.s,"launch",metadata);
        validate(dir.s);
        printf("%s\t0 timeout --kill-after=2 300 make %s %s %s\n",dir.s,args[8],variable,gate);
    } else {
        printf("attempt %s %u\n",dir.s,num);
        REQUIRE(!fflush(stdout));
        write_new(dir.s,"launch",metadata);
        char info[128];
        snprintf(info,sizeof info,"%"PRIu64"\n",stamp());
        write_new(dir.s,"start",info);
        int rc=invoke(args);
        uint64_t end=stamp();
        bool ok=complete(dir.s,rc);
        snprintf(info,sizeof info,"end=%"PRIu64" guard=%d complete=%d\n",end,rc,ok);
        write_new(dir.s,"result",info);
        if (access(path(dir.s,"guard.stderr").s,F_OK)) return 125;
        integrity(dir.s,true);
        if (!ok) return rc?rc:125;
        validate(dir.s);
    }
    free(metadata);
    return fflush(stdout) || ferror(stdout);
}
