/* Use declaration identity WITHIN each Fil-C AST. The textual name
 * "entries" is also used by the exit planner. Never carry host addresses
 * from one AST into the next, or write them into a certificate. */
static bool members22(void) {
    FILE *units = fopen("build/gd20/units.sha256","r");
    if (!units) exit(4);
    const char *names[] = {"arena","entries","count","entry_cap","buckets","bucket_cap"};
    unsigned scanned = 0, owners = 0, internal = 0, outside = 0;
    char line[16384], path[512];
    while (fgets(line,sizeof line,units)) {
        if (sscanf(line,"%*64s %500s",path) != 1) exit(5);
        size_t n = strlen(path);
        if (n < 3 || strcmp(path+n-2,".i")) exit(5);
        strcpy(path+n-1,"ast");
        FILE *unit = fopen(path,"r");
        if (!unit) exit(4);
        unsigned row = 0, fields = 0;
        char ids[6][40] = {};
        bool found = false;
        size_t read_depth = 0;
        ++scanned;
        while (fgets(line,sizeof line,unit)) {
            ++row;
            if (!strchr(line,'\n')) exit(3);
            if (strstr(line,"RecordDecl ") && strstr(line," struct ScInterner definition")) {
                if (found) return false;
                ++owners;
                found = true;
                continue;
            }
            if (!found) continue;
            if (fields < 6) {
                char *decl = strstr(line,"FieldDecl ");
                char key[80];
                snprintf(key,sizeof key," %s '",names[fields]);
                if (!decl || !strstr(decl,key) ||
                    sscanf(decl,"FieldDecl %39s",ids[fields]) != 1) return false;
                ++fields;
                continue;
            }
            char *cast = strstr(line,"ImplicitCastExpr ");
            size_t previous = read_depth;
            read_depth = cast && strstr(cast,"<LValueToRValue>") ? (size_t)(cast-line) : 0;
            char *member = strstr(line,"MemberExpr ");
            if (!member) continue;
            char *id = strrchr(member,' ');
            if (!id) return false;
            ++id;
            id[strcspn(id,"\r\n")] = 0;
            for (unsigned i = 0; i < 6; ++i) {
                if (strcmp(ids[i],id)) continue;
                char key[80];
                snprintf(key,sizeof key,"%s %s",names[i],id);
                if (!strstr(member,key)) return false;
                if (strcmp(path,"build/gd20/common/intern.ast")) {
                    ++outside;
                    if (!previous || previous+2 != (size_t)(member-line)) return false;
                    bool snapshot = i == 2 && (!strcmp(path,"build/gd20/backend/dwarf.ast") ||
                                               !strcmp(path,"build/gd20/sema/typeck.ast"));
                    bool borrow = i == 0 && !strcmp(path,"build/gd20/backend/enc_driver.ast");
                    if (!snapshot && !borrow) return false;
                } else ++internal;
                printf("field\t%s\t%u\t%s\n",path,row,names[i]);
            }
        }
        if (ferror(unit) || fclose(unit)) exit(4);
        if (found && fields != 6) return false;
    }
    if (ferror(units) || fclose(units)) exit(4);
    printf("typed-members\tunits=%u\tdeclaring=%u\tinternal=%u\texternal=%u\n",
           scanned,owners,internal,outside);
    return scanned == 55 && owners == 45 && internal == 43 && outside == 3;
}

/* Least may-effect solution on the historical production graph. An
 * unresolved indirect edge is a separate coverage premise. Joining
 * duplicate static spellings can add effects and never proves absence
 * of a writer through a different spelling. */
enum { Access22=1, Extend22=2, Allocate22=4, End22=8, Start22=16 };
static char symbols22[4096][160];
static unsigned symbol_count22;

static unsigned symbol22(const char *name) {
    for (unsigned i = 0; i < symbol_count22; ++i)
        if (!strcmp(name,symbols22[i])) return i;
    if (symbol_count22 == 4096 || strlen(name) >= 160) exit(3);
    strcpy(symbols22[symbol_count22],name);
    return symbol_count22++;
}

static bool effects22(void) {
    static unsigned caller[8192], callee[8192], effect[4096];
    unsigned edges = 0;
    FILE *graph_file = fopen("build/gd20/graph.tsv","r");
    if (!graph_file) exit(4);
    char line[2048], a[160], b[160];
    while (fgets(line,sizeof line,graph_file)) {
        if (edges == 8192 || !strchr(line,'\n')) exit(3);
        if (sscanf(line,"%*s %159s %159s",a,b) != 2) exit(5);
        caller[edges] = symbol22(a);
        callee[edges++] = symbol22(b);
    }
    if (ferror(graph_file) || fclose(graph_file)) exit(4);
    effect[symbol22("sc_intern_n")] = Access22|Extend22;
    effect[symbol22("sc_intern_len")] = Access22;
    effect[symbol22("sc_intern_str")] = Access22;
    effect[symbol22("sc_arena_alloc_aligned")] = Allocate22;
    effect[symbol22("sc_intern_destroy")] = End22;
    effect[symbol22("sc_arena_destroy")] = End22;
    effect[symbol22("sc_arena_reset")] = End22;
    effect[symbol22("sc_intern_init")] = Start22;
    bool changed;
    do {
        changed = false;
        for (unsigned i = 0; i < edges; ++i) {
            unsigned former = effect[caller[i]];
            effect[caller[i]] |= effect[callee[i]];
            changed |= former != effect[caller[i]];
        }
    } while (changed);
    for (unsigned i = 0; i < symbol_count22; ++i)
        if (effect[i]) printf("may-effect\t%s\t%u\n",symbols22[i],effect[i]);
    const char *required[] = {"sc_preprocess_file","sc_pp_process_file","sc_lex_file",
        "sc_parse","sc_parse_block_item","frontend_parse_source","frontend_parse"};
    for (unsigned i = 0; i < sizeof required / sizeof *required; ++i)
        if (effect[symbol22(required[i])] != (Access22|Extend22|Allocate22)) return false;
    return edges == 5018;
}
