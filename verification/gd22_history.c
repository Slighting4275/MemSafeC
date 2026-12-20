/* The inherited decoders have no access to witness construction. */
#define main subject18_main
#include "gd18_source.c"
#undef main
#include "common/intern.h"
#include "affine_consequence.h"
#include "gd21_source.h"
#define ROW22(...) ((Form){{__VA_ARGS__}})
#include "gd22_index.h"
#include "gd22_transition.h"
#include "gd22_observer.h"
#include "gd22_production.h"
#include "gd22_fields.h"

enum {
    Imports, Init, Prefix, Capacity, Placement, Probe, Rehash, ReallocEntry,
    StringCopy, Publish, Internal, Writers, Callers, Consumers, External,
    History, Parser, Merge, Nodes
};
#define NEED(i) (1u << (i))

/* Open requirements of an individual production theorem are kept
 * separate from the dependencies of its represented transition rule. */
static bool closure22(const Byte22 *edges, bool report) {
    static const char *names[] = {
        "GD20-GD21", "init", "prefix", "capacity", "placement", "probe", "rehash",
        "realloc", "strndup", "publication", "framed-history", "external-writers",
        "caller-inputs", "last-uses", "external-applicability", "production-history",
        "parser-premise", "merge-interner-component"
    };
    const unsigned required[] = {
        0, NEED(Imports), NEED(Imports), NEED(Init), NEED(Init)|NEED(Prefix),
        NEED(Prefix)|NEED(Capacity)|NEED(Placement),
        NEED(Capacity)|NEED(Placement)|NEED(Probe),
        NEED(Prefix)|NEED(Capacity), NEED(Imports),
        NEED(Placement)|NEED(Probe)|NEED(Rehash)|NEED(ReallocEntry)|NEED(StringCopy),
        NEED(Init)|NEED(Prefix)|NEED(Capacity)|NEED(Placement)|NEED(Probe)|
            NEED(Rehash)|NEED(ReallocEntry)|NEED(StringCopy)|NEED(Publish),
        NEED(Imports)|NEED(Internal), NEED(Imports)|NEED(Internal), NEED(Imports)|NEED(Internal),
        NEED(Writers)|NEED(Callers)|NEED(Consumers), NEED(Internal)|NEED(External),
        NEED(History)|NEED(Imports), NEED(Parser)
    };
    unsigned reach[Nodes] = {}, residual[Nodes] = {}, direct = 0, pairs = 0;
    for (unsigned i = 0; i < Nodes; ++i) {
        unsigned inputs = unsigned_word(edges + 4*i);
        if (inputs >= NEED(i) || inputs != required[i]) return false;
        reach[i] = inputs;
        if (i >= Writers && i <= Consumers) residual[i] = NEED(i-Writers);
        for (unsigned j = 0; j < i; ++j) {
            if (!(inputs & NEED(j))) continue;
            ++direct;
            reach[i] |= reach[j];
            residual[i] |= residual[j];
            if (report) printf("edge\t%s\t%s\n", names[i], names[j]);
        }
        for (unsigned j = 0; j < i; ++j) pairs += !!(reach[i] & NEED(j));
        if (report) printf("node\t%s\t%s\t%u\n", names[i],
                           residual[i] ? "open" : "local", residual[i]);
    }
    if (report) printf("interner\tdirect=%u\tpairs=%u\topen=%u\tuniversal=%u\n",
                       direct,pairs,residual[History],!residual[History]);
    return edges[4*Nodes] == residual[Merge] && edges[4*Nodes+1] == !residual[History];
}

enum { Adder=100, Inverse=Adder+8, Selection=Inverse+8, Phase=Selection+8,
       Epoch=Phase+5, Observer=Epoch+8, Graph22=Observer+51, Witness22=Graph22+4*Nodes+2 };

static bool proof22(const Byte22 *w, size_t length, Transfer op, bool report) {
    return length == Witness22 && capacities(w,op) && permutation(w+Adder,op.stride) &&
        prefix_step(w+Selection) && migration22(w+Inverse,w+Adder) && progress22() &&
        transitions22(w+Phase,w+Epoch,op) && arguments22(op) &&
        observe22(w+Observer,w+Selection,w+Epoch) && closure22(w+Graph22,report);
}

