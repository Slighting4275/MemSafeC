#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "soundness_model.h"

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
enum { CHILDREN = 5, NODE_LIMIT = 16384, REWRITE_LIMIT = 2048, LINE_LIMIT = 512 };
typedef unsigned Term;
typedef struct Node { unsigned symbol, variable; Sort sort; Term child[CHILDREN]; } Node;
typedef struct Equation { Term left, right; } Equation;
enum { PATTERN = COUNT(signature), RIGID };

static const struct { const char *name; Sort sort; } variables[] = {
    { "$w", WORD }, { "$w0", WORD }, { "$w1", WORD }, { "$w2", WORD },
    { "$w3", WORD }, { "$w4", WORD }, { "$x", INPUTS }, { "$k", KEY }, { "$j", KEY },
    { "$a", AFFINE }, { "$b", AFFINE }, { "$b0", BOOL }, { "$s", A_STATE },
    { "$m", W_STATE }, { "$e", EXPR }, { "$i", STEP }, { "$p", CODE }, { "$q", CODE },
    { "$t", TERMINAL }, { "$u", TERMINAL },
};
typedef Term Substitution[COUNT(variables)];

typedef struct Goal {
    const char *name, *equation, *premise, *split;
    bool induction, algebra, unfold_lift;
} Goal;

static const Goal goals[] = {
    { "literal", "dot lit $w $x = $w", .algebra = true },
    { "mapped-choice", "dot if-a $b0 $a $b $x = if-w $b0 dot $a $x dot $b $x", .split = "$b0" },
    { "lookup", "get-w lift $s $x $k = dot get-a $s $k $x",
      .split = "$s", .induction = true, .unfold_lift = true },
    { "constant-read", "get-w lift $s $x $k = $w", .premise = "get-a $s $k = lit $w" },
    { "expression", "eval-w $e lift $s $x $x = dot eval-a $e $s $x", .split = "$e", .algebra = true },
    { "step", "step-w $i lift $s $x $x = lift step-a $i $s $x", .split = "$i" },
    { "trace", "run-w $p lift $s $x $x = lift run-a $p $s $x", .split = "$p", .induction = true },
    { "terminal", "obs-w $t lift $s $x = obs-lift obs-a $t $s $x", .split = "$t" },
    { "acceptance",
      "obs-w $t run-w $p lift NilA $x $x = obs-w $u run-w $q lift NilA $x $x",
      .premise = "obs-a $t run-a $p NilA = obs-a $u run-a $q NilA" },
};

typedef struct Kernel {
    Node nodes[NODE_LIMIT];
    unsigned count, fresh, proved, cases;
    Equation definition[COUNT(definitions)], theorem[COUNT(goals)];
    bool exhausted, quiet;
} Kernel;

static Term make(Kernel *k, Node node) {
    for (Term i = 1; i < k->count; ++i) {
        const Node *old = &k->nodes[i];
        if (old->symbol == node.symbol && old->variable == node.variable && old->sort == node.sort &&
            memcmp(old->child, node.child, sizeof node.child) == 0) return i;
    }
    if (k->count == NODE_LIMIT) {
        k->exhausted = true;
        return 0;
    }
    k->nodes[k->count] = node;
    return k->count++;
}

static unsigned variable(const char *name, size_t length) {
    for (unsigned i = 0; i < COUNT(variables); ++i)
        if (strlen(variables[i].name) == length && strncmp(name, variables[i].name, length) == 0) return i;
    return COUNT(variables);
}

static Term parse(Kernel *k, const char **cursor, unsigned depth) {
    if (depth == 48) return 0;
    const char *start = *cursor + strspn(*cursor, " \t");
    const size_t length = strcspn(start, " \t=\n");
    *cursor = start + length;
    const unsigned v = variable(start, length);
    if (v < COUNT(variables)) return make(k, (Node){ .symbol = PATTERN, .variable = v, .sort = variables[v].sort });
    for (unsigned i = 0; i < COUNT(signature); ++i) {
        const Signature *sig = &signature[i];
        if (strlen(sig->name) != length || strncmp(sig->name, start, length) != 0) continue;
        Node node = { .symbol = i, .sort = sig->sort };
        for (unsigned j = 0; j < sig->arity; ++j) {
            node.child[j] = parse(k, cursor, depth + 1);
            if (node.child[j] == 0 || k->nodes[node.child[j]].sort != sig->child[j]) return 0;
        }
        return make(k, node);
    }
    return 0;
}

static Equation equation(Kernel *k, const char *source) {
    const Term left = parse(k, &source, 0);
    source += strspn(source, " \t");
    if (left == 0 || *source++ != '=') return (Equation){};
    const Term right = parse(k, &source, 0);
    if (right == 0 || k->nodes[left].sort != k->nodes[right].sort || source[strspn(source, " \t")] != '\0')
        return (Equation){};
    return (Equation){ left, right };
}

