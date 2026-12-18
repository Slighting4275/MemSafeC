/* Dependency and staged-compilation diagnostics for actual Fil-C build logs.
 * The input is the whitespace-delimited Makefile command grammar used here.
 * The tool retains every staged object and preprocessing result. */
#include "test_process.h"
#include "backend/sha256.h"
#include <stdlib.h>
#include <string.h>

enum { MAX_FILES=512, MAX_UNITS=256, MAX_ARGS=256, PATH_CAP=512, LINE_CAP=65536 };

typedef struct Unit {
    char *source;
    char *flags[MAX_ARGS];
    size_t flag_count;
    bool varies;
} Unit;

typedef struct Artifact {
    char path[PATH_CAP];
    bool different, object, described;
    size_t edges[MAX_FILES], edge_count;
    size_t units[MAX_UNITS], unit_count;
} Artifact;

static Artifact files[MAX_FILES];
static Unit units[MAX_UNITS];
static size_t file_count, unit_count;

static bool ends_with(const char *value,const char *tail) {
    size_t n=strlen(value), m=strlen(tail);
    return n>=m && strcmp(value+n-m,tail)==0;
}

static size_t file_index(const char *path) {
    for (size_t i=0;i<file_count;++i)
        if (!strcmp(files[i].path,path)) return i;
    return MAX_FILES;
}

static char *duplicate(const char *s) {
    char *copy=malloc(strlen(s)+1);
    REQUIRE(copy);
    strcpy(copy,s);
    return copy;
}

static void read_comparisons(const char *path) {
    FILE *in=fopen(path,"r");
    REQUIRE(in);
    char line[LINE_CAP], result[32], name[PATH_CAP];
    unsigned text=0, relocation=0, data=0, metadata=0, unknown=0;
    while (fgets(line,sizeof line,in)) {
        if (sscanf(line,"%31s %511s",result,name)!=2) continue;
        if (strcmp(result,"IDENTICAL") && strcmp(result,"DIFFERENT")) continue;
        REQUIRE(file_count<MAX_FILES && file_index(name)==MAX_FILES);
        Artifact *f=&files[file_count++];
        strcpy(f->path,name);
        f->object=ends_with(name,".o");
        f->different=!strcmp(result,"DIFFERENT");
        if (f->different) {
            bool xt=strstr(line," .text=")!=nullptr;
            bool rel=strstr(line," .rela.")!=nullptr || strstr(line," .rel.")!=nullptr;
            bool dat=strstr(line," .data")!=nullptr || strstr(line," .rodata")!=nullptr;
            text+=xt; relocation+=rel; data+=dat;
            /* A metadata-only classification requires a named changed section
             * and every reported section to belong to the debug family. */
            char *sections=strstr(line," .");
            bool only=sections!=nullptr;
            if (strstr(line," layout-change") || strstr(line," section-count")) only=false;
            for (char *p=sections;p;) {
                if (strncmp(p," .debug",7) && strncmp(p," .rela.debug",12)) only=false;
                p=strstr(p+2," .");
            }
            metadata+=only;
            unknown+=!xt&&!rel&&!dat&&!only;
        }
    }
    REQUIRE(!ferror(in) && fclose(in)==0 && file_count);
    printf("SECTIONS text=%u relocation=%u data=%u debug-only=%u other=%u\n",text,relocation,data,metadata,unknown);
}

static size_t unit_index(const char *source,char *const flags[],size_t count) {
    for (size_t i=0;i<unit_count;++i) {
        Unit *u=&units[i];
        if (strcmp(u->source,source) || u->flag_count!=count) continue;
        size_t j=0;
        while (j<count && !strcmp(u->flags[j],flags[j])) ++j;
        if (j==count) return i;
    }
    REQUIRE(unit_count<MAX_UNITS);
    Unit *u=&units[unit_count];
    u->source=duplicate(source);
    u->flag_count=count;
    for (size_t j=0;j<count;++j) u->flags[j]=duplicate(flags[j]);
    return unit_count++;
}

