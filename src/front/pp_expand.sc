/*
 * The table of macros and their expansion in Safe C23. The bootstrap emits this unit with
 * `emit-c --lib`; pp_expand_host.c adapts it to the C API in pp_expand.h.
 *
 * Nothing here allocates, lexes, interns or reads a spelling. A token is a few numbers: its
 * kind, its name, its hide set and the caller's own token that it stands for. The expansion
 * stops where it needs `##`, `#` or a longer array, and goes on when it is called again.
 *
 * Nothing recurses either. An argument that has to be expanded suspends the list around it
 * as a frame. The three lists of tokens are stacks: what a nested expansion adds to them is
 * above what the suspended ones have, and is gone when they go on.
 *
 * Stage 0 cannot link this module, because it needs an expander to emit it. It has
 * pp_expand.c instead, which nothing else links. selfhost_wf_test compares the two.
 */

#include <stddef.h>
#include <stdint.h>

/* The kinds that matter here, with the values of ScTokKind in token.h; pp_expand_host.c
 * checks that. A token of any other kind has a value without a name. */
enum PmKind : uint16_t {
    PM_EOF = 0, /* In a list, what an empty argument leaves for `##`. */
    PM_IDENT = 2,
    PM_KW_AUTO = 9, /* The keywords, any of which can name a macro, go from here */
    PM_KW_BIT_CAST = 65, /* to here. */
    PM_LPAREN = 66,
    PM_RPAREN = 67,
    PM_COMMA = 75,
    PM_HASH = 83,
    PM_HASH2 = 84,
};

struct PmToken {
    size_t what;  /* The caller's token that has its value and spelling. */
    size_t where; /* The caller's token that has its place in the source. */
    size_t hide;  /* The macros that it no longer calls: a node of `hides`, or 0. */
    uint32_t name;
    enum PmKind kind;
    bool space;  /* There is space before it. */
    bool pastes; /* It is a `##` that joins its neighbors, not one that an argument brought. */
};

/* A hide set is a list. Nodes never change, so sets share them. */
struct PmHide {
    size_t next;
    uint32_t name;
    uint32_t length; /* Of the list from here. */
};

struct PmMacro {
    size_t first_param; /* In `params`. */
    size_t param_count;
    size_t first_token; /* In `tokens`. */
    size_t token_count;
    uint32_t name;
    bool function_like;
    bool variadic;
};

/* An argument of a call: its tokens in `work`, and what they expand to once that is needed. */
struct PmArgument {
    size_t first;
    size_t count;
    size_t expansion;
    size_t expansion_count;
    bool expanded;
};

enum PmPhase : uint8_t {
    PM_SCAN = 0,   /* Look for the next call in the list. */
    PM_ARGUMENTS,  /* Read the arguments of the call. */
    PM_SUBSTITUTE, /* Copy the macro's tokens to `body`, with the arguments in place. */
    PM_SPELLED,    /* `made` is the string of a `#`. */
    PM_JOIN,       /* Do each `##` in `body`. */
    PM_JOINED,     /* `made` is the token of a `##`. */
    PM_HIDE,       /* The body is done. Find its hide set. */
    PM_RESCAN,     /* Put the body back in front of the list. */
};

/* A list being expanded, and the call in it that is under way. */
struct PmFrame {
    enum PmPhase phase;
    bool optional; /* The tokens being copied are those of a __VA_OPT__. */
    bool gap;      /* There was space since the last token kept. */
    size_t input;  /* The list is input[input..], its first token last. */
    size_t output; /* What is done of it is work[output..]. */

    struct PmToken name; /* The call. */
    size_t macro;
    size_t arguments;    /* Its arguments are args[arguments..]. */
    size_t argument;     /* The one being read or expanded. */
    size_t parens;       /* How many are open inside it. */
    size_t raw;          /* All of their tokens are work[raw..]. */
    size_t closing_hide; /* Of the `)`. */
    size_t body;         /* Its replacement is body[body..]. */

    size_t first; /* The macro's tokens to copy are tokens[first..end], */
    size_t next;  /* from here on. */
    size_t end;
    size_t mark;  /* The token being copied, or the `#` before it, */
    size_t shown; /* the token itself */
    size_t after; /* and where to go on after it. */
    size_t part;  /* Its string goes to body[part]. */
    size_t optional_mark; /* The same two for the __VA_OPT__ itself. */
    size_t optional_part;

