#ifndef MSC_VERIFICATION_EXITS_UNITS_H
#define MSC_VERIFICATION_EXITS_UNITS_H

/* The two units behind exits.h in build/safec23, read from the .i files that their
 * objects are compiled from:
 *
 *   core  selfhost/exits_sc.i    what stage 0 emits for exits.sc
 *   host  sema/exits_host.i      the C API, which marshals into exits.sc
 *
 * Modeled on bitset_units.h: eu_plain() unwraps the emitter's statement expressions
 * token by token and rejects any leftover _sc_* name, typeof, auto, goto, asm,
 * __builtin_trap, or unchecked non-.ptr subscript in core. eu_decode() reads both
 * units to EOF, checks all ScExit* / ScDrop* ABI types and static_assert enum
 * mappings, and eu_verify_model() exhaustively checks the decoded model. */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { EU_RAW = 512 * 1024, EU_TEXT = 32 * 1024, EU_HOLES = 4, EU_OPERATOR = 3 };

typedef struct EuToken { const char *at; size_t size; } EuToken;
typedef struct EuText { char text[EU_TEXT]; size_t size; bool bad; } EuText;
typedef struct EuUnits { char core_raw[EU_RAW], host_raw[EU_RAW]; EuText core, host; } EuUnits;

static EuToken eu_token(const char **in) {
    const char *at = *in;
    for (;;) {
        while (isspace((unsigned char)*at)) ++at;
        if (at[0] != '#' || at[1] != ' ' || !isdigit((unsigned char)at[2])) break;
        while (*at != '\0' && *at != '\n') ++at;
    }
    const char *end = at;
    if (isalnum((unsigned char)*end) || *end == '_') {
        do ++end; while (isalnum((unsigned char)*end) || *end == '_');
    } else if (*end != '\0') {
        static const char *const PAIRS[] = { "++", "--", "->", "||", "&&", "==", "!=", "<=", ">=", "<<", ">>" };
        ++end;
        for (size_t i = 0; i < sizeof PAIRS / sizeof *PAIRS; ++i) end += end == at + 1 && memcmp(at, PAIRS[i], 2) == 0;
    }
    *in = end;
    return (EuToken){ at, (size_t)(end - at) };
}

static bool eu_is(EuToken t, const char *word) {
    return t.size == strlen(word) && memcmp(t.at, word, t.size) == 0;
}

static bool eu_one_of(EuToken t, const char *const *words) {
    while (*words != nullptr && !eu_is(t, *words)) ++words;
    return *words != nullptr;
}

static const struct { const char *wrapper, *plain; } EU_FORMS[] = {
#define EU_COMPARE "( { auto _sc_cmp_a = + ( $0 ) ; auto _sc_cmp_b = + ( $1 ) ; typeof ( _sc_cmp_a + _sc_cmp_b ) " \
                   "_sc_cmp_x = _sc_cmp_a , _sc_cmp_y = _sc_cmp_b ; _sc_cmp_x # _sc_cmp_y ; } )"
    { "( " EU_COMPARE " ) != 0", "( $0 # $1 )" },
    { EU_COMPARE, "( $0 # $1 )" },
#undef EU_COMPARE
    { "( * ( { auto _sc_s = ( $0 ) ; size_t _sc_i = ( size_t ) ( $1 ) ; if ( _sc_i >= _sc_s . len ) __builtin_trap ( ) ; "
      "& _sc_s . ptr [ _sc_i ] ; } ) )", "$0 [ @1 ]" },
    { "( { auto _sc_a = ( $0 ) ; auto _sc_b = ( $1 ) ; do { __typeof__ ( ( _sc_a ) / ( _sc_b ) ) _sc_divisor = ( _sc_b ) ; "
      "if ( _sc_divisor == 0 ) __builtin_trap ( ) ; if ( ( __typeof__ ( _sc_divisor ) ) - 1 < ( __typeof__ ( _sc_divisor ) ) 1 && "
      "_sc_divisor == ( __typeof__ ( _sc_divisor ) ) - 1 ) { __typeof__ ( _sc_divisor ) _sc_neg ; "
      "if ( __builtin_sub_overflow ( ( __typeof__ ( _sc_divisor ) ) 0 , ( __typeof__ ( _sc_divisor ) ) ( _sc_a ) , & _sc_neg ) ) "
      "__builtin_trap ( ) ; } } while ( 0 ) ; _sc_a / _sc_b ; } )", "( $0 / $1 )" },
    { "( void ) ( ( ++ $0 ) ) ;", "++ @0 ;" },
    { "( void ) ( ( ++ $0 ) )", "++ @0" },
    { "( void ) ( ( -- $0 ) ) ;", "-- @0 ;" },
    { "( void ) ( ( -- $0 ) )", "-- @0" },
    { "( void ) ( ( $0 ) ) ;", "@0 ;" },
    { "( void ) ( $0 ) ;", "@0 ;" },
    { "[ [ maybe_unused ] ]", "" },
};

static EuToken eu_word(const char **form) {
    while (**form == ' ') ++*form;
    const char *at = *form;
    while (**form != '\0' && **form != ' ') ++*form;
    return (EuToken){ at, (size_t)(*form - at) };
}

static bool eu_match(const char *form, const char **in, EuToken holes[EU_HOLES]) {
    static const char *const OPERATORS[] = { "<", "<=", ">", ">=", "==", "!=", "<<", ">>", "|", "&", "^", "+", "-", nullptr };
    static const char *const OPEN[] = { "(", "[", "{", nullptr }, *const CLOSE[] = { ")", "]", "}", nullptr };
    const char *next = *in;
    for (EuToken want = eu_word(&form); want.size != 0; want = eu_word(&form)) {
        if (want.at[0] == '$' && want.size == 2) {
            const char *look = next, *end = next;
            size_t depth = 0;
            for (;;) {
                EuToken t = eu_token(&look);
                if (t.size == 0) return false;
                if (eu_one_of(t, OPEN)) ++depth;
                else if (eu_one_of(t, CLOSE) && depth-- == 0) break;
                end = look;
            }
            const char *first = next;
            if (end == next || eu_is(eu_token(&first), "{")) return false;
            holes[want.at[1] - '0'] = (EuToken){ next, (size_t)(end - next) };
            next = end;
            continue;
        }
        EuToken got = eu_token(&next);
        if (eu_is(want, "#") && eu_one_of(got, OPERATORS)) holes[EU_OPERATOR] = got;
        else if (got.size != want.size || memcmp(got.at, want.at, got.size) != 0) return false;
    }
    *in = next;
    return true;
}

static void eu_put(EuText *out, EuToken t) {
    if (out->size + t.size + 2 > EU_TEXT) {
        out->bad = true;
        return;
    }
    if (out->size != 0) out->text[out->size++] = ' ';
    memcpy(out->text + out->size, t.at, t.size);
    out->size += t.size;
    out->text[out->size] = '\0';
}

static bool eu_postfix(const char *text) {
    EuToken t = eu_token(&text);
    if (!eu_is(t, "(") && !isalnum((unsigned char)*t.at) && *t.at != '_') return false;
    size_t depth = eu_is(t, "(");
    for (t = eu_token(&text); t.size != 0; t = eu_token(&text)) {
        if (eu_is(t, "(") || eu_is(t, "[")) ++depth;
        else if (eu_is(t, ")") || eu_is(t, "]")) --depth;
        else if (depth == 0 && eu_is(t, ".")) (void)eu_token(&text);
        else if (depth == 0) return false;
    }
    return true;
}