static void read_recipes(const char *path) {
    FILE *in=fopen(path,"r");
    REQUIRE(in);
    char line[LINE_CAP];
    while (fgets(line,sizeof line,in)) {
        REQUIRE(strchr(line,'\n'));
        if (strncmp(line,"/opt/fil/bin/filcc ",19)) continue;
        char *args[MAX_ARGS], *flags[MAX_ARGS];
        size_t argc=0, flag_count=0;
        char *target=nullptr;
        bool preprocess=false;
        for (char *word=strtok(line," \t\r\n");word;word=strtok(nullptr," \t\r\n")) {
            if (!strcmp(word,"-o")) { target=strtok(nullptr," \t\r\n"); REQUIRE(target); continue; }
            if (!strcmp(word,"-MF") || !strcmp(word,"-MT")) { REQUIRE(strtok(nullptr," \t\r\n")); continue; }
            if (!strcmp(word,"-MMD") || !strcmp(word,"-MP") || !strcmp(word,"-c")) continue;
            if (!strcmp(word,"-E")) { preprocess=true; continue; }
            REQUIRE(argc<MAX_ARGS && flag_count<MAX_ARGS);
            if (*word=='-' || argc==0) flags[flag_count++]=word;
            args[argc++]=word;
        }
        if (!target) continue;
        size_t t=file_index(target);
        if (t==MAX_FILES) {
            if (preprocess)
                for (size_t j=1;j<argc;++j)
                    if (ends_with(args[j],".c")) printf("PREPROCESS %s <- %s\n",target,args[j]);
            continue;
        }
        Artifact *f=&files[t];
        if (f->described) continue;
        f->described=true;
        printf("RECIPE %s",target);
        for (size_t j=0;j<flag_count;++j) printf(" %s",flags[j]);
        putchar('\n');
        for (size_t j=1;j<argc;++j) {
            char *input=args[j];
            if (ends_with(input,".o")) {
                size_t dep=file_index(input);
                REQUIRE(dep<MAX_FILES && f->edge_count<MAX_FILES);
                f->edges[f->edge_count++]=dep;
                printf("OBJECT %s <- %s\n",target,input);
            } else if (ends_with(input,".c") || ends_with(input,".i")) {
                printf("SOURCE %s <- %s\n",target,input);
                if (!f->object) {
                    REQUIRE(ends_with(input,".c") && f->unit_count<MAX_UNITS);
                    size_t u=unit_index(input,flags,flag_count);
                    f->units[f->unit_count++]=u;
                    printf("DIRECT %s <- unit-%03zu\n",target,u);
                }
            }
        }
    }
    REQUIRE(!ferror(in) && fclose(in)==0);
}

static void checked_run(const char *const cmd[]) {
    Result result=run_command(cmd);
    if (result.status) fprintf(stderr,"%s\n%s\n",result.out.data,result.err.data);
    REQUIRE(result.status==0);
    free_result(result);
}
static void digest(Blob data) {
    uint8_t result[32];
    sc_sha256((const uint8_t *)data.data,data.size,result);
    for (unsigned i=0;i<32;++i) printf("%02x",result[i]);
}

static void stage_units(const char *dir) {
    for (size_t i=0;i<unit_count;++i) {
        Unit *u=&units[i];
        char preprocessed[PATH_CAP], object[PATH_CAP], second[PATH_CAP];
        REQUIRE(snprintf(preprocessed,sizeof preprocessed,"%s/unit-%03zu.i",dir,i)<PATH_CAP);
        REQUIRE(snprintf(object,sizeof object,"%s/unit-%03zu-a.o",dir,i)<PATH_CAP);
        REQUIRE(snprintf(second,sizeof second,"%s/unit-%03zu-b.o",dir,i)<PATH_CAP);
        const char *cmd[MAX_ARGS+8]={};
        size_t n=u->flag_count;
        for (size_t j=0;j<n;++j) cmd[j]=u->flags[j];
        printf("UNIT %zu %s",i,u->source);
        for (size_t j=0;j<n;++j) printf(" %s",cmd[j]);
        putchar('\n');
        fflush(stdout);
        cmd[n]="-E"; cmd[n+1]=u->source; cmd[n+2]="-o"; cmd[n+3]=preprocessed;
        checked_run(cmd);
        n=0;
        for (size_t j=0;j<u->flag_count;++j)
            if (strncmp(u->flags[j],"-I",2) && strncmp(u->flags[j],"-D",2)) cmd[n++]=u->flags[j];
        cmd[n]="-c"; cmd[n+1]=preprocessed; cmd[n+2]="-o"; cmd[n+3]=object; cmd[n+4]=nullptr;
        checked_run(cmd);
        Blob first=read_file(object);
        /* Keep the same compiler output name in both invocations. */
        checked_run((const char *[]) {"cp",object,second,nullptr});
        checked_run(cmd);
        Blob next=read_file(object);
        u->varies=first.size!=next.size || memcmp(first.data,next.data,first.size)!=0;
        printf("UNIT-PAIR %zu %s ",i,u->varies?"DIFFERENT":"IDENTICAL");
        digest(first); putchar(' '); digest(next); putchar('\n');
        fflush(stdout);
        free(first.data);
        free(next.data);
    }
}

int main(int argc,char **argv) {
    REQUIRE(argc==4);
    read_comparisons(argv[1]);
    read_recipes(argv[2]);
    for (size_t i=0;i<file_count;++i) REQUIRE(files[i].described);
    stage_units(argv[3]);
    unsigned different_objects=0, different_tools=0, inherited=0, direct=0, both=0, unexplained=0;
    for (size_t i=0;i<file_count;++i) {
        Artifact *f=&files[i];
        if (!f->different) continue;
        if (f->object) { ++different_objects; continue; }
        ++different_tools;
        bool object=false, unit=false;
        for (size_t j=0;j<f->edge_count;++j) object|=files[f->edges[j]].different;
        for (size_t j=0;j<f->unit_count;++j) unit|=units[f->units[j]].varies;
        printf("ATTRIBUTION %s differing-object=%d variable-direct-unit=%d\n",f->path,object,unit);
        inherited+=object; direct+=unit; both+=object&&unit; unexplained+=!object&&!unit;
    }
    unsigned varying=0;
    for (size_t i=0;i<unit_count;++i) varying+=units[i].varies;
    printf("TOTAL objects=%u tools=%u direct-units=%zu variable=%u inherited=%u direct=%u both=%u unexplained=%u\n",
        different_objects,different_tools,unit_count,varying,inherited,direct,both,unexplained);
    return 0;
}
