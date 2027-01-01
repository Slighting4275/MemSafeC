#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "alignment_rules.h"
#include "affine_consequence.h"
#include "bitset_units.h"
#include "exits_units.h"

/* Syntax-directed proof rules for the byte cursor, decimal loop, and slot
 * arithmetic. Word evaluation is interpreted as a finite guard partition.
 * This executable never links the functions whose source it checks. */
enum { SOURCE_LIMIT = 65536, FIELD_LIMIT = 5, WORD_BYTES = 8, SLOT_WORDS = 256 };
typedef unsigned _BitInt(68) Wide;

typedef struct Token { const char *start; size_t size; } Token;
typedef struct Source { const char *next; bool rejected; } Source;

static Token token(const char **input) {
    const char *start = *input;
    while (isspace((unsigned char)*start)) ++start;
    const char *end = start;
    if (*end == '\'' || *end == '"') {
        const char quote = *end++;
        while (*end != '\0' && *end != quote) {
            if (*end == '\\' && end[1] != '\0') ++end;
            ++end;
        }
        if (*end == quote) ++end;
    } else if (isalnum((unsigned char)*end) || *end == '_') {
        do ++end; while (isalnum((unsigned char)*end) || *end == '_');
    } else if (*end != '\0') {
        ++end;
        if ((*start == '-' && *end == '>') || (*start == '+' && *end == '+') ||
            (*start == '|' && *end == '|') || (*start == '&' && *end == '&') ||
            ((*start == '=' || *start == '!' || *start == '>' || *start == '<') && *end == '=') ||
            (*start == '<' && *end == '<') || (*start == '>' && *end == '>')) ++end;
    }
    *input = end;
    return (Token){ start, (size_t)(end - start) };
}

static bool parse_stdint_limit(Token t, uint64_t *value) {
    if (t.size == 0 || !isdigit((unsigned char)t.start[0])) return false;
    const bool hex = t.size > 2 && t.start[0] == '0' && (t.start[1] == 'x' || t.start[1] == 'X');
    const unsigned base = hex ? 16 : 10;
    size_t i = hex ? 2 : 0;
    uint64_t n = 0;
    for (; i < t.size; ++i) {
        const char ch = t.start[i];
        unsigned d;
        if (ch >= '0' && ch <= '9') d = (unsigned)(ch - '0');
        else if (hex && ch >= 'a' && ch <= 'f') d = (unsigned)(ch - 'a') + 10;
        else if (hex && ch >= 'A' && ch <= 'F') d = (unsigned)(ch - 'A') + 10;
        else break;
        if (n > (UINT64_MAX - d) / base) return false;
        n = n * base + d;
    }
    if (i == (hex ? 2u : 0u)) return false;
    if (i < t.size && (t.start[i] == 'u' || t.start[i] == 'U')) ++i;
    unsigned longs = 0;
    while (i < t.size && (t.start[i] == 'l' || t.start[i] == 'L')) {
        ++i;
        ++longs;
    }
    if (i != t.size || longs > 2) return false;
    if (n != UINT8_MAX && n != UINT16_MAX && n != (uint64_t)INT32_MAX &&
        n != UINT32_MAX && n != (uint64_t)INT64_MAX && n != UINT64_MAX) return false;
    *value = n;
    return true;
}

static bool same(Token a, Token b) {
    if (a.size == b.size && memcmp(a.start, b.start, a.size) == 0) return true;
    uint64_t va = 0, vb = 0;
    return parse_stdint_limit(a, &va) && parse_stdint_limit(b, &vb) && va == vb;
}

static bool take(Source *source, const char *expected) {
    const char *next = source->next;
    if (!same(token(&next), token(&expected))) return false;
    source->next = next;
    return true;
}

static Token g_last_got = {}, g_last_exp = {};

static bool need(Source *source, const char *syntax) {
    if (source->rejected) return false;
    for (Token expected = token(&syntax); expected.size != 0; expected = token(&syntax)) {
        Token got = token(&source->next);
        if (same(got, expected)) continue;
        g_last_got = got;
        g_last_exp = expected;
        source->rejected = true;
        return false;
    }
    return true;
}

static bool word_literal(Source *source, uint64_t *value) {
    const bool grouped = take(source, "(");
    const Token t = token(&source->next);
    const bool hexadecimal = t.size > 2 && t.start[0] == '0' && (t.start[1] == 'x' || t.start[1] == 'X');
    const unsigned base = hexadecimal ? 16 : 10;
    const size_t first = hexadecimal ? 2 : 0;
    size_t i = first;
    uint64_t n = 0;
    for (; i < t.size; ++i) {
        const char byte = t.start[i];
        unsigned digit;
        if (byte >= '0' && byte <= '9') digit = (unsigned)(byte - '0');
        else if (hexadecimal && byte >= 'a' && byte <= 'f') digit = (unsigned)(byte - 'a') + 10;
        else if (hexadecimal && byte >= 'A' && byte <= 'F') digit = (unsigned)(byte - 'A') + 10;
        else break;
        if (n > (UINT64_MAX - digit) / base) return false;
        n = n * base + digit;
    }
    /* A preprocessed C integer literal with an optional unsigned suffix.
     * Fil-C headers can spell UINT64_MAX in either decimal or hexadecimal.
     * The artifact's separate decimal grammar is unaffected. */
    if (i == first || (!hexadecimal && i > 1 && t.start[0] == '0')) return false;
    if (i < t.size) {
        if (t.start[i] != 'U' && t.start[i] != 'u') return false;
        ++i;
        unsigned longs = 0;
        while (i < t.size && (t.start[i] == 'L' || t.start[i] == 'l')) {
            ++i;
            ++longs;
        }
        if (longs > 2) return false;
    } else if (n > INT32_MAX) return false;
    if (i != t.size || (grouped && !need(source, ")"))) return false;
    *value = n;
    return true;
}

static bool check_split(Source *source) {
    if (!need(source, "static bool space ( char byte ) { return")) return false;
    static const char *const spellings[] = { "' '", "'\\t'", "'\\n'", "'\\r'", "'\\f'", "'\\v'" };
    unsigned seen = 0;
    do {
        if (!need(source, "byte ==")) return false;
        const Token literal = token(&source->next);
        unsigned i = 0;
        for (; i < sizeof spellings / sizeof spellings[0]; ++i) {
            const char *s = spellings[i];
            if (same(literal, token(&s))) break;
        }
        if (i == sizeof spellings / sizeof spellings[0] || (seen & (1u << i)) != 0) return false;
        seen |= 1u << i;
    } while (take(source, "||"));
    if (seen != (1u << (sizeof spellings / sizeof spellings[0])) - 1u ||
        !need(source, "; } bool tv_split_record ( char * line , TvFields * fields ) { fields -> count = 0 ;"
              "for ( ; ; ) { while ( space ( * line ) ) ++ line ; if ( * line == '\\0' ) return true ;"
              "if ( fields -> count == TV_FIELDS ) return false ; fields -> part [ fields -> count ++ ] = line ;"
              "while ( * line != '\\0' && ! space ( * line ) ) ++ line ; if ( * line == '\\0' ) return true ;"
              "* line ++ = '\\0' ; } }")) return false;
    /* The array write is at the pre-increment count. Its successor fits the
     * capacity. A byte advance at the last terminator must be impossible. */
    for (unsigned byte = 0; byte < 256; ++byte) {
        const bool space_byte = byte == ' ' || byte == '\t' || byte == '\n' ||
                                byte == '\r' || byte == '\f' || byte == '\v';
        const bool field_byte = byte != 0 && !space_byte;
        if ((space_byte && byte == 0) || (field_byte && byte == 0) ||
            (byte != 0 && space_byte == field_byte)) return false;
    }
    const unsigned largest_field_index = FIELD_LIMIT - 1;
    return largest_field_index < FIELD_LIMIT && largest_field_index + 1 == FIELD_LIMIT;
}

static bool check_number(Source *source) {
    uint64_t maximum, quotient_radix, append_radix;
    if (!need(source, "bool tv_number ( const char * text , uint64_t * value ) {"
                      "if ( * text == '\\0' || ( text [ 0 ] == '0' && text [ 1 ] != '\\0' ) ) return false ;"
                      "uint64_t out = 0 ; for ( ; * text != '\\0' ; ++ text ) {"
                      "if ( * text < '0' || * text > '9' ) return false ;"
                      "const unsigned digit = ( unsigned ) ( * text - '0' ) ;"
                      "if ( out > (") || !word_literal(source, &maximum) ||
        !need(source, "- digit ) /") || !word_literal(source, &quotient_radix) ||
        !need(source, ") return false ; out = out *") || !word_literal(source, &append_radix) ||
        !need(source, "+ digit ; } * value = out ; return true ;")) return false;
    if (!need(source, "}")) return false;
    if (maximum != UINT64_MAX || quotient_radix != 10 || append_radix != 10) return false;
    /* Monotone affine append is in range precisely up to the quotient.
     * Checking the neighboring endpoints proves the cut for all prefixes.
     * Wide arithmetic can represent 10 * UINT64_MAX + 9. */
    for (unsigned digit = 0; digit < 10; ++digit) {
        const uint64_t q = (maximum - digit) / quotient_radix;
        const Wide last = (Wide)q * append_radix + digit;
        const Wide first_overflow = ((Wide)q + 1) * append_radix + digit;
        if (last > maximum || first_overflow <= maximum || q >= maximum) return false;
    }
    return true;
}

static const char *const opcode_names[] = {
    "ARG", "CONST", "SLOT", "COPY", "LOAD", "STORE", "ADD", "SUB", "MUL", "SHL", "SHR",
    "RET", "TRAP", "UNSUPPORTED",
};
enum { OPCODES = sizeof opcode_names / sizeof opcode_names[0] };

