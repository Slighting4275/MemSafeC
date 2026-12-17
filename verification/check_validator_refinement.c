#include "validator_logic.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Independent evaluator for the pointer-free C23 fragment in the checked
 * unit. It reads Fil-C's actual preprocessed input. Unmodeled syntax fails. */
enum {
    AFFINE_WORDS = 11, MODEL_WORDS = 5, ARITY_FIELD = 11, TRAP_FIELD = 12, VALUE_FIELDS = 13,
    SOURCE_LIMIT = 65536, NESTING_LIMIT = 32,
};
typedef enum Type { BAD, BOOL, WORD, ARITY, INT_LITERAL, AFFINE, OBSERVATION, STATUS } Type;
typedef enum Function { ADD, SCALE, SAME, CONSTANT, MATCH, DECIDE, FUNCTION_COUNT } Function;
enum { ACCEPT, INVALID, UNSUPPORTED, STATUS_COUNT };
typedef enum Result { PROVED, OUT_OF_SCOPE, DISAGREES } Result;
typedef struct Value { Type type; unsigned field[VALUE_FIELDS]; } Value;
typedef struct Place { Type type; unsigned *field; } Place;
typedef struct Frame {
    Value a, b, same, first, second;
    int index;
} Frame;
typedef struct Reader {
    const char *next;
    ValidatorLogic *logic;
    unsigned depth;
    bool function_equality_proved, observation_match_proved, failed;
} Reader;
typedef struct Interface {
    const char *name, *signature;
    Type result, a, b;
} Interface;

static const Interface functions[] = {
    { "tv_add", "TvAffine tv_add ( TvAffine a , TvAffine b )", AFFINE, AFFINE, AFFINE },
    { "tv_scale", "TvAffine tv_scale ( TvAffine a , uint64_t factor )", AFFINE, AFFINE, WORD },
    { "tv_same", "bool tv_same ( TvAffine a , TvAffine b )", BOOL, AFFINE, AFFINE },
    { "tv_constant", "bool tv_constant ( TvAffine a )", BOOL, AFFINE, BAD },
    { "tv_observations_match", "bool tv_observations_match ( TvObservation a , TvObservation b )",
      BOOL, OBSERVATION, OBSERVATION },
    { "tv_translation_decision",
      "TvStatus tv_translation_decision ( TvStatus first , TvStatus second , TvObservation a , TvObservation b )",
      STATUS, OBSERVATION, OBSERVATION },
};

typedef struct Token { const char *text; size_t length; } Token;

static Token token(const char **input) {
    const char *start = *input;
    while (isspace((unsigned char)*start)) ++start;
    const char *end = start;
    if (isalnum((unsigned char)*end) || *end == '_') {
        do ++end; while (isalnum((unsigned char)*end) || *end == '_');
    } else if (*end != '\0') {
        ++end;
        if ((*start == '=' && *end == '=') || (*start == '!' && *end == '=') ||
            (*start == '&' && *end == '&') || (*start == '|' && *end == '|') ||
            (*start == '+' && *end == '+')) ++end;
    }
    *input = end;
    return (Token){ start, (size_t)(end - start) };
}

static bool is(Token t, const char *expected) {
    return t.length == strlen(expected) && memcmp(t.text, expected, t.length) == 0;
}

static bool take(Reader *r, const char *expected) {
    const char *after = r->next;
    if (!is(token(&after), expected)) return false;
    r->next = after;
    return true;
}

static bool require(Reader *r, const char *tokens) {
    for (Token expected = token(&tokens); expected.length != 0; expected = token(&tokens)) {
        const Token actual = token(&r->next);
        if (actual.length != expected.length || memcmp(actual.text, expected.text, expected.length) != 0) {
            r->failed = true;
            return false;
        }
    }
    return true;
}

static bool integer(Token t, unsigned *out) {
    unsigned n = 0;
    if (t.length == 0 || (t.length > 1 && t.text[0] == '0')) return false;
    for (size_t i = 0; i < t.length; ++i) {
        if (t.text[i] < '0' || t.text[i] > '9') return false;
        const unsigned digit = (unsigned)(t.text[i] - '0');
        if (n > (UINT32_C(2147483647) - digit) / 10) return false;
        n = n * 10 + digit;
    }
    *out = n;
    return true;
}

