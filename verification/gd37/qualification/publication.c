#include "test_process.h"
#include <stdlib.h>
#include <string.h>

/* Explicit opt-in. Never run a network operation from a proof or CI gate.
 * A moved default branch, a stale wiki or a second host lagging the first
 * must all fail, even if the queried commit still exists on that host. */
static bool full_id(const char *id) {
    return strlen(id)==40 && strspn(id,"0123456789abcdef")==40;
}

static bool check_tip(const char *label,const char *repo,const char *branch,const char *id) {
    Result r=run_command_options((const char *[]){"git","ls-remote","--symref","--exit-code",
        "--",repo,"HEAD",nullptr},(RunOptions){.seconds=60,.null_stdin=true});
    char expected[160];
    int n=snprintf(expected,sizeof expected,"ref: refs/heads/%s\tHEAD\n%s\tHEAD\n",branch,id);
    REQUIRE(n>0 && (size_t)n<sizeof expected);
    bool ok=!r.status && r.out.size==(size_t)n && !memcmp(r.out.data,expected,r.out.size);
    if (ok) printf("%s\t%s\t%s\n",label,branch,id);
    else fprintf(stderr,"%s: missing, inaccessible or unexpected %s tip (git %d)\n",label,branch,r.status);
    free_result(r);
    return ok;
}

int main(int argc,char **argv) {
    if (argc!=4 || !full_id(argv[1]) || !full_id(argv[2]) || !full_id(argv[3])) {
        fputs("expected full commit IDs for source, GitHub wiki and GitLab wiki\n",stderr);
        return 2;
    }
    Result base=run_command((const char *[]){"git","merge-base","--is-ancestor",
        "a358f5ce0c10b78ae3b0022c016f1ced618041fd",argv[1],nullptr});
    if (base.status) {
        free_result(base);
        fputs("source commit missing locally or predates GD37 publication\n",stderr);
        return 1;
    }
    free_result(base);
    bool ok=check_tip("GitHub","git@github.com:Slighting4275/MemSafeC.git","main",argv[1]);
    ok &= check_tip("GitLab","git@gitlab.com:Slighting4275/MemSafeC.git","main",argv[1]);
    ok &= check_tip("GitHub wiki","git@github.com:Slighting4275/MemSafeC.wiki.git","master",argv[2]);
    ok &= check_tip("GitLab wiki","git@gitlab.com:Slighting4275/MemSafeC.wiki.git","main",argv[3]);
    return fflush(stdout) || !ok;
}