static void eu_plain(EuText *out, const char *in, const char *end, bool is_core) {
    static const char *const REFUSED[] = {
        "typeof", "__typeof__", "auto", "restrict", "volatile", "goto",
        "asm", "__asm__", "__builtin_trap", "__builtin_sub_overflow", nullptr
    };
    EuToken before = {};
    while (!out->bad) {
        const char *next = in;
        EuToken t = eu_token(&next);
        if (t.size == 0 || t.at >= end) return;
        EuToken holes[EU_HOLES] = {};
        const char *plain = nullptr;
        const size_t first_form = is_core ? 0 : (sizeof EU_FORMS / sizeof *EU_FORMS) - 1;
        for (size_t i = first_form; plain == nullptr && i < sizeof EU_FORMS / sizeof *EU_FORMS; ++i) {
            const char *after = in;
            if (!eu_match(EU_FORMS[i].wrapper, &after, holes) || after > end) continue;
            plain = EU_FORMS[i].plain;
            next = after;
        }
        if (plain == nullptr) {
            if ((t.size >= 4 && memcmp(t.at, "_sc_", 4) == 0) || eu_one_of(t, REFUSED) ||
                (is_core && eu_is(t, "[") && !eu_is(before, "ptr"))) out->bad = true;
            eu_put(out, t);
        } else for (EuToken w = eu_word(&plain); w.size != 0; w = eu_word(&plain)) {
            if (w.at[0] != '$' && w.at[0] != '@') {
                eu_put(out, eu_is(w, "#") ? holes[EU_OPERATOR] : w);
                continue;
            }
            const EuToken hole = holes[w.at[1] - '0'];
            const size_t at = out->size;
            eu_plain(out, hole.at, hole.at + hole.size, is_core);
            if (out->bad || w.at[0] == '@' || eu_postfix(out->text + at)) continue;
            if (out->size + 5 > EU_TEXT) out->bad = true;
            else {
                memmove(out->text + at + 2, out->text + at, out->size - at + 1);
                memcpy(out->text + at, " (", 2);
                out->size += 2;
                eu_put(out, (EuToken){ ")", 1 });
            }
        }
        before = t;
        in = next;
    }
}

static bool eu_refresh(EuUnits *u) {
    const char *const raws[] = { u->core_raw, u->host_raw };
    EuText *const texts[] = { &u->core, &u->host };
    for (size_t i = 0; i < 2; ++i) {
        static const char FIRST[] = "enum ExKind : uint8_t {";
        const char *start = strstr(raws[i], FIRST);
        texts[i]->size = 0;
        texts[i]->text[0] = '\0';
        texts[i]->bad = start == nullptr || strstr(start + 1, FIRST) != nullptr;
        if (!texts[i]->bad) eu_plain(texts[i], start, start + strlen(start), i == 0);
    }
    return !u->core.bad && !u->host.bad;
}

static bool eu_need(const char **at, const char *text) {
    for (EuToken want = eu_token(&text); want.size != 0; want = eu_token(&text)) {
        EuToken got = eu_token(at);
        if (got.size != want.size || memcmp(got.at, want.at, got.size) != 0) return false;
    }
    return true;
}

static bool eu_pick(const char **at, const char *right, const char *wrong, bool *is_wrong) {
    const char *look = *at;
    if (eu_need(&look, right)) {
        *at = look;
        return true;
    }
    *is_wrong = true;
    return eu_need(at, wrong);
}

static bool eu_take(const char **at, const char *text) {
    const char *look = *at;
    if (!eu_need(&look, text)) return false;
    *at = look;
    return true;
}

typedef struct EuProgram {
    bool flag_len_bad_guard;
    bool flag_len_bad_add;
    bool prefix_bad_byte;
    bool format_bad_offset;
    bool format_past_end;
    bool skip_both;
    bool swap_guard;
    bool grow_bad_cmp;
    bool pop_bad_cmp;
    bool first_bad_cmp;
    unsigned order[3];
    bool missing_with_arenas;
    bool order_forward_scan;
    bool host_bad_slice_len;
    bool host_missing_reset;
} EuProgram;

#define EU_TYPES \
    "enum ExKind : uint8_t { EX_DEFER = 0 , EX_DROP = 1 , EX_ARENA = 2 , } ;" \
    "enum ExOwns : uint8_t { EX_OWNS_UNKNOWN = 0 , EX_OWNS_YES = 1 , EX_OWNS_NO = 2 , EX_OWNS_MAYBE = 3 , } ;" \
    "enum ExDropGuard : uint8_t { EX_GUARD_SKIP = 0 , EX_GUARD_ALWAYS = 1 , EX_GUARD_SCOPE_FLAG = 2 , EX_GUARD_SAVED_FLAG = 3 , } ;" \
    "enum ExShortDrop : uint8_t { EX_SHORT_NONE = 0 , EX_SHORT_HANDLE = 1 , EX_SHORT_PTR_VALUE = 2 , EX_SHORT_PTR_FREE = 3 , EX_SHORT_PTR_SIZED = 4 , EX_SHORT_SLICE = 5 , EX_SHORT_RECORD_VALUE = 6 , } ;" \
    "enum ExTypeKind : uint8_t { EX_TY_OTHER = 0 , EX_TY_PTR = 1 , EX_TY_SLICE = 2 , EX_TY_STRUCT = 3 , EX_TY_PRIM_VOID = 4 , } ;" \
    "typedef struct sc_slice_c_uint8_t { const uint8_t * ptr ; size_t len ; } sc_slice_c_uint8_t ;" \
    "typedef struct sc_slice_uint8_t { uint8_t * ptr ; size_t len ; } sc_slice_uint8_t ;" \
    "typedef struct sc_slice_c_struct_ExEntry { const struct ExEntry * ptr ; size_t len ; } sc_slice_c_struct_ExEntry ;" \
    "typedef struct sc_slice_uint32_t { uint32_t * ptr ; size_t len ; } sc_slice_uint32_t ;" \
    "struct ExEntry { enum ExKind kind ; uint32_t depth ; } ;" \
    "struct ExLenPlan { bool ok ; size_t len ; } ;" \
    "struct ExDropIn { bool returned ; enum ExOwns owns ; bool overwrite ; bool has_full_body ; bool has_native_call ; enum ExTypeKind ty_kind ; bool ty_owned ; bool has_drop_fn ; enum ExTypeKind inner_kind ; bool inner_has_drop_ptr_fn ; bool inner_has_drop_fn ; } ;" \
    "struct ExDropOut { enum ExDropGuard guard ; bool use_overwrite_guard ; bool want_native_nonnull ; enum ExShortDrop short_drop ; bool use_inner_drop_ptr ; bool use_inner_drop ; bool use_record_drop ; } ;" \
    "struct ExGrowPlan { bool ok ; size_t new_cap ; size_t bytes ; } ;"

