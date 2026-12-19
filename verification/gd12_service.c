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

static bool option(const char **s,const char *normal,const char *variant,bool *flag) {
    *flag=take(s,variant);
    return *flag || take(s,normal);
}

static bool decode(const char *unit,Program *p) {
    const char *s=strstr(unit,"static inline FILE **sc_fd_table_slot(");
    const char *lookup="    FILE **slot = sc_fd_table_slot(fd);\n"
        "    if (slot == nullptr || *slot == nullptr) return -1;\n";
    if (!s || !take(&s,"static inline FILE **sc_fd_table_slot(int32_t fd) {\n"
        "    static FILE *tbl[32] = {};\n"
        "    if (fd < 3 || fd >= 35) return nullptr;\n"
        "    return &tbl[fd - 3];\n}\n")) return false;
    s=strstr(s,"static inline int64_t sc_read_fd(");
    return s && take(&s,"static inline int64_t sc_read_fd(int32_t fd, uint8_t *buf, size_t len) {\n")
        && take(&s,lookup)
        && take(&s,"    clearerr(*slot);\n    size_t n = fread(buf, 1, len, *slot);\n    return n == 0 ")
        && option(&s,"&&","||",&p->read_or)
        && take(&s," ferror(*slot) ? -1 : (int64_t)n;\n}\n\n"
            "static inline int64_t sc_write_fd(int32_t fd, const uint8_t *buf, size_t len) {\n")
        && take(&s,lookup)
        && take(&s,"    clearerr(*slot);\n    size_t n = fwrite(buf, 1, len, *slot);\n    if (fflush(*slot) ")
        && option(&s,"!=","==",&p->flush_success)
        && take(&s," 0 || (n == 0 ")
        && option(&s,"&&","||",&p->write_or)
        && take(&s," ferror(*slot))) return -1;\n    return (int64_t)n;\n}\n\n"
            "static inline int32_t sc_close_fd(int32_t fd) {\n")
        && take(&s,lookup)
        && take(&s,"    int rc = fclose(*slot);\n")
        && option(&s,"    *slot = nullptr;\n","    ;\n",&p->retain)
        && take(&s,"    return rc ")
        && option(&s,"==","!=",&p->invert_close)
        && take(&s," 0 ? 0 : -1;\n}\n");
}

/* A selected table key and an arbitrary other key suffice for the frame
 * property. A positive byte count is an uninterpreted exact value N.
 * The external prefix component is independent of the return status. */
static bool step(Program p) {
    for (unsigned bits=0;bits<256;bits++) {
        bool valid=bits&1, occupied=bits&2, positive=bits&4, error=bits&8;
        bool flush_bad=bits&16, close_bad=bits&32, selected=bits&64, prior=bits&128;
        if (selected && prior!=occupied) continue;
        bool call=valid && occupied;
        bool read_bad=p.read_or ? !positive || error : !positive && error;
        bool write_bad=p.write_or ? !positive || error : !positive && error;
        bool failed=flush_bad!=p.flush_success;
        bool read_count=call && !read_bad;
        bool write_count=call && !(failed || write_bad);
        bool close_ok=call && (close_bad==p.invert_close);
        bool after=selected && call ? p.retain : prior;
        bool result_allowed=call && (positive || !error);
        if (read_count!=result_allowed || write_count!=(result_allowed && !flush_bad)) return false;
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