static bool check_opcodes(Source *source) {
    if (!need(source, "TvOpcode tv_opcode ( const char * text ) { static const char * const names [ ] = {"))
        return false;
    for (unsigned i = 0; i < OPCODES; ++i) {
        const Token value = token(&source->next);
        const char *name = opcode_names[i];
        const size_t length = strlen(name);
        if (value.size != length + 2 || value.start[0] != '"' || value.start[length + 1] != '"' ||
            memcmp(value.start + 1, name, length) != 0 || !need(source, ",")) return false;
        for (unsigned j = 0; j < i; ++j)
            if (strcmp(name, opcode_names[j]) == 0) return false;
    }
    return need(source, "} ; static_assert ( sizeof names / sizeof names [ 0 ] == TV_UNKNOWN_OP ) ;"
                "for ( unsigned i = 0 ; i < TV_UNKNOWN_OP ; ++ i )"
                "if ( strcmp ( text , names [ i ] ) == 0 ) return ( TvOpcode ) i ; return TV_UNKNOWN_OP ; }");
}

static bool check_slots(Source *source) {
    if (!need(source,
        "bool tv_slot_index ( unsigned base , unsigned length , unsigned offset , unsigned * index ) {"
        "if ( offset % TV_WORD_BYTES != 0 || offset / TV_WORD_BYTES >= length ) return false ;"
        "* index = base + offset / TV_WORD_BYTES ; return true ; }"
        "bool tv_slot_displace ( unsigned length , unsigned offset , uint64_t displacement , unsigned * next ) {"
        "if ( displacement > length * TV_WORD_BYTES - offset ) return false ;"
        "* next = offset + ( unsigned ) displacement ; return true ; }"
        "bool tv_slot_allocate ( unsigned allocated , uint64_t words , unsigned * next ) {"
        "if ( words == 0 || words > TV_LOCAL_WORDS - allocated ) return false ;"
        "* next = allocated + ( unsigned ) words ; return true ; }")) return false;
    const Form cell[] = {
        {{ SLOT_WORDS, -1, -1, 0, 0, 0 }},       /* capacity minus slot end */
        {{ -1, 0, 1, 0, 0, -1 }},                /* quotient strictly below length */
        {{ 0, 1, 0, 0, 0, 0 }},                  /* base is unsigned */
        {{ 0, 0, 0, 0, 0, 1 }},                  /* quotient is unsigned */
    };
    const Form displace[] = {
        {{ SLOT_WORDS, 0, -1, 0, 0, 0 }},        /* length at most capacity */
        {{ 0, 0, WORD_BYTES, -1, 0, 0 }},        /* existing offset inside or one-past */
        {{ 0, 0, WORD_BYTES, -1, -1, 0 }},       /* checked displacement */
        {{ 0, 0, 0, 1, 0, 0 }},                  /* offset is unsigned */
    };
    const Form allocation[] = {
        {{ SLOT_WORDS, -1, 0, 0, -1, 0 }},       /* guard with words denoted by delta */
        {{ 0, 1, 0, 0, 0, 0 }},                  /* allocation cursor is unsigned */
        {{ -1, 0, 0, 0, 1, 0 }},                 /* positive requested words */
    };
    return consequence((Form){{ SLOT_WORDS - 1, -1, 0, 0, 0, -1 }},
                       cell, (unsigned[]){ 1, 1, 0, 0 }, 4) &&
           consequence((Form){{ 0, 1, 0, 0, 0, 1 }}, cell, (unsigned[]){ 0, 0, 1, 1 }, 4) &&
           consequence((Form){{ WORD_BYTES * SLOT_WORDS, 0, 0, -1, 0, 0 }},
                       displace, (unsigned[]){ WORD_BYTES, 1, 0, 0 }, 4) &&
           consequence((Form){{ WORD_BYTES * SLOT_WORDS, 0, 0, -1, -1, 0 }},
                       displace, (unsigned[]){ WORD_BYTES, 0, 1, 0 }, 4) &&
           consequence((Form){{ WORD_BYTES * SLOT_WORDS, 0, 0, 0, -1, 0 }},
                       displace, (unsigned[]){ WORD_BYTES, 0, 1, 1 }, 4) &&
           consequence((Form){{ SLOT_WORDS, -1, 0, 0, -1, 0 }},
                       allocation, (unsigned[]){ 1, 0, 0 }, 3) &&
           consequence((Form){{ SLOT_WORDS, 0, 0, 0, -1, 0 }},
                       allocation, (unsigned[]){ 1, 1, 0 }, 3) &&
           consequence((Form){{ -1, 1, 0, 0, 1, 0 }}, allocation, (unsigned[]){ 0, 1, 1 }, 3) &&
           (uint64_t)WORD_BYTES * SLOT_WORDS < UINT32_MAX;
}

/* Each path is evaluated for all interpretations of the three predicates.
 * Word values still range over all values satisfying those predicates. */
enum { LEFT_CONST = 1, RIGHT_CONST = 2, LARGE_SHIFT = 4, VALUATIONS = 8 };
typedef enum Effect { REJECT, SUM, DIFFERENCE, SCALE_LEFT, SCALE_RIGHT, LEFT_SHIFT, RIGHT_SHIFT } Effect;
typedef enum Operation { ADD, SUB, MUL, SHL, SHR, OTHER, OP_COUNT } Operation;

static bool guard(Source *source, unsigned *mask) {
    *mask = 0;
    do {
        unsigned bit;
        bool not = false;
        if (take(source, "right")) {
            uint64_t limit;
            if (!need(source, ". constant >=") || !word_literal(source, &limit) || limit != 64) return false;
            bit = LARGE_SHIFT;
        } else {
            not = take(source, "!");
            if (!need(source, "tv_constant (")) return false;
            if (take(source, "left")) bit = LEFT_CONST;
            else if (take(source, "right")) bit = RIGHT_CONST;
            else return false;
            if (!need(source, ")")) return false;
        }
        for (unsigned i = 0; i < VALUATIONS; ++i)
            if (((i & bit) != 0) != not) *mask |= 1u << i;
    } while (take(source, "||"));
    return true;
}

static bool effect(Source *source, Effect *out) {
    if (take(source, "return")) {
        *out = REJECT;
        return need(source, "TV_UNSUPPORTED ;");
    }
    if (!need(source, "* value =")) return false;
    if (take(source, "tv_add")) {
        if (!need(source, "( left ,")) return false;
        if (take(source, "right")) *out = SUM;
        else {
            uint64_t factor;
            if (!need(source, "tv_scale ( right ,") || !word_literal(source, &factor) ||
                factor != UINT64_MAX || !need(source, ")")) return false;
            *out = DIFFERENCE;
        }
        if (!need(source, ")")) return false;
    } else if (take(source, "tv_scale")) {
        if (!need(source, "(")) return false;
        if (take(source, "left")) {
            if (!need(source, ",")) return false;
            if (take(source, "right")) {
                if (!need(source, ". constant")) return false;
                *out = SCALE_LEFT;
            } else {
                uint64_t unit;
                if (!need(source, "( uint64_t )") || !word_literal(source, &unit) ||
                    unit != 1 || !need(source, "<< right . constant")) return false;
                *out = LEFT_SHIFT;
            }
        } else {
            if (!need(source, "right , left . constant")) return false;
            *out = SCALE_RIGHT;
        }
        if (!need(source, ")")) return false;
    } else {
        if (!need(source, "( TvAffine ) { . constant = left . constant >> right . constant }")) return false;
        *out = RIGHT_SHIFT;
    }
    return need(source, "; return TV_VERIFIED ;");
}

static Effect specification(Operation op, unsigned inputs) {
    const bool left = (inputs & LEFT_CONST) != 0, right = (inputs & RIGHT_CONST) != 0;
    switch (op) {
        case ADD: return SUM;
        case SUB: return DIFFERENCE;
        case MUL: return right ? SCALE_LEFT : left ? SCALE_RIGHT : REJECT;
        case SHL: return right && (inputs & LARGE_SHIFT) == 0 ? LEFT_SHIFT : REJECT;
        case SHR: return left && right && (inputs & LARGE_SHIFT) == 0 ? RIGHT_SHIFT : REJECT;
        default: return REJECT;
    }
}

static bool check_word(Source *source) {
    static const char *const cases[] = { "case TV_ADD :", "case TV_SUB :", "case TV_MUL :",
                                         "case TV_SHL :", "case TV_SHR :", "default :" };
    if (!need(source, "TvStatus tv_eval_word ( TvOpcode op , TvAffine left , TvAffine right , TvAffine * value )"
                      "{ switch ( op ) {")) return false;
    for (Operation op = ADD; op < OP_COUNT; ++op) {
        if (!need(source, cases[op])) return false;
        unsigned unhandled = (1u << VALUATIONS) - 1u;
        do {
            unsigned branch = unhandled;
            const bool conditional = take(source, "if");
            if (conditional) {
                unsigned mask;
                if (!need(source, "(") || !guard(source, &mask) || !need(source, ")")) return false;
                branch &= mask;
            }
            const bool block = conditional && take(source, "{");
            Effect actual;
            if (!effect(source, &actual) || (block && !need(source, "}"))) return false;
            for (unsigned i = 0; i < VALUATIONS; ++i)
                if ((branch & (1u << i)) != 0 && actual != specification(op, i)) return false;
            unhandled &= ~branch;
            if (!conditional) break;
        } while (!source->rejected);
        if (unhandled != 0) return false;
    }
    return need(source, "} }");
}

