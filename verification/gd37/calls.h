/* Direct-call inventory for the pinned expansion slice. C comments and
 * literal contents cannot introduce calls. Top-level sc_ definitions in
 * these files have ordinary declarators. Body identities and the two
 * inline headers are pinned separately. This is not a C parser. */
enum { PP, Lex, InternUnit, ArenaUnit, SpanUnit, DiagUnit, SpanInline, DiagInline };
static const char *const unit_path[]={
    "src/front/pp.c","src/front/lex.c","src/common/intern.c","src/common/arena.c",
    "src/common/span.c","src/common/diag.c","src/common/span.h","src/common/diag.h"
};
typedef struct {
    char name[72];
    unsigned unit, first, last;
    bool reached;
} Body37;
typedef struct {
    unsigned parent, line;
    size_t offset;
    char name[72];
} Call37;
static Body37 bodies[192];
static Call37 calls[1024];
static unsigned body_count, call_count;
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))


static void inventory(unsigned unit) {
    Blob source=read_file(unit_path[unit]);
    unsigned depth=0, line=1, start=0;
    char name[72]={};
    bool inside=false;
    for (const char *p=source.data; *p;) {
        if (*p=='\n') { line++; p++; continue; }
        if (p[0]=='/' && p[1]=='/') { p+=strcspn(p,"\n"); continue; }
        if (p[0]=='/' && p[1]=='*') {
            p+=2;
            while (p[0]!='*' || p[1]!='/') { REQUIRE(*p); line+=*p++=='\n'; }
            p+=2;
            continue;
        }
        if (*p=='"' || *p=='\'') {
            char end=*p++;
            while (*p!=end) {
                REQUIRE(*p);
                if (*p=='\\') { ++p; REQUIRE(*p); }
                line+=*p++=='\n';
            }
            ++p;
            continue;
        }
        if (*p=='{') {
            if (!depth++ && start) {
                REQUIRE(body_count<COUNT(bodies));
                bodies[body_count]=(Body37){.unit=unit,.first=start};
                strcpy(bodies[body_count].name,name);
                inside=true;
                start=0;
            }
            ++p;
        } else if (*p=='}') {
            REQUIRE(depth);
            if (!--depth && inside) {
                bodies[body_count++].last=line;
                inside=false;
            }
            ++p;
        } else if (ident(*p)) {
            const char *begin=p;
            do ++p; while (ident(*p));
            if (p[strspn(p," \n\r\t")]!='(') continue;
            char id[72]={};
            REQUIRE((size_t)(p-begin)<sizeof id);
            memcpy(id,begin,(size_t)(p-begin));
            if (!depth && !strncmp(id,"sc_",3)) {
                start=line;
                strcpy(name,id);
            }
            if (!inside || !strcmp(id,"if") || !strcmp(id,"for") || !strcmp(id,"while") ||
                !strcmp(id,"switch") || !strcmp(id,"return") || !strcmp(id,"sizeof") ||
                !strcmp(id,"alignof")) continue;
            REQUIRE(call_count<COUNT(calls));
            Call37 *call=&calls[call_count++];
            *call=(Call37){.parent=body_count,.line=line,.offset=(size_t)(p-source.data)};
            strcpy(call->name,!strcmp(id,"sc_arena_alloc") ? "sc_arena_calloc_aligned" : id);
        } else {
            if (!depth && *p==';') start=0;
            ++p;
        }
    }
    REQUIRE(!depth);
    free(source.data);
}

static Body37 *definition(const char *name) {
    for (unsigned i=0;i<body_count;i++)
        if (!strcmp(name,bodies[i].name)) return &bodies[i];
    return nullptr;
}

/* External leaves of the actual call graph. Only allocators can give
 * fresh identities. No retired event is revived. The host footprint
 * contract applies to the passed objects and ordinary stream state. */
static const char *leaf(const char *name) {
    static const struct { const char *name,*kind; } host[]={
        {"malloc","fresh"},{"calloc","fresh-zero"},{"realloc","replace"},{"free","release"},
        {"abort","stop"},{"memcpy","copy-bytes"},{"memset","set-bytes"},
        {"ckd_add","checked-store"},{"ckd_mul","checked-store"},
        {"snprintf","format"},{"fprintf","stream"},{"fputs","stream"},{"fputc","stream"},
        {"strchr","interior"},{"memcmp","read"},{"strcmp","read"},{"strlen","read"},{"strncmp","read"},
        {"__builtin_frame_address","stack-test"},{"strtod","convert"},{"strtof","convert"},
        {"isalpha","classify"},{"isalnum","classify"},{"isdigit","classify"},
        {"isxdigit","classify"},{"isspace","classify"},{"tolower","classify"}
    };
    for (size_t j=0;j<COUNT(host);j++) if (!strcmp(name,host[j].name)) return host[j].kind;
    fprintf(stderr,"unclassified direct call %s\n",name);
    exit(2);
}

static bool at_call(unsigned unit,unsigned line,const char *callee) {
    for (unsigned i=0;i<call_count;i++) {
        Call37 c=calls[i];
        if (bodies[c.parent].reached && bodies[c.parent].unit==unit &&
            c.line==line && !strcmp(c.name,callee)) return true;
    }
    return false;
}

static void close_calls(void) {
    for (unsigned i=0;i<COUNT(unit_path);i++) inventory(i);
    Body37 *root=definition("sc_pp_expand");
    REQUIRE(root && root->first==588);
    root->reached=true;
    bool change;
    do {
        change=false;
        for (unsigned i=0;i<call_count;i++) {
            if (!bodies[calls[i].parent].reached) continue;
            Body37 *to=definition(calls[i].name);
            if (to && !to->reached) { to->reached=true; change=true; }
        }
    } while (change);
    static const char *const prohibited[]={
        "sc_arena_reset","sc_arena_destroy","sc_intern_destroy","sc_intern_init",
        "sc_pp_define","sc_pp_undef","sc_srcmgr_load_file"
    };
    for (size_t i=0;i<COUNT(prohibited);i++) {
        Body37 *b=definition(prohibited[i]);
        REQUIRE(!b || !b->reached);
    }
}

static void call_edges(bool print) {
    if (print) puts("file\tcaller\tline\tcallee\tdefinition-or-host-effect");
    for (unsigned i=0;i<call_count;i++) {
        Call37 c=calls[i];
        Body37 b=bodies[c.parent];
        if (!b.reached) continue;
        Body37 *to=definition(c.name);
        const char *kind=to ? unit_path[to->unit] : leaf(c.name);
        /* The only transition back into the expansion code from a
         * callee must come from the explicitly classified PP graph. */
        REQUIRE(!to || b.unit==PP || to->unit!=PP);
        if (print) printf("%s\t%s\t%u\t%s\t%s\n",unit_path[b.unit],b.name,c.line,c.name,kind);
    }
    REQUIRE(at_call(PP,414,"sc_pp_expand") && at_call(PP,598,"sc_pp_expand_macro") &&
            at_call(PP,501,"sc_pp_substitute") && at_call(PP,269,"sc_arena_calloc_aligned") &&
            at_call(PP,332,"sc_lex_file") && at_call(PP,340,"sc_intern_n"));
}
