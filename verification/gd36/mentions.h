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