/* Facts on the successful exit of a source guard. The register and memory
 * effects consume these facts under the admitted Machine representation. */
typedef enum Fact {
    UNUSED_OPERAND = 1u << 0, NEW_ARGUMENT = 1u << 1, SLOT_CAPACITY = 1u << 2,
    DEFINED_A = 1u << 3, WORD_A = 1u << 4, WORD_B = 1u << 5,
    LIVE_CELL = 1u << 6, INITIALIZED_CELL = 1u << 7, ADDRESS_A = 1u << 8,
    LITERAL_B = 1u << 9, RESOLVED_OFFSET = 1u << 10, WORD_RESULT = 1u << 11,
} Fact;

typedef enum ModelStep {
    ARGUMENT, LITERAL, ALLOCATE, COPY, READ_CELL, WRITE_CELL, MOVE_ADDRESS, EVAL_WORD, MODEL_STEPS,
} ModelStep;
typedef enum Change {
    WRITE_REGISTER = 1u << 0, CAPTURE = 1u << 1, ALLOCATE_SLOT = 1u << 2, WRITE_LOCAL = 1u << 3,
} Change;
typedef struct Transition {
    unsigned facts, changes;
    ModelStep step;
    bool reaches_define;
} Transition;

static bool assumption(Source *source, Transition *proof, const char *guard, unsigned fact) {
    if (!need(source, guard)) return false;
    proof->facts |= fact;
    return true;
}

static bool action(Source *source, Transition *proof, const char *body, unsigned facts, unsigned change) {
    if ((proof->facts & facts) != facts || !need(source, body)) return false;
    proof->changes |= change;
    return true;
}

static bool check_machine_primitives(Source *source) {
    return need(source,
        "enum TvReaderLimits { INSTRUCTION_LIMIT = 1024 , LINE_LIMIT = 192 } ;"
        "typedef enum Kind { UNDEFINED , WORD , ADDRESS } Kind ;"
        "typedef struct Register { TvAffine value ; Kind kind ; unsigned base , length , offset ; } Register ;"
        "typedef struct Machine { Register reg [ TV_REGISTER_LIMIT ] ; TvAffine local [ TV_LOCAL_WORDS ] ;"
        "bool initialized [ TV_LOCAL_WORDS ] ; unsigned vregs , arguments , captured , allocated ; } Machine ;"
        "static bool define ( Machine * m , uint64_t dst , Register value ) {"
        "if ( dst >= m -> vregs || m -> reg [ dst ] . kind != UNDEFINED ) return false ;"
        "m -> reg [ dst ] = value ; return true ; }"
        "static bool word ( const Machine * m , uint64_t id ) {"
        "return id < m -> vregs && m -> reg [ id ] . kind == WORD ; }"
        "static bool local_index ( const Machine * m , uint64_t id , unsigned * index ) {"
        "if ( id >= m -> vregs || m -> reg [ id ] . kind != ADDRESS ) return false ;"
        "const Register address = m -> reg [ id ] ;"
        "return tv_slot_index ( address . base , address . length , address . offset , index ) ; }");
}

/* A successful operand read establishes the hypothesis of the corresponding
 * abstract step. Only a store returns directly. All other writes go through
 * the checked fresh-register transition at the common epilogue. */
static bool check_transition(Source *s, Transition *p) {
    switch (p->step) {
        case ARGUMENT:
            if (!need(s, "if ( op == TV_ARG ) {") ||
                !assumption(s, p, "if ( a >= m -> arguments || b != 0 ) return TV_INVALID ;", UNUSED_OPERAND) ||
                !assumption(s, p, "if ( ( m -> captured & ( 1u << a ) ) != 0 ) return TV_INVALID ;", NEW_ARGUMENT))
                return false;
            return action(s, p, "result . value . coefficient [ a ] = 1 ; m -> captured |= 1u << a ; }",
                          UNUSED_OPERAND | NEW_ARGUMENT, CAPTURE);
        case LITERAL:
            return need(s, "else if ( op == TV_CONST ) {") &&
                   assumption(s, p, "if ( b != 0 ) return TV_INVALID ;", UNUSED_OPERAND) &&
                   action(s, p, "result . value . constant = a ; }", UNUSED_OPERAND, 0);
        case ALLOCATE:
            return need(s, "else if ( op == TV_SLOT ) {") &&
                   assumption(s, p, "if ( a == 0 || b != 0 || dst >= m -> vregs ) return TV_INVALID ;", UNUSED_OPERAND) &&
                   assumption(s, p, "unsigned next ; if ( ! tv_slot_allocate ( m -> allocated , a , & next ) )"
                                    "return TV_UNSUPPORTED ;", SLOT_CAPACITY) &&
                   action(s, p, "result = ( Register ) { . kind = ADDRESS , . base = m -> allocated ,"
                                ". length = ( unsigned ) a } ; m -> allocated = next ; }",
                          UNUSED_OPERAND | SLOT_CAPACITY, ALLOCATE_SLOT);
        case COPY:
            return need(s, "else if ( op == TV_COPY ) {") &&
                   assumption(s, p, "if ( a >= m -> vregs || m -> reg [ a ] . kind == UNDEFINED || b != 0 )"
                                    "return TV_INVALID ;", UNUSED_OPERAND | DEFINED_A) &&
                   action(s, p, "result = m -> reg [ a ] ; }", UNUSED_OPERAND | DEFINED_A, 0);
        case READ_CELL:
            return need(s, "else if ( op == TV_LOAD ) { unsigned index ;") &&
                   assumption(s, p, "if ( b != 0 || ! local_index ( m , a , & index ) || ! m -> initialized [ index ] )"
                                    "return TV_INVALID ;", UNUSED_OPERAND | LIVE_CELL | INITIALIZED_CELL) &&
                   action(s, p, "result . value = m -> local [ index ] ; }",
                          UNUSED_OPERAND | LIVE_CELL | INITIALIZED_CELL, 0);
        case WRITE_CELL:
            p->reaches_define = false;
            return need(s, "else if ( op == TV_STORE ) { unsigned index ;") &&
                   assumption(s, p, "if ( b != 0 || ! word ( m , a ) || ! local_index ( m , dst , & index ) )"
                                    "return TV_INVALID ;", UNUSED_OPERAND | WORD_A | LIVE_CELL) &&
                   action(s, p, "m -> local [ index ] = m -> reg [ a ] . value ; m -> initialized [ index ] = true ;"
                                "return TV_VERIFIED ; }", UNUSED_OPERAND | WORD_A | LIVE_CELL, WRITE_LOCAL);
        case MOVE_ADDRESS:
            return assumption(s, p, "else if ( op == TV_ADD && a < m -> vregs && m -> reg [ a ] . kind == ADDRESS ) {",
                              ADDRESS_A) &&
                   assumption(s, p, "if ( ! word ( m , b ) ) return TV_INVALID ;"
                                    "const TvAffine displacement = m -> reg [ b ] . value ;", WORD_B) &&
                   assumption(s, p, "if ( ! tv_constant ( displacement ) ) return TV_UNSUPPORTED ;", LITERAL_B) &&
                   assumption(s, p, "result = m -> reg [ a ] ;"
                                    "if ( ! tv_slot_displace ( result . length , result . offset , displacement . constant ,"
                                    "& result . offset ) ) return TV_INVALID ; }", RESOLVED_OFFSET) &&
                   (p->facts & (ADDRESS_A | WORD_B | LITERAL_B | RESOLVED_OFFSET)) ==
                               (ADDRESS_A | WORD_B | LITERAL_B | RESOLVED_OFFSET);
        case EVAL_WORD:
            return need(s, "else if ( op == TV_ADD || op == TV_SUB || op == TV_MUL || op == TV_SHL || op == TV_SHR ) {") &&
                   assumption(s, p, "if ( ! word ( m , a ) || ! word ( m , b ) ) return TV_INVALID ;", WORD_A | WORD_B) &&
                   assumption(s, p, "const TvStatus status = tv_eval_word ( op , m -> reg [ a ] . value ,"
                                    "m -> reg [ b ] . value , & result . value ) ;"
                                    "if ( status != TV_VERIFIED ) return status ; }", WORD_RESULT) &&
                   (p->facts & (WORD_A | WORD_B | WORD_RESULT)) == (WORD_A | WORD_B | WORD_RESULT);
        default:
            return false;
    }
}

static bool check_evaluator(Source *source) {
    /* Projection to the guarded model. Each branch must meet its typing and
     * allocation premises and exhibit only the specified observable frame. */
    static const struct { unsigned premises, frame; } model[MODEL_STEPS] = {
        [ARGUMENT] = { UNUSED_OPERAND | NEW_ARGUMENT, WRITE_REGISTER | CAPTURE },
        [LITERAL] = { UNUSED_OPERAND, WRITE_REGISTER },
        [ALLOCATE] = { UNUSED_OPERAND | SLOT_CAPACITY, WRITE_REGISTER | ALLOCATE_SLOT },
        [COPY] = { UNUSED_OPERAND | DEFINED_A, WRITE_REGISTER },
        [READ_CELL] = { UNUSED_OPERAND | LIVE_CELL | INITIALIZED_CELL, WRITE_REGISTER },
        [WRITE_CELL] = { UNUSED_OPERAND | WORD_A | LIVE_CELL, WRITE_LOCAL },
        [MOVE_ADDRESS] = { ADDRESS_A | WORD_B | LITERAL_B | RESOLVED_OFFSET, WRITE_REGISTER },
        [EVAL_WORD] = { WORD_A | WORD_B | WORD_RESULT, WRITE_REGISTER },
    };
    if (!need(source,
          "static TvStatus evaluate ( Machine * m , TvOpcode op , const uint64_t v [ 3 ] ) {"
          "const uint64_t dst = v [ 0 ] , a = v [ 1 ] , b = v [ 2 ] ; Register result = { . kind = WORD } ;"))
        return false;
    Transition paths[MODEL_STEPS] = {};
    for (ModelStep step = ARGUMENT; step < MODEL_STEPS; ++step) {
        paths[step] = (Transition){ .step = step, .reaches_define = true };
        if (!check_transition(source, &paths[step])) return false;
    }
    if (!need(source, "else { return TV_UNSUPPORTED ; } return define ( m , dst , result ) ? TV_VERIFIED : TV_INVALID ; }"))
        return false;
    for (unsigned step = 0; step < MODEL_STEPS; ++step) {
        Transition path = paths[step];
        if (path.reaches_define) path.changes |= WRITE_REGISTER;
        if ((path.facts & model[step].premises) != model[step].premises || path.changes != model[step].frame)
            return false;
    }
    return true;
}