    size_t kept; /* body[..kept] is done. */
    size_t read; /* The rest starts here. */
    size_t hide;
    size_t last_hide;  /* The last set joined with `hide`, */
    size_t last_union; /* and the result. */
};

enum PmPool : uint8_t {
    PM_INPUT = 0,
    PM_WORK,
    PM_BODY,
    PM_HIDES,
    PM_ARGS,
    PM_FRAMES,
};

enum PmStatus : uint8_t {
    PM_RUNNING = 0, /* Never returned. */
    PM_DONE,        /* work[..work_len] is the expansion. */
    /* Answer, then call again. */
    PM_GROW,   /* Make `pool` at least `room` long, keeping what it holds. */
    PM_PASTE,  /* Set the kind, name and `what` of `made` to those of `left` and `right` in one. */
    PM_STRING, /* The same with a string of `count` tokens from `first` on, in `body` if from_body, else in `work`. */
    /* An error at `at`. The expansion is over. */
    PM_TOO_DEEP,
    PM_TOO_MUCH_WORK,
    PM_ARGUMENT_COUNT,
    PM_OPEN_CALL,
    PM_NO_NEIGHBOR,
    PM_NO_PARAMETER,
    PM_OPT_NO_PAREN,
    PM_OPT_NESTED,
    PM_OPT_OPEN,
};

/* The caller's arrays. Only PM_GROW makes one longer during an expansion, and nothing is
 * read there that was not written before. The caller changes `macros`, `tokens` and
 * `params` between expansions. */
struct PmTables {
    const struct PmMacro[_Slice] macros;
    const struct PmToken[_Slice] tokens;
    const uint32_t[_Slice] params;
    struct PmToken[_Slice] input;
    struct PmToken[_Slice] work;
    struct PmToken[_Slice] body;
    struct PmHide[_Slice] hides; /* The first is not used. */
    struct PmArgument[_Slice] args;
    struct PmFrame[_Slice] frames; /* The suspended ones. */
};

/* An expansion. It starts as {}, but for the first five members, and with the list in
 * `input`, its first token last. */
struct PmRun {
    size_t input_len;
    size_t work_left; /* How many more tokens it may make or copy. */
    size_t max_depth;
    uint32_t va_args;
    uint32_t va_opt;

    size_t work_len;
    size_t body_len;
    size_t hide_count;
    size_t arg_count;
    size_t depth; /* Suspended frames. */
    struct PmFrame now;

    /* What it asks for, or where the error is. */
    size_t at; /* A token of the caller. */
    enum PmPool pool;
    size_t room;
    struct PmToken left;
    struct PmToken right;
    struct PmToken made; /* The `#` or `##`, until the caller answers. */
    bool from_body;
    size_t first;
    size_t count;
};

static constexpr size_t NONE = SIZE_MAX;

/* ==== The table ==== */

/* The macro with this name, or macros.len. */
size_t sc_pp_expand_core_find(const struct PmMacro[_Slice] macros, uint32_t name) {
    for (size_t i = 0; i < macros.len; ++i) {
        if (macros[i].name == name) return i;
    }
    return macros.len;
}

/* Puts a macro in macros[..count], in place of one with its name if there is one. If not,
 * there must be room for one more. Returns how many there are now. */
size_t sc_pp_expand_core_define(struct PmMacro[_Slice] macros, size_t count, struct PmMacro macro) {
    size_t at = sc_pp_expand_core_find(macros[..count], macro.name);
    macros[at] = macro;
    return at == count ? count + 1 : count;
}

/* Takes the macro with this name out of the table, if there is one. The last one gets its
 * place. Returns how many are left. */
size_t sc_pp_expand_core_undef(struct PmMacro[_Slice] macros, uint32_t name) {
    size_t at = sc_pp_expand_core_find(macros, name);
    if (at == macros.len) return macros.len;
    size_t last = macros.len - 1;
    macros[at] = macros[last];
    return last;
}

/* ==== Hide sets ==== */

