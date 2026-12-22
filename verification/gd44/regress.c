#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static const char proof[]="build/gd44/forward.cert";
static void demand(const char *path,const char *mode,int code,const char *expected) {
    Result r=run_command((const char *[]){"build/tests/gd44_check",path,mode,nullptr});
    if (r.status!=code || r.out.size || r.err.size!=strlen(expected) || strcmp(expected,r.err.data)) {
        fprintf(stderr,"expected %d %sreceived %d %s%s",code,expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}
static void trial(Blob b,const char *start,const char *end,const char *change,int code,const char *error) {
    char path[]="build/gd44/trial.XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0 && start && end && start<=end);
    FILE *f=fdopen(fd,"w");
    size_t n=(size_t)(start-b.data);
    REQUIRE(f && fwrite(b.data,1,n,f)==n && fputs(change,f)>=0 && fputs(end,f)>=0 && !fclose(f));
    demand(path,nullptr,code,error);
    REQUIRE(!unlink(path));
}
typedef struct { const char *from,*to,*why; } Change;
static const Change cases[]={
    {"edge 36 462 192","edge 36 462 128","predecessor"},
    {"edge 41 348 192","edge 41 348 128","failure predecessor"},
    {"cut 0 65 64 1","cut 0 64 64 0","initiation"},
    {"cut 1 194 192 2","cut 1 192 192 0","forward closure"},
    {"cut 8 200 192 8","cut 8 200 64 8","failure coverage"},
    {"cut 0 65 64 1","cut 0 65 65 0","initial exclusion"},
    {"edge 0 358 0","edge 0 358 1","unsupported inverse"},
    {"edge 33 460 128","edge 33 469 128","source edge"},
    {"edge 38 319 128","edge 38 319 0","predecessor"},
    {"possible 529 2 64","possible 529 0 64","weak alternatives"},
    {"possible 529 2 64","possible 529 2 0","weak preservation"},
    {"share 462 2 0","share 462 3 0","duplicate authority"},
    {"share 408 1 0","share 408 2 1","nonminimal strengthening"},
    {"world 1 1 2 2","world 1 2 2 2","common witness"},
    {"publish 508 536 546","publish 508 546 546","publisher"},
    {"callers 504 523 502 561","callers 504 504 502 561","constructor"},
    {"possible 529 2 64","possible 0 2 64","indirect effect"},
    {"ancestors 1 1 0","ancestors 1 0 0","suspended"},
    {"word 1 2 1","word 1 2 2","occurrence"},
    {"world 1 1 2 2","world 1 1 2 1","generation"},
    {"interval 1 1 1","interval 1 1 0","physical lifetime"},
    {"loan 1 2 2 1","loan 1 2 2 2","lender"},
    {"loan 1 2 2 1","loan 1 2 1 1","borrow"},
    {"inference 0 0 0","inference 0 1 0","unproved caller"},
    {"inference 0 0 0","inference 0 0 1","unproved caller"},
    {"consumers 414 590 520 523 534 528 529","consumers 414 590 520 523 534 528 530","selection caller"},
    {"inference 0 0 0","inference 1 0 0","circular resource"},
    {"inverse 4 1 1 2","inverse 4 1 1 1","entry refresh"},
    {"inverse 3 1 0 1","inverse 3 0 0 1","query decision"},
    {"suffix 1 1","suffix 0 1","arena overlap"},
    {"derivation 414 1 501 1","derivation 414 0 501 1","strict subderivation"},
    {"derivation 414 1 501 1","derivation 414 1 501 0","circular summary"},
    {"custody 1 2 1 1","custody 1 2 2 1","borrowed disposal"},
    {"custody 1 2 1 1","custody 1 2 1 2","retirement owner"},
    {"effects 316 348 0 0","effects 348 348 0 0","missing failure"},
    {"effects 316 348 0 0","effects 316 348 1 0","unresolved effect"},
    {"scope 0","scope 1","scope promotion"},
    {"escape 0 1 2","escape 0 0 2","quoted length"},
    {"interval 1 1 1","interval 1 0 1","initialized"},
    {"fold 1 2 1","fold 1 1 1","fold coordinates"},
    {"share 389 0 1","share 389 0 0","invalid frame"},
    {"cut 3 194 192 2","cut 3 194 192 0","difference"},
    {"cut 0 65 64 1","cut 0 65 0 65","backward closure"},
    {"ancestors 1 1 0","ancestors 1 1 1","loan return"}
};
int main(void) {
    Blob b=read_file(proof);
    size_t count=sizeof cases/sizeof *cases;
    for (size_t i=0;i<count;i++) {
        Change c=cases[i];
        const char *p=b.data;
        size_t n=strlen(c.from);
        while (*p) {
            const char *q=strchr(p,'\n');
            REQUIRE(q);
            if ((size_t)(q-p)==n && !memcmp(p,c.from,n)) break;
            p=q+1;
        }
        REQUIRE(*p);
        char msg[96];
        int len=snprintf(msg,sizeof msg,"GD44 reject\t%s\n",c.why);
        REQUIRE(len>0 && (size_t)len<sizeof msg);
        trial(b,p,p+n,c.to,1,msg);
    }
    trial(b,b.data,b.data+1,"?",3,"GD44 reject\tsyntax\n");
    trial(b,b.data+b.size-4,b.data+b.size,"",4,"GD44 reject\tmissing end\n");
    trial(b,b.data+b.size,b.data+b.size,"x",3,"GD44 reject\tsyntax\n");
    demand("build/gd44",nullptr,2,"GD44 reject\tI/O\n");
    demand(proof,"--unknown",87,"GD44 reject\tunsupported\n");
    demand(proof,"--tight",1,"GD44 reject\ttight projection\n");
    demand(proof,"--rename",1,"GD44 reject\trenaming\n");
    printf("GD44 rejected %zu alterations and seven diagnostics\n",count);
    free(b.data);
    return fflush(stdout)||ferror(stdout);
}