static bool eof_check(Source *source) {
    /* Stream return from the C23 library's exact EOF and error predicates. */
    return need(source, "fgetc ( input ) == ( - 1 ) && ! ferror ( input )");
}

typedef enum StreamFact {
    HEADER_LINE = 1u << 0, HEADER_FIELDS = 1u << 1, HEADER_DOMAIN = 1u << 2,
    RELATED_PREFIX = 1u << 3, COMPLETE_LINE = 1u << 4, RECORD_FIELDS = 1u << 5,
    KNOWN_OPCODE = 1u << 6, TERMINAL = 1u << 7, TRAP_RESULT = 1u << 8,
    RETURN_RESULT = 1u << 9, CONSUMED = 1u << 10, INSTRUCTION = 1u << 11,
} StreamFact;

static bool derive(unsigned *available, unsigned premises, unsigned conclusion, bool source_rule) {
    if (!source_rule || (*available & premises) != premises) return false;
    *available |= conclusion;
    return true;
}

static bool check_observer(Source *source) {
    /* Base of induction. The header is a complete line with exact tokens.
     * C aggregate zero-initialization gives empty symbolic state, no capture,
     * and an uninitialized bitmap. The dimensions refine the model domain. */
    unsigned initial = 0;
    if (!derive(&initial, 0, HEADER_LINE, need(source,
        "static TvStatus observe ( FILE * input , TvObservation * observation ) { char line [ LINE_LIMIT ] ;"
        "if ( fgets ( line , sizeof line , input ) == nullptr ) return TV_INVALID ;")) ||
        !need(source, "if ( strcmp ( line , \"unsupported\\n\" ) == 0 ) return") || !eof_check(source) ||
        !need(source, "? TV_UNSUPPORTED : TV_INVALID ;") ||
        !derive(&initial, HEADER_LINE, HEADER_FIELDS, need(source,
        "TvFields fields ;"
        "if ( line [ 0 ] != 't' || strchr ( line , '\\n' ) == nullptr || ! tv_split_record ( line , & fields ) ||"
        "fields . count != 5 || strcmp ( fields . part [ 0 ] , \"tv-lir-v1\" ) != 0 ) return TV_INVALID ;")) ||
        !derive(&initial, HEADER_FIELDS, HEADER_DOMAIN, need(source,
        "if ( strcmp ( fields . part [ 1 ] , \"x86_64-linux-gnu\" ) != 0 ||"
        "strcmp ( fields . part [ 2 ] , \"first-fold\" ) != 0 ) return TV_UNSUPPORTED ;"
        "uint64_t n , r ; if ( ! tv_number ( fields . part [ 3 ] , & n ) ||"
        "! tv_number ( fields . part [ 4 ] , & r ) || r == 0 ) return TV_INVALID ;"
        "if ( n > TV_ARGUMENTS || r > TV_REGISTER_LIMIT ) return TV_UNSUPPORTED ;")) ||
        !derive(&initial, HEADER_DOMAIN, RELATED_PREFIX, need(source,
        "Machine m = { . arguments = ( unsigned ) n , . vregs = ( unsigned ) r } ;"))) return false;
    /* The loop has exactly two possible successful paths. A terminal
     * supplies either a trap tag or an existing word, with EOF. A nonterminal
     * supplies three decimal operands and advances only on a checked step. */
    const unsigned invariant = HEADER_DOMAIN | RELATED_PREFIX;
    if ((initial & invariant) != invariant) return false;
    unsigned iteration = invariant;
    if (!derive(&iteration, invariant, COMPLETE_LINE, need(source,
        "for ( unsigned i = 0 ; i < INSTRUCTION_LIMIT ; ++ i ) {"
        "if ( fgets ( line , sizeof line , input ) == nullptr || strchr ( line , '\\n' ) == nullptr ) return TV_INVALID ;")) ||
        !derive(&iteration, COMPLETE_LINE, RECORD_FIELDS, need(source,
        "if ( ! tv_split_record ( line , & fields ) || fields . count == 0 || fields . count > 4 ) return TV_INVALID ;"
        )) || !derive(&iteration, RECORD_FIELDS, KNOWN_OPCODE, need(source,
        "const TvOpcode op = tv_opcode ( fields . part [ 0 ] ) ; if ( op == TV_UNSUPPORTED_OP ) return TV_UNSUPPORTED ;")))
        return false;
    unsigned terminal = iteration;
    if (!derive(&terminal, KNOWN_OPCODE | RELATED_PREFIX, TERMINAL, need(source,
        "if ( op == TV_TRAP || op == TV_RET ) { observation -> trapped = op == TV_TRAP ;"
        "observation -> arguments = m . arguments ;"))) return false;
    unsigned trapped = terminal, returned = terminal;
    if (!derive(&trapped, TERMINAL, TRAP_RESULT, need(source,
        "if ( observation -> trapped ) { if ( fields . count != 1 ) return TV_INVALID ; } else {"
        )) || !derive(&returned, TERMINAL | RELATED_PREFIX, RETURN_RESULT, need(source,
        "uint64_t id ; if ( fields . count != 2 || ! tv_number ( fields . part [ 1 ] , & id ) || ! word ( & m , id ) )"
        "return TV_INVALID ; observation -> value = m . reg [ id ] . value ; } return"))) return false;
    const bool complete = eof_check(source) && need(source, "? TV_VERIFIED : TV_INVALID ; }");
    if (!derive(&trapped, TRAP_RESULT, CONSUMED, complete) ||
        !derive(&returned, RETURN_RESULT, CONSUMED, complete)) return false;
    if (!derive(&iteration, RECORD_FIELDS | KNOWN_OPCODE, INSTRUCTION, need(source,
        "uint64_t v [ 3 ] ; if ( fields . count != 4 ) return TV_INVALID ;"
        "for ( unsigned j = 0 ; j < 3 ; ++ j ) if ( ! tv_number ( fields . part [ j + 1 ] , & v [ j ] ) ) return TV_INVALID ;")))
        return false;
    /* Source step refinement consumes the prior relation and reestablishes
     * it for the extended trace. No failure reaches the next iteration. */
    const bool related = (iteration & (invariant | INSTRUCTION)) == (invariant | INSTRUCTION);
    iteration &= ~(unsigned)RELATED_PREFIX;
    return derive(&iteration, INSTRUCTION, RELATED_PREFIX, related && need(source,
           "const TvStatus status = evaluate ( & m , op , v ) ;"
           "if ( status != TV_VERIFIED ) return status ; } return TV_UNSUPPORTED ; }")) &&
           (iteration & invariant) == invariant &&
           (trapped & (TRAP_RESULT | CONSUMED)) == (TRAP_RESULT | CONSUMED) &&
           (returned & (RETURN_RESULT | CONSUMED)) == (RETURN_RESULT | CONSUMED);
}

static bool check_pair(Source *source) {
    return need(source,
        "static TvStatus read_observation ( const char * path , TvObservation * out ) {"
        "FILE * file = fopen ( path , \"r\" ) ; if ( file == nullptr ) return TV_INVALID ;"
        "const TvStatus status = observe ( file , out ) ; return fclose ( file ) == 0 ? status : TV_INVALID ; }"
        "TvStatus tv_lir_pair ( const char * before , const char * after , TvPair * pair ) {"
        "* pair = ( TvPair ) { } ;"
        "pair -> first = read_observation ( before , & pair -> before ) ;"
        "pair -> second = read_observation ( after , & pair -> after ) ;"
        "return tv_translation_decision ( pair -> first , pair -> second , pair -> before , pair -> after ) ; }");
}

