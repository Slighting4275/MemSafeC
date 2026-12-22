/* Local phase supervisor. Only this invocation's fresh scratch is disposable. */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define GIB UINT64_C(1073741824)
#include "storage_pressure.h"
enum { GUARD_ERROR = 125 };
static volatile sig_atomic_t interrupted;

static void interrupt(int sig) {
    interrupted = sig;
}


static bool space(uint64_t *capacity, uint64_t *available) {
    struct statvfs fs;
    if (statvfs(".", &fs) || !fs.f_frsize || fs.f_bavail > fs.f_blocks ||
        fs.f_blocks > UINT64_MAX / fs.f_frsize) return false;
    *capacity = (uint64_t)fs.f_blocks * fs.f_frsize;
    *available = (uint64_t)fs.f_bavail * fs.f_frsize;
    return true;
}

/* First inspect the entire tree. Never follow links or traverse a Git tree.
 * No background writers, mounts or imported files are allowed in scratch. */
struct inventory {
    bool nonempty;
    uint64_t allocated;
};

static bool walk(int root, dev_t device, bool remove_files, struct inventory *items) {
    int fd = openat(root, ".", O_DIRECTORY | O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    DIR *dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        return false;
    }
    bool ok = true;
    while (ok) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            ok = !errno;
            break;
        }
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        items->nonempty = true;
        struct stat s;
        if (!strcmp(name, ".git") || fstatat(fd, name, &s, AT_SYMLINK_NOFOLLOW) ||
            s.st_dev != device) {
            ok = false;
            break;
        }
        if (S_ISDIR(s.st_mode)) {
            int sub = openat(fd, name, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
            if (sub < 0) {
                ok = false;
                break;
            }
            ok = walk(sub, device, remove_files, items);
            close(sub);
        } else if ((!S_ISREG(s.st_mode) && !S_ISLNK(s.st_mode)) || s.st_nlink != 1) {
            ok = false;
        }
        if (!ok) break;
        if (remove_files) ok = !unlinkat(fd, name, S_ISDIR(s.st_mode) ? AT_REMOVEDIR : 0);
        else items->allocated += (uint64_t)s.st_blocks * 512;
    }
    return !closedir(dir) && ok;
}

/* timeout and guest runners can start independent process groups. As a
 * Linux subreaper, wait for ECHILD even if the leader is already gone.
 * Only direct, as yet unreaped children can be signalled by pid here.
 * Killing a parent makes its remaining children eligible on the next pass. */
static bool signal_children(int sig) {
    FILE *f=fopen("/proc/thread-self/children","r");
    if (!f) return false;
    int child;
    bool ok=true;
    while (fscanf(f,"%d",&child)==1)
        if (child<=1 || (sig && kill(child,sig) && errno!=ESRCH)) ok=false;
    ok=ok && feof(f) && !ferror(f);
    return !fclose(f) && ok;
}

static uint64_t clock_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}

static bool on_time(uint64_t stamp,uint64_t last,uint64_t sampled,uint64_t *max_gap) {
    if (stamp>=last && stamp-last>*max_gap) *max_gap=stamp-last;
    return current_sample(stamp,last,sampled);
}

