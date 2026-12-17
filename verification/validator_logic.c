#include "validator_logic.h"

#include <limits.h>

void vl_init(ValidatorLogic *logic) {
    *logic = (ValidatorLogic){ .word_count = 1, .predicate_count = 2, .budget = 100000 };
    logic->predicates[LOGIC_FALSE].variable = UINT_MAX;
    logic->predicates[LOGIC_TRUE].variable = UINT_MAX;
}

static WordTerm intern_word(ValidatorLogic *logic, WordNode key) {
    if (key.operation != WORD_ATOM) {
        for (WordTerm term = 1; term < logic->word_count; ++term) {
            const WordNode n = logic->words[term];
            if (n.operation == key.operation && n.literal == key.literal && n.left == key.left &&
                n.right == key.right && n.width == key.width) return term;
        }
    }
    if (logic->word_count == LOGIC_CAPACITY) {
        logic->failed = true;
        return 0;
    }
    logic->words[logic->word_count] = key;
    return logic->word_count++;
}

WordTerm vl_word_input(ValidatorLogic *logic, unsigned width) {
    return intern_word(logic, (WordNode){ .operation = WORD_ATOM, .width = width });
}

WordTerm vl_literal(ValidatorLogic *logic, unsigned width, uint64_t value) {
    return intern_word(logic, (WordNode){ .operation = WORD_LITERAL, .literal = value, .width = width });
}

WordTerm vl_arithmetic(ValidatorLogic *logic, WordOperation operation, WordTerm a, WordTerm b) {
    if (a == 0 || b == 0 || logic->words[a].width != 64 || logic->words[b].width != 64 ||
        (operation != WORD_ADD && operation != WORD_MUL)) {
        logic->failed = true;
        return 0;
    }
    /* Both unsigned word operations commute. Interning is sufficient for
     * the pointwise transfer obligations. No completeness is assumed. */
    return intern_word(logic, (WordNode){ .operation = operation, .width = 64,
                                         .left = a < b ? a : b, .right = a < b ? b : a });
}

static Predicate decision(ValidatorLogic *logic, unsigned variable, Predicate low, Predicate high) {
    if (low == high) return low;
    for (Predicate p = 2; p < logic->predicate_count; ++p) {
        const PredicateNode n = logic->predicates[p];
        if (n.variable == variable && n.low == low && n.high == high) return p;
    }
    if (logic->predicate_count == LOGIC_CAPACITY) {
        logic->failed = true;
        return LOGIC_FALSE;
    }
    logic->predicates[logic->predicate_count] = (PredicateNode){ variable, low, high };
    return logic->predicate_count++;
}

Predicate vl_boolean_input(ValidatorLogic *logic) {
    return decision(logic, logic->variable_count++, LOGIC_FALSE, LOGIC_TRUE);
}

Predicate vl_equal(ValidatorLogic *logic, WordTerm a, WordTerm b) {
    if (a == 0 || b == 0 || logic->words[a].width != logic->words[b].width) {
        logic->failed = true;
        return LOGIC_FALSE;
    }
    if (a == b) return LOGIC_TRUE;
    const EqualityAtom atom = { .left = a < b ? a : b, .right = a < b ? b : a };
    for (unsigned i = 0; i < logic->atom_count; ++i) {
        if (logic->atoms[i].left == atom.left && logic->atoms[i].right == atom.right)
            return decision(logic, logic->atom_variable[i], LOGIC_FALSE, LOGIC_TRUE);
    }
    if (logic->atom_count == LOGIC_CAPACITY) {
        logic->failed = true;
        return LOGIC_FALSE;
    }
    logic->atom_variable[logic->atom_count] = logic->variable_count;
    logic->atoms[logic->atom_count++] = atom;
    return vl_boolean_input(logic);
}

static Predicate branch(const ValidatorLogic *logic, Predicate p, unsigned variable, bool value) {
    const PredicateNode node = logic->predicates[p];
    if (node.variable != variable) return p;
    return value ? node.high : node.low;
}

Predicate vl_choose(ValidatorLogic *logic, Predicate condition, Predicate yes, Predicate no) {
    if (logic->failed || logic->budget == 0) {
        logic->failed = true;
        return LOGIC_FALSE;
    }
    --logic->budget;
    if (condition == LOGIC_TRUE) return yes;
    if (condition == LOGIC_FALSE) return no;
    if (yes == no) return yes;
    if (yes == LOGIC_TRUE && no == LOGIC_FALSE) return condition;
    unsigned variable = logic->predicates[condition].variable;
    if (logic->predicates[yes].variable < variable) variable = logic->predicates[yes].variable;
    if (logic->predicates[no].variable < variable) variable = logic->predicates[no].variable;
    /* Shannon expansion with a shared variable order, including for the
     * free Word equality atoms. Both branches are required for equality. */
    const Predicate low = vl_choose(logic, branch(logic, condition, variable, false),
                                    branch(logic, yes, variable, false), branch(logic, no, variable, false));
    const Predicate high = vl_choose(logic, branch(logic, condition, variable, true),
                                     branch(logic, yes, variable, true), branch(logic, no, variable, true));
    return decision(logic, variable, low, high);
}