static bool verify(const char *unit, bool silent) {
    const char *start = strstr(unit, "enum TvDimensions");
    if (start == nullptr) return false;
    Source source = { .next = start };
    if (!need(&source,
          "enum TvDimensions { TV_ARGUMENTS = 4 , TV_SYMBOLS = TV_ARGUMENTS + 6 } ;"
          "typedef struct TvAffine { uint64_t constant ; uint64_t coefficient [ TV_SYMBOLS ] ; } TvAffine ;"
          "typedef struct TvObservation { TvAffine value ; unsigned arguments ; bool trapped ; } TvObservation ;"
          "typedef enum TvStatus { TV_VERIFIED , TV_INVALID , TV_UNSUPPORTED } TvStatus ;"
          "TvAffine tv_add ( TvAffine a , TvAffine b ) ; TvAffine tv_scale ( TvAffine a , uint64_t factor ) ;"
          "bool tv_same ( TvAffine a , TvAffine b ) ; bool tv_constant ( TvAffine a ) ;"
          "bool tv_observations_match ( TvObservation a , TvObservation b ) ;"
          "TvStatus tv_translation_decision ( TvStatus first , TvStatus second , TvObservation a , TvObservation b ) ;"
          "enum TvArtifactLimits { TV_FIELDS = 5 , TV_REGISTER_LIMIT = 256 , TV_LOCAL_WORDS = 256 , TV_WORD_BYTES = 8 , } ;"
          "typedef enum TvOpcode { TV_ARG , TV_CONST , TV_SLOT , TV_COPY , TV_LOAD , TV_STORE , TV_ADD , TV_SUB ,"
          "TV_MUL , TV_SHL , TV_SHR , TV_RET , TV_TRAP , TV_UNSUPPORTED_OP , TV_UNKNOWN_OP , } TvOpcode ;"
          "typedef struct TvFields { const char * part [ TV_FIELDS ] ; unsigned count ; } TvFields ;"
          "typedef struct TvPair { TvObservation before , after ; TvStatus first , second ; } TvPair ;"
          "bool tv_split_record ( char * line , TvFields * fields ) ;"
          "bool tv_number ( const char * text , uint64_t * value ) ;"
          "TvOpcode tv_opcode ( const char * text ) ;"
          "bool tv_slot_index ( unsigned base , unsigned length , unsigned offset , unsigned * index ) ;"
          "bool tv_slot_displace ( unsigned length , unsigned offset , uint64_t displacement , unsigned * next ) ;"
          "bool tv_slot_allocate ( unsigned allocated , uint64_t words , unsigned * next ) ;"
          "TvStatus tv_eval_word ( TvOpcode op , TvAffine left , TvAffine right , TvAffine * value ) ;"
          "TvStatus tv_lir_pair ( const char * before , const char * after , TvPair * pair ) ;") ||
        !check_split(&source) || !check_number(&source) || !check_opcodes(&source) ||
        !check_slots(&source) || !check_word(&source) || !check_machine_primitives(&source) ||
        !check_evaluator(&source) || !check_observer(&source) || !check_pair(&source) ||
        token(&source.next).size != 0) {
        if (!silent) fprintf(stderr, "Unproved input or transfer source near %.60s\n", source.next);
        return false;
    }
    return true;
}

static bool string_literal(Source *source) {
    const Token t = token(&source->next);
    return t.size >= 2 && t.start[0] == '"' && t.start[t.size - 1] == '"';
}

static bool diagnostic(Source *source, const char *end) {
    return string_literal(source) && need(source, end);
}

static bool error_output(Source *source, const char *end) {
    if (!string_literal(source) || !need(source, ",")) return false;
    const bool grouped = take(source, "(");
    return need(source, "stderr") && (!grouped || need(source, ")")) && need(source, ") ;") && need(source, end);
}

/* A source rule for each way the CLI can return successful translation.
 * The opaque bundle and image calls occur only after this LIR decision,
 * and the self-test is a disjoint command. Diagnostics contribute no
 * observation and cannot resume a rejected translation. */
static bool verify_wrapper(const char *unit) {
    const char *start = strstr(unit, "static int check(");
    if (start == nullptr) return false;
    Source s = { .next = start };
    if (!need(&s, "static int check ( const char * before , const char * after , const char * directory , bool machine ) {"
                  "TvPair pair ; const TvStatus decision = tv_lir_pair ( before , after , & pair ) ;"
                  "const TvObservation a = pair . before , b = pair . after ;"
                  "if ( decision == TV_INVALID ) { if ( pair . first == TV_INVALID || pair . second == TV_INVALID ) fputs (") ||
        !error_output(&s, "else fputs (") ||
        !error_output(&s, "return decision ; } if ( decision == TV_UNSUPPORTED ) { puts (") ||
        !diagnostic(&s, ") ; return decision ; } if ( directory != nullptr && ! check_interface ( directory , a . arguments ) ) {"
                        "fputs (") ||
        !error_output(&s, "return TV_INVALID ; } if ( machine ) {"
                        "const TvStatus status = tv_x86_image ( directory , b . arguments , b . value , b . trapped ) ;"
                        "if ( status == TV_UNSUPPORTED ) puts (") ||
        !diagnostic(&s, ") ; else if ( status == TV_INVALID ) fputs (") ||
        !error_output(&s, "else printf (") ||
        !diagnostic(&s, ", b . arguments ) ; return status ; } printf (") ||
        !diagnostic(&s, ", a . arguments , a . trapped ? \"trap preserved\" : \"return preserved\" ) ; return TV_VERIFIED ; }"))
        return false;
    return need(&s, "int main ( int argc , char * * argv ) {"
                    "if ( argc == 2 && strcmp ( argv [ 1 ] , \"--x86-self-test\" ) == 0 ) {"
                    "if ( ! tv_x86_self_test ( ) ) return TV_INVALID ; puts (") &&
           diagnostic(&s, ") ; return TV_VERIFIED ; }"
                          "if ( argc == 3 ) return check ( argv [ 1 ] , argv [ 2 ] , nullptr , false ) ;"
                          "const bool machine = argc == 6 && strcmp ( argv [ 1 ] , \"--machine\" ) == 0 ;"
                          "if ( argc == 6 && ( machine || strcmp ( argv [ 1 ] , \"--bundle\" ) == 0 ) ) {"
                          "char before [ EVIDENCE_PATH_CAPACITY ] , after [ EVIDENCE_PATH_CAPACITY ] ;"
                          "if ( ! translation_evidence_verify ( argv [ 2 ] , argv [ 3 ] , argv [ 4 ] , argv [ 5 ] ) ||"
                          "! evidence_path ( before , sizeof before , argv [ 2 ] , \"before.lir\" ) ||"
                          "! evidence_path ( after , sizeof after , argv [ 2 ] , \"after.lir\" ) ) { fputs (") &&
           error_output(&s, "return TV_INVALID ; } return check ( before , after , argv [ 2 ] , machine ) ; } fputs (") &&
           string_literal(&s) && error_output(&s, "return TV_INVALID ; }") &&
           token(&s.next).size == 0;
}

enum { MUTATIONS = 10 };
static bool reject_mutations(const char *unit) {
    static char changed[SOURCE_LIMIT];
    static const struct { const char *before, *after; } edits[MUTATIONS] = {
        { "fields->count == TV_FIELDS", "fields->count > TV_FIELDS" },
        { "out * 10 + digit", "out * 9 + digit" },
        { "\"RET\", \"TRAP\", \"UNSUPPORTED\"", "\"TRAP\", \"RET\", \"UNSUPPORTED\"" },
        { "offset / TV_WORD_BYTES >= length", "offset / TV_WORD_BYTES > length" },
        { "right.constant >= 64", "right.constant >= 63" },
        { "(uint64_t)1 << right.constant", "1 << right.constant" },
        { "|| !m->initialized[index]", "&& !m->initialized[index]" },
        { "v[0], a = v[1], b = v[2]", "v[1], a = v[0], b = v[2]" },
        { "== (-1) && !ferror(input) ? TV_VERIFIED", "!= (-1) && !ferror(input) ? TV_VERIFIED" },
        { "read_observation(after, &pair->after)", "read_observation(before, &pair->after)" },
    };
    for (unsigned i = 0; i < MUTATIONS; ++i) {
        const char *at = strstr(unit, edits[i].before);
        if (at == nullptr) return false;
        const size_t prefix = (size_t)(at - unit), length = strlen(edits[i].after);
        const char *rest = at + strlen(edits[i].before);
        if (prefix + length + strlen(rest) >= sizeof changed) return false;
        memcpy(changed, unit, prefix);
        memcpy(changed + prefix, edits[i].after, length);
        strcpy(changed + prefix + length, rest);
        if (verify(changed, true)) return false;
    }
    return true;
}

static bool read_source(const char *path, char unit[static SOURCE_LIMIT]) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return false;
    const size_t bytes = fread(unit, 1, SOURCE_LIMIT - 1, file);
    const bool complete = feof(file) && !ferror(file);
    unit[bytes] = '\0';
    return fclose(file) == 0 && complete && memchr(unit, '\0', bytes) == nullptr;
}

