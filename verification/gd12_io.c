#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Exercise the actual inline header with short transfers and errors after
 * successful flush and consumption. The file contents are observed separately. */
static size_t bound;
static bool flush_failure, close_failure;
static size_t short_write(const void *p, size_t size, size_t count, FILE *stream) {
    return fwrite(p,size,count < bound ? count : bound,stream);
}
static int flush_result(FILE *stream) {
    if (fflush(stream)) return EOF;
    return flush_failure ? EOF : 0;
}
static int close_result(FILE *stream) {
    if (fclose(stream)) exit(4);
    return close_failure ? EOF : 0;
}
#define fwrite short_write
#define fflush flush_result
#define fclose close_result
#include "safec23.h"
#undef fclose
#undef fflush
#undef fwrite

/* Lower only this test process soft limit. Keep the hard limit and restore
 * the soft limit before publishing any evidence. */
static void limited_write(rlim_t limit) {
    struct rlimit prior;
    struct stat state_stat;
    FILE **slot=sc_fd_table_slot(3);
    _Atomic(uint32_t) *state=sc_fd_state_slot(3);
    *slot=tmpfile();
    if (!*slot || !state || getrlimit(RLIMIT_FSIZE,&prior) || prior.rlim_cur<limit) exit(4);
    atomic_store(state, 2U);
    struct rlimit restricted=prior;
    restricted.rlim_cur=limit;
    flush_failure=close_failure=false;
    bound=7;
    if (setrlimit(RLIMIT_FSIZE,&restricted)) exit(4);
    int64_t result=sc_write_fd(3,(const uint8_t *)"abcdefg",7);
    if (fstat(fileno(*slot),&state_stat)) exit(4);
    int closed=sc_close_fd(3);
    if (*slot || atomic_load(state)!=0U || setrlimit(RLIMIT_FSIZE,&prior)) exit(4);
    printf("limit %llu %lld %lld %d\n",(unsigned long long)limit,(long long)result,
           (long long)state_stat.st_size,closed);
}

int main(void) {
    static const uint8_t data[]="abcdefg";
    for (bound=0;bound<sizeof data;++bound) {
        for (unsigned outcome=0;outcome<4;++outcome) {
            flush_failure=outcome&1;
            close_failure=outcome&2;
            FILE **slot=sc_fd_table_slot(3);
            _Atomic(uint32_t) *state=sc_fd_state_slot(3);
            *slot=tmpfile();
            if (!*slot || !state) return 4;
            atomic_store(state, 2U);
            int64_t result=sc_write_fd(3,data,sizeof data-1);
            long visible=ftell(*slot);
            if (fseek(*slot,0,SEEK_SET)) return 4;
            uint8_t buffer[9];
            memset(buffer,'_',sizeof buffer);
            buffer[8]=0;
            int64_t read_count=sc_read_fd(3,buffer,8);
            int closed=sc_close_fd(3);
            if (*slot || atomic_load(state)!=0U) return 1;
            int retry=sc_close_fd(3);
            int64_t stale=sc_read_fd(3,buffer,8);
            printf("%zu %u %lld %ld %lld %s %d %d %lld\n",bound,outcome,
                   (long long)result,visible,(long long)read_count,(char *)buffer,
                   closed,retry,(long long)stale);
        }
    }
    if (fflush(stdout) || signal(SIGXFSZ,SIG_IGN)==SIG_ERR) return 4;
    limited_write(0);
    limited_write(3);
    limited_write(7);
    return fflush(stdout) ? 4 : 0;
}