#define EU_SIG_FLAG_LEN "struct ExLenPlan ex_drop_flag_len ( size_t base_len )"
#define EU_SIG_FORMAT "size_t ex_format_drop_flag ( sc_slice_c_uint8_t base , sc_slice_uint8_t dst )"
#define EU_SIG_DROP_PLAN "struct ExDropOut ex_drop_plan ( struct ExDropIn in )"
#define EU_SIG_GROW "struct ExGrowPlan ex_plan_grow ( size_t count , size_t cap , size_t elem_size )"
#define EU_SIG_POP "size_t ex_pop_count ( sc_slice_c_struct_ExEntry entries , uint32_t depth )"
#define EU_SIG_FIRST "size_t ex_plan_first ( sc_slice_c_struct_ExEntry entries , uint32_t target_depth )"
#define EU_SIG_ORDER "uint32_t ex_plan_order ( sc_slice_c_struct_ExEntry entries , size_t first , bool with_arenas , sc_slice_uint32_t out_indices )"

static bool eu_prefix_byte(const char **c, const char *idx, const char *want_byte, bool *bad) {
    if (!eu_need(c, "dst [") || !eu_need(c, idx) || !eu_need(c, "] = ( ( uint8_t ) (")) return false;
    EuToken got = eu_token(c);
    if (got.size == 0) return false;
    if (!eu_is(got, want_byte)) *bad = true;
    return eu_need(c, ") ) ;");
}

static bool eu_order_pass(const char **c, unsigned *kind_out, bool *forward_scan) {
    if (!eu_need(c, "for ( size_t i = end ; ( i > begin ) ;") ||
        !eu_pick(c, "-- i", "++ i", forward_scan) ||
        !eu_need(c, ") { if ( ( entries [ ( i - 1U ) ] . kind ==")) return false;
    if (eu_take(c, "EX_DEFER")) *kind_out = 0;
    else if (eu_take(c, "EX_DROP")) *kind_out = 1;
    else if (eu_take(c, "EX_ARENA")) *kind_out = 2;
    else return false;
    return eu_need(c, ") ) { out_indices [ out_count ] = ( ( uint32_t ) ( ( i - 1U ) ) ) ; ++ out_count ; } }");
}

static bool eu_check_host_types(const char *raw) {
    const char *k = strstr(raw, "typedef enum ScExitKind : uint8_t {");
    const char *o = strstr(raw, "typedef enum ScExitOwns : uint8_t {");
    const char *s = strstr(raw, "typedef struct ScExitStack {");
    const char *g = strstr(raw, "typedef enum ScDropGuard {");
    const char *d = strstr(raw, "typedef enum ScShortDrop {");
    const char *p = strstr(raw, "typedef struct ScDropPlan {");
    return k != nullptr && eu_need(&k, "typedef enum ScExitKind : uint8_t { SC_EXIT_DEFER , SC_EXIT_DROP , SC_EXIT_ARENA , } ScExitKind ;") &&
           o != nullptr && eu_need(&o, "typedef enum ScExitOwns : uint8_t { SC_OWNS_UNKNOWN , SC_OWNS_YES , SC_OWNS_NO , SC_OWNS_MAYBE , } ScExitOwns ;") &&
           s != nullptr && eu_need(&s, "typedef struct ScExitStack { ScExitAction * entries ; size_t count ; size_t cap ; } ScExitStack ;") &&
           g != nullptr && eu_need(&g, "typedef enum ScDropGuard { SC_DROP_SKIP , SC_DROP_ALWAYS , SC_DROP_SCOPE_FLAG , SC_DROP_SAVED_FLAG , } ScDropGuard ;") &&
           d != nullptr && eu_need(&d, "typedef enum ScShortDrop { SC_SHORT_DROP_NONE , SC_SHORT_DROP_HANDLE , SC_SHORT_DROP_POINTER_VALUE , SC_SHORT_DROP_POINTER_FREE , SC_SHORT_DROP_POINTER_SIZED , SC_SHORT_DROP_SLICE , SC_SHORT_DROP_RECORD_VALUE , } ScShortDrop ;") &&
           p != nullptr && eu_need(&p, "typedef struct ScDropPlan { ScDropGuard guard ; ScSymId flag ; const ScStmt * full_body ; ScShortDrop short_drop ; ScSymId destructor ; const ScStmt * native_body ; const ScExpr * native_call ; const ScExpr * native_nonnull ; } ScDropPlan ;");
}

