#define _XOPEN_SOURCE 700
#include "test_process.h"
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <signal.h>
#include <inttypes.h>
#include <sys/wait.h>

/* Exercise the real launch and drain paths in isolated test processes.
 * Only this copy sees a clock jump. The outer guard uses the real clock. */
#include <sys/statvfs.h>
static bool delay_setup, delay_between, synced, drained;
static unsigned observations, final_stamp;
static int test_sample(const char *path,struct statvfs *s) {
    int rc=statvfs(path,s);
    if (synced) ++observations;
    return rc;
}
static int test_sync(int fd) {
    int result=fsync(fd);
    if (!result) synced=true;
    return result;
}
static pid_t test_wait(pid_t pid,int *status,int options) {
    /* Guarantee two observations even if the marker process already exited. */
    if (delay_between && !observations && (options&WNOHANG)) return 0;
    pid_t child=waitpid(pid,status,options);
    if (child<0 && errno==ECHILD) drained=true;
    return child;
}
static int test_clock(clockid_t clock,struct timespec *t) {
    if (clock_gettime(clock,t)) return -1;
    if (delay_setup && synced) t->tv_sec+=7;
    long delay=0;
    if (delay_between && observations) {
        /* Pause after the first observation, then inside the next one.
         * The post-times alone would report two gaps below 250 ms. */
        delay=observations==1 ? 120000000 : 220000000;
    } else if (!delay_setup && !delay_between && drained && ++final_stamp>=3) {
        delay=300000000; /* During the last pressure capture. */
    }
    t->tv_nsec+=delay;
    if (t->tv_nsec>=1000000000) { t->tv_nsec-=1000000000; t->tv_sec++; }
    return 0;
}
#define statvfs(...) test_sample(__VA_ARGS__)
#define fsync test_sync
#define waitpid test_wait
#define clock_gettime test_clock
#define main guard_entry
#include "storage_guard.c"
#undef main
#undef clock_gettime
#undef waitpid
#undef fsync
#undef statvfs

static void timing_cases(const char *program,const char *base) {
    const char *names[]={"late-setup","late-final","late-between"};
    bool passed=true;
    for (size_t i=0;i<sizeof names/sizeof *names;i++) {
        char log[PATH_MAX],side[PATH_MAX];
        REQUIRE(snprintf(log,sizeof log,"%s/%s",base,names[i])<PATH_MAX);
        REQUIRE(snprintf(side,sizeof side,"%s.pressure",log)<PATH_MAX);
        Result r=run_command((const char *[]){program,names[i],log,nullptr});
        Blob record=read_file(log);
        printf("%s status=%d\n%s",names[i],r.status,record.data);
        passed &= r.status==125 && strstr(record.data,"phase_status=125 ") &&
                  strstr(record.data,"cleanup=inspect ");
        if (i==0) {
            passed &= strstr(record.data,"refused before launch: stale admission") &&
                      !strstr(record.data,"timing child ran") && !strstr(record.data,"child_exit=");
        } else {
            passed &= strstr(record.data,"timing child ran") && strstr(record.data,"timing=0") &&
                      strstr(record.data,"child_exit=0 child_signal=0 stop=1 descendants=0 drained=1 ");
        }
        if (i==2) passed &= strstr(record.data,"samples=2 ")!=nullptr;
        if (r.status==125) {
            char *scratch=strstr(record.data,"scratch=");
            REQUIRE(scratch);
            scratch+=strlen("scratch=");
            scratch[strcspn(scratch," ")]=0;
            REQUIRE(!strncmp(scratch,log,strlen(log)) &&
                    !strncmp(scratch+strlen(log),".scratch.",9) && !rmdir(scratch));
        }
        free_result(r);
        free(record.data);
        REQUIRE(!unlink(side) && !unlink(log));
    }
    REQUIRE(passed);
}

static void boundaries(void);
static const char guard[] = "./build/tests/storage_guard";

