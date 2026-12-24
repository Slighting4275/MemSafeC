#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Closed syntax, open input values. Reject any unrecognized operation.
 * Decode the result tests, branch combinators and slot state transition. */
typedef struct {
    bool read_or, write_or, flush_success, retain, invert_close;
} Program;

static bool take(const char **s,const char *literal) {
    size_t n=strlen(literal);
    if (strncmp(*s,literal,n)) return false;
    *s+=n;
    return true;
}

static bool take_i64_max(const char **s) {
    const char *p=*s;
    bool paren=*p=='(';
    if (paren) p++;
    char *end=nullptr;
    unsigned long long v=strtoull(p,&end,0);
    if (end==p || v!=(unsigned long long)INT64_MAX) return false;
    while (*end=='u' || *end=='U' || *end=='l' || *end=='L') end++;
    if (paren) {
        if (*end!=')') return false;
        end++;
    }
    *s=end;
    return true;
}

static bool option(const char **s,const char *normal,const char *variant,bool *flag) {
    *flag=take(s,variant);
    return *flag || take(s,normal);
}

static bool decode(const char *unit,Program *p) {
    const char *s=strstr(unit,"static inline FILE **sc_fd_table_slot(");
    const char *lookup="    FILE **slot = sc_fd_table_slot(fd);\n"
        "    _Atomic(uint32_t) *state = sc_fd_state_slot(fd);\n"
        "    if (slot == nullptr || state == nullptr) return -1;\n"
        "    uint32_t cur = __c11_atomic_load(state, memory_order_relaxed);\n"
        "    for (;;) {\n"
        "        if ((cur & 7U) != 2U || cur >= 0xFFFFFFF0U) return -1;\n"
        "        if (__c11_atomic_compare_exchange_weak(state, &cur, cur + 8U,\n"
        "                                                  memory_order_acquire, memory_order_relaxed)) {\n"
        "            break;\n"
        "        }\n"
        "    }\n"
        "    FILE *f = *slot;\n"
        "    int64_t res = -1;\n";
    const char *release="    if (__c11_atomic_fetch_sub(state, 8U, memory_order_acq_rel) == (4U | 8U)) {\n"
        "        if (f != nullptr) (void)fclose(f);\n"
        "        *slot = nullptr;\n"
        "        __c11_atomic_store(state, 0U, memory_order_release);\n"
        "    }\n"
        "    return res;\n}\n";
    if (!s || !take(&s,"static inline FILE **sc_fd_table_slot(int32_t fd) {\n"
        "    static FILE *tbl[32] = {};\n"
        "    if (fd < 3 || fd >= 35) return nullptr;\n"
        "    return &tbl[fd - 3];\n}\n\n\n\n\n\n\n\n"
        "static inline _Atomic(uint32_t) *sc_fd_state_slot(int32_t fd) {\n"
        "    static _Atomic(uint32_t) state[32] = {};\n"
        "    if (fd < 3 || fd >= 35) return nullptr;\n"
        "    return &state[fd - 3];\n}\n")) return false;
    s=strstr(s,"static inline int64_t sc_read_fd(");
    return s && take(&s,"static inline int64_t sc_read_fd(int32_t fd, uint8_t *buf, size_t len) {\n")
        && take(&s,lookup)
        && take(&s,"    if (f != nullptr) {\n"
            "        clearerr(f);\n"
            "        size_t n = fread(buf, 1, len, f);\n"
            "        if (n <= (size_t)")
        && take_i64_max(&s)
        && take(&s,") {\n"
            "            res = n == 0 ")
        && option(&s,"&&","||",&p->read_or)
        && take(&s," ferror(f) ? -1 : (int64_t)n;\n"
            "        }\n"
            "    }\n")
        && take(&s,release)
        && take(&s,"\nstatic inline int64_t sc_write_fd(int32_t fd, const uint8_t *buf, size_t len) {\n")
        && take(&s,lookup)
        && take(&s,"    if (f != nullptr) {\n"
            "        clearerr(f);\n"
            "        size_t n = fwrite(buf, 1, len, f);\n"
            "        if (n <= (size_t)")
        && take_i64_max(&s)
        && take(&s,") {\n"
            "            bool short_write = n > 0 && n < len;\n"
            "            if (!((fflush(f) ")
        && option(&s,"!=","==",&p->flush_success)
        && take(&s," 0 && !short_write) || (n == 0 ")
        && option(&s,"&&","||",&p->write_or)
        && take(&s," ferror(f)))) {\n"
            "                res = (int64_t)n;\n"
            "            }\n"
            "        }\n"
            "    }\n")
        && take(&s,release)
        && take(&s,"\nstatic inline int32_t sc_close_fd(int32_t fd) {\n"
            "    FILE **slot = sc_fd_table_slot(fd);\n"
            "    _Atomic(uint32_t) *state = sc_fd_state_slot(fd);\n"
            "    if (slot == nullptr || state == nullptr) return -1;\n"
            "    uint32_t cur = __c11_atomic_load(state, memory_order_relaxed);\n"
            "    for (;;) {\n"
            "        if ((cur & 7U) != 2U) return -1;\n"
            "        uint32_t next = (cur & ~7U) | 4U;\n"
            "        if (__c11_atomic_compare_exchange_weak(state, &cur, next,\n"
            "                                                  memory_order_acq_rel, memory_order_relaxed)) {\n"
            "            break;\n"
            "        }\n"
            "    }\n"
            "    if ((cur & ~7U) != 0U) {\n"
            "        return 0;\n"
            "    }\n"
            "    FILE *f = *slot;\n")
        && option(&s,"    *slot = nullptr;\n","    ;\n",&p->retain)
        && take(&s,"    int rc = f != nullptr ? fclose(f) : (-1);\n"
            "    __c11_atomic_store(state, 0U, memory_order_release);\n"
            "    return rc ")
        && option(&s,"==","!=",&p->invert_close)
        && take(&s," 0 ? 0 : -1;\n}\n");
}