static unsigned fields(Type type) {
    if (type == AFFINE) return AFFINE_WORDS;
    if (type == OBSERVATION) return VALUE_FIELDS;
    if (type == STATUS) return STATUS_COUNT;
    return 1;
}

static Value input(ValidatorLogic *logic, Type type) {
    Value value = { .type = type };
    if (type == BAD) return value;
    for (unsigned i = 0; i < fields(type); ++i) {
        if (i == TRAP_FIELD || type == BOOL) value.field[i] = vl_boolean_input(logic);
        else value.field[i] = vl_word_input(logic, i == ARITY_FIELD || type == ARITY ? 32 : 64);
    }
    return value;
}

static Place place(Reader *r, Frame *f, Token name) {
    Value *value = nullptr;
    if (is(name, "a")) value = &f->a;
    else if (is(name, f->b.type == WORD ? "factor" : "b")) value = &f->b;
    else if (is(name, "same")) value = &f->same;
    else if (is(name, "first")) value = &f->first;
    else if (is(name, "second")) value = &f->second;
    if (value == nullptr || value->type == BAD) return (Place){};
    Place p = { value->type, value->field };
    if (p.type == OBSERVATION && take(r, ".")) {
        if (take(r, "arguments")) return (Place){ ARITY, p.field + ARITY_FIELD };
        if (take(r, "trapped")) return (Place){ BOOL, p.field + TRAP_FIELD };
        if (!require(r, "value")) return (Place){};
        p.type = AFFINE;
    }
    if (p.type == AFFINE && take(r, ".")) {
        if (take(r, "constant")) return (Place){ WORD, p.field };
        if (!require(r, "coefficient [")) return (Place){};
        unsigned index;
        const Token subscript = token(&r->next);
        if (f->index >= 0 && is(subscript, "i")) index = (unsigned)f->index;
        else if (!integer(subscript, &index)) return (Place){};
        if (index >= AFFINE_WORDS - 1 || !require(r, "]")) return (Place){};
        return (Place){ WORD, p.field + 1 + index };
    }
    return p;
}

static Value load(Place p) {
    Value v = { .type = p.type };
    if (p.type != BAD) memcpy(v.field, p.field, fields(p.type) * sizeof v.field[0]);
    return v;
}

static Predicate either(ValidatorLogic *logic, Predicate a, Predicate b) {
    return vl_choose(logic, a, LOGIC_TRUE, b);
}

static Predicate both(ValidatorLogic *logic, Predicate a, Predicate b) {
    return vl_choose(logic, a, b, LOGIC_FALSE);
}

static Predicate invert(ValidatorLogic *logic, Predicate a) {
    return vl_choose(logic, a, LOGIC_FALSE, LOGIC_TRUE);
}

static Predicate all_coordinates(ValidatorLogic *logic, Value a, Value b, unsigned limit) {
    Predicate equal = LOGIC_TRUE;
    for (unsigned i = 0; i < limit; ++i)
        equal = both(logic, equal, vl_equal(logic, a.field[i], b.field[i]));
    return equal;
}

static Value status_value(unsigned tag) {
    Value status = { .type = STATUS };
    status.field[tag] = LOGIC_TRUE;
    return status;
}

static Predicate same_observation(ValidatorLogic *logic, Frame frame, unsigned coordinates);
static Value expression(Reader *r, Frame *f, unsigned precedence);