static bool is_hidden(const struct PmHide[_Slice] hides, size_t set, uint32_t name) {
    for (size_t at = set; at != 0; at = hides[at].next) {
        if (hides[at].name == name) return true;
    }
    return false;
}

static size_t length_of(const struct PmHide[_Slice] hides, size_t set) {
    return set == 0 ? 0 : (size_t)hides[set].length;
}

/* The set and one more name. The caller made sure of the room. */
static size_t hide_name(struct PmRun *r, const struct PmTables *t, size_t set, uint32_t name) {
    size_t at = r->hide_count;
    t->hides[at] = (struct PmHide){ .next = set, .name = name, .length = (uint32_t)length_of(t->hides, set) + 1 };
    r->hide_count = at + 1;
    return at;
}

/* Needs room for all of `a`. */
static size_t intersect(struct PmRun *r, const struct PmTables *t, size_t a, size_t b) {
    if (a == b) return a;
    size_t result = 0;
    if (b == 0) return result;
    for (size_t at = a; at != 0; at = t->hides[at].next) {
        uint32_t name = t->hides[at].name;
        if (is_hidden(t->hides, b, name)) result = hide_name(r, t, result, name);
    }
    return result;
}

/* Needs room for all of `b`. */
static size_t unite(struct PmRun *r, const struct PmTables *t, size_t a, size_t b) {
    size_t result = a;
    for (size_t at = b; at != 0; at = t->hides[at].next) {
        uint32_t name = t->hides[at].name;
        if (!is_hidden(t->hides, result, name)) result = hide_name(r, t, result, name);
    }
    return result;
}

/* ==== Steps ==== */

static bool is_name(enum PmKind kind) {
    return kind == PM_IDENT || (kind >= PM_KW_AUTO && kind <= PM_KW_BIT_CAST);
}

static enum PmStatus fail(struct PmRun *r, enum PmStatus status, size_t at) {
    r->at = at;
    return status;
}

/* Whether an array has the room. If not, the caller returns PM_GROW before it changes
 * anything, and does the same step again later. */
static bool fits(struct PmRun *r, enum PmPool pool, size_t have, size_t need) {
    if (need <= have) return true;
    r->pool = pool;
    r->room = need;
    return false;
}

static bool charge(struct PmRun *r) {
    if (r->work_left == 0) return false;
    --r->work_left;
    return true;
}

/* Adds a token of the macro to the body, with space before it if the token `mark` has. */
static enum PmStatus add(struct PmRun *r, const struct PmTables *t, struct PmToken token) {
    if (!charge(r)) return fail(r, PM_TOO_MUCH_WORK, token.where);
    token.space = t->tokens[r->now.mark].space;
    t->body[r->body_len] = token;
    ++r->body_len;
    r->now.next = r->now.after;
    return PM_RUNNING;
}

/* The place of a parameter of the macro, or NONE. The variable arguments come last. */
static size_t param_of(const struct PmRun *r, const struct PmTables *t, const struct PmMacro *m, struct PmToken token) {
    if (!is_name(token.kind)) return NONE;
    for (size_t p = 0; p < m->param_count; ++p) {
        if (t->params[m->first_param + p] == token.name) return p;
    }
    return m->variadic && token.name == r->va_args ? m->param_count : NONE;
}

/* The end of the list: the expansion of an argument, or the whole. */
static enum PmStatus end_list(struct PmRun *r, const struct PmTables *t) {
    if (r->depth == 0) return PM_DONE;
    size_t output = r->now.output;
    --r->depth;
    r->now = t->frames[r->depth];
    size_t at = r->now.arguments + r->now.argument;
    /* Only here is an argument expanded, so an error leaves it as it was. */
    t->args[at].expansion = output;
    t->args[at].expansion_count = r->work_len - output;
    t->args[at].expanded = true;
    return PM_RUNNING;
}