static int phase(const char *mode, const char *sentinel) {
    const char *scratch = getenv("MEMSAFEC_SCRATCH");
    REQUIRE(scratch && !chdir(scratch));
    REQUIRE(umask(0077) == 0027);
    if (!strcmp(mode,"timing-child")) { puts("timing child ran"); return 0; }
    if (!strcmp(mode,"stubborn")) { REQUIRE(signal(SIGTERM,SIG_IGN)!=SIG_ERR); pause(); return 1; }
    if (!strcmp(mode,"child125")) return 125;
    if (!strcmp(mode,"substitute")) {
        REQUIRE(!unlink(sentinel));
        write_file(sentinel,"replacement");
        return 0;
    }
    if (!strcmp(mode,"timed")) { pause(); return 1; }
    if (!strncmp(mode,"writer",6)) {
        pid_t child=fork();
        REQUIRE(child>=0);
        if (child) return !strcmp(mode,"writer-timeout")?124:0;
        if (strcmp(mode,"writer-group")) REQUIRE(!setpgid(0,0));
        nanosleep(&(struct timespec){.tv_nsec=300000000},nullptr);
        _exit(!strcmp(mode,"writer-ok")?0:17);
    }
    if (!strcmp(mode,"nested")) {
        pid_t supervisor=getppid();
        pid_t child=fork();
        REQUIRE(child>=0);
        if (!child) {
            REQUIRE(!setpgid(0,0) && signal(SIGTERM,SIG_IGN)!=SIG_ERR);
            REQUIRE(!kill(supervisor,SIGTERM));
            sleep(4);
            write_file("late","unsupervised");
            _exit(1);
        }
        pause();
        return 1;
    }
    if (!strcmp(mode, "empty")) return 0;
    if (!strcmp(mode, "unmarked")) {
        write_file("zero", "");
        return 0;
    }
    REQUIRE(!mkdir("nested", 0700));
    REQUIRE(!symlink(sentinel, "nested/link"));
    write_file("nested/data", "temporary\n");
    if (!strcmp(mode,"hardlink")) REQUIRE(!link("nested/data","nested/linked"));
    write_file(".evidence-retained", !strcmp(mode,"partial")?"incomplete":"");
    if (!strcmp(mode, "git")) write_file(".git", "protected");
    puts("evidence outside scratch");
    if (!strcmp(mode,"interrupt")) { REQUIRE(!kill(getppid(),SIGTERM)); pause(); }
    return !strcmp(mode, "failure") ? 17 : 0;
}