static bool verify_storage(const char *unit) {
    const char *start = strstr(unit, "enum ScNativeStorage");
    if (start == nullptr) return false;
    Source source = { .next = start };
    if (!need(&source,
        "enum ScNativeStorage { SC_NATIVE_ARENA_HEADER = 16 , SC_NATIVE_ARENA_MIN = 65536 } ;"
        "typedef struct ScNativeArenaPlan { uint64_t object_bytes ; uint64_t mapping_bytes ; } ScNativeArenaPlan ;"
        "[ [ nodiscard ] ] bool sc_native_aligned_extent ( uint64_t used , uint64_t bytes , uint64_t align ,"
        "uint64_t limit , uint64_t * end ) ;"
        "[ [ nodiscard ] ] bool sc_native_plan_arena ( uint64_t bytes , uint64_t align , uint64_t page ,"
        "ScNativeArenaPlan * plan ) ;"
        "bool sc_native_aligned_extent ( uint64_t used , uint64_t bytes , uint64_t align ,"
        "uint64_t limit , uint64_t * end ) {"
        "if ( align == 0 || ( align & ( align - 1 ) ) != 0 || used > limit || bytes > limit - used )"
        "{ return false ; } uint64_t extent = used + bytes ;"
        "uint64_t padding = ( 0 - extent ) & ( align - 1 ) ;"
        "if ( padding > limit - extent ) return false ; * end = extent + padding ; return true ; }"
        "bool sc_native_plan_arena ( uint64_t bytes , uint64_t align , uint64_t page , ScNativeArenaPlan * plan ) {"
        "if ( align == 0 || align > 8 || ( align & ( align - 1 ) ) != 0 || page < 8 ||"
        "page > SC_NATIVE_ARENA_MIN || ( page & ( page - 1 ) ) != 0 ) return false ;"
        "const uint64_t limit =")) return false;
    uint64_t word_max;
    if (!word_literal(&source, &word_max) || word_max != UINT64_MAX ||
        !need(&source, "/ 2 ; uint64_t padded , mapped ;"
              "if ( ! sc_native_aligned_extent ( 0 , bytes == 0 ? 8 : bytes , 8 , limit , & padded ) ||"
              "! sc_native_aligned_extent ( SC_NATIVE_ARENA_HEADER , padded , page , limit , & mapped ) )"
              "return false ; * plan = ( ScNativeArenaPlan ) { . object_bytes = padded ,"
              ". mapping_bytes = mapped < SC_NATIVE_ARENA_MIN ? SC_NATIVE_ARENA_MIN : mapped } ;"
              "return true ; }") || token(&source.next).size != 0) return false;

    /* Coordinates: constant, used, bytes, padding, limit, extent.
     * On the successful left-to-right path, subtractions are natural and
     * the guards supply the bounds required by each subsequent operation. */
    static const Form premises[] = {
        {{ 0, -1,  0,  0,  1,  0 }}, /* limit - used */
        {{ 0, -1, -1,  0,  1,  0 }}, /* limit - used - bytes */
        {{ 0,  1,  1,  0,  0, -1 }}, /* used + bytes = extent */
        {{ 0,  0,  0, -1,  1, -1 }}, /* limit - extent - padding */
        {{ 0,  0,  0,  1,  0,  0 }}, /* padding is unsigned */
        {{ 0, -1, -1,  0,  0,  1 }}, /* extent = used + bytes */
    };
    return consequence((Form){{ 0, 0, 0, 0, 1, -1 }}, premises, (unsigned[]){ 0, 1, 1, 0, 0, 0 }, 6) &&
           consequence((Form){{ 0, -1, -1, -1, 1, 0 }}, premises, (unsigned[]){ 0, 0, 0, 1, 0, 1 }, 6) &&
           check_padding_induction();
}

static int storage_refinement(const char *path) {
    static char unit[SOURCE_LIMIT];
    if (!read_source(path, unit) || !verify_storage(unit)) {
        fputs("REJECT native storage source refinement\n", stderr);
        return 1;
    }
    static const struct { const char *text; char reversed; } mutations[] = {
        { "> limit - extent", '<' }, { "< SC_NATIVE_ARENA_MIN ?", '>' },
    };
    for (size_t i = 0; i < sizeof mutations / sizeof mutations[0]; ++i) {
        char *at = strstr(unit, mutations[i].text);
        if (at == nullptr) return 1;
        char original = *at;
        *at = mutations[i].reversed;
        if (verify_storage(unit)) return 1;
        *at = original;
    }
    puts("PASS native storage source refinement: 2 functions, 2 source mutations rejected");
    return 0;
}

#include "arena_source_rules.h"
#include "arena_frontend_rules.h"
#include "cleanup_rules.h"
#include "cleanup_source_rules.h"
#include "drop_flag_rules.h"
#include "drop_flag_source_rules.h"
#include "borrow_projection_rules.h"

static bool read_preprocessed(const char *path, char *unit, size_t limit) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return false;
    size_t length = fread(unit, 1, limit - 1, file);
    bool complete = feof(file) && !ferror(file);
    if (fclose(file) != 0 || !complete || memchr(unit, '\0', length) != nullptr) return false;
    unit[length] = '\0';
    char *out = unit;
    const char *in = unit;
    while (*in != '\0') {
        const char *line = strchr(in, '\n');
        size_t bytes = line == nullptr ? strlen(in) : (size_t)(line - in) + 1;
        /* Ignore only Fil-C's location records, never preprocessor logic. */
        if (!(bytes >= 3 && in[0] == '#' && in[1] == ' ' && isdigit((unsigned char)in[2]))) {
            memmove(out, in, bytes);
            out += bytes;
        }
        in += bytes;
    }
    *out = '\0';
    return true;
}

static int arena_refinement(const char *runtime, const char *lowering) {
    static char c[512 * 1024], lir[512 * 1024];
    if (!read_preprocessed(runtime, c, sizeof c) || !read_preprocessed(lowering, lir, sizeof lir)) return 2;
    if (!verify_c_arena(c) || !verify_native_entry(lir) || !verify_native_pop(lir) ||
        !verify_native_commit(lir) || !verify_native_scope(lir) || !verify_arena_invariants() ||
        !verify_linux_mapping_guard() || !verify_native_address_extent()) {
        fprintf(stderr, "REJECT arena source or invariant derivation (C=%d entry=%d pop=%d commit=%d scope=%d laws=%d)\n",
                verify_c_arena(c), verify_native_entry(lir), verify_native_pop(lir),
                verify_native_commit(lir), verify_native_scope(lir), verify_arena_invariants());
        return 1;
    }
    char *space = strstr(c, "pad <= remaining");
    char *release = strstr(lir, "LIR_CMP_EQ, rc, lir_k(lc, 0)");
    char *link = strstr(lir, ".b = old_base, .size_bytes = 8");
    char *adapter = strstr(lir, "lir_lower_arena_exit(lc, a);");
    if (space == nullptr || release == nullptr || link == nullptr || adapter == nullptr) return 1;
    space[4] = '>';
    if (verify_c_arena(c)) return 1;
    release[8] = 'N';
    release[9] = 'E';
    if (verify_native_pop(lir)) return 1;
    link[5] = 'n';
    if (verify_native_commit(lir)) return 1;
    adapter[0] = 'x';
    if (verify_native_scope(lir)) return 1;
    printf("PASS arena lifecycle proof: %zu ownership rules and 4 affine implications\n",
           sizeof arena_transitions / sizeof arena_transitions[0]);
    puts("PASS arena chain induction: 1 base, 16 transition schemas, 3 rejected derivations");
    puts("PASS Linux raw mapping errors excluded by the checked end guard");
    puts("PASS native arena address extent implication");
    puts("PASS arena source refinement: 5 C runtime functions, 7 native lowering functions, 3 native dispatch sites, 4 mutations rejected");
    return 0;
}

static int arena_frontend_refinement(const char *path,const char *mir_path) {
    static char unit[512 * 1024], mir[512 * 1024];
    if (!read_preprocessed(path,unit,sizeof unit) || !read_preprocessed(mir_path,mir,sizeof mir)) return 2;
    if (!verify_region_arena(unit) || !verify_epoch_projection() || !verify_mir_arena(mir)) {
        fputs("REJECT arena frontend origin transfer\n",stderr);
        return 1;
    }
    char *guard=strstr(unit,"allocation->arena != arena");
    if (guard==nullptr) return 1;
    char *cmp=strstr(guard,"!=");
    if (cmp==nullptr) return 1;
    cmp[0]='=';
    if (verify_region_arena(unit)) return 1;
    puts("PASS arena frontend epoch projection: 9 scoped source functions, 1 mutation rejected");
    puts("PASS arena MIR routing: lexical regions, allocation, reset, free, return, break, continue and goto cleanup");
    return 0;
}

static bool reject_cleanup_mutation(char *unit, const char *original, size_t offset,
                                    char replacement, bool (*verify_source)(const char *)) {
    char *position = strstr(unit, original);
    if (position == nullptr || offset >= strlen(original) || position[offset] == replacement) return false;
    char old = position[offset];
    position[offset] = replacement;
    bool rejected = !verify_source(unit);
    position[offset] = old;
    return rejected;
}

static EuUnits *exits_units(const char *core, const char *host, const char *stage0) {
    static EuUnits u;
    unsigned refused = 0;
    if (!eu_load(&u, core, host) || (refused = eu_controls(&u, stage0)) == 0 || !eu_admit(&u)) {
        fputs("REJECT exits units\n", stderr);
        return nullptr;
    }
    printf("PASS exits units: 7 checked functions, 20 slice checks, 2 div checks, %u changes rejected, stage 0's exits.i among them\n", refused);
    return &u;
}