static int supervise(char **cmd, int log, int pressure, int out, int err, uint64_t capacity, uint64_t limit,
                     uint64_t *low, uint64_t admission_ns) {
    struct sigaction action = {.sa_handler = interrupt};
    if (sigemptyset(&action.sa_mask) || sigaction(SIGINT, &action, nullptr) ||
        sigaction(SIGTERM, &action, nullptr) || sigaction(SIGHUP, &action, nullptr))
        return GUARD_ERROR;
    if (prctl(PR_SET_CHILD_SUBREAPER,1ul,0ul,0ul,0ul) || !signal_children(0))
        return GUARD_ERROR;
    /* Neither setup nor the initial log sync refreshes the admission samples. */
    uint64_t last=admission_ns, sampled=admission_ns, max_gap=0;
    if (!on_time(clock_ns(),last,sampled,&max_gap)) {
        dprintf(log,"refused before launch: stale admission gap_ns=%"PRIu64"\n",max_gap);
        return GUARD_ERROR;
    }
    pid_t pid = fork();
    if (pid < 0) return GUARD_ERROR;
    if (!pid) {
        if (setpgid(0, 0) || dup2(out, STDOUT_FILENO) < 0 ||
            dup2(err, STDERR_FILENO) < 0) _exit(GUARD_ERROR);
        execvp(cmd[0], cmd);
        perror(cmd[0]);
        _exit(127);
    }
    if (setpgid(pid, pid) && errno != EACCES && errno != ESRCH) interrupted = SIGTERM;
    int status = 0;
    unsigned stopping=0, descendants=0, samples=0, lingering=0;
    bool finished=false, auxiliary_failed=false;
    for (;;) {
        bool drained=false, reaped=true;
        for (;;) {
            int value;
            pid_t done=waitpid(-1,&value,WNOHANG);
            if (done==0) break;
            if (done<0) {
                if (errno==EINTR) continue;
                drained=errno==ECHILD;
                if (!drained || !finished) reaped=false;
                break;
            }
            if (done==pid) { status=value; finished=true; }
            else {
                descendants++;
                if (dprintf(log,"\nadopted_exit=%d adopted_signal=%d\n",
                        WIFEXITED(value)?WEXITSTATUS(value):-1,
                        WIFSIGNALED(value)?WTERMSIG(value):0)<0 || value) auxiliary_failed=true;
            }
        }
        uint64_t total, now;
        /* Bound the distance between observations even when preempted
         * between statvfs and the timestamp following it. */
        uint64_t before=clock_ns();
        bool measured = space(&total, &now) && total == capacity;
        if (measured && now < *low) *low = now;
        uint64_t stamp=clock_ns();
        bool timing=on_time(stamp,last,sampled,&max_gap) && before>=last && stamp>=before;
        measured=measured && timing;
        last=before;
        samples++;
        if (measured && now>=limit && !stopping && (drained || stamp-sampled>=4900000000ULL)) {
            measured=monitor(pressure,capacity,now-limit);
            /* A drained group has no next poll to detect a blocked monitor.
             * Keep the statvfs timestamp as the origin of the next gap. */
            timing=on_time(clock_ns(),before,sampled,&max_gap);
            measured=measured && timing;
            sampled=stamp;
        }
        /* Allow already completing registry writers to exit under supervision.
         * This never changes the foreground command's deadline. */
        bool overdue=finished && !drained && (++lingering>=100 || status);
        if (interrupted || !measured || !within_budget(*low,limit) || stopping ||
            overdue || auxiliary_failed || !reaped) {
            if (!stopping)
                dprintf(log, "\nguard stop signal=%d measured=%d low=%" PRIu64
                        " orphan=%d grace=%d auxiliary=%d reaped=%d timing=%d\n",
                        (int)interrupted, measured, *low,overdue && status,
                        overdue && !status,auxiliary_failed,reaped,timing);
            int sig=++stopping>=20 ? SIGKILL : SIGTERM;
            if (!finished) kill(-pid,sig);
            if (!drained && !signal_children(sig)) dprintf(log,"child enumeration error\n");
        }
        if (drained) {
            int code=finished && WIFEXITED(status)?WEXITSTATUS(status):-1;
            int sig=finished && WIFSIGNALED(status)?WTERMSIG(status):0;
            if (dprintf(log,"\nchild_exit=%d child_signal=%d stop=%d descendants=%u drained=1 "
                        "samples=%u max_gap_ns=%"PRIu64"\n",code,sig,!!stopping,
                        descendants,samples,max_gap)<0 || stopping || !finished) return GUARD_ERROR;
            return sig ? 128+sig : code;
        }
        nanosleep(&(struct timespec){.tv_nsec = 100000000}, nullptr);
    }
}

static bool intact(int fd,char *path,const char *log,const char *suffix) {
    struct stat a,b;
    strcat(strcpy(path,log),suffix);
    return !fsync(fd) && !fstat(fd,&a) && !lstat(path,&b) && S_ISREG(b.st_mode) &&
        b.st_nlink==1 && a.st_dev==b.st_dev && a.st_ino==b.st_ino;
}