static bool inventory22(void) {
    FILE *f = fopen("build/gd20/effects.tsv","r");
    if (!f) exit(4);
    char line[8192];
    unsigned calls = 0, definitions = 0, inits = 0, destroys = 0, stores = 0;
    while (fgets(line,sizeof line,f)) {
        if (!strchr(line,'\n')) exit(3);
        char *field[8];
        for (unsigned i = 0; i < 8; ++i) {
            field[i] = strtok(i ? nullptr : line,"\t\n");
            if (!field[i]) exit(5);
        }
        const char *kind = field[4], *expression = field[5];
        const char *role = nullptr;
        if (!strcmp(kind,"call")) {
            char name[160];
            if (sscanf(expression," CallExpr %159s",name) != 1) continue;
            if (!strcmp(name,"sc_arena_reset")) return false;
            if (!strcmp(name,"sc_intern_init")) {
                role = "initialize";
                ++inits;
            } else if (!strcmp(name,"sc_intern_destroy")) {
                role = "retire";
                ++destroys;
            } else if (!strcmp(name,"sc_intern") || !strcmp(name,"sc_intern_n")) {
                role = "lookup-or-insert";
                ++definitions;
            } else if (!strcmp(name,"sc_intern_len") || !strcmp(name,"sc_intern_str"))
                role = "observe";
            else if (!strncmp(name,"sc_arena_",9)) role = "arena";
            else if (!strcmp(field[2],"src/common/intern.c")) role = "helper";
            if (role) ++calls;
        } else if (!strcmp(field[2],"src/common/intern.c") && strcmp(kind,"control")) {
            role = "interner-candidate";
            ++stores;
        }
        if (role) printf("site\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n",role,field[0],
                         field[1],field[2],field[3],kind,expression);
    }
    if (ferror(f) || fclose(f)) exit(4);
    printf("projection\tcalls=%u\tlookup-or-insert=%u\tinit=%u\tretire=%u\tcandidates=%u\n",
           calls,definitions,inits,destroys,stores);
    return inits == 3 && destroys == 3 && definitions && stores;
}

#ifndef GD22_DRIVER
#define GD22_DRIVER main
#endif
int GD22_DRIVER(int argc, char **argv) {
    if (argc != 2) return 4;
    imports22();
    Transfer op = {};
    decode22(&op);
    callers22();
    if (!inventory22() || !members22() || !effects22()) return 2;
    FILE *certificate = fopen(argv[1],"rb");
    if (!certificate) return 4;
    Byte22 w[Witness22+1];
    size_t n = fread(w,1,sizeof w,certificate);
    if (ferror(certificate) || fclose(certificate)) return 4;
    if (!proof22(w,n,op,true)) return 1;
    for (size_t i = 0; i < n; ++i) {
        if (proof22(w,i,op,false)) return 1;
        w[i] ^= 255;
        if (proof22(w,n,op,false)) return 1;
        w[i] ^= 255;
    }
    unsigned changes = 0;
    for (unsigned mask = 1; mask < 64; ++mask) {
        Transfer bad = op;
        if (mask & 1) bad.stride = 2;
        if (mask & 2) bad.entry_factor = 1;
        if (mask & 4) bad.bucket_factor = 1;
        if (mask & 8) bad.decrement = 0;
        if (mask & 16) bad.link = 5;
        if (mask & 32) bad.count = -1;
        if (proof22(w,n,bad,false)) return 1;
        ++changes;
    }
    for (unsigned i = 0; i < Nodes; ++i) {
        for (unsigned j = 0; j <= i; ++j) {
            size_t at = Graph22 + 4*i + j/8;
            unsigned bit = 1u << (j%8);
            if (i != j && !(w[at] & bit)) continue;
            w[at] ^= bit;
            if (closure22(w+Graph22,false)) return 1;
            w[at] ^= bit;
            ++changes;
        }
    }
    w[n-2] = 0;
    w[n-1] = 1;
    if (closure22(w+Graph22,false)) return 1;
    ++changes;
    printf("GD22\tconditional history replay\t%zu bytes\t%zu refusals\tproduction applicability open\n",
           n,2*n+changes);
    return ferror(stdout) ? 4 : 0;
}