/* A selected table key and an arbitrary other key suffice for the frame
 * property. A positive byte count is an uninterpreted exact value N.
 * Genuine partial writes (0 < n < len) preserve the written count rather than
 * concealing it behind a flush failure. */
static bool step(Program p) {
    for (unsigned bits=0;bits<512;bits++) {
        bool valid=bits&1, occupied=bits&2, positive=bits&4, error=bits&8;
        bool flush_bad=bits&16, close_bad=bits&32, selected=bits&64, prior=bits&128;
        bool partial=(bits&256)!=0;
        if (partial && !positive) continue;
        if (selected && prior!=occupied) continue;
        bool call=valid && occupied;
        bool read_bad=p.read_or ? !positive || error : !positive && error;
        bool write_bad=p.write_or ? !positive || error : !positive && error;
        bool failed=(flush_bad!=p.flush_success) && !partial;
        bool read_count=call && !read_bad;
        bool write_count=call && !(failed || write_bad);
        bool close_ok=call && (close_bad==p.invert_close);
        bool after=selected && call ? p.retain : prior;
        bool result_allowed=call && (positive || !error);
        if (read_count!=result_allowed || write_count!=(result_allowed && (partial || !flush_bad))) return false;
        if (close_ok!=(valid && occupied && !close_bad)) return false;
        if (after!=(prior && !(valid && selected))) return false;
        if (selected && valid && after) return false;
    }
    return true;
}

#include "gd13_open.h"
int main(int argc,char **argv) {
    static char source[1024*1024];
    if (argc!=2) return 4;
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 4;
    size_t n=fread(source,1,sizeof source,f);
    if (ferror(f) || fclose(f)) return 4;
    if (n==sizeof source) return 3;
    Program p;
    OpenCode code;
    if (!decode_open(source,&code) || !acquisition(code)) return 1;
    for(unsigned i=1;i<16;i++) if(acquisition((OpenCode){i&1,i&2,i&4,i&8})) return 1;
    puts("GD13 stream acquisition and frame, 15 alternate transitions rejected");
    if (memchr(source,0,n) || !decode(source,&p) || !step(p)) return 1;
    for (unsigned k=1;k<32;k++) {
        Program mutant={k&1,k&2,k&4,k&8,k&16};
        if (step(mutant)) return 1;
    }
    puts("PASS slot frame, count projection, close consumption, 31 alternate transitions rejected");
    return 0;
}