static bool match(const Kernel *k, Term pattern, Term term, Substitution bindings) {
    const Node p = k->nodes[pattern], t = k->nodes[term];
    if (p.sort != t.sort) return false;
    if (p.symbol == PATTERN) {
        if (bindings[p.variable] == 0) bindings[p.variable] = term;
        return bindings[p.variable] == term;
    }
    if (p.symbol != t.symbol || p.variable != t.variable) return false;
    if (p.symbol == RIGID) return true;
    for (unsigned i = 0; i < signature[p.symbol].arity; ++i)
        if (!match(k, p.child[i], t.child[i], bindings)) return false;
    return true;
}

static Term substitute(Kernel *k, Term term, const Substitution bindings) {
    Node n = k->nodes[term];
    if (n.symbol == PATTERN) return bindings[n.variable];
    if (n.symbol == RIGID) return term;
    for (unsigned i = 0; i < signature[n.symbol].arity; ++i) {
        n.child[i] = substitute(k, n.child[i], bindings);
        if (n.child[i] == 0) return 0;
    }
    return make(k, n);
}

static Equation instance(Kernel *k, Equation eq, const Substitution bindings) {
    if (eq.left == 0) return eq;
    return (Equation){ substitute(k, eq.left, bindings), substitute(k, eq.right, bindings) };
}

static Term apply(Kernel *k, Equation eq, Term term) {
    Substitution bindings = {};
    if (eq.left != 0 && match(k, eq.left, term, bindings)) {
        const Term out = substitute(k, eq.right, bindings);
        if (out != 0) return out;
        k->exhausted = true;
    }
    return term;
}

/* Each call returns the result of one equality substitution, at the root
 * or under a congruence. Ring expansion goes last so that structural rules
 * can match terms such as lift and dot before they are unfolded. */
static Term rewrite(Kernel *k, Term term, Equation premise, Equation ih, const Goal *goal, unsigned depth) {
    if (depth == 96 || k->exhausted) {
        k->exhausted = true;
        return term;
    }
    Term next = apply(k, premise, term);
    if (next != term) return next;
    next = apply(k, ih, term);
    if (next != term) return next;
    for (unsigned i = 0; i < k->proved; ++i) {
        next = apply(k, k->theorem[i], term);
        if (next != term) return next;
    }
    for (unsigned i = 0; i < COUNT(definitions); ++i) {
        const Orientation orientation = definitions[i].orientation;
        if (orientation == RING_RULE || (orientation == LIFT_BASE && !goal->unfold_lift)) continue;
        Equation eq = k->definition[i];
        if (orientation == LIFT_STEP && !goal->unfold_lift) eq = (Equation){ eq.right, eq.left };
        next = apply(k, eq, term);
        if (next != term) return next;
    }
    Node node = k->nodes[term];
    if (node.symbol < COUNT(signature)) {
        for (unsigned i = 0; i < signature[node.symbol].arity; ++i) {
            next = rewrite(k, node.child[i], premise, ih, goal, depth + 1);
            if (next != node.child[i]) {
                node.child[i] = next;
                return make(k, node);
            }
        }
    }
    if (goal->algebra) {
        for (unsigned i = 0; i < COUNT(definitions); ++i) {
            if (definitions[i].orientation != RING_RULE) continue;
            next = apply(k, k->definition[i], term);
            if (next != term) return next;
        }
    }
    return term;
}

static Term normalize(Kernel *k, Term term, Equation premise, Equation ih, const Goal *goal) {
    for (unsigned i = 0; i < REWRITE_LIMIT && term != 0 && !k->exhausted; ++i) {
        Term next = rewrite(k, term, premise, ih, goal, 0);
        if (term == next) return term;
        term = next;
    }
    k->exhausted = true;
    return 0;
}

/* Free commutative polynomial algebra over Word64. Any other Word64 term
 * is an atom. Matching normal forms establishes equality for every choice
 * of atoms, including valuations in which distinct atoms coincide. */
enum { DEGREE = 4, MONOMIALS = 96 };
typedef struct Monomial { Term atom[DEGREE]; uint64_t coefficient; } Monomial;
typedef struct Polynomial { Monomial terms[MONOMIALS]; unsigned count; } Polynomial;

static bool add_monomial(Polynomial *p, Monomial m) {
    for (unsigned i = 0; i < p->count; ++i) {
        if (memcmp(p->terms[i].atom, m.atom, sizeof m.atom) != 0) continue;
        p->terms[i].coefficient += m.coefficient;
        return true;
    }
    if (p->count == MONOMIALS) return false;
    p->terms[p->count++] = m;
    return true;
}

