/* Runtime closure for the standalone GD36 reader. The compile-time
 * dependency audit has no knowledge of files opened by child processes. */
#include <sys/stat.h>

typedef struct {
    char **paths;
    size_t count,capacity;
} Inputs;

static void input(Inputs *set,const char *path) {
    REQUIRE(*path && *path!='/' && *path!='-' && !strstr(path,".."));
    REQUIRE(strspn(path,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")==strlen(path));
    for (size_t i=0; i<set->count; i++) if (!strcmp(path,set->paths[i])) return;
    struct stat st;
    if (lstat(path,&st) || !S_ISREG(st.st_mode)) {
        fprintf(stderr,"GD36 missing replay input: %s\n",path);
        exit(1);
    }
    if (set->count==set->capacity) {
        REQUIRE(set->capacity<=SIZE_MAX/2/sizeof *set->paths);
        set->capacity=set->capacity ? 2*set->capacity : 32;
        set->paths=realloc(set->paths,set->capacity*sizeof *set->paths);
        REQUIRE(set->paths);
    }
    char *copy=strdup(path);
    REQUIRE(copy);
    set->paths[set->count++]=copy;
}

static void manifest(Inputs *set,const char *name,bool units) {
    input(set,name);
    FILE *f=fopen(name,"rb");
    REQUIRE(f);
    char row[1024];
    size_t before=set->count;
    while (fgets(row,sizeof row,f)) {
        size_t n=strlen(row);
        REQUIRE(n>67 && row[n-1]=='\n' && !memcmp(row+64,"  ",2));
        REQUIRE(strspn(row,"0123456789abcdef")==64);
        row[n-1]=0;
        char *path=row+66;
        input(set,path);
        if (units) {
            /* Same pairing as members22 and inventory24. */
            REQUIRE(!strncmp(path,"build/gd20/",11) && !strcmp(row+n-3,".i"));
            REQUIRE(n+2<=sizeof row);
            strcpy(row+n-2,"ast");
            input(set,path);
        }
    }
    REQUIRE(set->count>before && !ferror(f) && !fclose(f));
    prerequisite((const char *[]){"sha256sum","--quiet","-c",name,nullptr});
}

static void replay_inputs(bool instance,bool list) {
    static const char *const readers[]={
        "build/tests/gd32_check","build/tests/gd35_descriptors","build/tests/gd35_replay",
        "build/gd35/fold.cert","build/gd32/joint.cert","build/gd32/observe.tsv",
        "build/gd20/result.tsv","build/gd21/result.tsv","build/gd22/history.tsv",
        "build/gd23/origin.tsv","build/gd23/witness.tsv","build/gd24/witness.tsv",
        "build/tests/gd22_history.cert","build/tests/gd23.cert",
        "build/tests/gd24_keep.cert","build/tests/gd24_grow.cert","build/tests/gd24_join.cert",
        "build/tests/gd25_lifetime.cert","build/tests/gd25_prefix.cert",
        "build/tests/gd26_lexer.cert","build/tests/gd26_route.cert","build/tests/gd27_child.cert",
        "verification/gd25-base/gd24_keep.cert","verification/gd25-base/gd24_grow.cert",
        "verification/gd25-base/gd24_join.cert","verification/gd26-base/gd25_lifetime.cert",
        "verification/gd26-base/gd25_prefix.cert"
    };
    Inputs set={};
    manifest(&set,"verification/gd36/source.sha256",false);
    manifest(&set,"verification/gd20.sha256",false);
    manifest(&set,"build/gd20/units.sha256",true);
    for (size_t i=0; i<sizeof readers/sizeof *readers; i++) input(&set,readers[i]);
    if (instance || list) {
        input(&set,"verification/gd32/selected.h");
        input(&set,"verification/gd32/partial.h");
        input(&set,"build/gd35/pair.live");
    }
    if (list) {
        input(&set,"build/tests/gd36_check");
        input(&set,"build/tests/gd36_derive");
        input(&set,"build/tests/gd36_regress");
        input(&set,"build/gd36/operand.cert");
        input(&set,"build/gd36/status.tsv");
    }
    for (size_t i=0; i<set.count; i++) {
        if (list) REQUIRE(puts(set.paths[i])>=0);
        free(set.paths[i]);
    }
    free(set.paths);
}
