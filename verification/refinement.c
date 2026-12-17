#include "refinement.h"
#include "core.h"

static int arity(CoreOp op) {
    switch (op) {
        case INPUT: case LITERAL: return 0;
        case READ: return 1;
        case ADD: case DIVIDE: return 2;
        case IF_ZERO: return 3;
    }
    return -1;
}

static bool prior(const RefProof *p, size_t current, size_t premise, size_t left, size_t right) {
    return premise < current && p->steps[premise].left == left && p->steps[premise].right == right;
}

static bool literal(const RefProof *p, size_t term, uint32_t value) {
    return p->terms[term].symbol.op == LITERAL && p->terms[term].symbol.literal == value;
}

static bool step_valid(const RefProof *p, const Symbol *symbols, size_t i) {
    const RefStep s = p->steps[i];
    if (s.left >= p->term_count || s.right >= p->term_count) return false;
    const RefTerm l = p->terms[s.left], r = p->terms[s.right];
    const Symbol a = l.symbol, b = r.symbol;
    switch (s.rule) {
        case REF_SAME:
            return s.left == s.right;
        case REF_SYMMETRY:
            return prior(p, i, s.first, s.right, s.left);
        case REF_TRANSITIVITY:
            return s.first < i && prior(p, i, s.first, s.left, p->steps[s.first].right) &&
                   prior(p, i, s.second, p->steps[s.first].right, s.right);
        case REF_CONGRUENCE: {
            if (a.op != b.op || l.unchecked != r.unchecked) return false;
            const int count = arity(a.op);
            if (count == 0) return a.op == INPUT || a.literal == b.literal;
            return prior(p, i, s.first, a.first, b.first) &&
                   (count < 2 || prior(p, i, s.second, a.second, b.second)) &&
                   (count < 3 || prior(p, i, s.third, a.third, b.third));
        }
        case REF_ADD_ZERO:
            return a.op == ADD && ((literal(p, a.first, 0) && s.right == a.second) ||
                                   (literal(p, a.second, 0) && s.right == a.first));
        case REF_FOLD: {
            if ((a.op != ADD && a.op != DIVIDE) || b.op != LITERAL) return false;
            const Symbol x = symbols[a.first], y = symbols[a.second];
            if (x.op != LITERAL || y.op != LITERAL) return false;
            if (a.op == ADD) return b.literal == (uint32_t)((uint64_t)x.literal + y.literal);
            return y.literal != 0 && b.literal == x.literal / y.literal;
        }
        case REF_SELECT:
            return a.op == IF_ZERO && symbols[a.first].op == LITERAL &&
                   s.right == (symbols[a.first].literal == 0 ? a.second : a.third);
        case REF_BOUNDS:
            return a.op == READ && b.op == READ && !l.unchecked && r.unchecked && a.first == b.first &&
                   check_certificate(symbols, p->ranges, a.first + 1, p->input) &&
                   p->ranges[a.first].claim.high < CORE_CELL_COUNT;
    }
    return false;
}

bool ref_check(const RefProof *p) {
    if (p == nullptr || p->term_count == 0 || p->term_count > REF_MAX_TERMS ||
        p->step_count == 0 || p->step_count > REF_MAX_STEPS || p->input.low > p->input.high ||
        p->source >= p->term_count || p->target >= p->term_count) return false;
    Symbol symbols[REF_MAX_TERMS];
    for (size_t i = 0; i < p->term_count; ++i) {
        const RefTerm term = p->terms[i];
        const Symbol s = term.symbol;
        const int n = arity(s.op);
        if (n < 0 || (term.unchecked && (s.op != READ || i <= p->source)) ||
            (n >= 1 && s.first >= i) || (n >= 2 && s.second >= i) || (n == 3 && s.third >= i)) return false;
        symbols[i] = s;
    }
    for (size_t i = 0; i < p->step_count; ++i) {
        if (!step_valid(p, symbols, i)) return false;
    }
    return prior(p, p->step_count, p->step_count - 1, p->source, p->target);
}
