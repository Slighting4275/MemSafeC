#ifndef MEMSAFEC_VALIDATOR_LOGIC_H
#define MEMSAFEC_VALIDATOR_LOGIC_H

#include <stdint.h>

typedef unsigned WordTerm;
typedef unsigned Predicate;

enum { LOGIC_CAPACITY = 2048, LOGIC_FALSE = 0, LOGIC_TRUE = 1 };
typedef enum WordOperation { WORD_ATOM, WORD_LITERAL, WORD_ADD, WORD_MUL } WordOperation;
typedef struct WordNode {
    WordOperation operation;
    uint64_t literal;
    WordTerm left, right;
    unsigned width;
} WordNode;
typedef struct PredicateNode { unsigned variable; Predicate low, high; } PredicateNode;
typedef struct EqualityAtom { WordTerm left, right; } EqualityAtom;
typedef struct ValidatorLogic {
    WordNode words[LOGIC_CAPACITY];
    PredicateNode predicates[LOGIC_CAPACITY];
    EqualityAtom atoms[LOGIC_CAPACITY];
    unsigned word_count, predicate_count, variable_count, atom_count, atom_variable[LOGIC_CAPACITY];
    unsigned budget;
    bool failed;
} ValidatorLogic;

void vl_init(ValidatorLogic *logic);
WordTerm vl_word_input(ValidatorLogic *logic, unsigned width);
WordTerm vl_literal(ValidatorLogic *logic, unsigned width, uint64_t value);
WordTerm vl_arithmetic(ValidatorLogic *logic, WordOperation operation, WordTerm a, WordTerm b);
Predicate vl_boolean_input(ValidatorLogic *logic);
Predicate vl_equal(ValidatorLogic *logic, WordTerm a, WordTerm b);
Predicate vl_choose(ValidatorLogic *logic, Predicate condition, Predicate yes, Predicate no);

#endif