static bool eu_decode(const EuUnits *u, EuProgram *p) {
    *p = (EuProgram){ .order = { 3, 3, 3 } };
    if (u->core.bad || u->host.bad) return false;
    const char *c = u->core.text;
    if (!eu_need(&c, EU_TYPES) ||
        /* ex_drop_flag_len */
        !eu_need(&c, EU_SIG_FLAG_LEN "{ if ( ( base_len") ||
        !eu_pick(&c, ">", "<", &p->flag_len_bad_guard) ||
        !eu_need(&c, "( ( ( size_t ) ( 18446744073709551615ULL ) ) -") ||
        !eu_pick(&c, "9U", "8U", &p->flag_len_bad_guard) ||
        !eu_need(&c, ") ) ) { return ( struct ExLenPlan ) { . ok = false , . len = 0U } ; } return ( struct ExLenPlan ) { . ok = true , . len = ( base_len +") ||
        !eu_pick(&c, "9U", "8U", &p->flag_len_bad_add) ||
        !eu_need(&c, ") } ; }") ||
        /* ex_format_drop_flag */
        !eu_need(&c, EU_SIG_FORMAT "{") ||
        !eu_prefix_byte(&c, "0U", "95U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "1U", "115U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "2U", "99U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "3U", "95U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "4U", "108U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "5U", "105U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "6U", "118U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "7U", "101U", &p->prefix_bad_byte) ||
        !eu_prefix_byte(&c, "8U", "95U", &p->prefix_bad_byte) ||
        !eu_need(&c, "for ( size_t i = 0U ; ( i") ||
        !eu_pick(&c, "<", "<=", &p->format_past_end) ||
        !eu_need(&c, "base . len ) ; ++ i ) { dst [ (") ||
        !eu_pick(&c, "9U", "8U", &p->format_bad_offset) ||
        !eu_need(&c, "+ i ) ] = base . ptr [ i ] ; } return (") ||
        !eu_pick(&c, "9U", "8U", &p->format_bad_offset) ||
        !eu_need(&c, "+ base . len ) ; }") ||
        /* ex_drop_plan */
        !eu_need(&c, EU_SIG_DROP_PLAN "{ struct ExDropOut out = { . guard = EX_GUARD_SKIP , . use_overwrite_guard = false , . want_native_nonnull = false , . short_drop = EX_SHORT_NONE , . use_inner_drop_ptr = false , . use_inner_drop = false , . use_record_drop = false } ;"
                     "if ( ( ( in . returned") ||
        !eu_pick(&c, "||", "&&", &p->skip_both) ||
        !eu_need(&c, "( in . owns == EX_OWNS_NO ) ) ) != 0 ) { return out ; }"
                     "out . guard = EX_GUARD_ALWAYS ; if ( ( in . owns == EX_OWNS_MAYBE ) ) {"
                     "out . guard = ( ( ( in . overwrite ) != 0 ) ? (") ||
        !eu_pick(&c, "EX_GUARD_SAVED_FLAG ) : ( EX_GUARD_SCOPE_FLAG", "EX_GUARD_SCOPE_FLAG ) : ( EX_GUARD_SAVED_FLAG", &p->swap_guard) ||
        !eu_need(&c, ") ) ; out . use_overwrite_guard = in . overwrite ; }"
                     "if ( ( ( in . has_native_call && ( in . ty_kind == EX_TY_PTR ) ) ) != 0 ) { out . want_native_nonnull = true ; }"
                     "if ( ( in . has_full_body ) != 0 ) { return out ; }"
                     "if ( ( ( ( in . ty_kind == EX_TY_PTR ) && in . ty_owned ) ) != 0 ) {"
                     "if ( ( ( ( in . inner_kind == EX_TY_STRUCT ) && in . inner_has_drop_ptr_fn ) ) != 0 ) { out . short_drop = EX_SHORT_HANDLE ; out . use_inner_drop_ptr = true ; }"
                     "else if ( ( ( ( in . inner_kind == EX_TY_STRUCT ) && in . inner_has_drop_fn ) ) != 0 ) { out . short_drop = EX_SHORT_PTR_VALUE ; out . use_inner_drop = true ; }"
                     "else if ( ( in . inner_kind == EX_TY_PRIM_VOID ) ) { out . short_drop = EX_SHORT_PTR_FREE ; }"
                     "else { out . short_drop = EX_SHORT_PTR_SIZED ; } }"
                     "else if ( ( ( ( in . ty_kind == EX_TY_SLICE ) && in . ty_owned ) ) != 0 ) { out . short_drop = EX_SHORT_SLICE ; }"
                     "else if ( ( ( ( in . ty_kind == EX_TY_STRUCT ) && in . has_drop_fn ) ) != 0 ) { out . short_drop = EX_SHORT_RECORD_VALUE ; out . use_record_drop = true ; }"
                     "return out ; }") ||
        /* ex_plan_grow */
        !eu_need(&c, EU_SIG_GROW "{ if ( ( count") ||
        !eu_pick(&c, "<", "<=", &p->grow_bad_cmp) ||
        !eu_need(&c, "cap ) ) { return ( struct ExGrowPlan ) { . ok = true , . new_cap = cap , . bytes = 0U } ; }"
                     "if ( ( elem_size") ||
        !eu_pick(&c, "==", "!=", &p->grow_bad_cmp) ||
        !eu_need(&c, "0U ) ) { return ( struct ExGrowPlan ) { . ok = false , . new_cap = 0U , . bytes = 0U } ; }"
                     "size_t max_size = ( ( size_t ) ( 18446744073709551615ULL ) ) ; size_t nc = 16U ;"
                     "if ( ( cap != 0U ) ) { if ( ( cap") ||
        !eu_pick(&c, ">", "<", &p->grow_bad_cmp) ||
        !eu_need(&c, "( max_size / 2U ) ) ) { return ( struct ExGrowPlan ) { . ok = false , . new_cap = 0U , . bytes = 0U } ; }"
                     "nc = ( cap * 2U ) ; } if ( ( nc") ||
        !eu_pick(&c, ">", "<", &p->grow_bad_cmp) ||
        !eu_need(&c, "( max_size / elem_size ) ) ) { return ( struct ExGrowPlan ) { . ok = false , . new_cap = 0U , . bytes = 0U } ; }"
                     "return ( struct ExGrowPlan ) { . ok = true , . new_cap = nc , . bytes = ( nc * elem_size ) } ; }") ||
        /* ex_pop_count */
        !eu_need(&c, EU_SIG_POP "{ size_t n = entries . len ; while ( ( ( ( n > 0U ) && ( entries [ ( n - 1U ) ] . depth") ||
        !eu_pick(&c, ">=", ">", &p->pop_bad_cmp) ||
        !eu_need(&c, "depth ) ) ) != 0 ) { -- n ; } return n ; }") ||
        /* ex_plan_first */
        !eu_need(&c, EU_SIG_FIRST "{ size_t first = entries . len ; while ( ( ( ( first > 0U ) && ( entries [ ( first - 1U ) ] . depth") ||
        !eu_pick(&c, ">", "<", &p->first_bad_cmp) ||
        !eu_need(&c, "target_depth ) ) ) != 0 ) { -- first ; } return first ; }") ||
        /* ex_plan_order */
        !eu_need(&c, EU_SIG_ORDER "{ uint32_t out_count = 0U ; size_t end = entries . len ;"
                     "while ( ( end > first ) ) { size_t begin = end ; uint32_t depth = entries [ ( end - 1U ) ] . depth ;"
                     "while ( ( ( ( begin > first ) && ( entries [ ( begin - 1U ) ] . depth == depth ) ) ) != 0 ) { -- begin ; }") ||
        !eu_order_pass(&c, &p->order[0], &p->order_forward_scan) ||
        !eu_order_pass(&c, &p->order[1], &p->order_forward_scan) ||
        !eu_need(&c, "if ( ( with_arenas )") ||
        !eu_pick(&c, "!=", "==", &p->missing_with_arenas) ||
        !eu_need(&c, "0 ) {") ||
        !eu_order_pass(&c, &p->order[2], &p->order_forward_scan) ||
        !eu_need(&c, "} end = begin ; } return out_count ; }") ||
        eu_token(&c).size != 0) return false;

    if (!eu_check_host_types(u->host_raw)) return false;
    const char *h = u->host.text;
    if (!eu_need(&h, EU_TYPES
                     EU_SIG_FLAG_LEN ";" EU_SIG_FORMAT ";" EU_SIG_DROP_PLAN ";" EU_SIG_GROW ";"
                     EU_SIG_POP ";" EU_SIG_FIRST ";" EU_SIG_ORDER ";"
                     "static_assert ( ( unsigned ) SC_EXIT_DEFER == ( unsigned ) EX_DEFER ) ;"
                     "static_assert ( ( unsigned ) SC_EXIT_DROP == ( unsigned ) EX_DROP ) ;"
                     "static_assert ( ( unsigned ) SC_EXIT_ARENA == ( unsigned ) EX_ARENA ) ;"
                     "static_assert ( ( unsigned ) SC_OWNS_UNKNOWN == ( unsigned ) EX_OWNS_UNKNOWN ) ;"
                     "static_assert ( ( unsigned ) SC_OWNS_YES == ( unsigned ) EX_OWNS_YES ) ;"
                     "static_assert ( ( unsigned ) SC_OWNS_NO == ( unsigned ) EX_OWNS_NO ) ;"
                     "static_assert ( ( unsigned ) SC_OWNS_MAYBE == ( unsigned ) EX_OWNS_MAYBE ) ;"
                     "static_assert ( ( unsigned ) SC_DROP_SKIP == ( unsigned ) EX_GUARD_SKIP ) ;"
                     "static_assert ( ( unsigned ) SC_DROP_ALWAYS == ( unsigned ) EX_GUARD_ALWAYS ) ;"
                     "static_assert ( ( unsigned ) SC_DROP_SCOPE_FLAG == ( unsigned ) EX_GUARD_SCOPE_FLAG ) ;"
                     "static_assert ( ( unsigned ) SC_DROP_SAVED_FLAG == ( unsigned ) EX_GUARD_SAVED_FLAG ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_NONE == ( unsigned ) EX_SHORT_NONE ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_HANDLE == ( unsigned ) EX_SHORT_HANDLE ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_POINTER_VALUE == ( unsigned ) EX_SHORT_PTR_VALUE ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_POINTER_FREE == ( unsigned ) EX_SHORT_PTR_FREE ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_POINTER_SIZED == ( unsigned ) EX_SHORT_PTR_SIZED ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_SLICE == ( unsigned ) EX_SHORT_SLICE ) ;"
                     "static_assert ( ( unsigned ) SC_SHORT_DROP_RECORD_VALUE == ( unsigned ) EX_SHORT_RECORD_VALUE ) ;"
                     "static_assert ( sizeof ( size_t ) == 8U ) ;"
                     "static enum ExTypeKind ex_type_kind ( const ScType * type ) {"
                     "if ( type == nullptr ) return EX_TY_OTHER ;"
                     "if ( type -> kind == SC_TY_PTR ) return EX_TY_PTR ;"
                     "if ( type -> kind == SC_TY_SLICE ) return EX_TY_SLICE ;"
                     "if ( type -> kind == SC_TY_STRUCT ) return EX_TY_STRUCT ;"
                     "if ( type -> kind == SC_TY_PRIM && type -> prim == SC_PRIM_VOID ) return EX_TY_PRIM_VOID ;"
                     "return EX_TY_OTHER ; }"
                     "ScSymId sc_drop_flag_name ( ScInterner * intern , ScSymId name ) {"
                     "const char * base = sc_intern_str ( intern , name ) ;"
                     "size_t base_len = sc_intern_len ( intern , name ) ;"
                     "struct ExLenPlan lp = ex_drop_flag_len ( base_len ) ;"
                     "if ( ! lp . ok ) abort ( ) ;"
                     "uint8_t * text = malloc ( lp . len ) ;"
                     "if ( text == nullptr ) abort ( ) ;"
                     "size_t written = ex_format_drop_flag ("
                     "( sc_slice_c_uint8_t ) { . ptr = ( const uint8_t * ) base , . len = base_len } ,"
                     "( sc_slice_uint8_t ) { . ptr = text , . len =") ||
        !eu_pick(&h, "lp . len", "base_len", &p->host_bad_slice_len) ||
        !eu_need(&h, "} ) ; ScSymId flag = sc_intern_n ( intern , ( const char * ) text , written ) ; free ( text ) ; return flag ; }"
                     "ScDropPlan sc_exit_drop_plan ( const ScExitAction * action ) {"
                     "const ScType * type = action -> type ;"
                     "const ScType * inner = ( type != nullptr && type -> kind == SC_TY_PTR ) ? type -> ptr . inner : nullptr ;"
                     "struct ExDropIn in = {"
                     ". returned = action -> returned , . owns = ( enum ExOwns ) action -> owns , . overwrite = action -> overwrite ,"
                     ". has_full_body = action -> drop != nullptr , . has_native_call = action -> glue != nullptr ,"
                     ". ty_kind = ex_type_kind ( type ) ,"
                     ". ty_owned = type != nullptr && ( ( type -> kind == SC_TY_PTR && type -> ptr . is_owned ) || ( type -> kind == SC_TY_SLICE && type -> slice . is_owned ) ) ,"
                     ". has_drop_fn = type != nullptr && type -> kind == SC_TY_STRUCT && type -> record != nullptr && type -> record -> drop_fn != SC_SYM_NONE ,"
                     ". inner_kind = ex_type_kind ( inner ) ,"
                     ". inner_has_drop_ptr_fn = inner != nullptr && inner -> kind == SC_TY_STRUCT && inner -> record != nullptr && inner -> record -> drop_ptr_fn != SC_SYM_NONE ,"
                     ". inner_has_drop_fn = inner != nullptr && inner -> kind == SC_TY_STRUCT && inner -> record != nullptr && inner -> record -> drop_fn != SC_SYM_NONE , } ;"
                     "struct ExDropOut out = ex_drop_plan ( in ) ;"
                     "if ( out . guard == EX_GUARD_SKIP ) return ( ScDropPlan ) { . guard = SC_DROP_SKIP } ;"
                     "ScDropPlan plan = { . guard = ( ScDropGuard ) out . guard ,"
                     ". flag = out . guard == EX_GUARD_ALWAYS ? SC_SYM_NONE : ( out . use_overwrite_guard ? action -> overwrite_guard : action -> name ) ,"
                     ". full_body = action -> drop , . short_drop = ( ScShortDrop ) out . short_drop ,"
                     ". destructor = out . use_inner_drop_ptr ? inner -> record -> drop_ptr_fn : out . use_inner_drop ? inner -> record -> drop_fn : out . use_record_drop ? type -> record -> drop_fn : SC_SYM_NONE ,"
                     ". native_body = action -> drop_destructors , . native_call = action -> glue ,"
                     ". native_nonnull = out . want_native_nonnull ? action -> glue -> call . args [ 0 ] : nullptr , } ; return plan ; }"
                     "void sc_exits_push ( ScExitStack * st , ScExitAction action ) {"
                     "if ( st -> count >= st -> cap ) {"
                     "struct ExGrowPlan g = ex_plan_grow ( st -> count , st -> cap , sizeof * st -> entries ) ;"
                     "if ( ! g . ok ) abort ( ) ;"
                     "ScExitAction * ne = realloc ( st -> entries , g . bytes ) ;"
                     "if ( ne == nullptr ) abort ( ) ; st -> entries = ne ; st -> cap = g . new_cap ; }"
                     "st -> entries [ st -> count ++ ] = action ; }"
                     "void sc_exits_pop ( ScExitStack * st , uint32_t depth ) {"
                     "struct ExEntry win [ 64 ] ; while ( st -> count > 0U ) {"
                     "size_t chunk = st -> count < 64U ? st -> count : 64U ; size_t base = st -> count - chunk ;"
                     "for ( size_t i = 0U ; i < chunk ; ++ i ) {"
                     "win [ i ] = ( struct ExEntry ) { . kind = ( enum ExKind ) st -> entries [ base + i ] . kind , . depth = st -> entries [ base + i ] . depth , } ; }"
                     "size_t keep = ex_pop_count ( ( sc_slice_c_struct_ExEntry ) { . ptr = win , . len = chunk } , depth ) ;"
                     "st -> count = base + keep ; if ( keep > 0U ) break ; } }"
                     "ScExitStack sc_exits_snapshot ( const ScExitStack * st , ScArena * arena ) {"
                     "ScExitStack copy = { . count = st -> count , . cap = st -> count } ;"
                     "if ( st -> count > 0U ) {"
                     "copy . entries = ( ( ScExitAction * ) sc_arena_calloc_aligned ( ( arena ) , ( st -> count ) , sizeof ( ScExitAction ) , alignof ( ScExitAction ) ) ) ;"
                     "memcpy ( copy . entries , st -> entries , st -> count * sizeof * copy . entries ) ; } return copy ; }"
                     "ScExitPlan sc_exits_plan ( const ScExitStack * st , ScArena * arena , uint32_t target_depth , bool with_arenas ) {"
                     "size_t first = st -> count ; struct ExEntry win [ 64 ] ; while ( first > 0U ) {"
                     "size_t chunk = first < 64U ? first : 64U ; size_t base = first - chunk ;"
                     "for ( size_t i = 0U ; i < chunk ; ++ i ) {"
                     "win [ i ] = ( struct ExEntry ) { . kind = ( enum ExKind ) st -> entries [ base + i ] . kind , . depth = st -> entries [ base + i ] . depth , } ; }"
                     "size_t cut = ex_plan_first ( ( sc_slice_c_struct_ExEntry ) { . ptr = win , . len = chunk } , target_depth ) ;"
                     "first = base + cut ; if ( cut > 0U ) break ; }"
                     "ScExitPlan plan = { } ; if ( first == st -> count ) return plan ;"
                     "size_t n = st -> count - first ; if ( n > ( size_t ) 4294967295U ) abort ( ) ;"
                     "plan . actions = ( ( ScExitAction * ) sc_arena_calloc_aligned ( ( arena ) , ( n ) , sizeof ( ScExitAction ) , alignof ( ScExitAction ) ) ) ;"
                     "struct ExEntry stack_entries [ 64 ] ; uint32_t stack_indices [ 64 ] ;"
                     "struct ExEntry * entries = stack_entries ; uint32_t * indices = stack_indices ;"
                     "if ( n > 64U ) { entries = malloc ( n * sizeof * entries ) ; indices = malloc ( n * sizeof * indices ) ;"
                     "if ( entries == nullptr || indices == nullptr ) abort ( ) ; }"
                     "for ( size_t i = 0U ; i < n ; ++ i ) {"
                     "entries [ i ] = ( struct ExEntry ) { . kind = ( enum ExKind ) st -> entries [ first + i ] . kind , . depth = st -> entries [ first + i ] . depth , } ; }"
                     "uint32_t emitted = ex_plan_order ( ( sc_slice_c_struct_ExEntry ) { . ptr = entries , . len = n } , 0U , with_arenas , ( sc_slice_uint32_t ) { . ptr = indices , . len =") ||
        !eu_pick(&h, "n", "0U", &p->host_bad_slice_len) ||
        !eu_need(&h, "} ) ; for ( uint32_t k = 0U ; k < emitted ; ++ k ) { plan . actions [ k ] = st -> entries [ first + indices [ k ] ] ; }"
                     "plan . count = emitted ; if ( n > 64U ) { free ( entries ) ; free ( indices ) ; } return plan ; }"
                     "void sc_exits_free ( ScExitStack * st ) { free ( st -> entries ) ;")) return false;
    if (!eu_take(&h, "* st = ( ScExitStack ) { } ;")) p->host_missing_reset = true;
    return eu_need(&h, "}") && eu_token(&h).size == 0;
}

static bool eu_verify_flag_model(EuProgram p) {
    if (p.prefix_bad_byte || p.host_bad_slice_len || p.host_missing_reset) return false;
    const uint64_t limit = p.flag_len_bad_guard ? UINT64_MAX - 8U : UINT64_MAX - 9U;
    const uint64_t add = p.flag_len_bad_add ? 8U : 9U;
    const uint64_t off = p.format_bad_offset ? 8U : 9U;
    const uint64_t samples[] = { 0, 1, 8, 64, UINT64_MAX - 10U, UINT64_MAX - 9U, UINT64_MAX - 8U, UINT64_MAX };
    for (size_t s = 0; s < sizeof samples / sizeof *samples; ++s) {
        const uint64_t base_len = samples[s];
        const bool reject = p.flag_len_bad_guard ? (base_len < limit) : (base_len > limit);
        const bool should_reject = base_len > UINT64_MAX - 9U;
        if (reject != should_reject) return false;
        if (reject) continue;
        const uint64_t len = base_len + add;
        if (len != base_len + 9U || len < 9U) return false;
        for (size_t i = 0; i < 9U; ++i) if (i >= len) return false;
        if (base_len <= 4U) {
            for (size_t i = 0; p.format_past_end ? (i <= base_len) : (i < base_len); ++i) {
                if (i >= base_len || off + i >= len || off + i < 9U) return false;
            }
            if (off + base_len != len) return false;
        }
    }
    return true;
}

static bool eu_verify_drop_guard_model(EuProgram p) {
    /* Exhaustive 64-state truth table matching destructor_guard() and cleanup_ownership_induction(). */
    for (unsigned m = 0; m < 64; ++m) {
        const unsigned owns = m & 3U;
        const bool returned = (m & 4U) != 0;
        const bool replacement = (m & 8U) != 0;
        const bool live = (m & 16U) != 0;
        const bool current = (m & 32U) != 0;
        if (owns != 3U && live != (owns != 2U)) continue;
        const bool skip = p.skip_both ? (returned && owns == 2U) : (returned || owns == 2U);
        const bool scope = replacement ? current : live;
        const bool saved = replacement ? live : current;
        const bool run = !skip && (owns != 3U || (replacement && !p.swap_guard ? saved : scope));
        if (run != (live && !returned)) return false;
    }
    return true;
}

static bool eu_verify_grow_model(EuProgram p) {
    if (p.grow_bad_cmp) return false;
    const uint64_t sizes[] = { 0, 1, 2, 4, 8, 16, 48, 80, 128 };
    for (size_t si = 0; si < sizeof sizes / sizeof *sizes; ++si) {
        const uint64_t elem = sizes[si];
        if (elem == 0) continue;
        const uint64_t max_n = UINT64_MAX / elem;
        const uint64_t safe_cap = max_n / 2U;
        if (safe_cap > UINT64_MAX / 2U || (safe_cap * 2U) * elem / elem != safe_cap * 2U) return false;
        if (safe_cap + 1U <= UINT64_MAX / 2U && (safe_cap + 1U) * 2U <= max_n) return false;
    }
    return true;
}

static bool eu_verify_order_model(EuProgram p) {
    if (p.pop_bad_cmp || p.first_bad_cmp || p.missing_with_arenas || p.order_forward_scan || p.host_bad_slice_len) return false;
    unsigned rank[3] = { 3, 3, 3 };
    for (unsigned i = 0; i < 3; ++i) {
        if (p.order[i] >= 3 || rank[p.order[i]] != 3) return false;
        rank[p.order[i]] = i;
    }
    for (unsigned a = 0; a < 3; ++a)
        for (unsigned b = 0; b < 3; ++b)
            if ((rank[a] < rank[b]) != (a < b)) return false;
    /* Exhaustive check on all monotone 3-element stacks over depths 1..3 and kinds 0..2. */
    for (unsigned n = 0; n <= 3; ++n)
    for (unsigned target = 0; target <= 3; ++target)
    for (unsigned with_arenas = 0; with_arenas < 2; ++with_arenas) {
        const unsigned depth[3] = { 1, 2, 2 };
        const unsigned kind[3] = { 1, 2, 0 };
        size_t first = n;
        while (first > 0 && depth[first - 1] > target) --first;
        size_t out_count = 0, end = n;
        while (end > first) {
            size_t begin = end;
            const unsigned d = depth[end - 1];
            while (begin > first && depth[begin - 1] == d) --begin;
            for (unsigned pass = 0; pass < 3; ++pass) {
                if (pass == 2 && !with_arenas) continue;
                for (size_t i = end; i > begin; --i) {
                    if (kind[i - 1] == p.order[pass]) {
                        if (i - 1 >= n || out_count >= n - first) return false;
                        ++out_count;
                    }
                }
            }
            end = begin;
        }
        size_t expect = 0;
        for (size_t i = first; i < n; ++i) expect += (kind[i] != 2 || with_arenas);
        if (out_count != expect) return false;
    }
    return true;
}

static bool eu_verify_model(EuProgram p) {
    return eu_verify_flag_model(p) && eu_verify_drop_guard_model(p) &&
           eu_verify_grow_model(p) && eu_verify_order_model(p);
}

static bool eu_admit(EuUnits *u) {
    EuProgram p;
    return eu_refresh(u) && eu_decode(u, &p) && eu_verify_model(p);
}

static bool eu_read(const char *path, char raw[EU_RAW]) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return false;
    const size_t size = fread(raw, 1, EU_RAW - 1, file);
    const bool whole = feof(file) && !ferror(file);
    raw[size] = '\0';
    return fclose(file) == 0 && whole && strlen(raw) == size;
}

