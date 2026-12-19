/* Inventory of compiler definitions from Fil-C's own checked C23 AST dumps.
 * It records only direct function definitions (a CompoundStmt child).
 * The original, unmodified dumps and preprocessing inputs remain evidence. */
#include <stdio.h>
#define REQUIRE(x)                                                                                         \
    do {                                                                                                   \
        if (!(x)) {                                                                                        \
            fprintf(stderr, "unsupported AST at %d\n", __LINE__);                                          \
            exit(2);                                                                                       \
        }                                                                                                  \
    } while (0)
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

enum { CAP = 16384, NAME_CAP = 160, PATH_CAP = 512 };
typedef struct Definition {
    char file[PATH_CAP], name[NAME_CAP];
    unsigned line;
} Definition;
static Definition entries[CAP];
static size_t count;

static bool top_level(const char *line) { return (line[0] == '|' || line[0] == '`') && line[1] == '-'; }
static bool direct_body(const char *line) {
    return (line[0] == '|' || line[0] == ' ') && line[1] == ' ' && (line[2] == '|' || line[2] == '`') &&
           !strncmp(line + 3, "-CompoundStmt ", 14);
}
static bool word(char c) { return isalnum((unsigned char)c) || c == '_'; }

static void save_definition(Definition definition) {
    for (size_t i = 0; i < count; ++i)
        if (!strcmp(entries[i].file, definition.file) && !strcmp(entries[i].name, definition.name)) {
            REQUIRE(entries[i].line == definition.line);
            return;
        }
    REQUIRE(count < CAP);
    entries[count++] = definition;
}

/* Keep every compiler definition, even outside the forward slice. An AST
 * address is neither an allocation identity nor a stable site identifier.
 * Use the TU and preorder line plus the first-child expression tree. */