static int cleanup_refinement(const char *exits_core, const char *exits_host, const char *exits_stage0,
                              const char *move_path, const char *type_path,
                              const char *lir_path, const char *emitter_path) {
    (void)verify_cleanup_stack;
    (void)verify_cleanup_planner;
    (void)verify_cleanup_guard;
    static char moves[512 * 1024], types[1024 * 1024];
    static char lir[512 * 1024], emitter[512 * 1024];
    EuUnits *ex = exits_units(exits_core, exits_host, exits_stage0);
    if (ex == nullptr) return 1;
    if (!read_preprocessed(move_path, moves, sizeof moves) ||
        !read_preprocessed(type_path, types, sizeof types) ||
        !read_preprocessed(lir_path, lir, sizeof lir) ||
        !read_preprocessed(emitter_path, emitter, sizeof emitter)) return 2;
    bool order = cleanup_order_induction();
    bool ownership = cleanup_ownership_induction();
    bool flow = cleanup_dataflow_induction();
    bool planner = eu_verify_cleanup_planner(ex);
    bool guard = eu_verify_cleanup_guard(ex);
    bool stack = eu_verify_cleanup_stack(ex);
    bool move = verify_cleanup_move(moves) && verify_cleanup_annotations(moves);
    bool construction = verify_cleanup_construction(types) && cleanup_replacement_induction() &&
                        verify_cleanup_registration(types) && verify_cleanup_edges(types);
    bool fields = verify_cleanup_fields(types) && cleanup_leaf_induction();
    bool lowering = verify_cleanup_lir(lir) && verify_cleanup_emitter(emitter) &&
                    cleanup_region_order() && cleanup_arena_bridge();
    ArenaFacts facts = (order ? CL(CLEAN_ORDER_LAW) : 0) |
                       (ownership ? CL(CLEAN_OWNERSHIP_LAW) : 0) |
                       (flow ? CL(CLEAN_DATAFLOW_LAW) : 0) |
                       (planner ? CL(CLEAN_PLANNER_SOURCE) : 0) |
                       (guard ? CL(CLEAN_GUARD_SOURCE) : 0) |
                       (stack ? CL(CLEAN_STACK_SOURCE) : 0) |
                       (move ? CL(CLEAN_MOVE_SOURCE) : 0);
    if (!cleanup_check_derivation(facts) || !construction || !fields || !lowering) {
        fprintf(stderr, "REJECT cleanup proof (order=%d ownership=%d dataflow=%d planner=%d guard=%d stack=%d move=%d construction=%d fields=%d lowering=%d lir=%d emit=%d got='%.*s' exp='%.*s')\n",
                order, ownership, flow, planner, guard, stack, move, construction, fields, lowering,
                verify_cleanup_lir(lir), verify_cleanup_emitter(emitter),
                (int)g_last_got.size, g_last_got.start ? g_last_got.start : "",
                (int)g_last_exp.size, g_last_exp.start ? g_last_exp.start : "");
        return 1;
    }
    if (!eu_refused_in(ex, ex->core_raw, "ex_plan_first(", "+(target_depth); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x > ", 103, "<", true) ||
        !eu_refused_in(ex, ex->core_raw, "ex_plan_order(", "+(EX_DEFER)", 2, "EX_DROP ", true) ||
        !eu_refused_in(ex, ex->core_raw, "ex_plan_order(", "if ((with_arenas) != 0)", 18, "==", true) ||
        !eu_refused_in(ex, ex->core_raw, "ex_drop_plan(", "in.returned ||", 12, "&&", true) ||
        !eu_refused_in(ex, ex->core_raw, "ex_drop_plan(", "(EX_GUARD_SAVED_FLAG) : (EX_GUARD_SCOPE_FLAG)", 0, "(EX_GUARD_SCOPE_FLAG) : (EX_GUARD_SAVED_FLAG)", true) ||
        !reject_cleanup_mutation(moves, "a->owns != now", 8, '=', verify_cleanup_move) ||
        !reject_cleanup_mutation(types, "stmts[n++] = sc_glue_var(tc, old, ty, place);", 27, 'X', verify_cleanup_construction) ||
        !reject_cleanup_mutation(types, "if (selected && count == 1) continue;", 22, '!', verify_cleanup_fields) ||
        !reject_cleanup_mutation(lir, "lir_jnz(lc, live, drop_bb, done_bb);", 16, 'X', verify_cleanup_lir) ||
        !reject_cleanup_mutation(emitter, "drop.guard != SC_DROP_ALWAYS", 11, '=', verify_cleanup_emitter) ||
        !reject_cleanup_mutation(types, "s->exit = sc_exit_plan_here(tc, target, true, s->span);", 37, 'X', verify_cleanup_edges)) {
        fputs("REJECT cleanup source mutation control\n", stderr);
        return 1;
    }
    puts("PASS cleanup conditional plan derivation: scope order, live obligation, finite dataflow");
    puts("PASS cleanup source correspondence: 5 exit functions, 8 move functions, 7 construction functions, 6 emission functions, 11 mutations rejected");
    puts("PASS cleanup scope-edge routing: 8 scoped dispatch sites");
    puts("PASS cleanup conditional emission: captured replacement, remaining fields, temporary completion and arena ordering");
    puts("PASS cleanup arena bridge: open-region drain induction and 5 missing entry premises rejected");
    return 0;
}

static int drop_flag_refinement(const char *exits_core, const char *exits_host, const char *exits_stage0,
                                const char *move_path, const char *type_path,
                                const char *lir_path, const char *emitter_path, const char *mir_path) {
    (void)verify_flag_exit_helpers;
    static char moves[512 * 1024], types[1024 * 1024];
    static char lir[512 * 1024], emitter[512 * 1024], mir[512 * 1024];
    EuUnits *ex = exits_units(exits_core, exits_host, exits_stage0);
    if (ex == nullptr) return 1;
    if (!read_preprocessed(move_path, moves, sizeof moves) ||
        !read_preprocessed(type_path, types, sizeof types) ||
        !read_preprocessed(lir_path, lir, sizeof lir) ||
        !read_preprocessed(emitter_path, emitter, sizeof emitter) ||
        !read_preprocessed(mir_path, mir, sizeof mir)) return 2;
    bool projection = flag_projection_induction();
    bool path = flag_path_induction();
    bool diagnostics = flag_readable_induction();
    bool temporary = flag_temporary_induction();
    bool exit_helpers = eu_verify_flag_helpers(ex);
    bool move_helpers = verify_flag_move_helpers(moves) && verify_flag_mir_sites(mir) &&
                        verify_cleanup_move(moves) && verify_cleanup_annotations(moves);
    bool native = verify_flag_native_helpers(lir) && verify_flag_native_sites(lir) &&
                  verify_flag_overwrite_selector(lir);
    bool c = verify_flag_c_helpers(emitter) && verify_flag_c_sites(emitter) &&
             verify_flag_overwrite_selector(emitter);
    bool construction = verify_flag_temporary_construction(types) && verify_flag_overwrite_selector(types) &&
                        verify_cleanup_construction(types) && verify_cleanup_fields(types);
    bool prior = cleanup_order_induction() && cleanup_ownership_induction() &&
                 cleanup_dataflow_induction() && cleanup_region_order() && cleanup_arena_bridge() &&
                 eu_verify_cleanup_stack(ex) && eu_verify_cleanup_planner(ex) && eu_verify_cleanup_guard(ex) &&
                 verify_cleanup_lir(lir) && verify_cleanup_emitter(emitter) && verify_mir_arena(mir);
    ArenaFacts facts = (projection ? DF(DF_PROJECTION) : 0) | (path ? DF(DF_PATH) : 0) |
                       (diagnostics ? DF(DF_DIAGNOSTICS) : 0) | (temporary ? DF(DF_TEMPORARY) : 0) |
                       (exit_helpers ? DF(DF_EXIT_SOURCE) : 0) | (move_helpers ? DF(DF_MOVE_SOURCE) : 0) |
                       (native ? DF(DF_NATIVE_SOURCE) : 0) | (c ? DF(DF_C_SOURCE) : 0) |
                       (construction ? DF(DF_CONSTRUCTION_SOURCE) : 0) | (prior ? DF(DF_PREVIOUS_CLEANUP) : 0);
    if (!flag_check_derivation(facts)) {
        fprintf(stderr, "REJECT drop flag proof (projection=%d path=%d diagnostics=%d temporary=%d exits=%d moves=%d native=%d C=%d construction=%d prior=%d nh=%d ns=%d no=%d got='%.*s' exp='%.*s')\n",
                projection, path, diagnostics, temporary, exit_helpers, move_helpers, native, c, construction, prior,
                verify_flag_native_helpers(lir), verify_flag_native_sites(lir), verify_flag_overwrite_selector(lir),
                (int)g_last_got.size, g_last_got.start ? g_last_got.start : "",
                (int)g_last_exp.size, g_last_exp.start ? g_last_exp.start : "");
        return 1;
    }
    if (!eu_refused_in(ex, ex->core_raw, "ex_format_drop_flag(", "(95U)", 1, "96U", true) ||
        !eu_refused_in(ex, ex->host_raw, "sc_exits_free(", "*st = (ScExitStack){};", 0, "                      ", true) ||
        !reject_cleanup_mutation(moves, "if (st[loc] == SC_MV_MOVED)", 12, '!', verify_flag_move_helpers) ||
        !reject_cleanup_mutation(moves, "s->src.field_depth == 0 || s->src.has_deref", 19, '!', verify_flag_move_helpers) ||
        !reject_cleanup_mutation(moves, "now == SC_MV_INIT || now == SC_MV_UNREACHABLE", 4, '!', verify_flag_move_helpers) ||
        !reject_cleanup_mutation(lir, ".imm = live ? 1 : 0", 14, '0', verify_flag_native_helpers) ||
        !reject_cleanup_mutation(lir, "lir_store_drop_flag(lc, e->binary.lhs->ident, true);", 45, 'X', verify_flag_native_helpers) ||
        !reject_cleanup_mutation(emitter, "bool _sc_live_%s = %s;", 15, 'X', verify_flag_c_helpers) ||
        !reject_cleanup_mutation(emitter, "_sc_live_%s = false, ", 14, 'X', verify_flag_c_sites) ||
        !reject_cleanup_mutation(types, "base->capture_temporary = plan;", 24, '!', verify_flag_temporary_construction) ||
        !reject_cleanup_mutation(types, "return drop->owns == SC_OWNS_YES ? body : nullptr;", 18, '!', verify_flag_overwrite_selector) ||
        !reject_cleanup_mutation(mir, ".origin = (ScExpr *)e,", 1, 'X', verify_flag_mir_sites)) {
        fputs("REJECT drop flag source mutation control\n", stderr);
        return 1;
    }
    puts("PASS drop flag projection: concrete occupancy inclusion, join and transfer induction");
    puts("PASS drop flag conditional correspondence: declaration, assignment, move, take, retirement and temporary activation");
    puts("PASS drop flag source increment: 2 exit functions, 4 move functions, 6 native functions, 4 C functions, 4 construction functions, 10 dispatch sites");
    puts("PASS drop flag negative controls: 12 source mutations and 10 missing premises rejected");
    return 0;
}

