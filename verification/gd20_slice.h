/* May-call closure. Merge same-name static definitions conservatively.
 * The historical edges are function references. Add actual dispatch
 * targets from the decoded table. Never infer no effect from no edge. */
enum { FUNC20 = 2048, CALL20 = 8192 };
static char names20[FUNC20][160];
static unsigned used20;
static unsigned name20(const char *s) {
    for (unsigned i = 0; i < used20; i++)
        if (!strcmp(names20[i], s))
            return i;
    if (used20 >= FUNC20 || strlen(s) >= 160)
        exit(3);
    strcpy(names20[used20], s);
    return used20++;
}
static void slice20(const char *graph, const char *effects) {
    unsigned from[CALL20], to[CALL20], n = 0;
    FILE *f = fopen(graph, "r");
    if (!f)
        exit(4);
    char line[8192], a[160], b[160];
    while (fgets(line, sizeof line, f)) {
        if (n >= CALL20 - 9)
            exit(3);
        if (sscanf(line, "%*s %159s %159s", a, b) != 2)
            exit(5);
        from[n] = name20(a);
        to[n++] = name20(b);
    }
    if (ferror(f) || fclose(f))
        exit(4);
    if (n != 5017)
        exit(2);
    for (unsigned i = 0; i < 9; i++) {
        from[n] = name20("frontend_step");
        to[n++] = name20(passes[i]);
        printf("dispatch\tfrontend_step\t%s\n", passes[i]);
    }
    bool callers[FUNC20] = {}, slice[FUNC20] = {};
    unsigned entry = name20("sc_enter_scope");
    callers[entry] = true;
    slice[name20("sc_frontend_init")] = slice[name20("sc_frontend_run")] =
        slice[name20("sc_frontend_destroy")] = true;
    bool changed;
    do {
        changed = false;
        for (unsigned i = 0; i < n; i++) {
            if (callers[to[i]] && !callers[from[i]])
                changed = callers[from[i]] = true;
            if (slice[from[i]] && !slice[to[i]])
                changed = slice[to[i]] = true;
        }
    } while (changed);
    unsigned producers = 0;
    for (unsigned i = 0; i < used20; i++) {
        if (callers[i] && i != entry) {
            printf("caller\t%s\tapplicability open\n", names20[i]);
            producers++;
        }
        if (slice[i])
            printf("reachable\t%s\n", names20[i]);
    }
    f = fopen(effects, "r");
    if (!f)
        exit(4);
    unsigned writes = 0, entries = 0, inits = 0, conditional = 0, branch = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strchr(line, '\n') || sscanf(line, "%*s %*u %*s %159s %159s", a, b) != 2)
            exit(5);
        unsigned k = name20(a);
        if (!slice[k] && !callers[k])
            continue;
        if (!strcmp(b, "call")) {
            entries += strstr(line, " CallExpr sc_enter_scope ") != nullptr;
            inits += strstr(line, " CallExpr sc_mir_emit ") != nullptr;
            if (!strstr(line, " CallExpr memcpy ") && !strstr(line, " CallExpr memset ") &&
                !strstr(line, " CallExpr memmove ") && !strstr(line, " CallExpr free ") &&
                !strstr(line, " CallExpr realloc "))
                continue;
        }
        if (!strcmp(b, "control")) {
            branch++;
            continue;
        }
        writes++;
        conditional += strstr(line, "\topen\t") == nullptr;
    }
    if (ferror(f) || fclose(f))
        exit(4);
    if (entries != scope.entries || inits != scope.literals || !callers[name20("main")] ||
        !callers[name20("check_choice")] || !slice[entry])
        exit(2);
    printf("slice\tcallers=%u\twrite candidates=%u\tconditional "
           "groups=%u\tcontrol=%u\tentries=%u\tinitializers=%u\n",
           producers, writes, conditional, branch, entries, inits);
}