/* Starts the call whose name is the next token. */
static enum PmStatus start_call(struct PmRun *r, const struct PmTables *t, struct PmToken name, size_t macro) {
    const struct PmMacro *m = &t->macros[macro];
    size_t count = m->param_count + (m->variadic ? 1 : 0);
    if (!fits(r, PM_ARGS, t->args.len, r->arg_count + count)) return PM_GROW;
    if (!charge(r)) return fail(r, PM_TOO_MUCH_WORK, name.where);
    r->input_len -= m->function_like ? 2 : 1; /* The name and the `(`. */
    r->now.phase = m->function_like ? PM_ARGUMENTS : PM_SUBSTITUTE;
    r->now.optional = false;
    r->now.name = name;
    r->now.macro = macro;
    r->now.arguments = r->arg_count;
    r->now.argument = 0;
    r->now.parens = 0;
    r->now.raw = r->work_len;
    r->now.closing_hide = 0;
    r->now.body = r->body_len;
    r->now.first = m->first_token;
    r->now.next = m->first_token;
    r->now.end = m->first_token + m->token_count;
    for (size_t i = 0; i < count; ++i) {
        t->args[r->arg_count] = (struct PmArgument){ .first = r->work_len };
        ++r->arg_count;
    }
    return PM_RUNNING;
}

static enum PmStatus scan(struct PmRun *r, const struct PmTables *t) {
    while (r->input_len > r->now.input) {
        if (!fits(r, PM_WORK, t->work.len, r->work_len + 1)) return PM_GROW;
        struct PmToken token = t->input[r->input_len - 1];
        if (is_name(token.kind)) {
            size_t macro = sc_pp_expand_core_find(t->macros, token.name);
            if (macro < t->macros.len && !is_hidden(t->hides, token.hide, token.name) &&
                (!t->macros[macro].function_like ||
                 (r->input_len - 1 > r->now.input && t->input[r->input_len - 2].kind == PM_LPAREN))) {
                return start_call(r, t, token, macro);
            }
        }
        --r->input_len;
        t->work[r->work_len] = token;
        ++r->work_len;
    }
    return end_list(r, t);
}

static enum PmStatus read_arguments(struct PmRun *r, const struct PmTables *t) {
    const struct PmMacro *m = &t->macros[r->now.macro];
    size_t call = r->now.name.where;
    while (r->input_len > r->now.input) {
        if (!fits(r, PM_WORK, t->work.len, r->work_len + 1)) return PM_GROW;
        --r->input_len;
        struct PmToken token = t->input[r->input_len];
        if (r->now.parens == 0 && token.kind == PM_RPAREN) {
            if (m->param_count == 0 ? !m->variadic && r->work_len != r->now.raw : r->now.argument + 1 < m->param_count) {
                return fail(r, PM_ARGUMENT_COUNT, call);
            }
            r->now.closing_hide = token.hide;
            r->now.phase = PM_SUBSTITUTE;
            return PM_RUNNING;
        }
        if (r->now.parens == 0 && token.kind == PM_COMMA && (!m->variadic || r->now.argument < m->param_count)) {
            ++r->now.argument;
            if (!m->variadic && r->now.argument >= m->param_count) return fail(r, PM_ARGUMENT_COUNT, call);
            t->args[r->now.arguments + r->now.argument].first = r->work_len;
            continue;
        }
        if (token.kind == PM_LPAREN) ++r->now.parens;
        if (token.kind == PM_RPAREN) --r->now.parens;
        /* A macro without parameters has nowhere to count them, and the `)` refuses them. */
        if (m->param_count != 0 || m->variadic) ++t->args[r->now.arguments + r->now.argument].count;
        t->work[r->work_len] = token;
        ++r->work_len;
    }
    return fail(r, PM_OPEN_CALL, call);
}

/* Suspends the list to expand an argument of its call. The input has room for it, since the
 * argument was there before the call was read. */
static enum PmStatus expand_argument(struct PmRun *r, const struct PmTables *t, size_t argument) {
    struct PmArgument a = t->args[r->now.arguments + argument];
    if (r->depth >= r->max_depth) return fail(r, PM_TOO_DEEP, r->now.name.where);
    if (!fits(r, PM_FRAMES, t->frames.len, r->depth + 1)) return PM_GROW;
    r->now.argument = argument;
    t->frames[r->depth] = r->now;
    ++r->depth;
    r->now = (struct PmFrame){ .phase = PM_SCAN, .input = r->input_len, .output = r->work_len };
    for (size_t i = a.count; i > 0; --i) {
        t->input[r->input_len] = t->work[a.first + i - 1];
        ++r->input_len;
    }
    return PM_RUNNING;
}