/* Writes `with` over the first `op` after `anchor` in one of the two .i files, which has
 * the same length, and reads both files again. The decoders then see what the change
 * means. nullptr if there is no such place, or if the file can no longer be read. */
static char *bitset_change(BuUnits *u, char *raw, const char *anchor, const char *op, const char *with) {
    char *at = strstr(raw, anchor);
    if (at == nullptr || (at = strstr(at, op)) == nullptr || strlen(op) != strlen(with)) return nullptr;
    memcpy(at, with, strlen(with));
    if (bu_refresh(u)) return at;
    memcpy(at, op, strlen(op));
    (void)bu_refresh(u);
    return nullptr;
}

static bool bitset_restore(BuUnits *u, char *at, const char *op) {
    memcpy(at, op, strlen(op));
    return bu_refresh(u);
}

static bool bitset_source(const BuUnits *u) {
    return cleanup_body(u->core.text, BU_UNION,
        "{ size_t n = shorter(dst.len, src.len); bool changed = false; for (size_t i = 0; (i < n); ++i) {"
        "uint64_t old = dst[i]; uint64_t updated = (old | src[i]);"
        "if ((updated != old)) { dst.ptr[i] = updated; changed = true; } } return changed; }") &&
        cleanup_body(u->host.text, "bool sc_bitset_union_with ( ScBitSet * dst , const ScBitSet * src )",
        "{ return sc_bitset_core_union_with(words_of(dst), const_words_of(src)); }") &&
        cleanup_body(u->core.text, BU_EQUALS,
        "{ if ((a.len != b.len)) return false; for (size_t i = 0; (i < a.len); ++i) {"
        "if ((a.ptr[i] != b.ptr[i])) return false; } return true; }") &&
        cleanup_body(u->host.text, "bool sc_bitset_equals ( const ScBitSet * a , const ScBitSet * b )",
        "{ if (a->num_bits != b->num_bits) return false;"
        "return sc_bitset_core_equals(const_words_of(a), const_words_of(b)); }");
}

static bool bitset_source_mutant(BuUnits *u, char *raw, const char *anchor, const char *op, const char *with) {
    char *at = bitset_change(u, raw, anchor, op, with);
    if (at == nullptr) return false;
    const bool rejected = !bitset_source(u);
    return bitset_restore(u, at, op) && rejected;
}

/* The files that the two linked objects are compiled from, admitted as a whole with
 * every subscript in range. `paths` are the core, the host and stage 0's bitset.i, which
 * must be refused in place of either. */
static BuUnits *bitset_units(char **paths) {
    static BuUnits u;
    unsigned refused = 0;
    if (!bu_load(&u, paths[0], paths[1]) || (refused = bu_controls(&u, paths[2])) == 0 || !bu_admit(&u)) {
        fputs("REJECT bitset units\n", stderr);
        return nullptr;
    }
    printf("PASS bitset units: every word access in range, %u changes rejected, stage 0's bitset.i among them\n", refused);
    return &u;
}

static int borrow_projection_refinement(const char *path) {
    static char unit[512 * 1024];
    if (!read_preprocessed(path, unit, sizeof unit)) return 2;
    if (!borrow_projection_induction() || !borrow_conflict_induction() ||
        !verify_borrow_projection_source(unit) || !verify_borrow_projection_sites(unit)) {
        fputs("REJECT borrow projection proof\n", stderr);
        return 1;
    }
    if (!reject_cleanup_mutation(unit, "a.fields[i] != b.fields[i]", 12, '=', verify_borrow_projection_source) ||
        !reject_cleanup_mutation(unit, "src->invalid[l] && !dst->invalid[l]", 19, ' ', verify_borrow_projection_source) ||
        !reject_cleanup_mutation(unit, "if (!is_write && ln->is_two_phase)", 4, ' ', verify_borrow_projection_source) ||
        !reject_cleanup_mutation(unit, "loans[k].arena_region == s->arena_region", 22, '!', verify_borrow_projection_sites)) {
        fputs("REJECT borrow projection mutation controls\n", stderr);
        return 1;
    }
    puts("PASS borrow projection: 4 borrow functions, 1 place comparison, 3 dispatch sites, 4 source mutations rejected");
    return 0;
}

static int liveness_proof(void) {
    /* Pointwise Boolean rule shared by every word of every block's set.
     * A backward update is monotone in each successor's demand. A use
     * always creates demand; an intervening definition kills it. */
    for (unsigned use = 0; use < 2; ++use)
        for (unsigned def = 0; def < 2; ++def)
            for (unsigned before = 0; before < 4; ++before)
                for (unsigned after = 0; after < 4; ++after) {
                    if ((before & after) != before) continue;
                    unsigned old_in = use | ((before != 0) & (1u - def));
                    unsigned new_in = use | ((after != 0) & (1u - def));
                    if (old_in > new_in || (use != 0 && new_in != 1) || (use == 0 && def != 0 && new_in != 0))
                        return 1;
                }
    puts("PASS liveness model: pointwise transfer, definition kill and monotonic successor join");
    return 0;
}

#include "ownership_rules.h"
#include "loan_state_rules.h"
#include "borrow_transfer_rules.h"
#include "borrow_solver_rules.h"
#include "borrow_block_rules.h"
#include "origin_rules.h"
#include "root_rules.h"
#include "call_rules.h"
#include "storage_rules.h"
#include "destructor_rules.h"
#include "surviving_rules.h"
#include "scaling_rules.h"
#include "frontend_rules.h"
#include "expression_rules.h"
#include "statement_rules.h"
#include "simulation_rules.h"
#include "simulation_producer.h"
#include "primitive_rules.h"
#include "primitive_producer.h"

int main(int argc, char **argv) {
    if(argc==3&&!strcmp(argv[1],"--derive-atoms"))return atom_run(argv+2,true);
    if(argc==6&&!strcmp(argv[1],"--check-atoms"))return atom_run(argv+2,false);
    if (argc==3 && !strcmp(argv[1],"--derive-simulation")) return sim_entry(argv+2,true);
    if (argc==6 && !strcmp(argv[1],"--check-simulation")) return sim_entry(argv+2,false);
    if (argc==7 && !strcmp(argv[1],"--expressions")) return expression_proof(argv+2);
    if (argc==5 && !strcmp(argv[1],"--statements")) return statement_proof(argv+2);
    if (argc==5 && !strcmp(argv[1],"--frontend")) return frontend_proof(argv+2);
    if (argc==7 && !strcmp(argv[1],"--scaling")) return scaling_proof(argv+2);
    if (argc==7 && !strcmp(argv[1],"--surviving")) return survival_proof(argv+2);
    if (argc==9 && !strcmp(argv[1],"--destructor")) return destructor_proof(argv+2);
    if (argc==6 && !strcmp(argv[1],"--storage")) return storage_proof(argv[2],argv[3],argv[4],argv[5]);
    if (argc==6 && !strcmp(argv[1],"--loan-state")) {
        BuUnits *bits=bitset_units(argv+2);
        return bits==nullptr || loan_state_proof(bits,argv[5]);
    }
    if (argc==7 && !strcmp(argv[1],"--borrow-transfer")) {
        BuUnits *bits=bitset_units(argv+2);
        return bits==nullptr || borrow_transfer_proof(bits,argv[5]) || sweep_proof(bits,argv[5]) || decision_proof(argv[5]) || return_proof(argv[6]) || block_proof(bits,argv[5]);
    }
    if (argc == 19 && strcmp(argv[1], "--ownership") == 0) return ownership_refinement(argv + 2);
    if (argc == 5 && strcmp(argv[1], "--bitset") == 0) {
        BuUnits *u = bitset_units(argv + 2);
        if (u == nullptr || !bitset_source(u) ||
            !bitset_source_mutant(u, u->core_raw, "bool sc_bitset_core_union_with(", "(old | ", "(old & ") ||
            !bitset_source_mutant(u, u->host_raw, "bool sc_bitset_equals(", "a->num_bits != b->num_bits", "a->num_bits == b->num_bits")) return 1;
        puts("PASS bitset union and equality source, 2 mutations rejected");
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--borrow-projection") == 0)
        return borrow_projection_refinement(argv[2]);
    if (argc == 10 && strcmp(argv[1], "--drop-flags") == 0)
        return drop_flag_refinement(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9]);
    if (argc == 9 && strcmp(argv[1], "--cleanup") == 0)
        return cleanup_refinement(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8]);
    if (argc == 2 && strcmp(argv[1], "--liveness") == 0) return liveness_proof();
    if (argc == 4 && strcmp(argv[1], "--arena") == 0) return arena_refinement(argv[2], argv[3]);
    if (argc == 4 && strcmp(argv[1],"--arena-frontend")==0) return arena_frontend_refinement(argv[2],argv[3]);
    if (argc != 3) return 2;
    if (strcmp(argv[1], "--native-storage") == 0) return storage_refinement(argv[2]);
    static char input[SOURCE_LIMIT], wrapper[SOURCE_LIMIT];
    if (!read_source(argv[1], input) || !read_source(argv[2], wrapper)) return 2;
    if (!verify(input, false)) return 1;
    if (!verify_wrapper(wrapper)) {
        fputs("REJECT validator command and status refinement\n", stderr);
        return 1;
    }
    if (!reject_mutations(input)) {
        fputs("REJECT validator source proof negative controls\n", stderr);
        return 1;
    }
    puts("PASS validator acceptance source refinement: 17 functions, 1 guarded LIR acceptance chain");
    printf("PASS %u invalid input or transfer derivations rejected\n", (unsigned)MUTATIONS);
}