static Value primary(Reader *r, Frame *f) {
    if (take(r, "(")) {
        const Value inside = expression(r, f, 1);
        return require(r, ")") ? inside : (Value){};
    }
    const Token first = token(&r->next);
    if (is(first, "true")) return (Value){ BOOL, { LOGIC_TRUE } };
    if (is(first, "false")) return (Value){ BOOL, { LOGIC_FALSE } };
    if (is(first, "TV_VERIFIED")) return status_value(ACCEPT);
    if (is(first, "TV_INVALID")) return status_value(INVALID);
    if (is(first, "TV_UNSUPPORTED")) return status_value(UNSUPPORTED);
    const bool same = is(first, "tv_same") && r->function_equality_proved;
    const bool match = is(first, "tv_observations_match") && r->observation_match_proved;
    if ((same || match) && require(r, "(")) {
        const Value a = expression(r, f, 1);
        if (!require(r, ",")) return (Value){};
        const Value b = expression(r, f, 1);
        const Type expected = same ? AFFINE : OBSERVATION;
        if (a.type != expected || b.type != expected || !require(r, ")")) return (Value){};
        const Predicate result = same ? all_coordinates(r->logic, a, b, AFFINE_WORDS)
            : same_observation(r->logic, (Frame){ .a = a, .b = b }, AFFINE_WORDS);
        return (Value){ BOOL, { result } };
    }
    unsigned n;
    if (integer(first, &n)) return (Value){ INT_LITERAL, { n } };
    return load(place(r, f, first));
}

typedef enum Operation { OR, AND, EQUAL, DIFFERENT, PLUS, TIMES } Operation;
static const struct { const char *text; unsigned precedence; } operators[] = {
    [OR] = { "||", 1 }, [AND] = { "&&", 2 },
    [EQUAL] = { "==", 3 }, [DIFFERENT] = { "!=", 3 },
    [PLUS] = { "+", 4 }, [TIMES] = { "*", 5 },
};

static Value conversion(ValidatorLogic *logic, Value v, Type target) {
    /* Only a representable nonnegative C int literal can convert. Other
     * conversions require a new semantics rule, including unsigned to Word. */
    if (v.type == INT_LITERAL && (target == WORD || target == ARITY))
        return (Value){ target, { vl_literal(logic, target == WORD ? 64 : 32, v.field[0]) } };
    return v;
}

static Value binary(Reader *r, Operation operation, Value a, Value b) {
    ValidatorLogic *logic = r->logic;
    a = conversion(logic, a, b.type);
    b = conversion(logic, b, a.type);
    if (a.type != b.type) return (Value){};
    if (operation == PLUS || operation == TIMES) {
        if (a.type != WORD) return (Value){};
        return (Value){ WORD, { vl_arithmetic(logic, operation == PLUS ? WORD_ADD : WORD_MUL,
                                              a.field[0], b.field[0]) } };
    }
    Predicate result;
    if (operation == AND || operation == OR) {
        if (a.type != BOOL) return (Value){};
        result = operation == AND ? both(logic, a.field[0], b.field[0]) : either(logic, a.field[0], b.field[0]);
    } else {
        if (a.type == BOOL)
            result = vl_choose(logic, a.field[0], b.field[0], invert(logic, b.field[0]));
        else if (a.type == WORD || a.type == ARITY)
            result = vl_equal(logic, a.field[0], b.field[0]);
        else if (a.type == STATUS) {
            result = LOGIC_FALSE;
            for (unsigned i = 0; i < STATUS_COUNT; ++i)
                result = either(logic, result, both(logic, a.field[i], b.field[i]));
        }
        else return (Value){};
        if (operation == DIFFERENT) result = invert(logic, result);
    }
    return (Value){ BOOL, { result } };
}

static Value expression(Reader *r, Frame *f, unsigned precedence) {
    if (r->depth == NESTING_LIMIT) return (Value){};
    ++r->depth;
    Value left = primary(r, f);
    while (left.type != BAD) {
        unsigned op = 0;
        while (op < sizeof operators / sizeof operators[0]) {
            if (operators[op].precedence >= precedence && take(r, operators[op].text)) break;
            ++op;
        }
        if (op == sizeof operators / sizeof operators[0]) break;
        const Value right = expression(r, f, operators[op].precedence + 1);
        left = binary(r, (Operation)op, left, right);
    }
    --r->depth;
    return left;
}

static bool assignment(Reader *r, Frame *f) {
    const Place p = place(r, f, token(&r->next));
    if ((p.type != WORD && p.type != ARITY && p.type != BOOL) || !require(r, "=")) return false;
    const Value v = conversion(r->logic, expression(r, f, 1), p.type);
    if (v.type != p.type || !require(r, ";")) return false;
    *p.field = v.field[0];
    return true;
}