/* Finds the `)` of the __VA_OPT__ at `at` and leaves it in `close`. */
static enum PmStatus find_close(struct PmRun *r, const struct PmTables *t, size_t at, size_t *close) {
    size_t call = r->now.name.where;
    size_t i = at + 1;
    if (i == r->now.end || t->tokens[i].kind != PM_LPAREN) return fail(r, PM_OPT_NO_PAREN, call);
    size_t open = 1;
    for (++i; i < r->now.end; ++i) {
        enum PmKind kind = t->tokens[i].kind;
        if (kind == PM_LPAREN) ++open;
        if (kind == PM_RPAREN) {
            --open;
            if (open == 0) {
                *close = i;
                return PM_RUNNING;
            }
        }
        if (is_name(kind) && t->tokens[i].name == r->va_opt) return fail(r, PM_OPT_NESTED, call);
    }
    return fail(r, PM_OPT_OPEN, call);
}

static enum PmStatus ask_string(struct PmRun *r, bool from_body, size_t first, size_t count) {
    r->at = r->now.name.where;
    r->now.part = from_body ? first : r->body_len;
    r->from_body = from_body;
    r->first = first;
    r->count = count;
    r->made = (struct PmToken){ .what = r->now.shown, .where = r->at };
    r->now.phase = PM_SPELLED;
    return PM_STRING;
}

/* A token of the macro as its body has it. */
static struct PmToken replaced(const struct PmRun *r, const struct PmTables *t, size_t at) {
    struct PmToken token = t->tokens[at];
    token.where = r->now.name.where;
    token.pastes = token.kind == PM_HASH2;
    return token;
}

/* What an argument that is empty, or an empty __VA_OPT__, leaves. */
static enum PmStatus add_nothing(struct PmRun *r, const struct PmTables *t) {
    struct PmToken token = replaced(r, t, r->now.shown);
    token.kind = PM_EOF;
    return add(r, t, token);
}

/* Copies the tokens of an argument to the body. The first takes the space of the parameter. */
static enum PmStatus add_argument(struct PmRun *r, const struct PmTables *t, size_t first, size_t count) {
    if (count == 0) return add_nothing(r, t);
    if (!fits(r, PM_BODY, t->body.len, r->body_len + count)) return PM_GROW;
    for (size_t i = 0; i < count; ++i) {
        struct PmToken token = t->work[first + i];
        if (i == 0) token.space = t->tokens[r->now.shown].space;
        if (!charge(r)) return fail(r, PM_TOO_MUCH_WORK, token.where);
        t->body[r->body_len] = token;
        ++r->body_len;
    }
    r->now.next = r->now.after;
    return PM_RUNNING;
}

/* A __VA_OPT__(...). Its tokens go to the body like the others and are joined on their own. */
static enum PmStatus start_optional(struct PmRun *r, const struct PmTables *t, const struct PmMacro *m, bool spell) {
    size_t close = 0;
    enum PmStatus status = find_close(r, t, r->now.shown, &close);
    if (status != PM_RUNNING) return status;
    struct PmArgument rest = t->args[r->now.arguments + m->param_count];
    if (!rest.expanded) return expand_argument(r, t, m->param_count);
    r->now.after = close + 1;
    if (rest.expansion_count == 0) {
        if (spell) return ask_string(r, true, r->body_len, 0);
        return add_nothing(r, t);
    }
    r->now.optional = true;
    r->now.optional_mark = r->now.mark;
    r->now.optional_part = r->body_len;
    r->now.first = r->now.shown + 2;
    r->now.next = r->now.first;
    r->now.end = close;
    return PM_RUNNING;
}

