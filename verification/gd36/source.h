/* A closed source map. The byte pins prevent a new operation on an
 * already covered line from inheriting that line's old classification. */
static void prerequisite(const char *const command[]) {
    Result r = run_command(command);
    if (r.status) fprintf(stderr, "%s: %s\n", command[0], r.err.data);
    REQUIRE(r.status == 0);
    free_result(r);
}

static bool ident(char c) {
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9');
}

static bool mentions(const char *line, const char *name) {
    for (const char *p = line; *p; p++) {
        if (*p == '"' || *p == '\'') {
            char delimiter = *p;
            while (*++p && *p != delimiter) {
                if (*p == '\\') { p++; REQUIRE(*p); }
            }
            REQUIRE(*p);
            continue;
        }
        if (strncmp(p, name, strlen(name))) continue;
        if (p > line && (ident(p[-1]) || p[-1] == '.' || p[-1] == '>')) continue;
        if (!ident(p[strlen(name)])) return true;
    }
    return false;
}

static void bind_source(void) {
    prerequisite((const char *[]){"sha256sum","--quiet","-c","verification/gd36/source.sha256",nullptr});
    prerequisite((const char *[]){"build/tests/gd32_check",nullptr});
    prerequisite((const char *[]){"build/tests/gd35_descriptors",nullptr});
    prerequisite((const char *[]){"build/tests/gd35_replay","--resources","build/gd35/fold.cert",nullptr});

    FILE *f = fopen("src/front/pp.c", "rb");
    REQUIRE(f);
    char line[1024];
    for (unsigned row = 1; row <= 605; row++) {
        REQUIRE(fgets(line, sizeof line, f) && strchr(line, '\n'));
        for (unsigned i = 1; i < Carriers; i++) {
            const CarrierRule *r = region + i;
            if (row < r->first || row > r->last) continue;
            bool classified = false;
            for (const Use *u = r->sites; u->line; u++) {
                REQUIRE(u->line >= r->first && u->line <= r->last && u->to < Carriers);
                classified |= u->line == row;
            }
            if (classified != mentions(line, r->name)) {
                fprintf(stderr, "unmatched use of %s at %u\n", r->name, row);
                exit(1);
            }
        }
    }
    REQUIRE(!fclose(f));
}