typedef struct {
    unsigned row, level, children;
    const char *kind;
    char expression[4096];
} Effect;
static Effect stack[256];
static unsigned depth;
static FILE *events;
static bool starts(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }
static void append(Effect *e, const char *p, size_t n) {
    size_t used = strlen(e->expression);
    if (used + n + 2 >= sizeof e->expression)
        exit(3);
    e->expression[used++] = ' ';
    memcpy(e->expression + used, p, n);
    e->expression[used + n] = 0;
}
static void flush(const Definition *fn, const char *unit, unsigned level) {
    while (depth && stack[depth - 1].level >= level) {
        Effect *e = &stack[--depth];
        const char *rule = "open";
        if (!strcmp(fn->name, "sc_enter_scope") || !strcmp(fn->name, "sc_leave_scope"))
            rule = "stack";
        if (!strcmp(fn->name, "sc_arena_init"))
            rule = "init";
        if (!strcmp(fn->name, "sc_arena_alloc_aligned") || !strcmp(fn->name, "sc_arena_new_chunk") ||
            !strcmp(fn->name, "sc_arena_calloc_aligned"))
            rule = "extent";
        fprintf(events, "%s\t%u\t%s\t%s\t%s\t%s\t%s\t%s\n", unit, e->row, fn->file, fn->name, e->kind,
                e->expression, rule, "requires live target, owner, subrange and frame");
    }
}
static void effect(const char *unit, unsigned row, const Definition *fn, char *line) {
    unsigned level = (unsigned)strspn(line, " |`-");
    char *p = line + level;
    flush(fn, unit, level);
    const char *kind = nullptr;
    if (starts(p, "BinaryOperator ") && strstr(p, " '='"))
        kind = "assign";
    if (starts(p, "CompoundAssignOperator "))
        kind = "update";
    if (starts(p, "UnaryOperator ") && (strstr(p, " '++'") || strstr(p, " '--'")))
        kind = "increment";
    if (starts(p, "CallExpr "))
        kind = "call";
    if (starts(p, "VarDecl ") && strstr(p, " cinit"))
        kind = "init";
    if (starts(p, "InitListExpr "))
        kind = "aggregate";
    if (starts(p, "AtomicExpr ") || starts(p, "GCCAsmStmt "))
        kind = "opaque";
    if (starts(p, "IfStmt ") || starts(p, "CaseStmt ") || starts(p, "ForStmt ") ||
        starts(p, "WhileStmt ") || starts(p, "ReturnStmt ") || starts(p, "ConditionalOperator ") ||
        starts(p, "SwitchStmt ") || starts(p, "DoStmt ") || starts(p, "GotoStmt ") ||
        starts(p, "BreakStmt ") || starts(p, "ContinueStmt "))
        kind = "control";
    if (kind) {
        if (depth == 256)
            exit(3);
        Effect *e = &stack[depth++];
        *e = (Effect){.row = row, .level = level, .kind = kind};
        append(e, p, strcspn(p, " "));
        if (!strcmp(kind, "init")) {
            char *quote = strchr(p, 39);
            if (quote) {
                char *a = quote;
                while (a > p && a[-1] == ' ')
                    a--;
                char *b = a;
                while (b > p && word(b[-1]))
                    b--;
                append(e, b, (size_t)(a - b));
            }
        }
    }
    for (unsigned i = 0; i < depth; i++) {
        Effect *e = &stack[i];
        if (e->level + 2 == level)
            e->children++;
        if (level <= e->level || !strcmp(e->kind, "control") || !strcmp(e->kind, "aggregate") ||
            !strcmp(e->kind, "init"))
            continue;
        if (e->children > 1 && (!strcmp(e->kind, "call") ? e->children > 2 : true))
            continue;
        if (starts(p, "MemberExpr ")) {
            char *a = strstr(p, " lvalue ");
            if (a)
                append(e, a + 8, strcspn(a + 8, " "));
        } else if (starts(p, "DeclRefExpr ")) {
            char *q = strstr(p, " 0x");
            if (q)
                q = strstr(q + 3, " 0x");
            if (q && (q = strchr(q, 39))) {
                q++;
                append(e, q, strcspn(q, "'"));
            }
        } else if (starts(p, "ArraySubscriptExpr "))
            append(e, "[]", 2);
        else if (starts(p, "UnaryOperator ") && strstr(p, "prefix '*'"))
            append(e, "*", 1);
        else if (starts(p, "IntegerLiteral ")) {
            char *v = strrchr(p, ' ');
            if (v)
                append(e, v + 1, strcspn(v + 1, "\n"));
        }
    }
}
static void parse_dump(const char *path) {
    FILE *file = fopen(path, "r");
    REQUIRE(file);
    char line[32768], location[PATH_CAP] = {};
    unsigned source_line = 0;
    Definition current = {};
    bool pending = false;
    unsigned row = 0;
    while (fgets(line, sizeof line, file)) {
        row++;
        if (top_level(line))
            flush(&current, path, 0);
        REQUIRE(strchr(line, '\n') || feof(file));
        if (top_level(line)) {
            current.name[0] = 0;
            pending = false;
            char *range = strchr(line, '<');
            if (range) {
                ++range;
                if (!strncmp(range, "line:", 5))
                    source_line = (unsigned)strtoul(range + 5, nullptr, 10);
                else if (strncmp(range, "col:", 4)) {
                    const char *colon = strchr(range, ':'), *end = strchr(range, '>');
                    if (colon && end && colon < end && (size_t)(colon - range) < sizeof location) {
                        memcpy(location, range, (size_t)(colon - range));
                        location[colon - range] = 0;
                        source_line = (unsigned)strtoul(colon + 1, nullptr, 10);
                    } else
                        location[0] = 0;
                }
            }
            if (strncmp(line + 2, "FunctionDecl ", 13) || strncmp(location, "src/", 4))
                continue;
            const char *quote = strchr(line, '\'');
            if (!quote)
                continue;
            const char *name_end = quote;
            while (name_end > line && name_end[-1] == ' ')
                --name_end;
            const char *name = name_end;
            while (name > line && word(name[-1]))
                --name;
            size_t length = (size_t)(name_end - name);
            REQUIRE(length > 0 && length < sizeof current.name && source_line);
            memset(&current, 0, sizeof current);
            strcpy(current.file, location);
            memcpy(current.name, name, length);
            current.line = source_line;
            pending = true;
        } else if (pending && direct_body(line)) {
            save_definition(current);
            pending = false;
        }
        if (top_level(line) && !pending)
            current.name[0] = 0;
        if (!pending && current.name[0])
            effect(path, row, &current, line);
        char *ref = strstr(line, " Function 0x");
        if (!pending && current.name[0] && ref && strstr(line, "DeclRefExpr ")) {
            char *name = strchr(ref, 39);
            REQUIRE(name);
            char *end = strchr(++name, 39);
            REQUIRE(end);
            *end = 0;
            printf("%s\t%s\t%s\n", current.file, current.name, name);
        }
    }
    flush(&current, path, 0);
    REQUIRE(!ferror(file) && !fclose(file));
}
int main(int argc, char **argv) {
    REQUIRE(argc == 57);
    events = fopen(argv[1], "w");
    if (!events)
        return 4;
    for (int i = 2; i < argc; i++)
        parse_dump(argv[i]);
    REQUIRE(count == 1338);
    if (ferror(events) || fclose(events) || ferror(stdout))
        return 4;
}