static bool multiply(Polynomial *out, const Polynomial *a, const Polynomial *b) {
    for (unsigned i = 0; i < a->count; ++i) {
        for (unsigned j = 0; j < b->count; ++j) {
            const Monomial left = a->terms[i], right = b->terms[j];
            Monomial product = { .coefficient = left.coefficient * right.coefficient };
            if (product.coefficient == 0) continue;
            unsigned l = 0, r = 0;
            for (unsigned n = 0; n < DEGREE; ++n) {
                const Term x = l < DEGREE ? left.atom[l] : 0, y = r < DEGREE ? right.atom[r] : 0;
                if (x == 0 && y == 0) break;
                product.atom[n] = y == 0 || (x != 0 && x <= y) ? left.atom[l++] : right.atom[r++];
            }
            if ((l < DEGREE && left.atom[l] != 0) || (r < DEGREE && right.atom[r] != 0) ||
                !add_monomial(out, product)) return false;
        }
    }
    return true;
}

static bool polynomial(const Kernel *k, Term term, Polynomial *out) {
    const Node n = k->nodes[term];
    const char *name = n.symbol < COUNT(signature) ? signature[n.symbol].name : "";
    if (strcmp(name, "+") == 0 || strcmp(name, "*") == 0) {
        Polynomial a = {}, b = {};
        if (!polynomial(k, n.child[0], &a) || !polynomial(k, n.child[1], &b)) return false;
        if (*name == '*') return multiply(out, &a, &b);
        *out = a;
        for (unsigned i = 0; i < b.count; ++i)
            if (!add_monomial(out, b.terms[i])) return false;
        return true;
    }
    if (strcmp(name, "zero") == 0) return true;
    if (strcmp(name, "one") == 0) return add_monomial(out, (Monomial){ .coefficient = 1 });
    if (strcmp(name, "minus-one") == 0) return add_monomial(out, (Monomial){ .coefficient = UINT64_MAX });
    return add_monomial(out, (Monomial){ .atom = { term }, .coefficient = 1 });
}

static bool same_polynomial(const Kernel *k, Term a, Term b) {
    Polynomial left = {}, right = {};
    if (!polynomial(k, a, &left) || !polynomial(k, b, &right)) return false;
    for (unsigned i = 0; i < right.count; ++i) {
        Monomial m = right.terms[i];
        m.coefficient = UINT64_C(0) - m.coefficient;
        if (!add_monomial(&left, m)) return false;
    }
    for (unsigned i = 0; i < left.count; ++i)
        if (left.terms[i].coefficient != 0) return false;
    return true;
}

static void print_term(const Kernel *k, Term t) {
    const Node n = k->nodes[t];
    if (n.symbol == RIGID) fprintf(stderr, " @%u", n.variable);
    else if (n.symbol == PATTERN) fprintf(stderr, " %s", variables[n.variable].name);
    else {
        fprintf(stderr, " %s", signature[n.symbol].name);
        for (unsigned i = 0; i < signature[n.symbol].arity; ++i) print_term(k, n.child[i]);
    }
}

static bool branch(Kernel *k, const Goal *goal, Equation eq, Equation hypothesis, unsigned v, unsigned ctor) {
    Substitution rigid = {};
    for (unsigned i = 0; i < COUNT(variables); ++i)
        rigid[i] = make(k, (Node){ .symbol = RIGID, .sort = variables[i].sort, .variable = ++k->fresh });
    Equation ih = {};
    if (ctor < COUNT(signature)) {
        const Signature sig = signature[ctor];
        Node value = { .symbol = ctor, .sort = sig.sort };
        for (unsigned i = 0; i < sig.arity; ++i) {
            value.child[i] = make(k, (Node){ .symbol = RIGID, .sort = sig.child[i], .variable = ++k->fresh });
            if (goal->induction && sig.child[i] == sig.sort) {
                if (ih.left != 0 || hypothesis.left != 0) return false;
                Substitution generalized = {};
                for (unsigned j = 0; j < COUNT(variables); ++j)
                    generalized[j] = make(k, (Node){ .symbol = PATTERN, .sort = variables[j].sort, .variable = j });
                generalized[v] = value.child[i];
                ih = instance(k, eq, generalized);
            }
        }
        rigid[v] = make(k, value);
    }
    const Equation premise = instance(k, hypothesis, rigid);
    const Equation statement = instance(k, eq, rigid);
    const Term left = normalize(k, statement.left, premise, ih, goal);
    const Term right = normalize(k, statement.right, premise, ih, goal);
    if (!k->exhausted && (left == right ||
        (goal->algebra && k->nodes[left].sort == WORD && same_polynomial(k, left, right)))) {
        ++k->cases;
        return true;
    }
    if (!k->quiet)
        fprintf(stderr, "Unproved %s (%s)\n", goal->name, ctor < COUNT(signature) ? signature[ctor].name : "direct");
    if (!k->quiet && !k->exhausted) {
        print_term(k, left);
        fputs("\n!=\n", stderr);
        print_term(k, right);
        fputc('\n', stderr);
    }
    return false;
}