int main(int argc, char **argv) {
    if (argc==3 && (!strcmp(argv[1],"late-setup") || !strcmp(argv[1],"late-final") || !strcmp(argv[1],"late-between"))) {
        delay_setup=!strcmp(argv[1],"late-setup");
        delay_between=!strcmp(argv[1],"late-between");
        char *command[]={argv[0],"1",argv[2],argv[0],"timing-child",argv[2],nullptr};
        return guard_entry(6,command);
    }
    if (argc == 3) return phase(argv[1], argv[2]);
    boundaries();
    char path[] = "build/tests/guard-test.XXXXXX";
    char base[PATH_MAX], sentinel[PATH_MAX], log[PATH_MAX];
    REQUIRE(mkdtemp(path) && realpath(path, base));
    REQUIRE(snprintf(sentinel, sizeof sentinel, "%s/sentinel", base) < PATH_MAX);
    write_file(sentinel, "preserve");
    umask(0027);
    timing_cases(argv[0],base);
    const struct { const char *mode; int status; } cases[] = {
        {"refused", 125}, {"empty", 0}, {"success", 0}, {"unmarked", 125},
        {"failure", 17}, {"git", 125}, {"interrupt",125}, {"partial",125}, {"nested",125},
        {"writer-ok",0},{"writer-group",125},{"writer-fail",125},{"writer-timeout",125},
        {"child125",125},{"timed",124},{"substitute",125},{"stubborn",125},{"hardlink",125}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        const char *mode = cases[i].mode;
        REQUIRE(snprintf(log, sizeof log, "%s/%s", base, mode) < PATH_MAX);
        int alive[2];
        REQUIRE(!pipe(alive) && !fcntl(alive[0],F_SETFL,O_NONBLOCK));
        char stream[PATH_MAX];
        REQUIRE(snprintf(stream,sizeof stream,"%s.stdout",log)<PATH_MAX);
        Result r = run_command(i==16?
            (const char *[]){guard,"1",log,"timeout","--kill-after=1","1",argv[0],mode,sentinel,nullptr}:i==15?
            (const char *[]){guard,"1",log,"--capture",argv[0],mode,stream,nullptr}:i==14?
            (const char *[]){guard,"1",log,"timeout","1",argv[0],mode,sentinel,nullptr}:
            (const char *[]){guard, i ? "1" : "99999999", log,argv[0],mode,sentinel,nullptr});
        char end;
        REQUIRE(!close(alive[1]) && !read(alive[0],&end,1) && !close(alive[0]));
        REQUIRE(r.status == cases[i].status);
        free_result(r);
        Blob record = read_file(log);
        printf("%s\n%s", mode, record.data);
        char *scratch = strstr(record.data, "scratch=");
        if (i == 0) {
            REQUIRE(!scratch && strstr(record.data, "refused before launch"));
        } else {
            REQUIRE(scratch && strstr(record.data, "sampled_peak_delta="));
            if (i == 2) REQUIRE(strstr(record.data, "evidence outside scratch"));
            if (i==10 || i==11) REQUIRE(strstr(record.data,"adopted_exit=17 adopted_signal=0"));
            if (i==12) REQUIRE(strstr(record.data,"orphan=1") && strstr(record.data,"child_exit=124 "));
            if (i==13) REQUIRE(strstr(record.data,"child_exit=125 child_signal=0 stop=0 "));
            if (i==14) REQUIRE(strstr(record.data,"child_exit=124 child_signal=0 stop=0 "));
            if (i==16) REQUIRE(strstr(record.data,"child_exit=-1 child_signal=9 stop=1 ") && strstr(record.data,"adopted_exit=-1 adopted_signal=9"));
            scratch += strlen("scratch=");
            scratch[strcspn(scratch, " ")] = 0;
            REQUIRE(!strncmp(scratch, log, strlen(log)) &&
                    !strncmp(scratch + strlen(log), ".scratch.", 9));
            if (cases[i].status == 0) {
                REQUIRE(access(scratch, F_OK) && errno == ENOENT);
            } else {
                char cwd[PATH_MAX];
                REQUIRE(getcwd(cwd, sizeof cwd) && !chdir(scratch));
                if (i == 8) {
                    REQUIRE(strstr(scratch+strlen(scratch)+1,"descendants=1 drained=1") &&
                            access("late",F_OK) && errno==ENOENT);
                } else if (i == 3) REQUIRE(!unlink("zero"));
                else if (i<8 || !strcmp(mode,"hardlink")) {
                    if (!strcmp(mode,"hardlink")) REQUIRE(!unlink("nested/linked"));
                    if (i == 5) REQUIRE(!unlink(".git"));
                    REQUIRE(!unlink("nested/data") && !unlink("nested/link") &&
                            !rmdir("nested") && !unlink(".evidence-retained"));
                }
                REQUIRE(!chdir(cwd) && !rmdir(scratch));
            }
        }
        free(record.data);
        if (i==15) {
            REQUIRE(!unlink(stream));
            REQUIRE(snprintf(stream,sizeof stream,"%s.stderr",log)<PATH_MAX && !unlink(stream));
        }
        REQUIRE(!unlink(log));
        if (i) {
            REQUIRE(strlen(log)+sizeof ".pressure"<=sizeof log);
            strcat(log,".pressure");
            Blob samples=read_file(log);
            REQUIRE(strstr(samples.data,"allocation=non-btrfs") ||
                (strstr(samples.data,"allocation=admitted") &&
                 (i==6 || i==8 || i==12 || i==16 || strstr(samples.data,"psi_interval_us="))));
            free(samples.data);
            REQUIRE(!unlink(log));
        }
    }
    REQUIRE(snprintf(log,sizeof log,"%s/block",base)<PATH_MAX);
    char side[PATH_MAX];
    REQUIRE(snprintf(side,sizeof side,"%s.pressure",log)<PATH_MAX);
    write_file(side,"original");
    Result collision=run_command((const char *[]){guard,"1",log,argv[0],"empty",sentinel,nullptr});
    REQUIRE(collision.status==125);
    free_result(collision);
    Blob kept=read_file(side);
    REQUIRE(!strcmp(kept.data,"original") && !unlink(side) && !unlink(log));
    free(kept.data);
    Result reuse = run_command((const char *[]){guard, "1", sentinel, argv[0],
                                               "empty", sentinel, nullptr});
    REQUIRE(reuse.status == 125);
    free_result(reuse);
    Blob preserved = read_file(sentinel);
    REQUIRE(!strcmp(preserved.data, "preserve"));
    free(preserved.data);
    REQUIRE(!unlink(sentinel) && !rmdir(base));
    puts("storage guard checks passed");
}