/* The tokens of a __VA_OPT__ are in the body and joined. */
static enum PmStatus end_optional(struct PmRun *r, const struct PmTables *t) {
    const struct PmMacro *m = &t->macros[r->now.macro];
    r->now.mark = r->now.optional_mark;
    r->now.shown = r->now.first - 2;
    r->now.after = r->now.end + 1;
    r->now.optional = false;
    r->now.first = m->first_token;
    r->now.end = m->first_token + m->token_count;
    r->now.phase = PM_SUBSTITUTE;
    size_t part = r->now.optional_part;
    size_t count = r->body_len - part;
    if (r->now.mark != r->now.shown) return ask_string(r, true, part, count);
    if (count == 0) return add_nothing(r, t);
    t->body[part].space = t->tokens[r->now.shown].space;
    for (size_t i = part; i < r->body_len; ++i) {
        if (!charge(r)) return fail(r, PM_TOO_MUCH_WORK, t->body[i].where);
    }
    r->now.next = r->now.after;
    return PM_RUNNING;
}

static enum PmStatus substitute(struct PmRun *r, const struct PmTables *t) {
    const struct PmMacro *m = &t->macros[r->now.macro];
    while (r->now.next < r->now.end) {
        if (!fits(r, PM_BODY, t->body.len, r->body_len + 1)) return PM_GROW;
        size_t i = r->now.next;
        r->now.mark = i;
        bool spell = m->function_like && t->tokens[i].kind == PM_HASH;
        if (spell) ++i;
        if (i == r->now.end) return fail(r, PM_NO_PARAMETER, r->now.name.where);
        r->now.shown = i;
        r->now.after = i + 1;
        struct PmToken token = replaced(r, t, i);

        enum PmStatus status = PM_RUNNING;
        size_t p = param_of(r, t, m, token);
        if (m->variadic && is_name(token.kind) && token.name == r->va_opt) {
            status = start_optional(r, t, m, spell);
        } else if (p != NONE) {
            struct PmArgument a = t->args[r->now.arguments + p];
            if (spell) {
                status = ask_string(r, false, a.first, a.count);
            } else if ((i > r->now.first && t->tokens[i - 1].kind == PM_HASH2) ||
                       (i + 1 < r->now.end && t->tokens[i + 1].kind == PM_HASH2)) {
                status = add_argument(r, t, a.first, a.count); /* `##` takes it as it is. */
            } else if (!a.expanded) {
                status = expand_argument(r, t, p);
            } else {
                status = add_argument(r, t, a.expansion, a.expansion_count);
            }
        } else if (spell) {
            return fail(r, PM_NO_PARAMETER, r->now.name.where);
        } else {
            status = add(r, t, token);
        }
        if (status != PM_RUNNING || r->now.phase != PM_SUBSTITUTE) return status;
    }
    r->now.phase = PM_JOIN;
    r->now.kept = r->now.optional ? r->now.optional_part : r->now.body;
    r->now.read = r->now.kept;
    return PM_RUNNING;
}

/* The string takes the place of what a __VA_OPT__ put in the body. */
static enum PmStatus take_string(struct PmRun *r, const struct PmTables *t) {
    r->body_len = r->now.part;
    r->now.phase = PM_SUBSTITUTE;
    struct PmToken token = r->made;
    token.where = r->now.name.where;
    token.hide = 0;
    token.pastes = false;
    return add(r, t, token);
}

static enum PmStatus join(struct PmRun *r, const struct PmTables *t) {
    size_t start = r->now.optional ? r->now.optional_part : r->now.body;
    while (r->now.read < r->body_len) {
        size_t read = r->now.read;
        struct PmToken token = t->body[read];
        if (!token.pastes) {
            t->body[r->now.kept] = token;
            ++r->now.kept;
            r->now.read = read + 1;
            continue;
        }
        if (r->now.kept == start || read + 1 == r->body_len || t->body[read + 1].pastes) {
            return fail(r, PM_NO_NEIGHBOR, r->now.name.where);
        }
        struct PmToken left = t->body[r->now.kept - 1];
        struct PmToken right = t->body[read + 1];
        if (left.kind != PM_EOF && right.kind != PM_EOF) {
            if (!fits(r, PM_HIDES, t->hides.len, r->hide_count + length_of(t->hides, left.hide))) return PM_GROW;
            r->at = token.where;
            r->left = left;
            r->right = right;
            r->made = token;
            r->now.phase = PM_JOINED;
            return PM_PASTE;
        }
        bool space = left.space;
        if (left.kind == PM_EOF) left = right;
        left.space = space;
        t->body[r->now.kept - 1] = left;
        r->now.read = read + 2;
    }
    r->body_len = r->now.kept;
    if (r->now.optional) return end_optional(r, t);
    r->now.phase = PM_HIDE;
    return PM_RUNNING;
}