int main(int argc, char **argv) {
    const char *requested = getenv("MEMSAFEC_RESERVE_GIB");
    uint64_t budget, minimum = 0;
    if (argc < 4 || argv[2][0] != '/' || !parse_gib(argv[1], &budget) ||
        (requested && !parse_gib(requested, &minimum))) {
        fputs("usage: storage_guard EXTRA_GiB /absolute/new.log COMMAND [ARG ...]\n", stderr);
        return GUARD_ERROR;
    }
    uint64_t capacity, start;
    uint64_t admission_ns=clock_ns();
    if (!admission_ns || !space(&capacity, &start)) return GUARD_ERROR;
    uint64_t reserve = (capacity / (20 * GIB) + (capacity % (20 * GIB) != 0)) * GIB;
    if (reserve < 64 * GIB) reserve = 64 * GIB;
    if (reserve < minimum) reserve = minimum;
    mode_t mask = umask(0077);
    int log = open(argv[2], O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
    if (log < 0) {
        perror(argv[2]);
        return GUARD_ERROR;
    }
    struct stat here, record;
    if (stat(".", &here) || fstat(log, &record) || here.st_dev != record.st_dev ||
        dprintf(log, "capacity=%" PRIu64 " start=%" PRIu64 " reserve=%" PRIu64
                " budget=%" PRIu64 "\n", capacity, start, reserve, budget) < 0)
        return GUARD_ERROR;
    if (!room(start,reserve,budget)) {
        dprintf(log, "refused before launch\n");
        fputs("storage_guard: insufficient headroom, see phase log\n", stderr);
        return GUARD_ERROR;
    }
    char *path=malloc(strlen(argv[2])+sizeof ".pressure");
    if (!path) return GUARD_ERROR;
    strcat(strcpy(path,argv[2]),".pressure");
    int pressure=open(path,O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC,0600);
    struct stat telemetry;
    if (pressure<0 || fstat(pressure,&telemetry) || telemetry.st_dev!=here.st_dev || !identify(pressure) || !monitor(pressure,capacity,budget)) {
        dprintf(log,"refused before launch: pressure or missing telemetry\n");
        return GUARD_ERROR;
    }
    uint64_t limit = start - budget;
    const char suffix[] = ".scratch.XXXXXX";
    char *scratch = malloc(strlen(argv[2]) + sizeof suffix);
    if (!scratch) return GUARD_ERROR;
    strcat(strcpy(scratch, argv[2]), suffix);
    if (!mkdtemp(scratch)) return GUARD_ERROR;
    fprintf(stderr, "storage_guard: %s\n", scratch);
    int root = open(scratch, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    struct stat original, current, marker;
    if (root < 0 || fstat(root, &original) || original.st_dev != here.st_dev ||
        setenv("MEMSAFEC_SCRATCH", scratch, 1) ||
        dprintf(log, "scratch=%s limit=%" PRIu64 "\n", scratch, limit) < 0 || fsync(log))
        return GUARD_ERROR;
    bool capture=argc>4 && !strcmp(argv[3],"--capture");
    int out=log,err=log;
    char *stream=nullptr;
    if (capture) {
        stream=malloc(strlen(argv[2])+sizeof ".stdout");
        if (!stream) return GUARD_ERROR;
        out=open(strcat(strcpy(stream,argv[2]),".stdout"),O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,0600);
        err=open(strcat(strcpy(stream,argv[2]),".stderr"),O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,0600);
        if (out<0 || err<0) return GUARD_ERROR;
    }
    umask(mask);
    uint64_t low = start;
    struct inventory items = {};
    int rc = supervise(argv + (capture?4:3), log, pressure, out, err, capacity, limit, &low,admission_ns);
    if (capture && (!intact(out,stream,argv[2],".stdout") || !intact(err,stream,argv[2],".stderr") ||
                    close(out) || close(err))) rc=GUARD_ERROR;
    free(stream);
    if (fsync(pressure) || close(pressure)) rc=GUARD_ERROR;
    if (dprintf(log, "\nphase_status=%d sampled_peak_delta=%" PRIu64 "\n", rc, start-low) < 0 ||
        fsync(log) || interrupted) rc = GUARD_ERROR;
    bool cleaned = false;
    if (!rc && !lstat(path,&current) && current.st_ino==telemetry.st_ino &&
        current.st_dev==telemetry.st_dev && !lstat(argv[2], &current) && current.st_ino == record.st_ino &&
        current.st_dev == record.st_dev && !lstat(scratch, &current) &&
        original.st_dev == current.st_dev && original.st_ino == current.st_ino &&
        walk(root, original.st_dev, false, &items) &&
        (!items.nonempty ||
         (!fstatat(root, ".evidence-retained", &marker, AT_SYMLINK_NOFOLLOW) &&
          S_ISREG(marker.st_mode) && marker.st_size==0)) &&
        !interrupted && walk(root, original.st_dev, true, &items) && !rmdir(scratch))
        cleaned = true;
    if (!cleaned && !rc) rc = GUARD_ERROR;
    uint64_t final;
    if (!space(&capacity, &final) ||
        dprintf(log, "cleanup=%s removed_file_allocations=%" PRIu64 " final=%" PRIu64 "\n",
                cleaned ? "complete" : "inspect", cleaned ? items.allocated : 0, final) < 0 ||
        fsync(log) || close(log)) rc = GUARD_ERROR;
    close(root);
    free(scratch);
    free(path);
    return rc;
}