static void boundaries(void) {
    uint64_t b;
    REQUIRE(current_sample(6000000001,5750000001,1));
    REQUIRE(!current_sample(6000000002,5750000002,1));
    REQUIRE(!current_sample(6000000001,5750000000,1));
    REQUIRE(!parse_gib("17179869184",&b) && parse_gib("17179869183",&b));
    REQUIRE(!room(UINT64_MAX,UINT64_MAX-1,b) && room(93*GIB,64*GIB,28*GIB));
    REQUIRE(!room(93*GIB-1,64*GIB,28*GIB));
    REQUIRE(within_budget(65*GIB,65*GIB) && !within_budget(65*GIB-1,65*GIB));
    Pressure a={.capacity=160*GIB,.data=90*GIB,.committed=50*GIB,.used=50*GIB,.meta=10*GIB,
        .occupied=3*GIB,.charged=4*GIB,.measured=true,.feature=true,.psi=true,
        .uptime=50,.io=5,.full=2,.pool=1,.held=1};
    REQUIRE(!admission(&a,nullptr,28*GIB));
    Pressure p=a;
#define REFUSE(field,value,msg) do { p=a; p.field=value; \
    const char *r=admission(&p,&a,28*GIB); REQUIRE(r && !strcmp(r,msg)); } while(0)
    REFUSE(meta,UINT64_MAX,"unknown accounting");
    REFUSE(recent,-1,"unknown accounting");
    REFUSE(recent,101,"unknown accounting");
    REFUSE(used,91*GIB,"unknown accounting");
    REFUSE(errors,1,"device error or global reserve in use");
    REFUSE(psi,false,"unknown accounting");
    REFUSE(measured,false,"unknown accounting");
    REFUSE(feature,false,"unknown accounting");
    REFUSE(grouped,true,"unknown accounting");
    a.groups=901;
    REFUSE(grouped,true,"unknown accounting");
    REFUSE(uptime,1,"counter reset");
    REFUSE(io,3,"counter reset");
    REFUSE(charged,6*GIB,"metadata burst");
    REFUSE(charged,9*GIB,"metadata");
    REFUSE(held,0,"device error or global reserve in use");
    REFUSE(data,91*GIB,"below target with pressure");
    a.capacity=130*GIB;
    REQUIRE(!admission(&a,nullptr,28*GIB));
    REFUSE(committed,70*GIB,"below target with pressure");
    REFUSE(recent,11,"below target with pressure");
    Pressure before=a;
    before.capacity=170*GIB;
    before.meta=24*GIB;
    before.occupied=16564764672;
    before.charged=17668308992;
    REQUIRE(!admission(&before,nullptr,GIB));
    p=before;
    p.charged=20746240000;
    REQUIRE(!admission(&p,&before,GIB));
    p.occupied+=2*GIB;
    REQUIRE(!strcmp(admission(&p,&before,GIB),"metadata burst"));
    before.occupied=16555769856;
    before.charged=18396069888;
    p=before;
    p.charged=20865974272;
    REQUIRE(!admission(&p,&before,GIB));
#undef REFUSE
}
