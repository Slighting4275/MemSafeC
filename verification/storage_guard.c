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

static int supervise(char **cmd, int log, int pressure, uint64_t capacity, uint64_t limit,
                     uint64_t *low) {
    struct sigaction action = {.sa_handler = interrupt};
    if (sigemptyset(&action.sa_mask) || sigaction(SIGINT, &action, nullptr) ||
        sigaction(SIGTERM, &action, nullptr) || sigaction(SIGHUP, &action, nullptr))
        return GUARD_ERROR;
    pid_t pid = fork();
    if (pid < 0) return GUARD_ERROR;
    if (!pid) {
        if (setpgid(0, 0) || dup2(log, STDOUT_FILENO) < 0 ||
            dup2(log, STDERR_FILENO) < 0) _exit(GUARD_ERROR);
        execvp(cmd[0], cmd);
        perror(cmd[0]);
        _exit(127);
    }
    if (setpgid(pid, pid) && errno != EACCES && errno != ESRCH) interrupted = SIGTERM;
    int status = 0;
    unsigned stopping = 0;
    unsigned ticks=0;
    for (;;) {
        uint64_t total, now;
        bool measured = space(&total, &now) && total == capacity;
        if (measured && now < *low) *low = now;
        pid_t done = waitpid(pid, &status, WNOHANG);
        if (done < 0 && errno != EINTR) return GUARD_ERROR;
        if (measured && now>=limit && !stopping && (done==pid || ++ticks==20)) {
            measured=monitor(pressure,capacity,now-limit);
            ticks=0;
        }
        if (interrupted || !measured || !within_budget(*low,limit) || stopping) {
            if (!stopping)
                dprintf(log, "\nguard stop signal=%d measured=%d low=%" PRIu64 "\n",
                        (int)interrupted, measured, *low);
            if (done == pid || ++stopping >= 10) {
                kill(-pid, SIGKILL);
                if (done != pid) {
                    kill(pid, SIGKILL);
                    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
                }
                return GUARD_ERROR;
            }
            kill(-pid, SIGTERM);
        }
        if (done == pid) {
            if (!kill(-pid, 0) || errno != ESRCH) {
                kill(-pid, SIGTERM);
                return GUARD_ERROR;
            }
            return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        }
        nanosleep(&(struct timespec){.tv_nsec = 250000000}, nullptr);
    }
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
    if (!space(&capacity, &start)) return GUARD_ERROR;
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
    umask(mask);
    uint64_t low = start;
    struct inventory items = {};
    int rc = supervise(argv + 3, log, pressure, capacity, limit, &low);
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