static bool loop(Reader *r, Frame *f) {
    if (!require(r, "( unsigned i = 0 ; i <")) return false;
    unsigned bound;
    if (take(r, "TV_SYMBOLS")) bound = AFFINE_WORDS - 1;
    else if (!integer(token(&r->next), &bound) || bound == 0 || bound >= AFFINE_WORDS) return false;
    if (!require(r, "; ++ i ) {")) return false;
    const char *body = r->next;
    for (unsigned i = 0; i < bound; ++i) {
        r->next = body;
        f->index = (int)i;
        while (!take(r, "}"))
            if (!assignment(r, f)) return false;
    }
    f->index = -1;
    return true;
}

static Value execute(Reader *r, Frame frame, Type result) {
    if (!require(r, "{")) return (Value){};
    while (!take(r, "return")) {
        if (take(r, "for")) {
            if (!loop(r, &frame)) return (Value){};
        } else if (take(r, "bool")) {
            if (frame.same.type != BAD || !require(r, "same =")) return (Value){};
            frame.same = expression(r, &frame, 1);
            if (frame.same.type != BOOL || !require(r, ";")) return (Value){};
        } else if (!assignment(r, &frame)) return (Value){};
    }
    const Value v = expression(r, &frame, 1);
    return v.type == result && require(r, "; }") ? v : (Value){};
}

/* The admitted status statements are conditional returns followed by an
 * unconditional return. Each tag carries the predicate of its return path. */
static Value execute_decision(Reader *r, Frame frame) {
    if (!require(r, "{")) return (Value){};
    Value result = { .type = STATUS };
    Predicate pending = LOGIC_TRUE;
    bool guarded;
    do {
        guarded = take(r, "if");
        if (guarded && !require(r, "(")) return (Value){};
        const Value condition = guarded ? expression(r, &frame, 1) : (Value){ BOOL, { LOGIC_TRUE } };
        if (guarded && !require(r, ")")) return (Value){};
        if (condition.type != BOOL || !require(r, "return")) return (Value){};
        const Value returned = expression(r, &frame, 1);
        if (returned.type != STATUS || !require(r, ";")) return (Value){};
        const Predicate path = both(r->logic, pending, condition.field[0]);
        for (unsigned i = 0; i < STATUS_COUNT; ++i)
            result.field[i] = either(r->logic, result.field[i], both(r->logic, path, returned.field[i]));
        pending = both(r->logic, pending, invert(r->logic, condition.field[0]));
    } while (guarded);
    return pending == LOGIC_FALSE && require(r, "}") ? result : (Value){};
}

static Predicate same_observation(ValidatorLogic *logic, Frame frame, unsigned coordinates) {
    const Value a = frame.a, b = frame.b;
    const Predicate arity = vl_equal(logic, a.field[ARITY_FIELD], b.field[ARITY_FIELD]);
    const Predicate a_traps = a.field[TRAP_FIELD], b_traps = b.field[TRAP_FIELD];
    const Predicate equal_returns = all_coordinates(logic, a, b, coordinates);
    const Predicate both_trap = both(logic, a_traps, b_traps);
    const Predicate both_return = both(logic, invert(logic, a_traps), invert(logic, b_traps));
    return both(logic, arity, either(logic, both_trap, both(logic, both_return, equal_returns)));
}

static Value specification(ValidatorLogic *logic, Function function, Frame frame) {
    const Value a = frame.a, b = frame.b;
    if (function == MATCH) return (Value){ BOOL, { same_observation(logic, frame, AFFINE_WORDS) } };
    if (function == SAME) return (Value){ BOOL, { all_coordinates(logic, a, b, AFFINE_WORDS) } };
    if (function == CONSTANT) {
        const WordTerm zero = vl_literal(logic, 64, 0);
        Predicate constant = LOGIC_TRUE;
        for (unsigned i = 1; i < AFFINE_WORDS; ++i)
            constant = both(logic, constant, vl_equal(logic, a.field[i], zero));
        return (Value){ BOOL, { constant } };
    }
    Value result = { .type = AFFINE };
    for (unsigned i = 0; i < AFFINE_WORDS; ++i)
        result.field[i] = vl_arithmetic(logic, function == ADD ? WORD_ADD : WORD_MUL,
                                        a.field[i], b.field[function == SCALE ? 0 : i]);
    return result;
}