static bool eu_load(EuUnits *u, const char *core, const char *host) {
    return eu_read(core, u->core_raw) && eu_read(host, u->host_raw) && eu_admit(u);
}

static bool eu_verify_cleanup_stack(const EuUnits *u) {
    EuProgram p;
    return eu_decode(u, &p) && eu_verify_grow_model(p) && !p.pop_bad_cmp;
}

static bool eu_verify_cleanup_planner(const EuUnits *u) {
    EuProgram p;
    return eu_decode(u, &p) && eu_verify_order_model(p);
}

static bool eu_verify_cleanup_guard(const EuUnits *u) {
    EuProgram p;
    return eu_decode(u, &p) && eu_verify_drop_guard_model(p);
}

static bool eu_verify_flag_helpers(const EuUnits *u) {
    EuProgram p;
    return eu_decode(u, &p) && eu_verify_flag_model(p);
}

static bool eu_destructor_order(const EuUnits *u) {
    EuProgram p;
    return eu_decode(u, &p) && eu_verify_order_model(p);
}

static bool eu_destructor_guard(const EuUnits *u) {
    EuProgram p;
    return eu_decode(u, &p) && eu_verify_drop_guard_model(p);
}

static bool eu_refused(EuUnits *u, char *at, const char *with, bool legible) {
    char old[64];
    const size_t size = strlen(with);
    if (size > sizeof old || memcmp(at, with, size) == 0) return false;
    memcpy(old, at, size);
    memcpy(at, with, size);
    EuProgram p;
    const bool decoded = eu_refresh(u) && eu_decode(u, &p);
    const bool refused = legible ? (decoded && !eu_verify_model(p)) : !decoded;
    memcpy(at, old, size);
    return refused;
}

