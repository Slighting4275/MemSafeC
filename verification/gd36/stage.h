/* Rehearse standalone replay with only the reader's runtime closure.
 * The caller supplies a NEW directory. Never reuse a populated tree. */
#include <sys/stat.h>
#include <unistd.h>

static Result staged(const char *root,const char *const args[]) {
    Result r=run_command_options(args,(RunOptions){.cwd=root});
    if (r.status || r.err.size)
        fprintf(stderr,"%s in %s: exit %d %s\n",args[0],root,r.status,r.err.data);
    REQUIRE(!r.status && !r.err.size);
    return r;
}

static void compare_output(const char *root,const char *const args[],Blob expected) {
    Result r=staged(root,args);
    REQUIRE(r.out.size==expected.size && !memcmp(r.out.data,expected.data,expected.size));
    free_result(r);
}

static char *under(const char *root,const char *path) {
    size_t n=strlen(root)+strlen(path)+2;
    char *s=malloc(n);
    REQUIRE(s && snprintf(s,n,"%s/%s",root,path)==(int)n-1);
    return s;
}

static void isolated(const char *root,const char *const paths[],bool compact) {
    for (size_t i=0; paths[i]; i++) {
        char *path=under(root,paths[i]);
        struct stat a,b;
        REQUIRE(!lstat(paths[i],&a) && !lstat(path,&b));
        bool shared=compact && !strncmp(paths[i],"build/tests/",12);
        REQUIRE(S_ISREG(b.st_mode) && b.st_mode==a.st_mode && b.st_nlink==(shared?2u:1u));
        REQUIRE(a.st_dev!=b.st_dev || a.st_ino!=b.st_ino);
        free(path);
    }
}

/* Reproduce the allowed sharing pattern only inside a new staging
 * directory. No staged file is ever linked to a developer's build. */
static void compact_copy(const char *primary,const char *compact,const char *peer,
                         const char *const paths[]) {
    free(command_output((const char *[]){"cp","-a","--",primary,compact,nullptr}).data);
    free(command_output((const char *[]){"cp","-a","--",primary,peer,nullptr}).data);
    for (size_t i=0; paths[i]; i++) {
        if (strncmp(paths[i],"build/tests/",12)) continue;
        char *a=under(compact,paths[i]), *b=under(peer,paths[i]);
        REQUIRE(!remove(b) && !link(a,b));
        free(a);
        free(b);
    }
    isolated(compact,paths,true);
    isolated(peer,paths,true);
}

static void missing_dump(const char *root) {
    const char *dump="build/gd20/backend/abi.ast";
    char *path=under(root,dump), *hold=under(root,"held.ast");
    REQUIRE(!rename(path,hold));
    Result r=run_command_options((const char *[]){checker,"--inputs",nullptr},(RunOptions){.cwd=root});
    REQUIRE(!rename(hold,path));
    static const char why[]="GD36 missing replay input: build/gd20/backend/abi.ast\n";
    REQUIRE(r.status==1 && !r.out.size && r.err.size==sizeof why-1 && !memcmp(r.err.data,why,sizeof why-1));
    free_result(r);
    free(path);
    free(hold);
}

static void replay_stage(const char *root,Blob files,Blob finite) {
    missing_dump(root);
    compare_output(root,(const char *[]){checker,"--inputs",nullptr},files);
    Blob cert=read_file(certificate);
    compare_output(root,(const char *[]){"build/tests/gd36_derive",nullptr},cert);
    free(cert.data);
    Blob status=read_file("build/gd36/status.tsv");
    compare_output(root,(const char *[]){checker,"--conditional",certificate,nullptr},status);
    compare_output(root,(const char *[]){checker,"--instance",certificate,nullptr},finite);
    Result r=run_command_options((const char *[]){checker,"--production",certificate,nullptr},(RunOptions){.cwd=root});
    REQUIRE(r.status==86 && !r.err.size && r.out.size==status.size && !memcmp(r.out.data,status.data,status.size));
    free_result(r);
    free(status.data);
    const char *demand[]={"build/tests/gd35_replay","--demand",nullptr};
    Result weak=run_command_options(demand,(RunOptions){.cwd=root});
    Result reference=run_command(demand);
    REQUIRE(weak.status==75 && reference.status==75 && !weak.out.size);
    REQUIRE(weak.err.size==reference.err.size && !memcmp(weak.err.data,reference.err.data,weak.err.size));
    free_result(reference);
    free_result(weak);
}

static void stage(const char *root) {
    const char *list[]={checker,"--inputs",nullptr};
    Blob files=command_output(list);
    REQUIRE(files.size && files.data[files.size-1]=='\n');
    char *names=strdup(files.data);
    REQUIRE(names);
    size_t n=0;
    for (size_t i=0; i<files.size; i++) n+=files.data[i]=='\n';
    const char **args=calloc(n+6,sizeof *args);
    REQUIRE(args);
    args[0]="cp"; args[1]="--parents"; args[2]="--preserve=mode"; args[3]="--";
    char *p=names;
    for (size_t i=0; i<n; i++) {
        args[4+i]=p;
        char *end=strchr(p,'\n');
        REQUIRE(end && end>p);
        *end=0;
        p=end+1;
    }
    REQUIRE(!mkdir(root,0700));
    char *primary=under(root,"primary"), *compact=under(root,"compact");
    char *peer=under(root,"peer"), *restored=under(root,"restored");
    REQUIRE(!mkdir(primary,0700));
    args[4+n]=primary;
    free(command_output(args).data);
    args[4+n]=nullptr;
    args[3]="sha256sum";
    Blob hashes=command_output(args+3);
    compact_copy(primary,compact,peer,args+4);
    compare_output(compact,args+3,hashes);
    free(command_output((const char *[]){"cp","-a","--",compact,restored,nullptr}).data);
    Blob finite=command_output((const char *[]){checker,"--instance",certificate,nullptr});
    const char *runs[]={primary,restored};
    for (size_t i=0; i<2; i++) {
        isolated(runs[i],args+4,false);
        compare_output(runs[i],args+3,hashes);
        replay_stage(runs[i],files,finite);
        compare_output(runs[i],args+3,hashes);
        isolated(runs[i],args+4,false);
    }
    compare_output(compact,args+3,hashes);
    isolated(compact,args+4,true);
    printf("GD36 primary and restored compact replay in %s: %zu inputs, missing AST rejected, 75/86, hashes and modes intact\n",root,n);
    free(primary);
    free(compact);
    free(peer);
    free(restored);
    free(finite.data);
    free(hashes.data);
    free(args);
    free(names);
    free(files.data);
}
