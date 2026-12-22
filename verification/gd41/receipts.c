/* Isolated preflight only. Deliberately create invalid copies in a NEW
 * private evidence root, never modify any original attempt. */
#define main attempt_main
#include "attempt.c"
#undef main

static void rejected(const char *const command[],const char *reason) {
    Result r=run_command(command);
    REQUIRE(r.status==65 && !r.out.size && !strcmp(r.err.data,reason));
    free_result(r);
}
int main(int argc,char **argv) {
    REQUIRE(argc==4);
    const char *root=argv[1],*rev=argv[2],*dist=argv[3];
    const char *tool="build/tests/gd41_attempt";
    const char *command[]={tool,"run",root,"C",rev,dist,"2",nullptr};
    const char *verify[]={tool,"verify",root,"C",rev,dist,"2","1",nullptr};
    REQUIRE(!getenv("GNUMAKEFLAGS") && !setenv("GNUMAKEFLAGS","-n",1));
    rejected(command,"GD41 evidence rejected environment\n");
    REQUIRE(!unsetenv("GNUMAKEFLAGS"));
    Result r=run_command(command);
    REQUIRE(!r.status);
    free_result(r);
    r=run_command(verify);
    REQUIRE(!r.status);
    char *tab=strchr(r.out.data,'\t');
    REQUIRE(tab);
    *tab=0;
    const char *real=r.out.data;
    const char *wrong="0000000000000000000000000000000000000000000000000000000000000000";
    verify[5]=wrong;
    rejected(verify,"GD41 evidence rejected distribution\n");
    verify[5]=dist;
    verify[7]="2";
    rejected(verify,"GD41 evidence rejected reservation\n");
    Path copy=path(root,"C-verify-invariants-XXXXXX");
    REQUIRE(mkdtemp(copy.s) && !symlink(copy.s,path(root,"C-verify-invariants-2").s));
    write_new(copy.s,"row","0 timeout 300 make verify-invariants\n");
    write_new(copy.s,"launch","0 timeout 300 make verify-invariants\n");
    rejected(verify,"GD41 evidence rejected launch\n");
    REQUIRE(!rename(path(copy.s,"launch").s,path(copy.s,"rejected.launch").s));
    Path fake=path(root,"C-verify-proofs-XXXXXX");
    REQUIRE(mkdtemp(fake.s) && !symlink(fake.s,path(root,"C-verify-proofs-1").s));
    write_new(fake.s,"launch","0 timeout 300 make verify-proofs\n");
    const char *first_gate[]={tool,"verify",root,"C",rev,dist,"1","1",nullptr};
    rejected(first_gate,"GD41 evidence rejected launch\n");
    rejected((const char *[]){"build/tests/gd41_audit",root,"C",rev,dist,
             "1","2","1","1","1","1","1","1","1",nullptr},"GD41 audit rejected receipt\n");
    const char *files[]={"launch","start","result","guard","guard.pressure","guard.stdout","guard.stderr"};
    for (unsigned i=0;i<7;i++) {
        Blob b=read_file(path(real,files[i]).s);
        if (!i) {
            REQUIRE(strlen(real)==strlen(copy.s));
            char *pos=strstr(b.data,"verify-invariants 1 retry=0 ");
            REQUIRE(pos);
            memcpy(pos,"verify-invariants 2 retry=1 ",strlen("verify-invariants 2 retry=1 "));
            for (pos=b.data;(pos=strstr(pos,real));pos+=strlen(real))
                memcpy(pos,copy.s,strlen(real));
        }
        write_new(copy.s,files[i],b.data);
        free(b.data);
    }
    integrity(copy.s,true);
    rejected(verify,"GD41 evidence rejected guard\n");
    REQUIRE(!truncate(path(copy.s,"guard.stdout").s,0));
    rejected(verify,"GD41 evidence rejected hashes\n");
    verify[7]="1";
    Result check=run_command(verify);
    REQUIRE(!check.status);
    free_result(check);
    free_result(r);
    r=run_command((const char *[]){tool,"support",root,"C",rev,dist,"failed","false",nullptr});
    REQUIRE(r.status==1);
    free_result(r);
    r=run_command(command);
    REQUIRE(!r.status);
    free_result(r);
    verify[7]="3";
    r=run_command(verify);
    REQUIRE(!r.status);
    free_result(r);
    puts("GD41 receipts accepted original and retry, rejected dry run, wrong digest, missing, fabricated, copied and truncated evidence");
}