static bool prove(Kernel *k, const Goal *goal, Equation *out) {
    *out = equation(k, goal->equation);
    const Equation premise = goal->premise != nullptr ? equation(k, goal->premise) : (Equation){};
    if (out->left == 0 || (goal->premise != nullptr && premise.left == 0)) return false;
    if (goal->split == nullptr) return branch(k, goal, *out, premise, COUNT(variables), COUNT(signature));
    const unsigned v = variable(goal->split, strlen(goal->split));
    if (v == COUNT(variables)) return false;
    bool seen = false;
    for (unsigned i = 0; i < COUNT(signature); ++i) {
        if (!signature[i].constructor || signature[i].sort != variables[v].sort) continue;
        if (!branch(k, goal, *out, premise, v, i)) return false;
        seen = true;
    }
    return seen;
}

static bool line(FILE *file, const char *expected) {
    char text[LINE_LIMIT];
    if (fgets(text, sizeof text, file) == nullptr) return false;
    const size_t length = strlen(expected);
    return strncmp(text, expected, length) == 0 && text[length] == '\n' && text[length + 1] == '\0';
}

static bool check(Kernel *k, FILE *file) {
    if (!line(file, "tv-validator-soundness-v1")) return false;
    for (unsigned i = 0; i < COUNT(definitions); ++i) {
        k->definition[i] = equation(k, definitions[i].equation);
        if (k->definition[i].left == 0) return false;
    }
    for (unsigned i = 0; i < COUNT(goals); ++i) {
        const Goal *goal = &goals[i];
        char heading[LINE_LIMIT];
        const int n = snprintf(heading, sizeof heading, "%s %s%s%s%s", goal->name,
                               goal->split == nullptr ? "direct" : goal->induction ? "induct" : "cases",
                               goal->split == nullptr ? "" : " ", goal->split == nullptr ? "" : goal->split,
                               goal->unfold_lift ? " unfold-lift" : "");
        if (n < 0 || (size_t)n >= sizeof heading || !line(file, heading) ||
            !line(file, goal->equation) || (goal->premise != nullptr && !line(file, goal->premise))) return false;
        Equation theorem;
        if (!prove(k, goal, &theorem)) return false;
        /* Conditional lemmas are checked but cannot be used as global rewrites. */
        if (goal->premise == nullptr) k->theorem[k->proved++] = theorem;
    }
    return fgetc(file) == EOF && !ferror(file);
}

static bool reject_false_derivations(Kernel *k) {
    const Goal mutations[] = {
        { "invalid arithmetic", "dot lit $w $x = + $w one", .algebra = true },
        { "wrong update key", "get-w lift PutA $s $j $a $x $k = dot $a $x", .premise = nullptr },
        { "no acceptance premise",
          "obs-w $t run-w $p lift NilA $x $x = obs-w $u run-w $q lift NilA $x $x",
          .premise = nullptr },
        { "missing induction", "run-w $p lift $s $x $x = lift run-a $p $s $x", .split = "$p" },
        { "ill typed", "TrapW = RetA lit zero", .premise = nullptr },
    };
    k->quiet = true;
    /* Prove the purported trace equation without using the accepted trace
     * or terminal theorem. Its empty case holds, and its step must fail. */
    const Equation trace = equation(k, mutations[3].equation);
    unsigned preceding = 0;
    while (preceding < k->proved && k->theorem[preceding].left != trace.left) ++preceding;
    if (preceding == k->proved) return false;
    const unsigned all_theorems = k->proved;
    const unsigned cases = k->cases;
    for (unsigned i = 0; i < COUNT(mutations); ++i) {
        Equation invalid;
        k->proved = mutations[i].split != nullptr ? preceding : all_theorems;
        if (prove(k, &mutations[i], &invalid) || k->exhausted) return false;
    }
    k->cases = cases;
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *file = fopen(argv[1], "r");
    if (file == nullptr) return 2;
    static Kernel kernel = { .count = 1 };
    const bool valid = check(&kernel, file);
    if (fclose(file) != 0 || !valid || !reject_false_derivations(&kernel)) {
        fputs("REJECT validator soundness certificate\n", stderr);
        return 1;
    }
    printf("PASS validator model: %zu theorems, %u proof cases, 1 acceptance theorem\n",
           COUNT(goals), kernel.cases);
    puts("PASS validator proof kernel rejected 5 invalid derivations");
}
