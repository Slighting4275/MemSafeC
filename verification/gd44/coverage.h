/* Exact word census on hash-bound text. Include even coincident field
 * names and words in literals. Each listed line is reviewed in the
 * address-flow argument. This is not an unpinned C parser. */
#include <ctype.h>
typedef struct {
    unsigned unit,begin,end;
    const char *word;
    unsigned lines[24];
} Use;
static const Use census[]={
    {0,351,393,"value",{363,365,374,381,388,391}},
    {0,351,393,"spelling",{359,364,365,368,375,382,383,386,389,390}},
    {0,351,393,"out",{352,389}},
    {1,75,113,"s",{75,76,88,105}},
    {1,12,19,"s",{12,15}},
    {2,125,136,"s",{125,132}},
    {2,125,136,"dst",{130,132,134,135}},
    {1,75,113,"copy",{105,107}},
    {0,551,586,"body",{556,560,560,561,567,568,573,579,584}},
    {0,473,549,"optional",{499,501,502,504,504,505,506,507,508,510,516}},
    {0,473,549,"out",{474,508,536,546}},
    {0,255,259,"out",{255,257}},
    {0,235,245,"tokens",{235,236,236,237,238,238,239,241,242,244,244}},
    {0,235,245,"data",{239,239,239,240,241,241,244}},
    {0,454,471,"tokens",{454,456,457,459,459,460,462,462,462,466,469}},
    {0,305,349,"out",{305,307,308,330,338,342,343}},
    {0,1,1199,"sc_pp_stringize",{351,504,523}},
    {0,1,1199,"sc_pp_arg_tokens",{407,414,520}},
    {0,1,1199,"sc_pp_expand_arg",{411,498,528}},
    {0,519,541,"data",{520,523,529,529,534}},
    {0,519,541,"len",{521,523,530,530,532,533}},
    {0,1,1199,"sc_pp_paste",{305,462}},
    {0,1,1199,"sc_pp_substitute",{451,473,501,560}},
    {0,1,1199,"sc_pp_finish_pastes",{454,502,561}},
    {0,1,1199,"sc_pp_add_replacement",{255,508,536,546}},
    {0,1,1199,"sc_intern_n",{302,340,388,389}},
    {3,1,717,"sc_intern_n",{414,531,602}},
    {0,1,1199,"sc_arena_alloc_array",{50,115}},
    {0,1,1199,"sc_arena_alloc",{269}}
};
static bool wordchar(unsigned char c) { return isalnum(c) || c=='_'; }
static void coverage(void) {
    const char *paths[]={"src/front/pp.c","src/common/intern.c","src/common/arena.c","src/front/lex.c"};
    Blob units[COUNT44(paths)];
    for (size_t j=0;j<COUNT44(paths);j++) units[j]=read_file(paths[j]);
    for (size_t j=0;j<COUNT44(census);j++) {
        const Use *u=&census[j];
        unsigned n=0,line=1;
        for (const char *p=units[u->unit].data;*p;) {
            if (*p=='\n') line++;
            if (!wordchar(*p)) { p++; continue; }
            const char *start=p++;
            while (wordchar(*p)) p++;
            if (line>=u->begin && line<=u->end && (size_t)(p-start)==strlen(u->word)
                && !memcmp(start,u->word,p-start)) {
                if (n>=COUNT44(u->lines) || u->lines[n++]!=line) {
                    fprintf(stderr,"GD44 occurrence %s %u\n",u->word,line);
                    exit(5);
                }
            }
        }
        require(n<COUNT44(u->lines) && !u->lines[n],"incomplete census");
    }
    for (size_t j=0;j<COUNT44(paths);j++) free(units[j].data);
}

/* Independent lower bound on the projection. Omitting a required case
 * in the shared statement must fail even with a regenerated certificate. */
static void arc(enum Cut from,enum Action act,enum Cut to,unsigned site) {
    size_t n=0;
    for (size_t i=0;i<COUNT44(edges);i++) {
        Arc e=edges[i];
        n+=e.from==from && e.to==to && e.action==act && e.site==site;
    }
    require(n==1,"missing alternative");
}
static void alternatives(void) {
    for (unsigned j=0;j<2;j++) {
        arc(Start,Acquire,Buffer,363+j);
        arc(Buffer,Inspect,Query,388+j);
        arc(Returned,Retire,Finished,390+j);
        arc(Query,ReadBack,Returned,j?112:89);
        arc(Paste,Keep,Failure,j?348:316);
        arc(Paste,WriteBack,Fold,j?348:309);
        arc(Owned,Keep,Fold,j?561:502);
        arc(Start,Keep,Building,j?556:499);
        enum Cut active=j?Owned:Building;
        arc(active,Keep,Finished,498);
        arc(active,Keep,Finished,528);
        arc(active,Keep,Finished,517);
        arc(active,Keep,Finished,256);
        arc(active,Keep,active,501);
        arc(active,Keep,active,414);
        const unsigned errors[]={478,486,493,496,511,523,543};
        for (size_t k=0;k<COUNT44(errors);k++) arc(active,Keep,Finished,errors[k]);
    }
    arc(Start,Keep,Finished,358);
    arc(Start,Stop,Terminal,365);
    arc(Buffer,Stop,Terminal,365);
    arc(Buffer,Keep,Buffer,379);
    arc(Query,Keep,Query,76);
    arc(Query,Keep,Query,88);
    arc(Query,Keep,Query,132);
    arc(Query,Stop,Terminal,79);
    arc(Returned,Keep,Returned,389);
    arc(Building,Stop,Terminal,240);
    arc(Owned,Stop,Terminal,237);
    arc(Owned,Stop,Terminal,240);
    arc(Fold,Keep,Finished,460);
    arc(Fold,Keep,Finished,469);
    arc(Building,Keep,Finished,469);
    arc(Paste,Stop,Terminal,319);
    arc(Paste,Keep,Paste,332);
    arc(Owned,Weak,Owned,529);
    arc(Owned,Keep,Owned,525);
    arc(Fold,Mutate,Paste,462);
    arc(Failure,WriteBack,Finished,463);
    arc(Building,Acquire,Allocated,241);
    arc(Owned,Replace,Detached,239);
    arc(Detached,Rebind,Allocated,241);
    arc(Allocated,Exclusive,Owned,244);
    arc(Owned,Exclusive,Owned,244);
    arc(Fold,Exclusive,Fold,466);
    for (size_t i=0;i<COUNT44(edges);i++)
        if (edges[i].to==Owned && edges[i].from!=Owned)
            require(edges[i].from==Allocated && edges[i].action==Exclusive &&
                    edges[i].site==244,"uninitialized entry");
}