static enum PmStatus take_paste(struct PmRun *r, const struct PmTables *t) {
    struct PmToken token = r->made;
    token.where = r->at;
    token.hide = intersect(r, t, r->left.hide, r->right.hide);
    token.space = r->left.space;
    token.pastes = false;
    t->body[r->now.kept - 1] = token;
    r->now.read += 2;
    r->now.phase = PM_JOIN;
    return PM_RUNNING;
}

/* No token of the body calls this macro again, or any that the call itself was made by. */
static enum PmStatus find_hide(struct PmRun *r, const struct PmTables *t) {
    const struct PmMacro *m = &t->macros[r->now.macro];
    size_t hide = r->now.name.hide;
    if (!fits(r, PM_HIDES, t->hides.len, r->hide_count + length_of(t->hides, hide) + 1)) return PM_GROW;
    if (m->function_like) hide = intersect(r, t, hide, r->now.closing_hide);
    r->now.hide = hide_name(r, t, hide, m->name);
    r->now.last_hide = 0;
    r->now.last_union = r->now.hide;
    r->now.gap = false;
    r->now.kept = r->now.body;
    r->now.read = r->now.body;
    r->now.phase = PM_RESCAN;
    return PM_RUNNING;
}

/* Drops what empty arguments left, adds the hide set to each token and puts the body back
 * on the input. The space before what was dropped goes to the next token. */
static enum PmStatus rescan(struct PmRun *r, const struct PmTables *t) {
    size_t body = r->now.body;
    if (!fits(r, PM_INPUT, t->input.len, r->input_len + (r->body_len - body))) return PM_GROW;
    while (r->now.read < r->body_len) {
        struct PmToken token = t->body[r->now.read];
        /* The tokens of an argument mostly share a hide set, so the last union is kept.
         * Nodes never change, so tokens can share it too. */
        if (token.kind != PM_EOF && token.hide != 0 && token.hide != r->now.last_hide) {
            if (!fits(r, PM_HIDES, t->hides.len, r->hide_count + length_of(t->hides, token.hide))) return PM_GROW;
            r->now.last_hide = token.hide;
            r->now.last_union = unite(r, t, r->now.hide, token.hide);
        }
        if (r->now.read != body && token.space) r->now.gap = true;
        ++r->now.read;
        if (token.kind == PM_EOF) continue;
        token.space = r->now.kept == body ? r->now.name.space : r->now.gap;
        token.hide = token.hide == 0 ? r->now.hide : r->now.last_union;
        t->body[r->now.kept] = token;
        ++r->now.kept;
        r->now.gap = false;
    }
    bool gap = r->now.gap || (r->now.kept == body && r->now.name.space);
    if (gap && r->input_len > r->now.input) t->input[r->input_len - 1].space = true;
    for (size_t i = r->now.kept; i > body; --i) {
        t->input[r->input_len] = t->body[i - 1];
        ++r->input_len;
    }
    r->body_len = body;
    r->work_len = r->now.raw;
    r->arg_count = r->now.arguments;
    r->now.phase = PM_SCAN;
    return PM_RUNNING;
}

/* Expands until it needs something or is done. After a status that asks, call again with
 * the same expansion. */
enum PmStatus sc_pp_expand_core_run(struct PmRun *r, const struct PmTables *t) {
    if (r->hide_count == 0) r->hide_count = 1;
    for (;;) {
        enum PmStatus status = PM_RUNNING;
        switch (r->now.phase) {
            case PM_SCAN: status = scan(r, t); break;
            case PM_ARGUMENTS: status = read_arguments(r, t); break;
            case PM_SUBSTITUTE: status = substitute(r, t); break;
            case PM_SPELLED: status = take_string(r, t); break;
            case PM_JOIN: status = join(r, t); break;
            case PM_JOINED: status = take_paste(r, t); break;
            case PM_HIDE: status = find_hide(r, t); break;
            case PM_RESCAN: status = rescan(r, t); break;
        }
        if (status != PM_RUNNING) return status;
    }
}