static Result verify_decision(Reader *r, unsigned *status_cases) {
    const char *body = r->next;
    for (unsigned first = ACCEPT; first < STATUS_COUNT; ++first) {
        for (unsigned second = ACCEPT; second < STATUS_COUNT; ++second) {
            r->next = body;
            ValidatorLogic *logic = r->logic;
            vl_init(logic);
            const Frame frame = { .a = input(logic, OBSERVATION), .b = input(logic, OBSERVATION),
                                  .first = status_value(first), .second = status_value(second), .index = -1 };
            const Value actual = execute_decision(r, frame);
            if (actual.type != STATUS || r->failed || logic->failed) return OUT_OF_SCOPE;
            Value expected = { .type = STATUS };
            if (first == INVALID || second == INVALID) expected = status_value(INVALID);
            else if (first == UNSUPPORTED || second == UNSUPPORTED) expected = status_value(UNSUPPORTED);
            else {
                expected.field[ACCEPT] = same_observation(logic, frame, AFFINE_WORDS);
                expected.field[INVALID] = invert(logic, expected.field[ACCEPT]);
            }
            const Predicate model_accepts = same_observation(logic, frame, MODEL_WORDS);
            const Predicate implication = vl_choose(logic, actual.field[ACCEPT], model_accepts, LOGIC_TRUE);
            if (logic->failed) return OUT_OF_SCOPE;
            if (implication != LOGIC_TRUE ||
                memcmp(actual.field, expected.field, STATUS_COUNT * sizeof actual.field[0]) != 0) return DISAGREES;
            ++*status_cases;
        }
    }
    return PROVED;
}

static Result verify(const char *source, unsigned *proved, unsigned *projection_cases,
                     unsigned *status_cases, bool silent) {
    /* The Fil-C system header prefix supplies the exact-width integer
     * typedefs. From the public data declarations onward consume all tokens. */
    const char *unit = strstr(source, "enum TvDimensions");
    if (unit == nullptr) return OUT_OF_SCOPE;
    ValidatorLogic logic;
    Reader r = { .next = unit, .logic = &logic };
    if (!require(&r,
        "enum TvDimensions { TV_ARGUMENTS = 4 , TV_SYMBOLS = TV_ARGUMENTS + 6 } ;"
        "typedef struct TvAffine { uint64_t constant ; uint64_t coefficient [ TV_SYMBOLS ] ; } TvAffine ;"
        "typedef struct TvObservation { TvAffine value ; unsigned arguments ; bool trapped ; } TvObservation ;"
        "typedef enum TvStatus { TV_VERIFIED , TV_INVALID , TV_UNSUPPORTED } TvStatus ;"))
        return OUT_OF_SCOPE;
    for (unsigned i = 0; i < FUNCTION_COUNT; ++i)
        if (!require(&r, functions[i].signature) || !require(&r, ";")) return OUT_OF_SCOPE;
    *proved = 0;
    *projection_cases = 0;
    *status_cases = 0;
    for (Function i = ADD; i < FUNCTION_COUNT; ++i) {
        const Interface spec = functions[i];
        if (!require(&r, spec.signature)) return OUT_OF_SCOPE;
        if (i == DECIDE) {
            const Result status = verify_decision(&r, status_cases);
            if (status != PROVED) {
                if (!silent) fprintf(stderr, "%s: status refinement failed near %.48s\n", spec.name, r.next);
                return status;
            }
            ++*projection_cases;
            ++*proved;
            continue;
        }
        vl_init(&logic);
        Frame frame = { .a = input(&logic, spec.a), .b = input(&logic, spec.b), .index = -1 };
        const char *body = r.next;
        const Value actual = execute(&r, frame, spec.result);
        if (actual.type == BAD || r.failed || logic.failed) {
            if (!silent) fprintf(stderr, "%s: unsupported code near %.48s\n", spec.name, r.next);
            return OUT_OF_SCOPE;
        }
        const Value expected = specification(&logic, i, frame);
        if (logic.failed) return OUT_OF_SCOPE;
        if (memcmp(actual.field, expected.field, fields(spec.result) * sizeof actual.field[0]) != 0) {
            if (!silent) fprintf(stderr, "%s: implementation disagrees with its specification\n", spec.name);
            return DISAGREES;
        }
        if (i == SAME) r.function_equality_proved = true;
        if (i == MATCH) {
            /* Executable equality implies the four-argument model's
             * equality even if unused auxiliary words are arbitrary. */
            const Predicate abstract = same_observation(&logic, frame, MODEL_WORDS);
            if (vl_choose(&logic, actual.field[0], abstract, LOGIC_TRUE) != LOGIC_TRUE || logic.failed)
                return DISAGREES;
            ++*projection_cases;
            /* Under the LIR representation invariant the relation is exact. */
            const WordTerm zero = vl_literal(&logic, 64, 0);
            for (unsigned j = MODEL_WORDS; j < AFFINE_WORDS; ++j)
                frame.a.field[j] = frame.b.field[j] = zero;
            r.next = body;
            const Value projected = execute(&r, frame, spec.result);
            if (projected.type != BOOL || r.failed || logic.failed || projected.field[0] != abstract)
                return DISAGREES;
            ++*projection_cases;
            r.observation_match_proved = true;
        }
        ++*proved;
    }
    return token(&r.next).length == 0 ? PROVED : OUT_OF_SCOPE;
}