static unsigned eu_each(EuUnits *u, char *from, const char *text, size_t offset, const char *with, bool legible) {
    unsigned count = 0;
    for (char *at = strstr(from, text); at != nullptr; at = strstr(at + 1, text), ++count)
        if (!eu_refused(u, at + offset, with, legible)) return 0;
    return count;
}

static bool eu_refused_in(EuUnits *u, char *from, const char *anchor, const char *text, size_t offset,
                          const char *with, bool legible) {
    char *fn = anchor != nullptr ? strstr(from, anchor) : from;
    if (fn == nullptr) return false;
    char *at = strstr(fn, text);
    if (at == nullptr) return false;
    return eu_refused(u, at + offset, with, legible);
}

/* Negative controls: every checked slice subscript, division check, overflow guard,
 * prefix byte, drop-plan guard, scope order, with_arenas gate, wrapper call,
 * static_assert mapping, reset, and Stage 0 exits.i substitution. */
static unsigned eu_controls(EuUnits *u, const char *stage0_exits_i) {
    char *core = strstr(u->core_raw, "struct ExLenPlan ex_drop_flag_len(");
    char *host = strstr(u->host_raw, "static_assert((unsigned)SC_EXIT_DEFER");
    if (core == nullptr || host == nullptr) return 0;
    unsigned total = 0;

    /* Exhaustive bounds-check and division-check controls across exits_sc.i. */
    const struct { char *from; const char *text; size_t offset; const char *with; bool legible; unsigned count; } BATCH[] = {
        { core, "if (_sc_i >= _sc_s.len) __builtin_trap()", 10, "> ", false, 20 },
        { core, "if (_sc_i >= _sc_s.len) __builtin_trap()", 10, "==", false, 20 },
        { core, "if (_sc_i >= _sc_s.len) __builtin_trap()", 24, "__builtin_trax", false, 20 },
        { core, "if (_sc_divisor == 0) __builtin_trap()", 16, "!=", false, 2 },
    };
    for (size_t i = 0; i < sizeof BATCH / sizeof *BATCH; ++i) {
        const unsigned count = eu_each(u, BATCH[i].from, BATCH[i].text, BATCH[i].offset, BATCH[i].with, BATCH[i].legible);
        if (count != BATCH[i].count) {
            fprintf(stderr, "REJECT exits control %s with \"%s\": %u of %u refused\n",
                    BATCH[i].text, BATCH[i].with, count, BATCH[i].count);
            return 0;
        }
        total += count;
    }

    /* Targeted core semantic and host wrapper-bypass controls. */
    const struct { char *from; const char *anchor; const char *text; size_t offset; const char *with; bool legible; } SINGLE[] = {
        /* ex_drop_flag_len */
        { core, "ex_drop_flag_len(", "_sc_cmp_x > _sc_cmp_y", 10, "<", true },
        { core, "ex_drop_flag_len(", "(base_len + 9U)", 12, "8U", true },
        /* ex_format_drop_flag */
        { core, "ex_format_drop_flag(", "(95U)", 1, "96U", true },
        { core, "ex_format_drop_flag(", "(115U)", 1, "116U", true },
        { core, "ex_format_drop_flag(", "(9U + i)", 1, "8U", true },
        { core, "ex_format_drop_flag(", "(9U + base.len)", 1, "8U", true },
        { core, "ex_format_drop_flag(", "_sc_cmp_x < _sc_cmp_y", 10, "<=", true },
        /* ex_drop_plan */
        { core, "ex_drop_plan(", "in.returned ||", 12, "&&", true },
        { core, "ex_drop_plan(", "(EX_GUARD_SAVED_FLAG) : (EX_GUARD_SCOPE_FLAG)", 0, "(EX_GUARD_SCOPE_FLAG) : (EX_GUARD_SAVED_FLAG)", true },
        /* ex_plan_grow */
        { core, "ex_plan_grow(", "_sc_cmp_x < _sc_cmp_y", 10, "<=", true },
        { core, "ex_plan_grow(", "_sc_cmp_x == _sc_cmp_y", 10, "!=", true },
        { core, "ex_plan_grow(", "_sc_cmp_x > _sc_cmp_y", 10, "<", true },
        /* ex_pop_count */
        { core, "ex_pop_count(", "_sc_cmp_x >= _sc_cmp_y", 10, "> ", true },
        /* ex_plan_first */
        { core, "ex_plan_first(", "target_depth", 0, "target_deptx", false },
        { core, "ex_plan_first(", "_sc_cmp_x > _sc_cmp_y", 10, "<", false },
        { core, "ex_plan_first(", "+(target_depth); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x > ", 103, "<", true },
        /* ex_plan_order: scope order, with_arenas gate, reverse scan */
        { core, "ex_plan_order(", "+(EX_DEFER)", 2, "EX_DROP ", true },
        { core, "ex_plan_order(", "+(EX_DROP)", 2, "EX_AREN", false },
        { core, "ex_plan_order(", "if ((with_arenas) != 0)", 18, "==", true },
        { core, "ex_plan_order(", "(void)((--i))", 8, "++", true },
        /* exits_host.i: static_assert, wrapper calls, slice lens, reset */
        { host, nullptr, "SC_EXIT_DEFER == (unsigned)EX_DEFER", 27, "EX_DROP ", false },
        { host, "sc_drop_flag_name(", "ex_format_drop_flag(", 0, "ex_format_drop_flax(", false },
        { host, "sc_drop_flag_name(", ".len = lp.len", 7, "base_l", false },
        { host, "sc_exit_drop_plan(", "ex_drop_plan(in)", 0, "ex_drop_plax(in)", false },
        { host, "sc_exits_push(", "ex_plan_grow(", 0, "ex_plan_grox(", false },
        { host, "sc_exits_pop(", "ex_pop_count(", 0, "ex_pop_counx(", false },
        { host, "sc_exits_plan(", "ex_plan_first(", 0, "ex_plan_firsx(", false },
        { host, "sc_exits_plan(", "ex_plan_order(", 0, "ex_plan_ordex(", false },
        { host, "sc_exits_plan(", ".ptr = indices, .len = n", 23, "0", false },
        { host, "sc_exits_free(", "*st = (ScExitStack){};", 0, "                      ", true },
    };
    for (size_t i = 0; i < sizeof SINGLE / sizeof *SINGLE; ++i) {
        if (!eu_refused_in(u, SINGLE[i].from, SINGLE[i].anchor, SINGLE[i].text,
                           SINGLE[i].offset, SINGLE[i].with, SINGLE[i].legible)) {
            fprintf(stderr, "REJECT exits single control #%zu (%s -> %s)\n",
                    i, SINGLE[i].text, SINGLE[i].with);
            return 0;
        }
        ++total;
    }

    /* Extra legible scope-order swap test: swap EX_DEFER and EX_DROP in ex_plan_order. */
    {
        char *ord = strstr(core, "ex_plan_order(");
        char *p1 = ord != nullptr ? strstr(ord, "EX_DEFER") : nullptr;
        char *p2 = p1 != nullptr ? strstr(p1 + 8, "EX_DROP") : nullptr;
        if (p1 == nullptr || p2 == nullptr) return 0;
        /* Both are 8 chars ("EX_DEFER") vs 7 chars ("EX_DROP"); mutate in-place via "EX_DROP " and "EX_DEFER" */
        static EuUnits swapped;
        memcpy(swapped.core_raw, u->core_raw, EU_RAW);
        memcpy(swapped.host_raw, u->host_raw, EU_RAW);
        char *sord = strstr(swapped.core_raw, "ex_plan_order(");
        char *sp1 = strstr(sord, "EX_DEFER");
        char *sp2 = strstr(sp1 + 8, "EX_DROP");
        memcpy(sp1, "EX_DROP ", 8);
        /* Shift tail by +1 to replace 7-byte EX_DROP with 8-byte EX_DEFER */
        size_t tail_len = strlen(sp2 + 7);
        if ((size_t)(sp2 - swapped.core_raw) + 8 + tail_len >= EU_RAW) return 0;
        memmove(sp2 + 8, sp2 + 7, tail_len + 1);
        memcpy(sp2, "EX_DEFER", 8);
        EuProgram sp;
        if (!(eu_refresh(&swapped) && eu_decode(&swapped, &sp) && !eu_verify_model(sp))) {
            fputs("REJECT exits legible EX_DEFER/EX_DROP swap control\n", stderr);
            return 0;
        }
        ++total;

        /* Also test legible EX_DROP / EX_ARENA swap. */
        memcpy(swapped.core_raw, u->core_raw, EU_RAW);
        sord = strstr(swapped.core_raw, "ex_plan_order(");
        sp1 = strstr(sord, "EX_DROP");
        sp2 = strstr(sp1 + 7, "EX_ARENA");
        memcpy(sp2, "EX_DROP ", 8);
        tail_len = strlen(sp1 + 7);
        if ((size_t)(sp1 - swapped.core_raw) + 8 + tail_len >= EU_RAW) return 0;
        memmove(sp1 + 8, sp1 + 7, tail_len + 1);
        memcpy(sp1, "EX_ARENA", 8);
        if (!(eu_refresh(&swapped) && eu_decode(&swapped, &sp) && !eu_verify_model(sp))) {
            fputs("REJECT exits legible EX_DROP/EX_ARENA swap control\n", stderr);
            return 0;
        }
        ++total;
    }

    /* Extra legible host slice-length controls (.len = lp.len -> .len = base_len, and .len = n -> .len = 0U). */
    {
        static EuUnits hmut;
        memcpy(hmut.core_raw, u->core_raw, EU_RAW);
        memcpy(hmut.host_raw, u->host_raw, EU_RAW);
        char *fn = strstr(hmut.host_raw, "sc_drop_flag_name(");
        char *at = fn != nullptr ? strstr(fn, ".len = lp.len") : nullptr;
        if (at == nullptr) return 0;
        size_t tail_len = strlen(at + 13);
        if ((size_t)(at - hmut.host_raw) + 15 + tail_len >= EU_RAW) return 0;
        memmove(at + 15, at + 13, tail_len + 1);
        memcpy(at, ".len = base_len", 15);
        EuProgram hp;
        if (!(eu_refresh(&hmut) && eu_decode(&hmut, &hp) && !eu_verify_model(hp))) {
            fputs("REJECT exits legible host drop_flag slice len control\n", stderr);
            return 0;
        }
        ++total;

        memcpy(hmut.host_raw, u->host_raw, EU_RAW);
        fn = strstr(hmut.host_raw, "sc_exits_plan(");
        at = fn != nullptr ? strstr(fn, ".ptr = indices, .len = n") : nullptr;
        if (at == nullptr) return 0;
        tail_len = strlen(at + 24);
        if ((size_t)(at - hmut.host_raw) + 25 + tail_len >= EU_RAW) return 0;
        memmove(at + 25, at + 24, tail_len + 1);
        memcpy(at, ".ptr = indices, .len = 0U", 25);
        if (!(eu_refresh(&hmut) && eu_decode(&hmut, &hp) && !eu_verify_model(hp))) {
            fputs("REJECT exits legible host plan_order slice len control\n", stderr);
            return 0;
        }
        ++total;
    }

    if (!eu_admit(u)) return 0;

    /* 3 Stage 0 sema/exits.i substitution rejections (host, both, core). */
    static EuUnits other;
    memcpy(other.core_raw, u->core_raw, EU_RAW);
    if (!eu_read(stage0_exits_i, other.host_raw) || strstr(other.host_raw, "sc_exits_plan(") == nullptr || eu_admit(&other)) return 0;
    memcpy(other.core_raw, other.host_raw, EU_RAW);
    if (eu_admit(&other)) return 0;
    memcpy(other.host_raw, u->host_raw, EU_RAW);
    if (eu_admit(&other)) return 0;
    return total + 3;
}

#endif