static bool test_rejections(const char *source) {
    const struct Mutation {
        const char *start, *old, *replacement;
        Result expected;
    } cases[] = {
        { "TvAffine tv_add(TvAffine a, TvAffine b) {", "a.constant + b.constant",
          "a.constant * b.constant", DISAGREES },
        { "bool tv_same(TvAffine a, TvAffine b) {", "i < TV_SYMBOLS", "i < 9", DISAGREES },
        { "bool tv_constant(TvAffine a) {", "a.coefficient[i] == 0", "a.coefficient[0] == 0", DISAGREES },
        { "bool tv_observations_match(TvObservation a, TvObservation b) {", "a.trapped == b.trapped",
          "a.trapped != b.trapped", DISAGREES },
        { "bool tv_observations_match(TvObservation a, TvObservation b) {", "a.trapped ||",
          "a.trapped &&", DISAGREES },
        { "TvStatus tv_translation_decision(TvStatus first, TvStatus second, TvObservation a, TvObservation b) {",
          "return TV_UNSUPPORTED", "return TV_VERIFIED", DISAGREES },
        { "TvAffine tv_scale(TvAffine a, uint64_t factor) {", "a.constant * factor",
          "a.constant / factor", OUT_OF_SCOPE },
    };
    static char changed[SOURCE_LIMIT];
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const struct Mutation m = cases[i];
        const char *body = strstr(source, m.start);
        const char *place = body != nullptr ? strstr(body, m.old) : nullptr;
        if (place == nullptr) return false;
        const size_t head = (size_t)(place - source), next = strlen(m.replacement);
        const char *tail = place + strlen(m.old);
        if (head + next + strlen(tail) >= sizeof changed) return false;
        memcpy(changed, source, head);
        memcpy(changed + head, m.replacement, next);
        strcpy(changed + head + next, tail);
        unsigned proved, projection_cases, status_cases;
        if (verify(changed, &proved, &projection_cases, &status_cases, true) != m.expected) return false;
    }
    printf("PASS executable refinement rejected %zu semantic or out-of-scope mutations\n",
           sizeof cases / sizeof cases[0]);
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *file = fopen(argv[1], "rb");
    if (file == nullptr) return 2;
    static char source[SOURCE_LIMIT];
    const size_t length = fread(source, 1, sizeof source - 1, file);
    const bool complete = feof(file) && !ferror(file);
    if (fclose(file) != 0 || !complete || memchr(source, '\0', length) != nullptr) return 2;
    unsigned proved, projection_cases, status_cases;
    const Result status = verify(source, &proved, &projection_cases, &status_cases, false);
    if (status != PROVED || !test_rejections(source)) {
        fputs("REJECT executable validator refinement\n", stderr);
        return status == OUT_OF_SCOPE ? 2 : 1;
    }
    printf("PASS executable validator refinement: %u functions, %u projection theorems, %u status cases\n",
           proved, projection_cases, status_cases);
}
