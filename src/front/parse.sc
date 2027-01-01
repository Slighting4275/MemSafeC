/*
 * Pure parser core (Stage 15c):
 *   - Stage 15a: token-stream cursor and sentinel validation, joined `]]`
 *     half-bracket span splitting, overflow-safe scratch growth planning,
 *     operator precedence and token classification tables, built-in type and
 *     typedef classifiers, standard C23 and `[[sc::*]]` attribute classifiers,
 *     primitive type-specifier resolution, `_BitInt(N)` width bounds,
 *     attribute placement and limit checks, signed 64-bit enum arithmetic
 *     without stdckdint, strict trailing-comma and `_Generic`/record predicates,
 *     and checked `_sc_local_tag_<file_id>_<count>` formatting.
 *   - Stage 15b: flat index-addressed POD pools (zero untagged unions, zero
 *     pointers), pre-classified `ParseTok` token view, checked Attributes /
 *     Lifetimes / Messages, Types / Declarators, and Expressions / Initializers
 *     with single-pointer `struct ParseCtx *ctx` recursion frames and pure
 *     idempotent `PARSE_GROW` retries.
 *   - Stage 15c: complete Safe C23 grammar over flat POD pools — Statements,
 *     Blocks, Switches (`[[fallthrough]]`), Arenas/Defers, nested Local-Tag
 *     scoping, Top-Level Declarations (`struct`/`union`/`enum`/`typedef`/
 *     functions/globals/`static_assert`), and whole-TU entry
 *     `parse_translation_unit` under a single pure `PARSE_GROW` contract.
 *
 * The bootstrap emits this unit with `emit-c --lib`; parse_host.c owns
 * token pre-classification, whole-TU pool grow-and-retry, non-recursive
 * O(1)-stack AST materialization and local-tag hoisting, ScArena allocation,
 * ScInterner interning, ScDiagEngine reporting, sc_check_source_tokens
 * (verified by GD17 ownership proofs), white-box test hooks, and the C API
 * in parse.h.
 *
 * Stage 0 links parse.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t PARSE_NONE = 4294967295U;
static constexpr uint32_t PARSE_U32_MAX = 4294967295U;
static constexpr uint64_t PARSE_U64_MAX = 18446744073709551615ULL;
static constexpr uint64_t PARSE_I64_MAX_U64 = 9223372036854775807ULL;
static constexpr uint64_t PARSE_I64_MIN_MAG = 9223372036854775808ULL;
static constexpr uint64_t PARSE_I32_MAX_U64 = 2147483647ULL;
static constexpr uint64_t PARSE_I32_MIN_MAG = 2147483648ULL;
static constexpr uint8_t PARSE_MAX_FUNC_LOCKS = 8U;
static constexpr size_t PARSE_MAX_LIFETIMES = 16U;

/* Exact ScTokKind numeric values from front/token.h; parse_host.c checks every
 * constant with static_assert. */
enum ParseTokKind : uint16_t {
    PARSE_TOK_EOF = 0,
    PARSE_TOK_ERROR = 1,
    PARSE_TOK_IDENT = 2,
    PARSE_TOK_LIFETIME = 3,
    PARSE_TOK_INT_LIT = 4,
    PARSE_TOK_FLOAT_LIT = 5,
    PARSE_TOK_CHAR_LIT = 6,
    PARSE_TOK_STR_LIT = 7,
    PARSE_TOK_PP_NUMBER = 8,
    PARSE_TOK_KW_AUTO = 9,
    PARSE_TOK_KW_BOOL = 10,
    PARSE_TOK_KW_BREAK = 11,
    PARSE_TOK_KW_CASE = 12,
    PARSE_TOK_KW_CHAR = 13,
    PARSE_TOK_KW_CONST = 14,
    PARSE_TOK_KW_CONSTEXPR = 15,
    PARSE_TOK_KW_CONTINUE = 16,
    PARSE_TOK_KW_DEFAULT = 17,
    PARSE_TOK_KW_DO = 18,
    PARSE_TOK_KW_DOUBLE = 19,
    PARSE_TOK_KW_ELSE = 20,
    PARSE_TOK_KW_ENUM = 21,
    PARSE_TOK_KW_EXTERN = 22,
    PARSE_TOK_KW_FALSE = 23,
    PARSE_TOK_KW_FLOAT = 24,
    PARSE_TOK_KW_FOR = 25,
    PARSE_TOK_KW_GOTO = 26,
    PARSE_TOK_KW_IF = 27,
    PARSE_TOK_KW_INLINE = 28,
    PARSE_TOK_KW_INT = 29,
    PARSE_TOK_KW_LONG = 30,
    PARSE_TOK_KW_NULLPTR = 31,
    PARSE_TOK_KW_RESTRICT = 32,
    PARSE_TOK_KW_RETURN = 33,
    PARSE_TOK_KW_SHORT = 34,
    PARSE_TOK_KW_SIGNED = 35,
    PARSE_TOK_KW_SIZEOF = 36,
    PARSE_TOK_KW_ALIGNOF = 37,
    PARSE_TOK_KW_ALIGNAS = 38,
    PARSE_TOK_KW_GENERIC = 39,
    PARSE_TOK_KW_STATIC = 40,
    PARSE_TOK_KW_STATIC_ASSERT = 41,
    PARSE_TOK_KW_STRUCT = 42,
    PARSE_TOK_KW_SWITCH = 43,
    PARSE_TOK_KW_TRUE = 44,
    PARSE_TOK_KW_TYPEDEF = 45,
    PARSE_TOK_KW_TYPEOF = 46,
    PARSE_TOK_KW_TYPEOF_UNQUAL = 47,
    PARSE_TOK_KW_BITINT = 48,
    PARSE_TOK_KW_UNION = 49,
    PARSE_TOK_KW_UNSIGNED = 50,
    PARSE_TOK_KW_VOID = 51,
    PARSE_TOK_KW_VOLATILE = 52,
    PARSE_TOK_KW_WHILE = 53,
    PARSE_TOK_KW_ATOMIC = 54,
    PARSE_TOK_KW_THREAD_LOCAL = 55,
    PARSE_TOK_KW_OWNED = 56,
    PARSE_TOK_KW_NULLABLE = 57,
    PARSE_TOK_KW_NOESCAPE = 58,
    PARSE_TOK_KW_SC_STATIC = 59,
    PARSE_TOK_KW_SLICE = 60,
    PARSE_TOK_KW_TAKE = 61,
    PARSE_TOK_KW_UNSAFE = 62,
    PARSE_TOK_KW_DEFER = 63,
    PARSE_TOK_KW_ARENA = 64,
    PARSE_TOK_KW_BIT_CAST = 65,
    PARSE_TOK_LPAREN = 66,
    PARSE_TOK_RPAREN = 67,
    PARSE_TOK_LBRACE = 68,
    PARSE_TOK_RBRACE = 69,
    PARSE_TOK_LBRACKET = 70,
    PARSE_TOK_RBRACKET = 71,
    PARSE_TOK_LBRACKET2 = 72,
    PARSE_TOK_RBRACKET2 = 73,
    PARSE_TOK_SEMI = 74,
    PARSE_TOK_COMMA = 75,
    PARSE_TOK_DOT = 76,
    PARSE_TOK_DOTDOT = 77,
    PARSE_TOK_ELLIPSIS = 78,
    PARSE_TOK_ARROW = 79,
    PARSE_TOK_COLON = 80,
    PARSE_TOK_COLON2 = 81,
    PARSE_TOK_QUESTION = 82,
    PARSE_TOK_HASH = 83,
    PARSE_TOK_HASH2 = 84,
    PARSE_TOK_PLUS = 85,
    PARSE_TOK_PLUSPLUS = 86,
    PARSE_TOK_PLUS_EQ = 87,
    PARSE_TOK_MINUS = 88,
    PARSE_TOK_MINUSMINUS = 89,
    PARSE_TOK_MINUS_EQ = 90,
    PARSE_TOK_STAR = 91,
    PARSE_TOK_STAR_EQ = 92,
    PARSE_TOK_SLASH = 93,
    PARSE_TOK_SLASH_EQ = 94,
    PARSE_TOK_PERCENT = 95,
    PARSE_TOK_PERCENT_EQ = 96,
    PARSE_TOK_AMP = 97,
    PARSE_TOK_AMPAMP = 98,
    PARSE_TOK_AMP_EQ = 99,
    PARSE_TOK_PIPE = 100,
    PARSE_TOK_PIPEPIPE = 101,
    PARSE_TOK_PIPE_EQ = 102,
    PARSE_TOK_CARET = 103,
    PARSE_TOK_CARET_EQ = 104,
    PARSE_TOK_TILDE = 105,
    PARSE_TOK_BANG = 106,
    PARSE_TOK_BANG_EQ = 107,
    PARSE_TOK_EQ = 108,
    PARSE_TOK_EQEQ = 109,
    PARSE_TOK_LT = 110,
    PARSE_TOK_LT_EQ = 111,
    PARSE_TOK_LSHIFT = 112,
    PARSE_TOK_LSHIFT_EQ = 113,
    PARSE_TOK_GT = 114,
    PARSE_TOK_GT_EQ = 115,
    PARSE_TOK_RSHIFT = 116,
    PARSE_TOK_RSHIFT_EQ = 117,
};

/* Exact ScPrimKind numeric values from front/ast.h; parse_host.c checks every
 * constant with static_assert. */
enum ParsePrimKind : uint8_t {
    PARSE_PRIM_VOID = 0,
    PARSE_PRIM_BOOL = 1,
    PARSE_PRIM_CHAR = 2,
    PARSE_PRIM_I8 = 3,
    PARSE_PRIM_U8 = 4,
    PARSE_PRIM_I16 = 5,
    PARSE_PRIM_U16 = 6,
    PARSE_PRIM_I32 = 7,
    PARSE_PRIM_U32 = 8,
    PARSE_PRIM_LONG = 9,
    PARSE_PRIM_ULONG = 10,
    PARSE_PRIM_LLONG = 11,
    PARSE_PRIM_ULLONG = 12,
    PARSE_PRIM_I64 = 13,
    PARSE_PRIM_U64 = 14,
    PARSE_PRIM_ISIZE = 15,
    PARSE_PRIM_USIZE = 16,
    PARSE_PRIM_F32 = 17,
    PARSE_PRIM_F64 = 18,
};

/* Exact ScAstTypeKind numeric values from front/ast.h. */
enum ParseAstTypeKind : uint8_t {
    PARSE_TY_PRIM = 0,
    PARSE_TY_NAMED = 1,
    PARSE_TY_PTR = 2,
    PARSE_TY_ARRAY = 3,
    PARSE_TY_SLICE = 4,
    PARSE_TY_AUTO = 5,
    PARSE_TY_TYPEOF = 6,
    PARSE_TY_BITINT = 7,
    PARSE_TY_FUNC_PTR = 8,
};

/* Exact ScExprKind numeric values from front/ast.h. */
enum ParseExprKind : uint8_t {
    PARSE_EXPR_INT = 0,
    PARSE_EXPR_FLOAT = 1,
    PARSE_EXPR_BOOL = 2,
    PARSE_EXPR_CHAR = 3,
    PARSE_EXPR_STR = 4,
    PARSE_EXPR_NULLPTR = 5,
    PARSE_EXPR_IDENT = 6,
    PARSE_EXPR_UNARY = 7,
    PARSE_EXPR_BINARY = 8,
    PARSE_EXPR_TERNARY = 9,
    PARSE_EXPR_CALL = 10,
    PARSE_EXPR_MEMBER = 11,
    PARSE_EXPR_INDEX = 12,
    PARSE_EXPR_SUBSLICE = 13,
    PARSE_EXPR_TAKE = 14,
    PARSE_EXPR_BIT_CAST = 15,
    PARSE_EXPR_CAST = 16,
    PARSE_EXPR_TYPE_QUERY = 17,
    PARSE_EXPR_SIZEOF_EXPR = 18,
    PARSE_EXPR_INIT_LIST = 19,
    PARSE_EXPR_ARENA_ALLOC = 20,
    PARSE_EXPR_DROP_FREE = 21,
    PARSE_EXPR_GENERIC = 22,
};

/* Exact ScStmtKind numeric values from front/ast.h. */
enum ParseStmtKind : uint8_t {
    PARSE_STMT_BLOCK = 0,
    PARSE_STMT_VAR = 1,
    PARSE_STMT_EXPR = 2,
    PARSE_STMT_IF = 3,
    PARSE_STMT_WHILE = 4,
    PARSE_STMT_DO_WHILE = 5,
    PARSE_STMT_FOR = 6,
    PARSE_STMT_RETURN = 7,
    PARSE_STMT_BREAK = 8,
    PARSE_STMT_CONTINUE = 9,
    PARSE_STMT_GOTO = 10,
    PARSE_STMT_LABEL = 11,
    PARSE_STMT_SWITCH = 12,
    PARSE_STMT_DEFER = 13,
    PARSE_STMT_ARENA = 14,
    PARSE_STMT_ARENA_RESET = 15,
    PARSE_STMT_ARENA_FREE = 16,
    PARSE_STMT_STATIC_ASSERT = 17,
};

/* Exact ScDeclKind numeric values from front/ast.h. */
enum ParseDeclKind : uint8_t {
    PARSE_DECL_FUNC = 0,
    PARSE_DECL_STRUCT = 1,
    PARSE_DECL_ENUM = 2,
    PARSE_DECL_TYPEDEF = 3,
    PARSE_DECL_GLOBAL = 4,
    PARSE_DECL_STATIC_ASSERT = 5,
};

enum ParseAttrArgs : uint8_t {
    PARSE_ATTR_ANYTHING = 0,
    PARSE_ATTR_MESSAGE = 1,
    PARSE_ATTR_NOTHING = 2,
};

enum ParseScAttrKind : uint8_t {
    PARSE_SC_ATTR_UNKNOWN = 0,
    PARSE_SC_ATTR_CELL = 1,
    PARSE_SC_ATTR_PACKED = 2,
    PARSE_SC_ATTR_FILC_EXTERN = 3,
    PARSE_SC_ATTR_GUARDED_BY = 4,
    PARSE_SC_ATTR_REQUIRES_LOCK = 5,
    PARSE_SC_ATTR_DROP = 6,
    PARSE_SC_ATTR_DROP_PTR = 7,
    PARSE_SC_ATTR_TAGGED_BY = 8,
    PARSE_SC_ATTR_WHEN = 9,
    PARSE_SC_ATTR_COUNTED_BY = 10,
    PARSE_SC_ATTR_SIZED_BY = 11,
};

enum ParseMisplacedAttr : uint8_t {
    PARSE_ATTR_OK = 0,
    PARSE_ATTR_BAD_CELL = 1,
    PARSE_ATTR_BAD_GUARDED_BY = 2,
    PARSE_ATTR_BAD_REQUIRES_LOCK = 3,
    PARSE_ATTR_BAD_FILC_EXTERN = 4,
};

enum ParseTrailingCommaKind : uint8_t {
    PARSE_COMMA_OK = 0,
    PARSE_COMMA_CALL_ARG = 1,
    PARSE_COMMA_PARAM = 2,
};

enum ParseSpecialIdent : uint8_t {
    PARSE_IDENT_NONE = 0,
    PARSE_IDENT_SC = 1,
    PARSE_IDENT_ARENA_ALLOC = 2,
    PARSE_IDENT_RESET = 3,
    PARSE_IDENT_FREE = 4,
    PARSE_IDENT_FALLTHROUGH = 5,
};

enum ParseStatus : uint8_t {
    PARSE_OK = 0,
    PARSE_GROW = 1,
    PARSE_ERROR = 2,
    PARSE_RECURSION_LIMIT = 3,
    PARSE_RECURSION_SUPPRESSED = 4,
};

enum ParsePoolId : uint8_t {
    PARSE_POOL_NONE = 0,
    PARSE_POOL_TYPES = 1,
    PARSE_POOL_EXPRS = 2,
    PARSE_POOL_STMTS = 3,
    PARSE_POOL_DECLS = 4,
    PARSE_POOL_TYPE_IDS = 5,
    PARSE_POOL_EXPR_IDS = 6,
    PARSE_POOL_STMT_IDS = 7,
    PARSE_POOL_DECL_IDS = 8,
    PARSE_POOL_PARAMS = 9,
    PARSE_POOL_INIT_ITEMS = 10,
    PARSE_POOL_GENERIC_ASSOCS = 11,
    PARSE_POOL_FIELDS = 12,
    PARSE_POOL_ENUM_VARIANTS = 13,
    PARSE_POOL_SWITCH_CASES = 14,
    PARSE_POOL_LIFETIMES = 15,
    PARSE_POOL_MSG_PARTS = 16,
    PARSE_POOL_SCRATCH_IDS = 17,
    PARSE_POOL_TYPEDEFS = 18,
    PARSE_POOL_LOCAL_TAGS = 19,
};

enum ParseErrKind : uint8_t {
    PARSE_ERR_NONE = 0,
    PARSE_ERR_ATTR_CELL_NO_ARGS = 1,
    PARSE_ERR_ATTR_PACKED_NO_ARGS = 2,
    PARSE_ERR_ATTR_FILC_EXTERN_NO_ARGS = 3,
    PARSE_ERR_ATTR_DUP_CELL = 4,
    PARSE_ERR_ATTR_DUP_FILC_EXTERN = 5,
    PARSE_ERR_ATTR_LOCK_LPAREN = 6,
    PARSE_ERR_ATTR_LOCK_IDENT = 7,
    PARSE_ERR_ATTR_LOCK_RPAREN = 8,
    PARSE_ERR_ATTR_DUP_GUARDED_BY = 9,
    PARSE_ERR_ATTR_DUP_REQUIRES_LOCK = 10,
    PARSE_ERR_ATTR_TOO_MANY_LOCKS = 11,
    PARSE_ERR_ATTR_ARG_RPAREN = 12,
    PARSE_ERR_ATTR_NO_ARGS = 13,
    PARSE_ERR_ATTR_MSG_STRING = 14,
    PARSE_ERR_ATTR_MSG_RPAREN = 15,
    PARSE_ERR_ATTR_CLOSE = 16,
    PARSE_ERR_ATTR_MISPLACED_PACKED = 17,
    PARSE_ERR_ATTR_MISPLACED_CELL = 18,
    PARSE_ERR_ATTR_MISPLACED_GUARDED_BY = 19,
    PARSE_ERR_ATTR_MISPLACED_REQUIRES_LOCK = 20,
    PARSE_ERR_ATTR_MISPLACED_FILC_EXTERN = 21,
    PARSE_ERR_LIFETIME_EXPECTED = 22,
    PARSE_ERR_LIFETIME_LIMIT = 23,
    PARSE_ERR_LIFETIME_GT = 24,
    PARSE_ERR_MSG_STRING = 25,
    PARSE_ERR_TYPEOF_LPAREN = 26,
    PARSE_ERR_TYPEOF_RPAREN = 27,
    PARSE_ERR_BITINT_LPAREN = 28,
    PARSE_ERR_BITINT_WIDTH_EXPECTED = 29,
    PARSE_ERR_BITINT_WIDTH_INVALID = 30,
    PARSE_ERR_BITINT_RPAREN = 31,
    PARSE_ERR_ALIGNAS_UNSUPPORTED = 32,
    PARSE_ERR_TAG_NAME = 33,
    PARSE_ERR_TAG_KIND_CONFLICT = 34,
    PARSE_ERR_TYPE_SPECIFIER = 35,
    PARSE_ERR_SLICE_RBRACKET = 36,
    PARSE_ERR_FUNCPTR_RPAREN = 37,
    PARSE_ERR_FUNCPTR_PARAMS_LPAREN = 38,
    PARSE_ERR_TRAILING_COMMA_PARAM = 39,
    PARSE_ERR_FUNCPTR_PARAMS_RPAREN = 40,
    PARSE_ERR_ARRAY_RBRACKET = 41,
    PARSE_ERR_INIT_LBRACE = 42,
    PARSE_ERR_INIT_FIELD_NAME = 43,
    PARSE_ERR_INIT_EQ = 44,
    PARSE_ERR_INIT_RBRACE = 45,
    PARSE_ERR_GENERIC_LPAREN = 46,
    PARSE_ERR_GENERIC_COMMA = 47,
    PARSE_ERR_GENERIC_CONTROL = 48,
    PARSE_ERR_GENERIC_COLON = 49,
    PARSE_ERR_GENERIC_ASSOC_EXPR = 50,
    PARSE_ERR_GENERIC_RPAREN = 51,
    PARSE_ERR_ARENA_ALLOC_NAME = 52,
    PARSE_ERR_ARENA_ALLOC_COMMA = 53,
    PARSE_ERR_ARENA_ALLOC_RPAREN = 54,
    PARSE_ERR_TAKE_LPAREN = 55,
    PARSE_ERR_TAKE_RPAREN = 56,
    PARSE_ERR_BITCAST_LPAREN = 57,
    PARSE_ERR_BITCAST_COMMA = 58,
    PARSE_ERR_BITCAST_RPAREN = 59,
    PARSE_ERR_TYPE_RPAREN = 60,
    PARSE_ERR_EXPR_RPAREN = 61,
    PARSE_ERR_EXPECTED_EXPR = 62,
    PARSE_ERR_TRAILING_COMMA_ARG = 63,
    PARSE_ERR_CALL_RPAREN = 64,
    PARSE_ERR_SUBSLICE_RBRACKET = 65,
    PARSE_ERR_INDEX_RBRACKET = 66,
    PARSE_ERR_MEMBER_FIELD = 67,
    PARSE_ERR_ALIGNOF_TYPE_RPAREN = 68,
    PARSE_ERR_SIZEOF_TYPE_RPAREN = 69,
    PARSE_ERR_ALIGNOF_REQUIRES_TYPE = 70,
    PARSE_ERR_CAST_RPAREN = 71,
    PARSE_ERR_TERNARY_COLON = 72,
    PARSE_ERR_VAR_NAME = 73,
    PARSE_ERR_VAR_SEMI = 74,
    PARSE_ERR_LOCAL_TAG_CONFLICT = 75,
    PARSE_ERR_SA_LPAREN = 76,
    PARSE_ERR_SA_MSG_STRING = 77,
    PARSE_ERR_SA_RPAREN = 78,
    PARSE_ERR_SA_SEMI = 79,
    PARSE_ERR_ARENA_NAME = 80,
    PARSE_ERR_ARENA_OP_SEMI = 81,
    PARSE_ERR_SWITCH_LPAREN = 82,
    PARSE_ERR_SWITCH_RPAREN = 83,
    PARSE_ERR_SWITCH_LBRACE = 84,
    PARSE_ERR_CASE_COLON = 85,
    PARSE_ERR_DEFAULT_COLON = 86,
    PARSE_ERR_SWITCH_LABEL = 87,
    PARSE_ERR_FALLTHROUGH_SEMI = 88,
    PARSE_ERR_FALLTHROUGH_PLACE = 89,
    PARSE_ERR_SWITCH_RBRACE = 90,
    PARSE_ERR_IF_LPAREN = 91,
    PARSE_ERR_IF_RPAREN = 92,
    PARSE_ERR_DO_WHILE_KW = 93,
    PARSE_ERR_WHILE_LPAREN = 94,
    PARSE_ERR_DO_WHILE_RPAREN = 95,
    PARSE_ERR_DO_WHILE_SEMI = 96,
    PARSE_ERR_WHILE_RPAREN = 97,
    PARSE_ERR_FOR_LPAREN = 98,
    PARSE_ERR_FOR_INIT_SEMI = 99,
    PARSE_ERR_FOR_COND_SEMI = 100,
    PARSE_ERR_FOR_RPAREN = 101,
    PARSE_ERR_RETURN_SEMI = 102,
    PARSE_ERR_BREAK_SEMI = 103,
    PARSE_ERR_CONTINUE_SEMI = 104,
    PARSE_ERR_GOTO_LABEL = 105,
    PARSE_ERR_GOTO_SEMI = 106,
    PARSE_ERR_EXPR_SEMI = 107,
    PARSE_ERR_RECORD_NAME = 108,
    PARSE_ERR_RECORD_FWD_ATTRS = 109,
    PARSE_ERR_RECORD_LBRACE = 110,
    PARSE_ERR_UNION_VARIANT_SEMI = 111,
    PARSE_ERR_UNION_RBRACE = 112,
    PARSE_ERR_UNION_SEMI = 113,
    PARSE_ERR_FIELD_NAME = 114,
    PARSE_ERR_STRUCT_FIELD_SEMI = 115,
    PARSE_ERR_STRUCT_SEMI = 116,
    PARSE_ERR_ENUM_INT_LIT = 117,
    PARSE_ERR_ENUM_RANGE = 118,
    PARSE_ERR_ENUM_DIFF_RANGE = 119,
    PARSE_ERR_ENUM_RPAREN = 120,
    PARSE_ERR_ENUM_NAME = 121,
    PARSE_ERR_ENUM_LBRACE = 122,
    PARSE_ERR_ENUM_VARIANT_NAME = 123,
    PARSE_ERR_ENUM_IMPLICIT_OVERFLOW = 124,
    PARSE_ERR_ENUM_RBRACE = 125,
    PARSE_ERR_ENUM_SEMI = 126,
    PARSE_ERR_TYPEDEF_FIELD_SEMI = 127,
    PARSE_ERR_TYPEDEF_NAME = 128,
    PARSE_ERR_TYPEDEF_SEMI = 129,
    PARSE_ERR_DECL_NAME = 130,
    PARSE_ERR_FUNC_ATOMIC_TL = 131,
    PARSE_ERR_FUNC_PARAMS_RPAREN = 132,
    PARSE_ERR_FUNC_SIG_END = 133,
    PARSE_ERR_FILC_EXTERN_STATIC = 134,
    PARSE_ERR_GLOBAL_SEMI = 135,
    PARSE_ERR_NO_PROGRESS = 136,
};

struct ParseRBracketSplit {
    uint32_t span_offset;
    uint32_t span_len;
    size_t next_half_closed;
    bool advance;
};

struct ParseGrowPlan {
    size_t new_cap;
    size_t bytes;
    bool ok;
};

struct ParsePrimResult {
    enum ParsePrimKind prim;
    bool found;
};

struct ParsePrimFlags {
    uint8_t long_count;
    bool saw_void;
    bool saw_bool;
    bool saw_float;
    bool saw_double;
    bool saw_char;
    bool saw_short;
    bool saw_int;
    bool saw_signed;
    bool saw_unsigned;
};

struct ParseEnumVal {
    int64_t value;
    bool ok;
};

struct ParseFormatResult {
    size_t len;
    bool ok;
};

struct ParseSpan {
    uint32_t file_id;
    uint32_t offset;
    uint32_t len;
    uint32_t macro_origin;
};

struct ParseTok {
    struct ParseSpan span;
    uint64_t int_val;
    double f64_val;
    uint32_t sym;
    enum ParseTokKind kind;
    uint8_t int_long_count;
    enum ParsePrimKind builtin_prim;
    enum ParseAttrArgs std_attr_args;
    enum ParseScAttrKind sc_attr_kind;
    enum ParseSpecialIdent special_ident;
    bool float_is_f32;
    bool int_is_unsigned;
    bool int_is_decimal;
    bool str_inexact;
    bool has_leading_space;
    bool is_builtin_type;
    bool is_builtin_typedef;
    bool is_string_prefix;
};

struct ParseLocalTag {
    uint32_t name;
    uint32_t prev_in_scope;
    struct ParseSpan span;
    bool is_union;
};

struct ParseTypeNode {
    enum ParseAstTypeKind kind;
    enum ParsePrimKind prim;
    bool is_const;
    bool is_constexpr;
    bool is_volatile;
    bool is_restrict;
    bool is_owned;
    bool is_nullable;
    bool is_noescape;
    bool is_static_lt;
    bool flag0; /* is_struct_tag / typeof_unqual / bitint_unsigned */
    bool flag1; /* is_union_tag */
    bool flag2; /* is_enum_tag */
    bool is_local_tag;
    struct ParseSpan span;
    uint32_t lifetime;
    uint32_t sym;          /* named.name */
    uint32_t local_tag_id; /* index in local_tags when is_local_tag */
    uint32_t inner;        /* ptr.inner / array.elem / slice.elem / typeof.type / func_ptr.ret */
    uint32_t expr_id;      /* array.len_expr / typeof.expr */
    uint32_t bitint_bits;
    uint32_t list_start;   /* func_ptr params in type_ids (indices into params) */
    uint32_t list_count;
};

struct ParseExprNode {
    enum ParseExprKind kind;
    enum ParseTokKind op;
    bool flag0; /* int.is_unsigned / float_is_f32 / bool_val / str_inexact / unary.is_postfix / member.is_arrow / type_query.alignment */
    bool flag1; /* int.is_decimal */
    uint8_t int_long_count;
    struct ParseSpan span;
    uint64_t int_val;
    double f64_val;
    uint32_t sym;        /* str_sym / ident / member.field / arena_alloc.arena_name */
    uint32_t lhs;        /* unary.operand / binary.lhs / ternary.cond / call.callee / member.base / index.base / subslice.base / take.place / cast.expr / sizeof_expr.expr / generic.control */
    uint32_t rhs;        /* binary.rhs / ternary.then_expr / index.index / subslice.lo */
    uint32_t extra;      /* ternary.else_expr / subslice.hi */
    uint32_t type_id;    /* cast.target_type / type_query.target_type / init_list.type / arena_alloc.alloc_type */
    uint32_t list_start; /* call args / init_list items / generic assocs in expr_ids */
    uint32_t list_count;
};

struct ParseStmtNode {
    enum ParseStmtKind kind;
    bool flag0; /* var.is_const */
    bool flag1; /* var.is_static */
    struct ParseSpan span;
    uint32_t sym;        /* var.name / goto.label / label.label / arena.name / arena_op.name */
    uint32_t type_id;    /* var.type */
    uint32_t expr0;      /* var.init / expr.expr / if.cond / while.cond / for.cond / ret.expr / switch.cond / static_assert.cond */
    uint32_t expr1;      /* for.step */
    uint32_t stmt0;      /* if.then_br / while.body / for.init / label.stmt / defer.body / arena.body */
    uint32_t stmt1;      /* if.else_br / for.body */
    uint32_t list_start; /* block.stmts (stmt_ids) / switch.cases (stmt_ids->switch_cases) / static_assert.msg (msg_parts) */
    uint32_t list_count;
};

struct ParseDeclNode {
    enum ParseDeclKind kind;
    bool flag0; /* func.is_extern / record.is_union / global.is_const */
    bool flag1; /* func.is_filc_extern / record.is_forward / global.is_static */
    bool flag2; /* func.is_static / record.is_cell / global.is_atomic */
    bool flag3; /* func.is_variadic / record.is_packed / global.is_thread_local */
    uint8_t requires_lock_count;
    struct ParseSpan span;
    uint32_t name;
    size_t tok_start;
    size_t tok_len;
    uint32_t type_id;    /* func.ret_type / enum.underlying_type / typedef.type / global.type */
    uint32_t expr_id;    /* global.init / static_assert.cond */
    uint32_t stmt_id;    /* func.body */
    uint32_t sym0;       /* record.tagged_by / global.guarded_by */
    uint32_t sym1;       /* record.drop_fn */
    uint32_t sym2;       /* record.drop_ptr_fn */
    uint32_t list_start; /* func.params (type_ids->params) / record.fields (fields) / enum.variants (enum_variants) / static_assert.msg (msg_parts) */
    uint32_t list_count;
    uint32_t lt_start;   /* record.lifetime_params (lifetimes) */
    uint32_t lt_count;
    uint32_t requires_locks[8];
};

struct ParseParamNode {
    uint32_t name;
    uint32_t type_id;
    struct ParseSpan span;
};

struct ParseInitItemNode {
    uint32_t field_name;
    uint32_t value_expr;
    struct ParseSpan span;
};

struct ParseGenericAssocNode {
    uint32_t type_id; /* PARSE_NONE for default */
    uint32_t expr_id;
    struct ParseSpan span;
};

struct ParseFieldDecl {
    uint32_t name;
    uint32_t type_id;
    struct ParseSpan span;
    bool is_union_variant;
    uint32_t when_variant;
    uint32_t counted_by;
    uint32_t sized_by;
    uint32_t bit_width_expr; /* PARSE_NONE if none */
};

struct ParseEnumVariant {
    uint32_t name;
    int64_t value;
    struct ParseSpan span;
};

struct ParseSwitchCase {
    bool is_default;
    bool fallthrough;
    uint32_t label_expr; /* PARSE_NONE for default */
    uint32_t stmt_start; /* in stmt_ids */
    uint32_t stmt_count;
    struct ParseSpan span;
};

struct ParsePools {
    const struct ParseTok[_Slice] toks;
    struct ParseTypeNode[_Slice] types;
    struct ParseExprNode[_Slice] exprs;
    struct ParseStmtNode[_Slice] stmts;
    struct ParseDeclNode[_Slice] decls;
    uint32_t[_Slice] type_ids;
    uint32_t[_Slice] expr_ids;
    uint32_t[_Slice] stmt_ids;
    uint32_t[_Slice] decl_ids;
    struct ParseParamNode[_Slice] params;
    struct ParseInitItemNode[_Slice] init_items;
    struct ParseGenericAssocNode[_Slice] generic_assocs;
    struct ParseFieldDecl[_Slice] fields;
    struct ParseEnumVariant[_Slice] enum_variants;
    struct ParseSwitchCase[_Slice] switch_cases;
    uint32_t[_Slice] lifetimes;
    uint32_t[_Slice] msg_parts;
    uint32_t[_Slice] scratch_ids;
    uint32_t[_Slice] typedefs;
    struct ParseLocalTag[_Slice] local_tags;
};

struct ParseInput {
    size_t pos;
    size_t half_closed;
    uint32_t recursion_depth;
    uint32_t recursion_limit;
    bool preset_exceeded;
};

struct ParseResult {
    enum ParseStatus status;
    enum ParsePoolId grow_pool;
    enum ParseErrKind err_kind;
    size_t grow_need;
    struct ParseSpan err_span;
    size_t end_pos;
    size_t end_half_closed;
    uint32_t types_used;
    uint32_t exprs_used;
    uint32_t stmts_used;
    uint32_t decls_used;
    uint32_t type_ids_used;
    uint32_t expr_ids_used;
    uint32_t stmt_ids_used;
    uint32_t decl_ids_used;
    uint32_t params_used;
    uint32_t init_items_used;
    uint32_t generic_assocs_used;
    uint32_t fields_used;
    uint32_t enum_variants_used;
    uint32_t switch_cases_used;
    uint32_t lifetimes_used;
    uint32_t msg_parts_used;
    uint32_t typedefs_used;
    uint32_t local_tags_used;
    uint32_t final_depth;
};

/* Internal unexported attribute accumulator and parser context; never
 * referenced by any exported signature so emit-c --lib omits them from
 * parse_sc.h. Passed solely by mutable pointer through all recursive parser
 * functions to keep Fil-C frames slim. */
struct ParseAttrs {
    uint32_t drop_fn;
    uint32_t drop_ptr_fn;
    uint32_t tagged_by;
    uint32_t when_variant;
    uint32_t counted_by;
    uint32_t sized_by;
    uint32_t guarded_by;
    uint32_t requires_locks[8];
    uint8_t requires_lock_count;
    bool is_cell;
    bool is_packed;
    bool is_filc_extern;
    struct ParseSpan cell_span;
    struct ParseSpan guarded_by_span;
    struct ParseSpan requires_lock_span;
    struct ParseSpan filc_extern_span;
};

struct ParseCtx {
    const struct ParseTok[_Slice] toks;
    struct ParseTypeNode[_Slice] types;
    struct ParseExprNode[_Slice] exprs;
    struct ParseStmtNode[_Slice] stmts;
    struct ParseDeclNode[_Slice] decls;
    uint32_t[_Slice] type_ids;
    uint32_t[_Slice] expr_ids;
    uint32_t[_Slice] stmt_ids;
    uint32_t[_Slice] decl_ids;
    struct ParseParamNode[_Slice] params;
    struct ParseInitItemNode[_Slice] init_items;
    struct ParseGenericAssocNode[_Slice] generic_assocs;
    struct ParseFieldDecl[_Slice] fields;
    struct ParseEnumVariant[_Slice] enum_variants;
    struct ParseSwitchCase[_Slice] switch_cases;
    uint32_t[_Slice] lifetimes;
    uint32_t[_Slice] msg_parts;
    uint32_t[_Slice] scratch_ids;
    uint32_t[_Slice] typedefs;
    struct ParseLocalTag[_Slice] local_tags;

    size_t pos;
    size_t half_closed;
    uint32_t recursion_depth;
    uint32_t recursion_limit;
    bool preset_exceeded;

    uint32_t local_tag_scope_head;
    uint32_t local_tag_block_head;

    enum ParseStatus status;
    enum ParsePoolId grow_pool;
    enum ParseErrKind err_kind;
    size_t grow_need;
    struct ParseSpan err_span;

    uint32_t types_used;
    uint32_t exprs_used;
    uint32_t stmts_used;
    uint32_t decls_used;
    uint32_t type_ids_used;
    uint32_t expr_ids_used;
    uint32_t stmt_ids_used;
    uint32_t decl_ids_used;
    uint32_t params_used;
    uint32_t init_items_used;
    uint32_t generic_assocs_used;
    uint32_t fields_used;
    uint32_t enum_variants_used;
    uint32_t switch_cases_used;
    uint32_t lifetimes_used;
    uint32_t msg_parts_used;
    uint32_t scratch_used;
    uint32_t typedefs_used;
    uint32_t local_tags_used;
};

static bool parse_bytes_eq(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static size_t parse_u64_digits(uint64_t val) {
    size_t n = 0U;
    uint64_t rest = val;
    do {
        ++n;
        rest /= 10ULL;
    } while (rest != 0ULL);
    return n;
}

static struct ParseSpan parse_span_merge(struct ParseSpan a, struct ParseSpan b) {
    if (a.file_id == 0U) return b;
    if (b.file_id == 0U || a.file_id != b.file_id) return a;
    uint32_t start = a.offset < b.offset ? a.offset : b.offset;
    uint32_t a_end = a.offset + a.len;
    uint32_t b_end = b.offset + b.len;
    uint32_t end = a_end > b_end ? a_end : b_end;
    return (struct ParseSpan){
        .file_id = a.file_id,
        .offset = start,
        .len = end - start,
        .macro_origin = a.macro_origin,
    };
}

/* ---- Cursor & sentinel validation ---- */

bool parse_stream_valid(bool has_data, size_t len, enum ParseTokKind last_kind) {
    return has_data && len > 0U && last_kind == PARSE_TOK_EOF;
}

/* Checked tail check for callers that pass a slice of token kinds directly. */
bool parse_check_stream_tail(const enum ParseTokKind[_Slice] kinds, size_t len) {
    if (len == 0U) return false;
    return kinds[len - 1U] == PARSE_TOK_EOF;
}

/* Clamped token index for sc_peek; returns 0 (== len) when len == 0. */
size_t parse_peek_idx(size_t len, size_t pos) {
    if (len == 0U) return 0U;
    if (pos >= len) return len - 1U;
    return pos;
}

/* Overflow-safe lookahead index for sc_peek_at; returns 0 (== len) when len == 0. */
size_t parse_peek_at_idx(size_t len, size_t pos, size_t offset) {
    if (len == 0U) return 0U;
    if (offset >= len || pos >= len - offset) return len - 1U;
    return pos + offset;
}

/* Overflow-safe cursor advance; stops at len - 1 (the EOF sentinel). */
size_t parse_advance_idx(size_t len, size_t pos) {
    if (len > 0U && pos < len - 1U) return pos + 1U;
    return pos;
}

/* ---- Joined `]]` half-bracket splitting ---- */

struct ParseRBracketSplit parse_split_rbracket(uint32_t span_offset, uint32_t span_len,
                                               uint64_t first_len_val, size_t pos,
                                               size_t half_closed) {
    bool halves = first_len_val < (uint64_t)span_len;
    uint32_t first = halves ? (uint32_t)first_len_val : 0U;
    size_t max_size = (size_t)0 - (size_t)1;
    size_t pos_tag = pos < max_size ? pos + 1U : max_size;
    bool second = half_closed != 0U && half_closed == pos_tag;
    if (second) {
        return (struct ParseRBracketSplit){
            .span_offset = span_offset + first,
            .span_len = span_len - first,
            .next_half_closed = 0U,
            .advance = true,
        };
    }
    return (struct ParseRBracketSplit){
        .span_offset = span_offset,
        .span_len = halves ? first : span_len,
        .next_half_closed = pos_tag,
        .advance = false,
    };
}

/* ---- Overflow-safe scratch capacity doubling without ckd_mul ---- */

struct ParseGrowPlan parse_plan_grow(size_t cur_cap, size_t elem_size, size_t init_cap) {
    struct ParseGrowPlan fail = { .new_cap = 0U, .bytes = 0U, .ok = false };
    if (elem_size == 0U) return fail;
    size_t max_size = (size_t)0 - (size_t)1;
    size_t new_cap = 0U;
    if (cur_cap == 0U) {
        if (init_cap == 0U) return fail;
        new_cap = init_cap;
    } else {
        if (cur_cap > max_size / 2U) return fail;
        new_cap = cur_cap * 2U;
    }
    if (new_cap > max_size / elem_size) return fail;
    return (struct ParseGrowPlan){
        .new_cap = new_cap,
        .bytes = new_cap * elem_size,
        .ok = true,
    };
}

/* ---- Operator & precedence tables ---- */

int32_t parse_binop_prec(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_STAR:
        case PARSE_TOK_SLASH:
        case PARSE_TOK_PERCENT:
            return 10;
        case PARSE_TOK_PLUS:
        case PARSE_TOK_MINUS:
            return 9;
        case PARSE_TOK_LSHIFT:
        case PARSE_TOK_RSHIFT:
            return 8;
        case PARSE_TOK_LT:
        case PARSE_TOK_LT_EQ:
        case PARSE_TOK_GT:
        case PARSE_TOK_GT_EQ:
            return 7;
        case PARSE_TOK_EQEQ:
        case PARSE_TOK_BANG_EQ:
            return 6;
        case PARSE_TOK_AMP:
            return 5;
        case PARSE_TOK_CARET:
            return 4;
        case PARSE_TOK_PIPE:
            return 3;
        case PARSE_TOK_AMPAMP:
            return 2;
        case PARSE_TOK_PIPEPIPE:
            return 1;
        default:
            return 0;
    }
}

bool parse_is_assign_tok(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_EQ:
        case PARSE_TOK_PLUS_EQ:
        case PARSE_TOK_MINUS_EQ:
        case PARSE_TOK_STAR_EQ:
        case PARSE_TOK_SLASH_EQ:
        case PARSE_TOK_PERCENT_EQ:
        case PARSE_TOK_AMP_EQ:
        case PARSE_TOK_PIPE_EQ:
        case PARSE_TOK_CARET_EQ:
        case PARSE_TOK_LSHIFT_EQ:
        case PARSE_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

bool parse_is_unary_prefix_tok(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_MINUS:
        case PARSE_TOK_PLUS:
        case PARSE_TOK_BANG:
        case PARSE_TOK_TILDE:
        case PARSE_TOK_AMP:
        case PARSE_TOK_STAR:
        case PARSE_TOK_PLUSPLUS:
        case PARSE_TOK_MINUSMINUS:
            return true;
        default:
            return false;
    }
}

/* ---- Keyword, identifier, and attribute classifiers ---- */

struct ParsePrimResult parse_builtin_type_name(const uint8_t[_Slice] name) {
    if (parse_bytes_eq(name, "int8_t"))    return (struct ParsePrimResult){ .prim = PARSE_PRIM_I8, .found = true };
    if (parse_bytes_eq(name, "uint8_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_U8, .found = true };
    if (parse_bytes_eq(name, "int16_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_I16, .found = true };
    if (parse_bytes_eq(name, "uint16_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_U16, .found = true };
    if (parse_bytes_eq(name, "int32_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_I32, .found = true };
    if (parse_bytes_eq(name, "uint32_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_U32, .found = true };
    if (parse_bytes_eq(name, "int64_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_I64, .found = true };
    if (parse_bytes_eq(name, "uint64_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_U64, .found = true };
    if (parse_bytes_eq(name, "size_t"))    return (struct ParsePrimResult){ .prim = PARSE_PRIM_USIZE, .found = true };
    if (parse_bytes_eq(name, "ssize_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_ISIZE, .found = true };
    if (parse_bytes_eq(name, "ptrdiff_t")) return (struct ParsePrimResult){ .prim = PARSE_PRIM_ISIZE, .found = true };
    if (parse_bytes_eq(name, "uintptr_t")) return (struct ParsePrimResult){ .prim = PARSE_PRIM_USIZE, .found = true };
    if (parse_bytes_eq(name, "intptr_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_ISIZE, .found = true };
    return (struct ParsePrimResult){ .prim = PARSE_PRIM_VOID, .found = false };
}

bool parse_builtin_typedef_name(const uint8_t[_Slice] name) {
    return parse_bytes_eq(name, "ScMutex") ||
           parse_bytes_eq(name, "ScLockGuard") ||
           parse_bytes_eq(name, "ScJoinHandle") ||
           parse_bytes_eq(name, "ScThreadScope");
}

bool parse_typedef_list_contains(const uint32_t[_Slice] typedefs, size_t count, uint32_t sym) {
    for (size_t i = 0U; i < count; ++i) {
        if (typedefs[i] == sym) return true;
    }
    return false;
}

bool parse_starts_type_tok(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_KW_AUTO:
        case PARSE_TOK_KW_TYPEOF:
        case PARSE_TOK_KW_TYPEOF_UNQUAL:
        case PARSE_TOK_KW_BITINT:
        case PARSE_TOK_KW_ALIGNAS:
        case PARSE_TOK_KW_CONST:
        case PARSE_TOK_KW_CONSTEXPR:
        case PARSE_TOK_KW_VOLATILE:
        case PARSE_TOK_KW_RESTRICT:
        case PARSE_TOK_KW_VOID:
        case PARSE_TOK_KW_BOOL:
        case PARSE_TOK_KW_CHAR:
        case PARSE_TOK_KW_SHORT:
        case PARSE_TOK_KW_INT:
        case PARSE_TOK_KW_LONG:
        case PARSE_TOK_KW_SIGNED:
        case PARSE_TOK_KW_UNSIGNED:
        case PARSE_TOK_KW_FLOAT:
        case PARSE_TOK_KW_DOUBLE:
        case PARSE_TOK_KW_STRUCT:
        case PARSE_TOK_KW_UNION:
        case PARSE_TOK_KW_ENUM:
        case PARSE_TOK_KW_ATOMIC:
            return true;
        default:
            return false;
    }
}

bool parse_starts_string_prefix(const uint8_t[_Slice] prefix) {
    return parse_bytes_eq(prefix, "u8") ||
           parse_bytes_eq(prefix, "u") ||
           parse_bytes_eq(prefix, "U") ||
           parse_bytes_eq(prefix, "L");
}

enum ParseAttrArgs parse_attr_arguments(const uint8_t[_Slice] name) {
    const uint8_t[_Slice] core =
        (name.len > 4U &&
         name[0] == (uint8_t)'_' && name[1] == (uint8_t)'_' &&
         name[name.len - 2U] == (uint8_t)'_' && name[name.len - 1U] == (uint8_t)'_')
            ? name[2U..name.len - 2U]
            : name;
    if (parse_bytes_eq(core, "deprecated") || parse_bytes_eq(core, "nodiscard")) {
        return PARSE_ATTR_MESSAGE;
    }
    if (parse_bytes_eq(core, "maybe_unused") ||
        parse_bytes_eq(core, "noreturn") ||
        parse_bytes_eq(core, "_Noreturn") ||
        parse_bytes_eq(core, "fallthrough") ||
        parse_bytes_eq(core, "unsequenced") ||
        parse_bytes_eq(core, "reproducible")) {
        return PARSE_ATTR_NOTHING;
    }
    return PARSE_ATTR_ANYTHING;
}

enum ParseScAttrKind parse_sc_attr_kind(const uint8_t[_Slice] name) {
    if (parse_bytes_eq(name, "cell"))          return PARSE_SC_ATTR_CELL;
    if (parse_bytes_eq(name, "packed"))        return PARSE_SC_ATTR_PACKED;
    if (parse_bytes_eq(name, "filc_extern"))   return PARSE_SC_ATTR_FILC_EXTERN;
    if (parse_bytes_eq(name, "guarded_by"))    return PARSE_SC_ATTR_GUARDED_BY;
    if (parse_bytes_eq(name, "requires_lock")) return PARSE_SC_ATTR_REQUIRES_LOCK;
    if (parse_bytes_eq(name, "drop"))          return PARSE_SC_ATTR_DROP;
    if (parse_bytes_eq(name, "drop_ptr"))      return PARSE_SC_ATTR_DROP_PTR;
    if (parse_bytes_eq(name, "tagged_by"))     return PARSE_SC_ATTR_TAGGED_BY;
    if (parse_bytes_eq(name, "when"))          return PARSE_SC_ATTR_WHEN;
    if (parse_bytes_eq(name, "counted_by"))    return PARSE_SC_ATTR_COUNTED_BY;
    if (parse_bytes_eq(name, "sized_by"))      return PARSE_SC_ATTR_SIZED_BY;
    return PARSE_SC_ATTR_UNKNOWN;
}

enum ParseSpecialIdent parse_special_ident_kind(const uint8_t[_Slice] name) {
    if (parse_bytes_eq(name, "sc"))          return PARSE_IDENT_SC;
    if (parse_bytes_eq(name, "arena_alloc")) return PARSE_IDENT_ARENA_ALLOC;
    if (parse_bytes_eq(name, "reset"))       return PARSE_IDENT_RESET;
    if (parse_bytes_eq(name, "free"))        return PARSE_IDENT_FREE;
    if (parse_bytes_eq(name, "fallthrough")) return PARSE_IDENT_FALLTHROUGH;
    return PARSE_IDENT_NONE;
}

/* ---- Type-specifier resolution & _BitInt(N) bounds ---- */

struct ParsePrimResult parse_resolve_prim(struct ParsePrimFlags f) {
    if (f.saw_void)   return (struct ParsePrimResult){ .prim = PARSE_PRIM_VOID, .found = true };
    if (f.saw_bool)   return (struct ParsePrimResult){ .prim = PARSE_PRIM_BOOL, .found = true };
    if (f.saw_float)  return (struct ParsePrimResult){ .prim = PARSE_PRIM_F32, .found = true };
    if (f.saw_double) return (struct ParsePrimResult){ .prim = PARSE_PRIM_F64, .found = true };
    if (f.saw_char) {
        enum ParsePrimKind p = f.saw_unsigned ? PARSE_PRIM_U8 : (f.saw_signed ? PARSE_PRIM_I8 : PARSE_PRIM_CHAR);
        return (struct ParsePrimResult){ .prim = p, .found = true };
    }
    if (f.saw_short) {
        return (struct ParsePrimResult){ .prim = f.saw_unsigned ? PARSE_PRIM_U16 : PARSE_PRIM_I16, .found = true };
    }
    if (f.long_count >= 2U) {
        return (struct ParsePrimResult){ .prim = f.saw_unsigned ? PARSE_PRIM_ULLONG : PARSE_PRIM_LLONG, .found = true };
    }
    if (f.long_count == 1U) {
        return (struct ParsePrimResult){ .prim = f.saw_unsigned ? PARSE_PRIM_ULONG : PARSE_PRIM_LONG, .found = true };
    }
    if (f.saw_unsigned) return (struct ParsePrimResult){ .prim = PARSE_PRIM_U32, .found = true };
    if (f.saw_int || f.saw_signed) return (struct ParsePrimResult){ .prim = PARSE_PRIM_I32, .found = true };
    return (struct ParsePrimResult){ .prim = PARSE_PRIM_VOID, .found = false };
}

bool parse_bitint_valid(uint64_t width, bool is_unsigned) {
    uint64_t min_bits = is_unsigned ? 1ULL : 2ULL;
    return width >= min_bits && width <= (uint64_t)PARSE_U32_MAX;
}

/* ---- Attribute placement & limit checks ---- */

enum ParseMisplacedAttr parse_check_misplaced_attrs(bool has_cell, bool has_guarded_by,
                                                    uint8_t requires_lock_count, bool has_filc_extern,
                                                    bool allow_cell, bool allow_guarded_by,
                                                    bool allow_requires_lock, bool allow_filc_extern) {
    if (!allow_cell && has_cell) return PARSE_ATTR_BAD_CELL;
    if (!allow_guarded_by && has_guarded_by) return PARSE_ATTR_BAD_GUARDED_BY;
    if (!allow_requires_lock && requires_lock_count > 0U) return PARSE_ATTR_BAD_REQUIRES_LOCK;
    if (!allow_filc_extern && has_filc_extern) return PARSE_ATTR_BAD_FILC_EXTERN;
    return PARSE_ATTR_OK;
}

bool parse_check_lock_limit(uint8_t current_count) {
    return current_count < PARSE_MAX_FUNC_LOCKS;
}

bool parse_lock_list_contains(const uint32_t[_Slice] locks, uint8_t count, uint32_t sym) {
    for (uint8_t k = 0U; k < count; ++k) {
        if (locks[(size_t)k] == sym) return true;
    }
    return false;
}

bool parse_check_lifetime_limit(size_t current_count) {
    return current_count < PARSE_MAX_LIFETIMES;
}

/* ---- Signed-64-bit enum arithmetic without stdckdint ---- */

struct ParseEnumVal parse_enum_literal_val(uint64_t magnitude, bool neg) {
    uint64_t limit = neg ? PARSE_I64_MIN_MAG : PARSE_I64_MAX_U64;
    if (magnitude > limit) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    uint64_t bits = neg ? ((uint64_t)0ULL - magnitude) : magnitude;
    return (struct ParseEnumVal){ .value = (int64_t)bits, .ok = true };
}

struct ParseEnumVal parse_enum_diff_val(int64_t lhs, uint64_t lhs_raw, uint8_t lhs_long_count, bool lhs_unsigned,
                                        int64_t rhs, uint64_t rhs_raw, uint8_t rhs_long_count, bool rhs_unsigned) {
    if (lhs_unsigned || rhs_unsigned) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    uint64_t lu = (uint64_t)lhs;
    uint64_t ru = (uint64_t)rhs;
    uint64_t du = lu - ru;
    bool overflow = (((lu ^ ru) & (lu ^ du)) & PARSE_I64_MIN_MAG) != 0ULL;
    if (overflow) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    int64_t diff = (int64_t)du;
    bool is_int = lhs_long_count == 0U && lhs_raw <= PARSE_I32_MAX_U64 &&
                  rhs_long_count == 0U && rhs_raw <= PARSE_I32_MAX_U64;
    int64_t i32_min = (int64_t)((uint64_t)0ULL - PARSE_I32_MIN_MAG);
    int64_t i32_max = (int64_t)PARSE_I32_MAX_U64;
    if (is_int && (diff < i32_min || diff > i32_max)) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    return (struct ParseEnumVal){ .value = diff, .ok = true };
}

struct ParseEnumVal parse_enum_next_val(int64_t val) {
    if ((uint64_t)val == PARSE_I64_MAX_U64) {
        return (struct ParseEnumVal){ .value = (int64_t)PARSE_I64_MIN_MAG, .ok = false };
    }
    uint64_t next_u = (uint64_t)val + 1ULL;
    return (struct ParseEnumVal){ .value = (int64_t)next_u, .ok = true };
}

/* ---- Trailing comma, _Generic, and record-declaration helpers ---- */

enum ParseTrailingCommaKind parse_check_trailing_comma(enum ParseTokKind next_kind, bool is_call_args) {
    if (next_kind != PARSE_TOK_RPAREN) return PARSE_COMMA_OK;
    return is_call_args ? PARSE_COMMA_CALL_ARG : PARSE_COMMA_PARAM;
}

bool parse_generic_bare_init_rejected(bool is_init_list, bool has_cast_type) {
    return is_init_list && !has_cast_type;
}

bool parse_is_local_record_fwd(enum ParseTokKind t0, enum ParseTokKind t1, enum ParseTokKind t2) {
    return (t0 == PARSE_TOK_KW_STRUCT || t0 == PARSE_TOK_KW_UNION) &&
           t1 == PARSE_TOK_IDENT &&
           t2 == PARSE_TOK_SEMI;
}

bool parse_is_top_record_start(enum ParseTokKind t0, enum ParseTokKind t1,
                               enum ParseTokKind t2, enum ParseTokKind t3) {
    return (t0 == PARSE_TOK_KW_STRUCT || t0 == PARSE_TOK_KW_UNION) &&
           t1 == PARSE_TOK_IDENT &&
           (t2 == PARSE_TOK_LBRACE || t2 == PARSE_TOK_SEMI ||
            (t2 == PARSE_TOK_LT && t3 == PARSE_TOK_LIFETIME));
}

bool parse_record_fwd_attrs_ok(bool is_cell, bool is_packed, bool has_tagged_by,
                               bool has_drop_fn, bool has_drop_ptr_fn, size_t lt_count) {
    return !(is_cell || is_packed || has_tagged_by || has_drop_fn || has_drop_ptr_fn || lt_count != 0U);
}

bool parse_is_standalone_enum_start(enum ParseTokKind t0, enum ParseTokKind t1, enum ParseTokKind t2) {
    return t0 == PARSE_TOK_KW_ENUM &&
           t1 == PARSE_TOK_IDENT &&
           (t2 == PARSE_TOK_LBRACE || t2 == PARSE_TOK_COLON);
}

/* ---- Checked local-tag unique-name formatter ---- */

/* Writes `_sc_local_tag_<file_id>_<count>\0` directly into `out`; caller
 * ensures `out.len` is large enough (traps on under-sized slice). */
size_t parse_write_local_tag_exact(uint32_t file_id, size_t count, uint8_t[_Slice] out) {
    const uint8_t[_Slice] prefix = "_sc_local_tag_";
    size_t pos = 0U;
    for (size_t i = 0U; i < prefix.len; ++i) {
        out[pos] = prefix[i];
        ++pos;
    }
    uint8_t d1[10] = {};
    size_t n1 = 0U;
    uint64_t r1 = (uint64_t)file_id;
    do {
        d1[n1] = (uint8_t)('0' + (r1 % 10ULL));
        ++n1;
        r1 /= 10ULL;
    } while (r1 != 0ULL);
    for (size_t i = 0U; i < n1; ++i) {
        out[pos] = d1[n1 - 1U - i];
        ++pos;
    }
    out[pos] = (uint8_t)'_';
    ++pos;
    uint8_t d2[20] = {};
    size_t n2 = 0U;
    uint64_t r2 = (uint64_t)count;
    do {
        d2[n2] = (uint8_t)('0' + (r2 % 10ULL));
        ++n2;
        r2 /= 10ULL;
    } while (r2 != 0ULL);
    for (size_t i = 0U; i < n2; ++i) {
        out[pos] = d2[n2 - 1U - i];
        ++pos;
    }
    out[pos] = 0U;
    return pos;
}

struct ParseFormatResult parse_format_local_tag(uint32_t file_id, size_t count, uint8_t[_Slice] out) {
    size_t need = 14U + parse_u64_digits((uint64_t)file_id) + 1U + parse_u64_digits((uint64_t)count);
    if (out.len <= need) {
        return (struct ParseFormatResult){ .len = 0U, .ok = false };
    }
    size_t written = parse_write_local_tag_exact(file_id, count, out);
    return (struct ParseFormatResult){ .len = written, .ok = true };
}

/* ========================================================================= */
/* Stage 15b/15c: Checked Attributes/Lifetimes/Messages, Types/Declarators,  */
/*                Expressions/Initializers, Statements/Blocks/Switches,      */
/*                Local Tags, Top-Level Decls, and Whole-TU Entry.           */
/* ========================================================================= */

/* Checked pool accessors (used by host/harness inspection and OOB trap probes). */
struct ParseTypeNode parse_type_node_at(const struct ParseTypeNode[_Slice] types, uint32_t id) {
    return types[(size_t)id];
}

struct ParseExprNode parse_expr_node_at(const struct ParseExprNode[_Slice] exprs, uint32_t id) {
    return exprs[(size_t)id];
}

struct ParseStmtNode parse_stmt_node_at(const struct ParseStmtNode[_Slice] stmts, uint32_t id) {
    return stmts[(size_t)id];
}

struct ParseDeclNode parse_decl_node_at(const struct ParseDeclNode[_Slice] decls, uint32_t id) {
    return decls[(size_t)id];
}

struct ParseFieldDecl parse_field_decl_at(const struct ParseFieldDecl[_Slice] fields, uint32_t id) {
    return fields[(size_t)id];
}

struct ParseEnumVariant parse_enum_variant_at(const struct ParseEnumVariant[_Slice] variants, uint32_t id) {
    return variants[(size_t)id];
}

struct ParseSwitchCase parse_switch_case_at(const struct ParseSwitchCase[_Slice] cases, uint32_t id) {
    return cases[(size_t)id];
}

/* ---- Context initialization & result packing (non-recursive) ---- */

static void ctx_init(struct ParseCtx *ctx, struct ParsePools *pools, struct ParseInput in) {
    *ctx = (struct ParseCtx){
        .toks = pools->toks,
        .types = pools->types,
        .exprs = pools->exprs,
        .stmts = pools->stmts,
        .decls = pools->decls,
        .type_ids = pools->type_ids,
        .expr_ids = pools->expr_ids,
        .stmt_ids = pools->stmt_ids,
        .decl_ids = pools->decl_ids,
        .params = pools->params,
        .init_items = pools->init_items,
        .generic_assocs = pools->generic_assocs,
        .fields = pools->fields,
        .enum_variants = pools->enum_variants,
        .switch_cases = pools->switch_cases,
        .lifetimes = pools->lifetimes,
        .msg_parts = pools->msg_parts,
        .scratch_ids = pools->scratch_ids,
        .typedefs = pools->typedefs,
        .local_tags = pools->local_tags,
        .pos = in.pos,
        .half_closed = in.half_closed,
        .recursion_depth = in.recursion_depth,
        .recursion_limit = in.recursion_limit,
        .preset_exceeded = in.preset_exceeded,
        .local_tag_scope_head = PARSE_NONE,
        .local_tag_block_head = PARSE_NONE,
        .status = PARSE_OK,
        .grow_pool = PARSE_POOL_NONE,
        .err_kind = PARSE_ERR_NONE,
        .grow_need = 0U,
    };
}

static struct ParseResult ctx_finish(const struct ParseCtx *ctx) {
    return (struct ParseResult){
        .status = ctx->status,
        .grow_pool = ctx->grow_pool,
        .err_kind = ctx->err_kind,
        .grow_need = ctx->grow_need,
        .err_span = ctx->err_span,
        .end_pos = ctx->pos,
        .end_half_closed = ctx->half_closed,
        .types_used = ctx->types_used,
        .exprs_used = ctx->exprs_used,
        .stmts_used = ctx->stmts_used,
        .decls_used = ctx->decls_used,
        .type_ids_used = ctx->type_ids_used,
        .expr_ids_used = ctx->expr_ids_used,
        .stmt_ids_used = ctx->stmt_ids_used,
        .decl_ids_used = ctx->decl_ids_used,
        .params_used = ctx->params_used,
        .init_items_used = ctx->init_items_used,
        .generic_assocs_used = ctx->generic_assocs_used,
        .fields_used = ctx->fields_used,
        .enum_variants_used = ctx->enum_variants_used,
        .switch_cases_used = ctx->switch_cases_used,
        .lifetimes_used = ctx->lifetimes_used,
        .msg_parts_used = ctx->msg_parts_used,
        .typedefs_used = ctx->typedefs_used,
        .local_tags_used = ctx->local_tags_used,
        .final_depth = ctx->recursion_depth,
    };
}

/* ---- Slim leaf token & status helpers (never copy ParseTok onto recursive frames) ---- */

static enum ParseTokKind ctx_peek_kind(const struct ParseCtx *ctx) {
    if (ctx->toks.len == 0U) return PARSE_TOK_EOF;
    return ctx->toks[parse_peek_idx(ctx->toks.len, ctx->pos)].kind;
}

static enum ParseTokKind ctx_peek_at_kind(const struct ParseCtx *ctx, size_t off) {
    if (ctx->toks.len == 0U) return PARSE_TOK_EOF;
    return ctx->toks[parse_peek_at_idx(ctx->toks.len, ctx->pos, off)].kind;
}

static struct ParseSpan ctx_peek_span(const struct ParseCtx *ctx) {
    if (ctx->toks.len == 0U) return (struct ParseSpan){};
    return ctx->toks[parse_peek_idx(ctx->toks.len, ctx->pos)].span;
}

static struct ParseSpan ctx_peek_at_span(const struct ParseCtx *ctx, size_t off) {
    if (ctx->toks.len == 0U) return (struct ParseSpan){};
    return ctx->toks[parse_peek_at_idx(ctx->toks.len, ctx->pos, off)].span;
}

static uint32_t ctx_peek_sym(const struct ParseCtx *ctx) {
    if (ctx->toks.len == 0U) return 0U;
    return ctx->toks[parse_peek_idx(ctx->toks.len, ctx->pos)].sym;
}

static size_t ctx_advance_idx(struct ParseCtx *ctx) {
    size_t idx = parse_peek_idx(ctx->toks.len, ctx->pos);
    ctx->pos = parse_advance_idx(ctx->toks.len, ctx->pos);
    return idx;
}

static bool ctx_match(struct ParseCtx *ctx, enum ParseTokKind kind) {
    if (ctx_peek_kind(ctx) == kind) {
        (void)ctx_advance_idx(ctx);
        return true;
    }
    return false;
}

static void ctx_set_error(struct ParseCtx *ctx, enum ParseErrKind err, struct ParseSpan span) {
    if (ctx->status == PARSE_OK) {
        ctx->status = PARSE_ERROR;
        ctx->err_kind = err;
        ctx->err_span = span;
    }
}

static void ctx_need_grow(struct ParseCtx *ctx, enum ParsePoolId pool, size_t need) {
    if (ctx->status == PARSE_OK) {
        ctx->status = PARSE_GROW;
        ctx->grow_pool = pool;
        ctx->grow_need = need;
    }
}

static bool ctx_expect(struct ParseCtx *ctx, enum ParseTokKind kind, enum ParseErrKind err) {
    if (ctx->preset_exceeded) {
        if (ctx->status == PARSE_OK) ctx->status = PARSE_RECURSION_SUPPRESSED;
        return false;
    }
    if (ctx_peek_kind(ctx) == kind) {
        (void)ctx_advance_idx(ctx);
        return true;
    }
    ctx_set_error(ctx, err, ctx_peek_span(ctx));
    return false;
}

static bool ctx_expect_rbracket(struct ParseCtx *ctx, struct ParseSpan *out_span, enum ParseErrKind err) {
    struct ParseSpan sp = ctx_peek_span(ctx);
    *out_span = sp;
    if (ctx_peek_kind(ctx) != PARSE_TOK_RBRACKET2 || ctx->preset_exceeded) {
        return ctx_expect(ctx, PARSE_TOK_RBRACKET, err);
    }
    size_t idx = parse_peek_idx(ctx->toks.len, ctx->pos);
    uint64_t fval = ctx->toks[idx].int_val;
    struct ParseRBracketSplit split = parse_split_rbracket(
        sp.offset, sp.len, fval, ctx->pos, ctx->half_closed);
    out_span->offset = split.span_offset;
    out_span->len = split.span_len;
    ctx->half_closed = split.next_half_closed;
    if (split.advance) {
        (void)ctx_advance_idx(ctx);
    }
    return true;
}

static bool ctx_refuse_trailing_comma(struct ParseCtx *ctx, bool is_call_args) {
    enum ParseTrailingCommaKind kind = parse_check_trailing_comma(ctx_peek_kind(ctx), is_call_args);
    if (kind == PARSE_COMMA_OK) return true;
    ctx_set_error(ctx,
                  kind == PARSE_COMMA_CALL_ARG ? PARSE_ERR_TRAILING_COMMA_ARG : PARSE_ERR_TRAILING_COMMA_PARAM,
                  ctx_peek_span(ctx));
    return false;
}

static bool ctx_recursion_enter(struct ParseCtx *ctx, struct ParseSpan span) {
    if (ctx->preset_exceeded) {
        if (ctx->status == PARSE_OK) ctx->status = PARSE_RECURSION_SUPPRESSED;
        return false;
    }
    if (ctx->recursion_depth >= ctx->recursion_limit) {
        if (ctx->status == PARSE_OK) {
            ctx->status = PARSE_RECURSION_LIMIT;
            ctx->err_span = span;
        }
        ctx->preset_exceeded = true;
        return false;
    }
    ++ctx->recursion_depth;
    return true;
}

static void ctx_recursion_leave(struct ParseCtx *ctx) {
    --ctx->recursion_depth;
}

/* ---- Leaf pool allocators (non-recursive so node temporaries stay off recursive frames) ---- */

static bool ctx_alloc_type(struct ParseCtx *ctx, uint32_t *out_id) {
    if (ctx->types_used == PARSE_NONE || (size_t)ctx->types_used >= ctx->types.len) {
        ctx_need_grow(ctx, PARSE_POOL_TYPES, (size_t)ctx->types_used + 1U);
        return false;
    }
    uint32_t id = ctx->types_used;
    ++ctx->types_used;
    ctx->types[(size_t)id] = (struct ParseTypeNode){
        .local_tag_id = PARSE_NONE,
        .inner = PARSE_NONE,
        .expr_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_alloc_expr(struct ParseCtx *ctx, uint32_t *out_id) {
    if (ctx->exprs_used == PARSE_NONE || (size_t)ctx->exprs_used >= ctx->exprs.len) {
        ctx_need_grow(ctx, PARSE_POOL_EXPRS, (size_t)ctx->exprs_used + 1U);
        return false;
    }
    uint32_t id = ctx->exprs_used;
    ++ctx->exprs_used;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .lhs = PARSE_NONE,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_alloc_stmt(struct ParseCtx *ctx, uint32_t *out_id) {
    if (ctx->stmts_used == PARSE_NONE || (size_t)ctx->stmts_used >= ctx->stmts.len) {
        ctx_need_grow(ctx, PARSE_POOL_STMTS, (size_t)ctx->stmts_used + 1U);
        return false;
    }
    uint32_t id = ctx->stmts_used;
    ++ctx->stmts_used;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .type_id = PARSE_NONE,
        .expr0 = PARSE_NONE,
        .expr1 = PARSE_NONE,
        .stmt0 = PARSE_NONE,
        .stmt1 = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_alloc_decl(struct ParseCtx *ctx, uint32_t *out_id) {
    if (ctx->decls_used == PARSE_NONE || (size_t)ctx->decls_used >= ctx->decls.len) {
        ctx_need_grow(ctx, PARSE_POOL_DECLS, (size_t)ctx->decls_used + 1U);
        return false;
    }
    uint32_t id = ctx->decls_used;
    ++ctx->decls_used;
    ctx->decls[(size_t)id] = (struct ParseDeclNode){
        .type_id = PARSE_NONE,
        .expr_id = PARSE_NONE,
        .stmt_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_push_scratch(struct ParseCtx *ctx, uint32_t id) {
    if (ctx->scratch_used == PARSE_NONE || (size_t)ctx->scratch_used >= ctx->scratch_ids.len) {
        ctx_need_grow(ctx, PARSE_POOL_SCRATCH_IDS, (size_t)ctx->scratch_used + 1U);
        return false;
    }
    ctx->scratch_ids[(size_t)ctx->scratch_used] = id;
    ++ctx->scratch_used;
    return true;
}

static bool ctx_commit_scratch_to_type_ids(struct ParseCtx *ctx, uint32_t base,
                                           uint32_t *out_start, uint32_t *out_count) {
    uint32_t count = ctx->scratch_used - base;
    if (count == 0U) {
        *out_start = ctx->type_ids_used;
        *out_count = 0U;
        return true;
    }
    size_t used = (size_t)ctx->type_ids_used;
    size_t n = (size_t)count;
    if (n > ctx->type_ids.len || used > ctx->type_ids.len - n) {
        ctx_need_grow(ctx, PARSE_POOL_TYPE_IDS, used + n);
        return false;
    }
    for (uint32_t i = 0U; i < count; ++i) {
        ctx->type_ids[used + (size_t)i] = ctx->scratch_ids[(size_t)(base + i)];
    }
    *out_start = ctx->type_ids_used;
    *out_count = count;
    ctx->type_ids_used += count;
    return true;
}

static bool ctx_commit_scratch_to_expr_ids(struct ParseCtx *ctx, uint32_t base,
                                           uint32_t *out_start, uint32_t *out_count) {
    uint32_t count = ctx->scratch_used - base;
    if (count == 0U) {
        *out_start = ctx->expr_ids_used;
        *out_count = 0U;
        return true;
    }
    size_t used = (size_t)ctx->expr_ids_used;
    size_t n = (size_t)count;
    if (n > ctx->expr_ids.len || used > ctx->expr_ids.len - n) {
        ctx_need_grow(ctx, PARSE_POOL_EXPR_IDS, used + n);
        return false;
    }
    for (uint32_t i = 0U; i < count; ++i) {
        ctx->expr_ids[used + (size_t)i] = ctx->scratch_ids[(size_t)(base + i)];
    }
    *out_start = ctx->expr_ids_used;
    *out_count = count;
    ctx->expr_ids_used += count;
    return true;
}

static bool ctx_commit_scratch_to_stmt_ids(struct ParseCtx *ctx, uint32_t base,
                                           uint32_t *out_start, uint32_t *out_count) {
    uint32_t count = ctx->scratch_used - base;
    if (count == 0U) {
        *out_start = ctx->stmt_ids_used;
        *out_count = 0U;
        return true;
    }
    size_t used = (size_t)ctx->stmt_ids_used;
    size_t n = (size_t)count;
    if (n > ctx->stmt_ids.len || used > ctx->stmt_ids.len - n) {
        ctx_need_grow(ctx, PARSE_POOL_STMT_IDS, used + n);
        return false;
    }
    for (uint32_t i = 0U; i < count; ++i) {
        ctx->stmt_ids[used + (size_t)i] = ctx->scratch_ids[(size_t)(base + i)];
    }
    *out_start = ctx->stmt_ids_used;
    *out_count = count;
    ctx->stmt_ids_used += count;
    return true;
}

static bool ctx_push_decl_id(struct ParseCtx *ctx, uint32_t id) {
    if (ctx->decl_ids_used == PARSE_NONE || (size_t)ctx->decl_ids_used >= ctx->decl_ids.len) {
        ctx_need_grow(ctx, PARSE_POOL_DECL_IDS, (size_t)ctx->decl_ids_used + 1U);
        return false;
    }
    ctx->decl_ids[(size_t)ctx->decl_ids_used] = id;
    ++ctx->decl_ids_used;
    return true;
}

static bool ctx_push_param(struct ParseCtx *ctx, uint32_t name, uint32_t type_id,
                           struct ParseSpan span, uint32_t *out_id) {
    if (ctx->params_used == PARSE_NONE || (size_t)ctx->params_used >= ctx->params.len) {
        ctx_need_grow(ctx, PARSE_POOL_PARAMS, (size_t)ctx->params_used + 1U);
        return false;
    }
    uint32_t id = ctx->params_used;
    ++ctx->params_used;
    ctx->params[(size_t)id] = (struct ParseParamNode){
        .name = name,
        .type_id = type_id,
        .span = span,
    };
    *out_id = id;
    return true;
}

static bool ctx_push_init_item(struct ParseCtx *ctx, uint32_t field_name, uint32_t value_expr,
                               struct ParseSpan span, uint32_t *out_id) {
    if (ctx->init_items_used == PARSE_NONE || (size_t)ctx->init_items_used >= ctx->init_items.len) {
        ctx_need_grow(ctx, PARSE_POOL_INIT_ITEMS, (size_t)ctx->init_items_used + 1U);
        return false;
    }
    uint32_t id = ctx->init_items_used;
    ++ctx->init_items_used;
    ctx->init_items[(size_t)id] = (struct ParseInitItemNode){
        .field_name = field_name,
        .value_expr = value_expr,
        .span = span,
    };
    *out_id = id;
    return true;
}

static bool ctx_push_generic_assoc(struct ParseCtx *ctx, uint32_t type_id, uint32_t expr_id,
                                   struct ParseSpan span, uint32_t *out_id) {
    if (ctx->generic_assocs_used == PARSE_NONE ||
        (size_t)ctx->generic_assocs_used >= ctx->generic_assocs.len) {
        ctx_need_grow(ctx, PARSE_POOL_GENERIC_ASSOCS, (size_t)ctx->generic_assocs_used + 1U);
        return false;
    }
    uint32_t id = ctx->generic_assocs_used;
    ++ctx->generic_assocs_used;
    ctx->generic_assocs[(size_t)id] = (struct ParseGenericAssocNode){
        .type_id = type_id,
        .expr_id = expr_id,
        .span = span,
    };
    *out_id = id;
    return true;
}

static bool ctx_push_field(struct ParseCtx *ctx, uint32_t name, uint32_t type_id,
                           struct ParseSpan span, bool is_union_variant,
                           uint32_t when_variant, uint32_t counted_by,
                           uint32_t sized_by, uint32_t bit_width_expr) {
    if (ctx->fields_used == PARSE_NONE || (size_t)ctx->fields_used >= ctx->fields.len) {
        ctx_need_grow(ctx, PARSE_POOL_FIELDS, (size_t)ctx->fields_used + 1U);
        return false;
    }
    uint32_t id = ctx->fields_used;
    ++ctx->fields_used;
    ctx->fields[(size_t)id] = (struct ParseFieldDecl){
        .name = name,
        .type_id = type_id,
        .span = span,
        .is_union_variant = is_union_variant,
        .when_variant = when_variant,
        .counted_by = counted_by,
        .sized_by = sized_by,
        .bit_width_expr = bit_width_expr,
    };
    return true;
}

static bool ctx_push_enum_variant(struct ParseCtx *ctx, uint32_t name, int64_t value,
                                  struct ParseSpan span) {
    if (ctx->enum_variants_used == PARSE_NONE ||
        (size_t)ctx->enum_variants_used >= ctx->enum_variants.len) {
        ctx_need_grow(ctx, PARSE_POOL_ENUM_VARIANTS, (size_t)ctx->enum_variants_used + 1U);
        return false;
    }
    uint32_t id = ctx->enum_variants_used;
    ++ctx->enum_variants_used;
    ctx->enum_variants[(size_t)id] = (struct ParseEnumVariant){
        .name = name,
        .value = value,
        .span = span,
    };
    return true;
}

static bool ctx_push_switch_case(struct ParseCtx *ctx, bool is_default, bool fallthrough,
                                 uint32_t label_expr, uint32_t stmt_start, uint32_t stmt_count,
                                 struct ParseSpan span, uint32_t *out_id) {
    if (ctx->switch_cases_used == PARSE_NONE ||
        (size_t)ctx->switch_cases_used >= ctx->switch_cases.len) {
        ctx_need_grow(ctx, PARSE_POOL_SWITCH_CASES, (size_t)ctx->switch_cases_used + 1U);
        return false;
    }
    uint32_t id = ctx->switch_cases_used;
    ++ctx->switch_cases_used;
    ctx->switch_cases[(size_t)id] = (struct ParseSwitchCase){
        .is_default = is_default,
        .fallthrough = fallthrough,
        .label_expr = label_expr,
        .stmt_start = stmt_start,
        .stmt_count = stmt_count,
        .span = span,
    };
    *out_id = id;
    return true;
}

static bool ctx_push_lifetime(struct ParseCtx *ctx, uint32_t sym) {
    if (ctx->lifetimes_used == PARSE_NONE || (size_t)ctx->lifetimes_used >= ctx->lifetimes.len) {
        ctx_need_grow(ctx, PARSE_POOL_LIFETIMES, (size_t)ctx->lifetimes_used + 1U);
        return false;
    }
    ctx->lifetimes[(size_t)ctx->lifetimes_used] = sym;
    ++ctx->lifetimes_used;
    return true;
}

static bool ctx_push_msg_part(struct ParseCtx *ctx, uint32_t sym) {
    if (ctx->msg_parts_used == PARSE_NONE || (size_t)ctx->msg_parts_used >= ctx->msg_parts.len) {
        ctx_need_grow(ctx, PARSE_POOL_MSG_PARTS, (size_t)ctx->msg_parts_used + 1U);
        return false;
    }
    ctx->msg_parts[(size_t)ctx->msg_parts_used] = sym;
    ++ctx->msg_parts_used;
    return true;
}

static bool ctx_typedef_contains(const struct ParseCtx *ctx, uint32_t sym) {
    for (uint32_t i = 0U; i < ctx->typedefs_used; ++i) {
        if (ctx->typedefs[(size_t)i] == sym) return true;
    }
    return false;
}

static bool ctx_register_typedef(struct ParseCtx *ctx, uint32_t sym) {
    if (ctx_typedef_contains(ctx, sym)) return true;
    if (ctx->typedefs_used == PARSE_NONE || (size_t)ctx->typedefs_used >= ctx->typedefs.len) {
        ctx_need_grow(ctx, PARSE_POOL_TYPEDEFS, (size_t)ctx->typedefs_used + 1U);
        return false;
    }
    ctx->typedefs[(size_t)ctx->typedefs_used] = sym;
    ++ctx->typedefs_used;
    return true;
}

static uint32_t ctx_find_local_tag(const struct ParseCtx *ctx, uint32_t sym, uint32_t stop) {
    uint32_t cur = ctx->local_tag_scope_head;
    while (cur != stop && cur != PARSE_NONE) {
        if (ctx->local_tags[(size_t)cur].name == sym) return cur;
        cur = ctx->local_tags[(size_t)cur].prev_in_scope;
    }
    return PARSE_NONE;
}

static bool ctx_push_local_tag(struct ParseCtx *ctx, uint32_t sym, struct ParseSpan span, bool is_union) {
    if (ctx->local_tags_used == PARSE_NONE || (size_t)ctx->local_tags_used >= ctx->local_tags.len) {
        ctx_need_grow(ctx, PARSE_POOL_LOCAL_TAGS, (size_t)ctx->local_tags_used + 1U);
        return false;
    }
    uint32_t id = ctx->local_tags_used;
    ++ctx->local_tags_used;
    ctx->local_tags[(size_t)id] = (struct ParseLocalTag){
        .name = sym,
        .prev_in_scope = ctx->local_tag_scope_head,
        .span = span,
        .is_union = is_union,
    };
    ctx->local_tag_scope_head = id;
    return true;
}

/* ---- Starts-string & starts-type predicates over ParseTok ---- */

static bool ctx_starts_string(const struct ParseCtx *ctx) {
    if (ctx->toks.len == 0U) return false;
    size_t i0 = parse_peek_idx(ctx->toks.len, ctx->pos);
    if (ctx->toks[i0].kind == PARSE_TOK_STR_LIT) return true;
    if (ctx->toks[i0].kind != PARSE_TOK_IDENT) return false;
    size_t i1 = parse_peek_at_idx(ctx->toks.len, ctx->pos, 1U);
    if (ctx->toks[i1].kind != PARSE_TOK_STR_LIT || ctx->toks[i1].has_leading_space) return false;
    return ctx->toks[i0].is_string_prefix;
}

bool parse_starts_type_at(const struct ParseTok[_Slice] toks, size_t pos,
                          const uint32_t[_Slice] typedefs, size_t typedef_count) {
    if (toks.len == 0U) return false;
    size_t idx = parse_peek_idx(toks.len, pos);
    enum ParseTokKind k = toks[idx].kind;
    if (parse_starts_type_tok(k)) return true;
    if (k == PARSE_TOK_IDENT) {
        if (toks[idx].is_builtin_type || toks[idx].is_builtin_typedef) return true;
        return parse_typedef_list_contains(typedefs, typedef_count, toks[idx].sym);
    }
    return false;
}

static bool ctx_starts_type(const struct ParseCtx *ctx) {
    if (ctx->toks.len == 0U) return false;
    size_t idx = parse_peek_idx(ctx->toks.len, ctx->pos);
    enum ParseTokKind k = ctx->toks[idx].kind;
    if (parse_starts_type_tok(k)) return true;
    if (k == PARSE_TOK_IDENT) {
        if (ctx->toks[idx].is_builtin_type || ctx->toks[idx].is_builtin_typedef) return true;
        return ctx_typedef_contains(ctx, ctx->toks[idx].sym);
    }
    return false;
}

/* ---- Domain 1: Messages, Attributes, Lifetimes ---- */

static bool ctx_parse_message(struct ParseCtx *ctx, enum ParseErrKind err,
                              uint32_t *out_start, uint32_t *out_count) {
    uint32_t start = ctx->msg_parts_used;
    do {
        if (ctx_starts_string(ctx)) (void)ctx_match(ctx, PARSE_TOK_IDENT);
        uint32_t part = ctx_peek_sym(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_STR_LIT, err)) return false;
        if (!ctx_push_msg_part(ctx, part)) return false;
    } while (ctx_starts_string(ctx));
    *out_start = start;
    *out_count = ctx->msg_parts_used - start;
    return true;
}

struct ParseResult parse_message_parts(struct ParsePools *pools, struct ParseInput in) {
    struct ParseCtx ctx = {};
    ctx_init(&ctx, pools, in);
    uint32_t mstart = 0U;
    uint32_t mcount = 0U;
    (void)ctx_parse_message(&ctx, PARSE_ERR_MSG_STRING, &mstart, &mcount);
    return ctx_finish(&ctx);
}

static bool ctx_parse_attributes(struct ParseCtx *ctx, struct ParseAttrs *out, bool record_out) {
    while (ctx_match(ctx, PARSE_TOK_LBRACKET2)) {
        bool closed = false;
        bool starts = true;
        size_t depth = 0U;
        while (ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
            if (ctx_match(ctx, PARSE_TOK_RBRACKET2)) {
                closed = true;
                break;
            }
            size_t i0 = parse_peek_idx(ctx->toks.len, ctx->pos);
            if (ctx->toks[i0].kind == PARSE_TOK_IDENT &&
                ctx->toks[i0].special_ident == PARSE_IDENT_SC &&
                ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_COLON2 &&
                ctx_peek_at_kind(ctx, 2U) == PARSE_TOK_IDENT) {
                (void)ctx_advance_idx(ctx); /* sc */
                (void)ctx_advance_idx(ctx); /* :: */
                size_t ai = ctx_advance_idx(ctx);
                struct ParseSpan attr_span = ctx->toks[ai].span;
                enum ParseScAttrKind akind = ctx->toks[ai].sc_attr_kind;

                if (akind == PARSE_SC_ATTR_CELL || akind == PARSE_SC_ATTR_PACKED ||
                    akind == PARSE_SC_ATTR_FILC_EXTERN) {
                    if (ctx_peek_kind(ctx) == PARSE_TOK_LPAREN) {
                        enum ParseErrKind ek =
                            akind == PARSE_SC_ATTR_CELL ? PARSE_ERR_ATTR_CELL_NO_ARGS
                            : akind == PARSE_SC_ATTR_PACKED ? PARSE_ERR_ATTR_PACKED_NO_ARGS
                                                            : PARSE_ERR_ATTR_FILC_EXTERN_NO_ARGS;
                        ctx_set_error(ctx, ek, ctx_peek_span(ctx));
                        return false;
                    }
                    if (record_out) {
                        if (akind == PARSE_SC_ATTR_CELL) {
                            if (out->is_cell) {
                                ctx_set_error(ctx, PARSE_ERR_ATTR_DUP_CELL, attr_span);
                                return false;
                            }
                            out->is_cell = true;
                            out->cell_span = attr_span;
                        } else if (akind == PARSE_SC_ATTR_FILC_EXTERN) {
                            if (out->is_filc_extern) {
                                ctx_set_error(ctx, PARSE_ERR_ATTR_DUP_FILC_EXTERN, attr_span);
                                return false;
                            }
                            out->is_filc_extern = true;
                            out->filc_extern_span = attr_span;
                        } else {
                            out->is_packed = true;
                        }
                    }
                    continue;
                }

                if (akind == PARSE_SC_ATTR_GUARDED_BY || akind == PARSE_SC_ATTR_REQUIRES_LOCK) {
                    if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_ATTR_LOCK_LPAREN)) return false;
                    if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                        ctx_set_error(ctx, PARSE_ERR_ATTR_LOCK_IDENT, ctx_peek_span(ctx));
                        return false;
                    }
                    uint32_t arg = ctx->toks[ctx_advance_idx(ctx)].sym;
                    if (ctx_peek_kind(ctx) != PARSE_TOK_RPAREN) {
                        ctx_set_error(ctx, PARSE_ERR_ATTR_LOCK_RPAREN, ctx_peek_span(ctx));
                        return false;
                    }
                    (void)ctx_advance_idx(ctx); /* ) */
                    if (record_out) {
                        if (akind == PARSE_SC_ATTR_GUARDED_BY) {
                            if (out->guarded_by != 0U) {
                                ctx_set_error(ctx, PARSE_ERR_ATTR_DUP_GUARDED_BY, attr_span);
                                return false;
                            }
                            out->guarded_by = arg;
                            out->guarded_by_span = attr_span;
                        } else {
                            if (parse_lock_list_contains(out->requires_locks[..], out->requires_lock_count, arg)) {
                                ctx_set_error(ctx, PARSE_ERR_ATTR_DUP_REQUIRES_LOCK, attr_span);
                                return false;
                            }
                            if (!parse_check_lock_limit(out->requires_lock_count)) {
                                ctx_set_error(ctx, PARSE_ERR_ATTR_TOO_MANY_LOCKS, attr_span);
                                return false;
                            }
                            if (out->requires_lock_count == 0U) out->requires_lock_span = attr_span;
                            out->requires_locks[(size_t)out->requires_lock_count] = arg;
                            ++out->requires_lock_count;
                        }
                    }
                    continue;
                }

                if (ctx_match(ctx, PARSE_TOK_LPAREN)) {
                    if (ctx_peek_kind(ctx) == PARSE_TOK_IDENT) {
                        uint32_t arg = ctx->toks[ctx_advance_idx(ctx)].sym;
                        if (record_out) {
                            if (akind == PARSE_SC_ATTR_DROP)            out->drop_fn = arg;
                            else if (akind == PARSE_SC_ATTR_DROP_PTR)   out->drop_ptr_fn = arg;
                            else if (akind == PARSE_SC_ATTR_TAGGED_BY)  out->tagged_by = arg;
                            else if (akind == PARSE_SC_ATTR_WHEN)       out->when_variant = arg;
                            else if (akind == PARSE_SC_ATTR_COUNTED_BY) out->counted_by = arg;
                            else if (akind == PARSE_SC_ATTR_SIZED_BY)   out->sized_by = arg;
                        }
                    }
                    while (ctx_peek_kind(ctx) != PARSE_TOK_EOF && ctx_peek_kind(ctx) != PARSE_TOK_RPAREN) {
                        (void)ctx_advance_idx(ctx);
                    }
                    if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_ATTR_ARG_RPAREN)) return false;
                }
                continue;
            }

            if (starts && ctx->toks[i0].kind == PARSE_TOK_IDENT &&
                ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_LPAREN) {
                enum ParseAttrArgs arguments = ctx->toks[i0].std_attr_args;
                if (arguments == PARSE_ATTR_NOTHING) {
                    ctx_set_error(ctx, PARSE_ERR_ATTR_NO_ARGS, ctx_peek_at_span(ctx, 1U));
                    return false;
                }
                if (arguments == PARSE_ATTR_MESSAGE) {
                    (void)ctx_advance_idx(ctx);
                    (void)ctx_advance_idx(ctx); /* ( */
                    uint32_t mstart = 0U;
                    uint32_t mcount = 0U;
                    if (!ctx_parse_message(ctx, PARSE_ERR_ATTR_MSG_STRING, &mstart, &mcount)) return false;
                    if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_ATTR_MSG_RPAREN)) return false;
                    continue;
                }
            }

            enum ParseTokKind kind = ctx->toks[ctx_advance_idx(ctx)].kind;
            if (kind == PARSE_TOK_LPAREN) ++depth;
            if (kind == PARSE_TOK_RPAREN && depth != 0U) --depth;
            starts = (kind == PARSE_TOK_COMMA && depth == 0U);
        }
        if (!closed) {
            return ctx_expect(ctx, PARSE_TOK_RBRACKET2, PARSE_ERR_ATTR_CLOSE);
        }
    }
    return true;
}

static bool ctx_validate_attrs(struct ParseCtx *ctx, const struct ParseAttrs *attrs,
                               struct ParseSpan next_span, bool allow_packed,
                               bool allow_cell, bool allow_guarded_by,
                               bool allow_requires_lock, bool allow_filc_extern) {
    if (!allow_packed && attrs->is_packed) {
        ctx_set_error(ctx, PARSE_ERR_ATTR_MISPLACED_PACKED, next_span);
        return false;
    }
    enum ParseMisplacedAttr bad = parse_check_misplaced_attrs(
        attrs->is_cell, attrs->guarded_by != 0U, attrs->requires_lock_count, attrs->is_filc_extern,
        allow_cell, allow_guarded_by, allow_requires_lock, allow_filc_extern);
    switch (bad) {
        case PARSE_ATTR_OK:
            return true;
        case PARSE_ATTR_BAD_CELL:
            ctx_set_error(ctx, PARSE_ERR_ATTR_MISPLACED_CELL, attrs->cell_span);
            return false;
        case PARSE_ATTR_BAD_GUARDED_BY:
            ctx_set_error(ctx, PARSE_ERR_ATTR_MISPLACED_GUARDED_BY, attrs->guarded_by_span);
            return false;
        case PARSE_ATTR_BAD_REQUIRES_LOCK:
            ctx_set_error(ctx, PARSE_ERR_ATTR_MISPLACED_REQUIRES_LOCK, attrs->requires_lock_span);
            return false;
        case PARSE_ATTR_BAD_FILC_EXTERN:
            ctx_set_error(ctx, PARSE_ERR_ATTR_MISPLACED_FILC_EXTERN, attrs->filc_extern_span);
            return false;
    }
    return true;
}

static bool ctx_parse_lifetime_params(struct ParseCtx *ctx, bool record_lifetimes) {
    if (ctx_peek_kind(ctx) != PARSE_TOK_LT || ctx_peek_at_kind(ctx, 1U) != PARSE_TOK_LIFETIME) {
        return true;
    }
    (void)ctx_advance_idx(ctx); /* < */
    size_t count = 0U;
    while (true) {
        if (ctx_peek_kind(ctx) != PARSE_TOK_LIFETIME) {
            ctx_set_error(ctx, PARSE_ERR_LIFETIME_EXPECTED, ctx_peek_span(ctx));
            return false;
        }
        if (!parse_check_lifetime_limit(count)) {
            ctx_set_error(ctx, PARSE_ERR_LIFETIME_LIMIT, ctx_peek_span(ctx));
            return false;
        }
        uint32_t sym = ctx->toks[ctx_advance_idx(ctx)].sym;
        if (record_lifetimes) {
            if (!ctx_push_lifetime(ctx, sym)) return false;
        }
        ++count;
        if (!ctx_match(ctx, PARSE_TOK_COMMA)) break;
    }
    return ctx_expect(ctx, PARSE_TOK_GT, PARSE_ERR_LIFETIME_GT);
}

/* ---- Leaf pool & token helpers (non-recursive so slice temporaries NEVER inflate recursive -O0 frames) ---- */

static uint32_t ctx_advance_sym(struct ParseCtx *ctx) {
    size_t idx = ctx_advance_idx(ctx);
    if (ctx->toks.len == 0U) return 0U;
    return ctx->toks[idx].sym;
}

static bool ctx_tok_is_arena_alloc_call(const struct ParseCtx *ctx) {
    if (ctx->toks.len == 0U) return false;
    size_t ti = parse_peek_idx(ctx->toks.len, ctx->pos);
    return ctx->toks[ti].special_ident == PARSE_IDENT_ARENA_ALLOC &&
           ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_LPAREN;
}

static struct ParseSpan ctx_expr_span(const struct ParseCtx *ctx, uint32_t id) {
    return ctx->exprs[(size_t)id].span;
}

static struct ParseSpan ctx_type_span(const struct ParseCtx *ctx, uint32_t id) {
    return ctx->types[(size_t)id].span;
}

static bool ctx_expr_is_bare_init(const struct ParseCtx *ctx, uint32_t id) {
    bool is_init = ctx->exprs[(size_t)id].kind == PARSE_EXPR_INIT_LIST;
    return parse_generic_bare_init_rejected(is_init, is_init && ctx->exprs[(size_t)id].type_id != PARSE_NONE);
}

static void ctx_link_type_inner(struct ParseCtx *ctx, uint32_t parent_id, uint32_t child_id) {
    ctx->types[(size_t)parent_id].inner = child_id;
}

static bool ctx_make_type_typeof(struct ParseCtx *ctx, struct ParseSpan sp, bool is_const,
                                 bool is_volatile, bool is_restrict, bool unqual,
                                 uint32_t child_ty, uint32_t child_expr, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_type(ctx, &id)) return false;
    ctx->types[(size_t)id] = (struct ParseTypeNode){
        .kind = PARSE_TY_TYPEOF,
        .span = sp,
        .is_const = is_const && !unqual,
        .is_volatile = is_volatile,
        .is_restrict = is_restrict,
        .flag0 = unqual,
        .local_tag_id = PARSE_NONE,
        .inner = child_ty,
        .expr_id = child_expr,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_type_func_ptr(struct ParseCtx *ctx, uint32_t ret_ty, struct ParseSpan rp_span,
                                   bool fp_const, bool fp_volatile, bool fp_nullable, bool fp_noescape,
                                   uint32_t list_start, uint32_t list_count, uint32_t *out_id) {
    uint32_t fp = PARSE_NONE;
    if (!ctx_alloc_type(ctx, &fp)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->types[(size_t)ret_ty].span, rp_span);
    ctx->types[(size_t)fp] = (struct ParseTypeNode){
        .kind = PARSE_TY_FUNC_PTR,
        .span = sp,
        .is_const = fp_const,
        .is_volatile = fp_volatile,
        .is_nullable = fp_nullable,
        .is_noescape = fp_noescape,
        .local_tag_id = PARSE_NONE,
        .inner = ret_ty,
        .expr_id = PARSE_NONE,
        .list_start = list_start,
        .list_count = list_count,
    };
    *out_id = fp;
    return true;
}

static bool ctx_make_type_trailing_slice(struct ParseCtx *ctx, uint32_t target_id,
                                         bool is_owned, uint32_t *out_id) {
    uint32_t sl = PARSE_NONE;
    if (!ctx_alloc_type(ctx, &sl)) return false;
    struct ParseSpan sp = ctx->types[(size_t)target_id].span;
    bool c = ctx->types[(size_t)target_id].is_const;
    bool v = ctx->types[(size_t)target_id].is_volatile;
    ctx->types[(size_t)sl] = (struct ParseTypeNode){
        .kind = PARSE_TY_SLICE,
        .span = sp,
        .is_const = c,
        .is_volatile = v,
        .is_owned = is_owned,
        .local_tag_id = PARSE_NONE,
        .inner = target_id,
        .expr_id = PARSE_NONE,
    };
    *out_id = sl;
    return true;
}

static bool ctx_make_type_trailing_array(struct ParseCtx *ctx, uint32_t target_id,
                                         uint32_t len_expr, uint32_t *out_id) {
    uint32_t arr = PARSE_NONE;
    if (!ctx_alloc_type(ctx, &arr)) return false;
    struct ParseSpan sp = ctx->types[(size_t)target_id].span;
    bool c = ctx->types[(size_t)target_id].is_const;
    ctx->types[(size_t)arr] = (struct ParseTypeNode){
        .kind = PARSE_TY_ARRAY,
        .span = sp,
        .is_const = c,
        .local_tag_id = PARSE_NONE,
        .inner = target_id,
        .expr_id = len_expr,
    };
    *out_id = arr;
    return true;
}

/* Non-recursive leaf: handles prefix slice `T[_Slice]` and pointer chain `* const _Owned 'a`. */
static bool ctx_parse_prefix_slice_and_ptrs(struct ParseCtx *ctx, uint32_t *io_ty) {
    uint32_t ty = *io_ty;
    if (ctx_peek_kind(ctx) == PARSE_TOK_LBRACKET && ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_KW_SLICE) {
        struct ParseSpan lb_span = ctx_peek_span(ctx);
        (void)ctx_advance_idx(ctx);
        (void)ctx_advance_idx(ctx); /* _Slice */
        struct ParseSpan dummy = {};
        if (!ctx_expect_rbracket(ctx, &dummy, PARSE_ERR_SLICE_RBRACKET)) return false;
        uint32_t sl = PARSE_NONE;
        if (!ctx_alloc_type(ctx, &sl)) return false;
        struct ParseSpan sp = parse_span_merge(ctx->types[(size_t)ty].span, lb_span);
        bool c = ctx->types[(size_t)ty].is_const;
        bool v = ctx->types[(size_t)ty].is_volatile;
        bool owned = false;
        while (ctx_peek_kind(ctx) == PARSE_TOK_KW_OWNED ||
               ctx_peek_kind(ctx) == PARSE_TOK_KW_CONST ||
               ctx_peek_kind(ctx) == PARSE_TOK_KW_VOLATILE) {
            if (ctx_match(ctx, PARSE_TOK_KW_OWNED)) owned = true;
            if (ctx_match(ctx, PARSE_TOK_KW_CONST)) c = true;
            if (ctx_match(ctx, PARSE_TOK_KW_VOLATILE)) v = true;
        }
        ctx->types[(size_t)sl] = (struct ParseTypeNode){
            .kind = PARSE_TY_SLICE,
            .span = sp,
            .is_const = c,
            .is_volatile = v,
            .is_owned = owned,
            .local_tag_id = PARSE_NONE,
            .inner = ty,
            .expr_id = PARSE_NONE,
        };
        ty = sl;
    }

    while (ctx_match(ctx, PARSE_TOK_STAR)) {
        uint32_t ptr = PARSE_NONE;
        if (!ctx_alloc_type(ctx, &ptr)) return false;
        struct ParseSpan sp = ctx->types[(size_t)ty].span;
        bool c = false;
        bool v = false;
        bool r = false;
        bool owned = false;
        bool nullable = false;
        bool noescape = false;
        bool static_lt = false;
        uint32_t lt = 0U;
        while (true) {
            if (ctx_match(ctx, PARSE_TOK_KW_CONST))          c = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_VOLATILE))  v = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_RESTRICT))  r = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_OWNED))     owned = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_NULLABLE))  nullable = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_NOESCAPE))  noescape = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_SC_STATIC)) static_lt = true;
            else if (ctx_peek_kind(ctx) == PARSE_TOK_LIFETIME) {
                lt = ctx_advance_sym(ctx);
            } else {
                break;
            }
        }
        ctx->types[(size_t)ptr] = (struct ParseTypeNode){
            .kind = PARSE_TY_PTR,
            .span = sp,
            .is_const = c,
            .is_volatile = v,
            .is_restrict = r,
            .is_owned = owned,
            .is_nullable = nullable,
            .is_noescape = noescape,
            .is_static_lt = static_lt,
            .lifetime = lt,
            .local_tag_id = PARSE_NONE,
            .inner = ty,
            .expr_id = PARSE_NONE,
        };
        ty = ptr;
    }

    *io_ty = ty;
    return true;
}

static bool ctx_make_expr_leaf_tok(struct ParseCtx *ctx, enum ParseTokKind tk, uint32_t *out_id) {
    size_t ti = ctx_advance_idx(ctx);
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseTok t = ctx->toks[ti];
    struct ParseExprNode n = {
        .span = t.span,
        .lhs = PARSE_NONE,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    switch (tk) {
        case PARSE_TOK_INT_LIT:
            n.kind = PARSE_EXPR_INT;
            n.int_val = t.int_val;
            n.flag0 = t.int_is_unsigned;
            n.int_long_count = t.int_long_count;
            n.flag1 = t.int_is_decimal;
            break;
        case PARSE_TOK_FLOAT_LIT:
            n.kind = PARSE_EXPR_FLOAT;
            n.f64_val = t.f64_val;
            n.flag0 = t.float_is_f32;
            break;
        case PARSE_TOK_KW_TRUE:
        case PARSE_TOK_KW_FALSE:
            n.kind = PARSE_EXPR_BOOL;
            n.flag0 = (tk == PARSE_TOK_KW_TRUE);
            break;
        case PARSE_TOK_CHAR_LIT:
            n.kind = PARSE_EXPR_CHAR;
            n.int_val = t.int_val;
            break;
        case PARSE_TOK_STR_LIT:
            n.kind = PARSE_EXPR_STR;
            n.sym = t.sym;
            n.flag0 = t.str_inexact;
            break;
        case PARSE_TOK_KW_NULLPTR:
            n.kind = PARSE_EXPR_NULLPTR;
            break;
        case PARSE_TOK_IDENT:
            n.kind = PARSE_EXPR_IDENT;
            n.sym = t.sym;
            break;
        default:
            break;
    }
    ctx->exprs[(size_t)id] = n;
    *out_id = id;
    return true;
}

static bool ctx_make_expr_unary(struct ParseCtx *ctx, enum ParseTokKind op, bool is_postfix,
                                uint32_t operand, struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_UNARY,
        .op = op,
        .flag0 = is_postfix,
        .span = parse_span_merge(a, b),
        .lhs = operand,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_binary(struct ParseCtx *ctx, enum ParseTokKind op,
                                 uint32_t lhs, uint32_t rhs, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->exprs[(size_t)lhs].span, ctx->exprs[(size_t)rhs].span);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_BINARY,
        .op = op,
        .span = sp,
        .lhs = lhs,
        .rhs = rhs,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_ternary(struct ParseCtx *ctx, uint32_t cond, uint32_t then_e,
                                  uint32_t else_e, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->exprs[(size_t)cond].span, ctx->exprs[(size_t)else_e].span);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_TERNARY,
        .span = sp,
        .lhs = cond,
        .rhs = then_e,
        .extra = else_e,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_call(struct ParseCtx *ctx, uint32_t callee, uint32_t list_start,
                               uint32_t list_count, struct ParseSpan rp_span, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->exprs[(size_t)callee].span, rp_span);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_CALL,
        .span = sp,
        .lhs = callee,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
        .list_start = list_start,
        .list_count = list_count,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_member(struct ParseCtx *ctx, uint32_t base, uint32_t field,
                                 bool is_arrow, struct ParseSpan fspan, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->exprs[(size_t)base].span, fspan);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_MEMBER,
        .flag0 = is_arrow,
        .span = sp,
        .sym = field,
        .lhs = base,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_index(struct ParseCtx *ctx, uint32_t base, uint32_t index,
                                struct ParseSpan rb_span, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->exprs[(size_t)base].span, rb_span);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_INDEX,
        .span = sp,
        .lhs = base,
        .rhs = index,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_subslice(struct ParseCtx *ctx, uint32_t base, uint32_t lo,
                                   uint32_t hi, struct ParseSpan rb_span, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(ctx->exprs[(size_t)base].span, rb_span);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_SUBSLICE,
        .span = sp,
        .lhs = base,
        .rhs = lo,
        .extra = hi,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_cast_like(struct ParseCtx *ctx, enum ParseExprKind kind, uint32_t ty,
                                    uint32_t operand, struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = kind,
        .span = parse_span_merge(a, b),
        .lhs = operand,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = ty,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_type_query(struct ParseCtx *ctx, uint32_t ty, bool alignment,
                                     struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_TYPE_QUERY,
        .flag0 = alignment,
        .span = parse_span_merge(a, b),
        .lhs = PARSE_NONE,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = ty,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_sizeof(struct ParseCtx *ctx, uint32_t sub, struct ParseSpan a, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    struct ParseSpan sp = parse_span_merge(a, ctx->exprs[(size_t)sub].span);
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_SIZEOF_EXPR,
        .span = sp,
        .lhs = sub,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_take(struct ParseCtx *ctx, uint32_t place,
                               struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_TAKE,
        .span = parse_span_merge(a, b),
        .lhs = place,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_arena_alloc(struct ParseCtx *ctx, uint32_t aname, uint32_t aty,
                                      struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_ARENA_ALLOC,
        .span = parse_span_merge(a, b),
        .sym = aname,
        .lhs = PARSE_NONE,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = aty,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_init_list(struct ParseCtx *ctx, uint32_t cast_ty, uint32_t list_start,
                                    uint32_t list_count, struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_INIT_LIST,
        .span = parse_span_merge(a, b),
        .lhs = PARSE_NONE,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = cast_ty,
        .list_start = list_start,
        .list_count = list_count,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_expr_generic(struct ParseCtx *ctx, uint32_t control, uint32_t list_start,
                                  uint32_t list_count, struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = PARSE_EXPR_GENERIC,
        .span = parse_span_merge(a, b),
        .lhs = control,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
        .list_start = list_start,
        .list_count = list_count,
    };
    *out_id = id;
    return true;
}

/* ---- Forward declarations for mutually recursive Type & Expr parsers ---- */

static bool ctx_parse_assign(struct ParseCtx *ctx, uint32_t *out_id);
static bool ctx_parse_type_with_declarator(struct ParseCtx *ctx, uint32_t *out_id,
                                           uint32_t *out_name, bool want_name);

/* ---- Domain 2: Types & Declarators ---- */

/* Non-recursive leaf for all non-typeof base types; returns 0=error, 1=done,
 * 2=saw typeof/typeof_unqual (with qualifiers and span populated for caller). */
static uint8_t ctx_parse_base_type_leaf(struct ParseCtx *ctx, uint32_t *out_id,
                                        struct ParseSpan *out_typeof_span,
                                        bool *out_const, bool *out_volatile,
                                        bool *out_restrict, bool *out_unqual) {
    struct ParseSpan start = ctx_peek_span(ctx);
    bool is_const = false;
    bool is_constexpr = false;
    bool is_volatile = false;
    bool is_restrict = false;
    struct ParsePrimFlags pflags = {};
    uint32_t named = PARSE_NONE;

    while (true) {
        enum ParseTokKind tk = ctx_peek_kind(ctx);
        if (tk == PARSE_TOK_KW_AUTO) {
            struct ParseSpan sp = ctx_peek_span(ctx);
            (void)ctx_advance_idx(ctx);
            uint32_t id = PARSE_NONE;
            if (!ctx_alloc_type(ctx, &id)) return 0U;
            ctx->types[(size_t)id] = (struct ParseTypeNode){
                .kind = PARSE_TY_AUTO,
                .span = sp,
                .is_const = is_const,
                .is_volatile = is_volatile,
                .is_restrict = is_restrict,
                .is_constexpr = is_constexpr,
                .local_tag_id = PARSE_NONE,
                .inner = PARSE_NONE,
                .expr_id = PARSE_NONE,
            };
            *out_id = id;
            return 1U;
        } else if (tk == PARSE_TOK_KW_TYPEOF || tk == PARSE_TOK_KW_TYPEOF_UNQUAL) {
            *out_unqual = (tk == PARSE_TOK_KW_TYPEOF_UNQUAL);
            *out_typeof_span = ctx_peek_span(ctx);
            *out_const = is_const;
            *out_volatile = is_volatile;
            *out_restrict = is_restrict;
            (void)ctx_advance_idx(ctx);
            return 2U;
        } else if (tk == PARSE_TOK_KW_BITINT) {
            struct ParseSpan sp = ctx_peek_span(ctx);
            (void)ctx_advance_idx(ctx);
            if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_BITINT_LPAREN)) return 0U;
            if (ctx_peek_kind(ctx) != PARSE_TOK_INT_LIT) {
                ctx_set_error(ctx, PARSE_ERR_BITINT_WIDTH_EXPECTED, ctx_peek_span(ctx));
                return 0U;
            }
            size_t wi = ctx_advance_idx(ctx);
            uint64_t width_val = ctx->toks[wi].int_val;
            struct ParseSpan width_span = ctx->toks[wi].span;
            if (!parse_bitint_valid(width_val, pflags.saw_unsigned)) {
                ctx_set_error(ctx, PARSE_ERR_BITINT_WIDTH_INVALID, width_span);
                return 0U;
            }
            if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_BITINT_RPAREN)) return 0U;
            uint32_t id = PARSE_NONE;
            if (!ctx_alloc_type(ctx, &id)) return 0U;
            ctx->types[(size_t)id] = (struct ParseTypeNode){
                .kind = PARSE_TY_BITINT,
                .span = parse_span_merge(start, sp),
                .is_const = is_const,
                .is_volatile = is_volatile,
                .is_restrict = is_restrict,
                .bitint_bits = (uint32_t)width_val,
                .flag0 = pflags.saw_unsigned,
                .local_tag_id = PARSE_NONE,
                .inner = PARSE_NONE,
                .expr_id = PARSE_NONE,
            };
            *out_id = id;
            return 1U;
        } else if (tk == PARSE_TOK_KW_ALIGNAS) {
            ctx_set_error(ctx, PARSE_ERR_ALIGNAS_UNSUPPORTED, ctx_peek_span(ctx));
            return 0U;
        } else if (tk == PARSE_TOK_KW_CONST || tk == PARSE_TOK_KW_CONSTEXPR) {
            is_const = true;
            if (tk == PARSE_TOK_KW_CONSTEXPR) is_constexpr = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_VOLATILE) {
            is_volatile = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_RESTRICT) {
            is_restrict = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_UNSIGNED) {
            pflags.saw_unsigned = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_SIGNED) {
            pflags.saw_signed = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_SHORT) {
            pflags.saw_short = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_LONG) {
            if (pflags.long_count < 2U) ++pflags.long_count;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_INT) {
            pflags.saw_int = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_CHAR) {
            pflags.saw_char = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_BOOL) {
            pflags.saw_bool = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_VOID) {
            pflags.saw_void = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_FLOAT) {
            pflags.saw_float = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_DOUBLE) {
            pflags.saw_double = true;
            (void)ctx_advance_idx(ctx);
        } else if (tk == PARSE_TOK_KW_STRUCT || tk == PARSE_TOK_KW_UNION || tk == PARSE_TOK_KW_ENUM) {
            (void)ctx_advance_idx(ctx);
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_TAG_NAME, ctx_peek_span(ctx));
                return 0U;
            }
            size_t ti = ctx_advance_idx(ctx);
            uint32_t tag_sym = ctx->toks[ti].sym;
            struct ParseSpan tag_span = ctx->toks[ti].span;
            bool is_struct_tag = (tk == PARSE_TOK_KW_STRUCT);
            bool is_union_tag = (tk == PARSE_TOK_KW_UNION);
            bool is_enum_tag = (tk == PARSE_TOK_KW_ENUM);
            bool is_local_tag = false;
            uint32_t local_tag_id = ctx_find_local_tag(ctx, tag_sym, PARSE_NONE);
            if (local_tag_id != PARSE_NONE) {
                if (is_enum_tag || ctx->local_tags[(size_t)local_tag_id].is_union != is_union_tag) {
                    ctx_set_error(ctx, PARSE_ERR_TAG_KIND_CONFLICT, tag_span);
                    return 0U;
                }
                is_local_tag = true;
            }
            if (!ctx_alloc_type(ctx, &named)) return 0U;
            ctx->types[(size_t)named] = (struct ParseTypeNode){
                .kind = PARSE_TY_NAMED,
                .span = parse_span_merge(start, tag_span),
                .sym = tag_sym,
                .is_local_tag = is_local_tag,
                .local_tag_id = local_tag_id,
                .flag0 = is_struct_tag,
                .flag1 = is_union_tag,
                .flag2 = is_enum_tag,
                .inner = PARSE_NONE,
                .expr_id = PARSE_NONE,
            };
            if (tk == PARSE_TOK_KW_STRUCT) {
                if (!ctx_parse_lifetime_params(ctx, false)) return 0U;
            }
            break;
        } else if (tk == PARSE_TOK_IDENT && named == PARSE_NONE &&
                   !pflags.saw_int && !pflags.saw_char && !pflags.saw_bool && !pflags.saw_void &&
                   !pflags.saw_float && !pflags.saw_double && !pflags.saw_unsigned && !pflags.saw_signed &&
                   !pflags.saw_short && pflags.long_count == 0U) {
            size_t ti = parse_peek_idx(ctx->toks.len, ctx->pos);
            struct ParseTok t = ctx->toks[ti];
            if (t.is_builtin_type) {
                (void)ctx_advance_idx(ctx);
                if (!ctx_alloc_type(ctx, &named)) return 0U;
                ctx->types[(size_t)named] = (struct ParseTypeNode){
                    .kind = PARSE_TY_PRIM,
                    .span = parse_span_merge(start, t.span),
                    .prim = t.builtin_prim,
                    .local_tag_id = PARSE_NONE,
                    .inner = PARSE_NONE,
                    .expr_id = PARSE_NONE,
                };
                break;
            }
            if (t.is_builtin_typedef || ctx_typedef_contains(ctx, t.sym)) {
                (void)ctx_advance_idx(ctx);
                if (!ctx_alloc_type(ctx, &named)) return 0U;
                ctx->types[(size_t)named] = (struct ParseTypeNode){
                    .kind = PARSE_TY_NAMED,
                    .span = parse_span_merge(start, t.span),
                    .sym = t.sym,
                    .local_tag_id = PARSE_NONE,
                    .inner = PARSE_NONE,
                    .expr_id = PARSE_NONE,
                };
                break;
            }
            break;
        } else {
            break;
        }
    }

    while (true) {
        if (ctx_match(ctx, PARSE_TOK_KW_CONST)) is_const = true;
        else if (ctx_match(ctx, PARSE_TOK_KW_VOLATILE)) is_volatile = true;
        else if (ctx_match(ctx, PARSE_TOK_KW_RESTRICT)) is_restrict = true;
        else break;
    }

    if (named != PARSE_NONE) {
        struct ParseTypeNode n = ctx->types[(size_t)named];
        n.is_const = is_const;
        n.is_constexpr = is_constexpr;
        n.is_volatile = is_volatile;
        n.is_restrict = is_restrict;
        ctx->types[(size_t)named] = n;
        *out_id = named;
        return 1U;
    }

    struct ParsePrimResult resolved = parse_resolve_prim(pflags);
    if (!resolved.found) {
        ctx_set_error(ctx, PARSE_ERR_TYPE_SPECIFIER, start);
        return 0U;
    }

    uint32_t ty = PARSE_NONE;
    if (!ctx_alloc_type(ctx, &ty)) return 0U;
    ctx->types[(size_t)ty] = (struct ParseTypeNode){
        .kind = PARSE_TY_PRIM,
        .span = start,
        .is_const = is_const,
        .is_constexpr = is_constexpr,
        .is_volatile = is_volatile,
        .is_restrict = is_restrict,
        .prim = resolved.prim,
        .local_tag_id = PARSE_NONE,
        .inner = PARSE_NONE,
        .expr_id = PARSE_NONE,
    };
    *out_id = ty;
    return 1U;
}

/* Slim recursive wrapper for typeof / typeof_unqual. */
static bool ctx_parse_base_type(struct ParseCtx *ctx, uint32_t *out_id) {
    struct ParseSpan sp = {};
    bool is_const = false;
    bool is_volatile = false;
    bool is_restrict = false;
    bool unqual = false;
    uint8_t step = ctx_parse_base_type_leaf(ctx, out_id, &sp, &is_const, &is_volatile, &is_restrict, &unqual);
    if (step != 2U) return step == 1U;

    if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_TYPEOF_LPAREN)) return false;
    uint32_t child_ty = PARSE_NONE;
    uint32_t child_expr = PARSE_NONE;
    if (ctx_starts_type(ctx)) {
        uint32_t unused = 0U;
        if (!ctx_parse_type_with_declarator(ctx, &child_ty, &unused, false)) return false;
    } else {
        if (!ctx_parse_assign(ctx, &child_expr)) return false;
    }
    if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_TYPEOF_RPAREN)) return false;
    return ctx_make_type_typeof(ctx, sp, is_const, is_volatile, is_restrict, unqual, child_ty, child_expr, out_id);
}

static bool ctx_parse_type_with_declarator(struct ParseCtx *ctx, uint32_t *out_id,
                                           uint32_t *out_name, bool want_name) {
    if (!ctx_recursion_enter(ctx, ctx_peek_span(ctx))) return false;

    uint32_t ty = PARSE_NONE;
    bool ok = ctx_parse_base_type(ctx, &ty) && ctx_parse_prefix_slice_and_ptrs(ctx, &ty);
    if (!ok) {
        ctx_recursion_leave(ctx);
        return false;
    }

    /* Function pointer declarator: `Ret (*[quals] [name])(ParamTypes...)` */
    if (ctx_peek_kind(ctx) == PARSE_TOK_LPAREN && ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_STAR) {
        (void)ctx_advance_idx(ctx); /* ( */
        (void)ctx_advance_idx(ctx); /* * */
        bool fp_const = false;
        bool fp_volatile = false;
        bool fp_nullable = false;
        bool fp_noescape = false;
        while (true) {
            if (ctx_match(ctx, PARSE_TOK_KW_CONST))         fp_const = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_VOLATILE)) fp_volatile = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_NULLABLE)) fp_nullable = true;
            else if (ctx_match(ctx, PARSE_TOK_KW_NOESCAPE)) fp_noescape = true;
            else break;
        }
        if (want_name) {
            *out_name = 0U;
            if (ctx_peek_kind(ctx) == PARSE_TOK_IDENT) *out_name = ctx_advance_sym(ctx);
        }
        if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_FUNCPTR_RPAREN) ||
            !ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_FUNCPTR_PARAMS_LPAREN)) {
            ctx_recursion_leave(ctx);
            return false;
        }

        uint32_t scratch_base = ctx->scratch_used;
        if (ctx_peek_kind(ctx) == PARSE_TOK_KW_VOID && ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_RPAREN) {
            (void)ctx_advance_idx(ctx);
        } else if (ctx_peek_kind(ctx) != PARSE_TOK_RPAREN) {
            while (ctx_peek_kind(ctx) != PARSE_TOK_RPAREN && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
                struct ParseSpan pspan = ctx_peek_span(ctx);
                uint32_t pt = PARSE_NONE;
                uint32_t dummy_name = 0U;
                uint32_t pid = PARSE_NONE;
                if (!ctx_parse_type_with_declarator(ctx, &pt, &dummy_name, true) ||
                    !ctx_push_param(ctx, dummy_name, pt, pspan, &pid) ||
                    !ctx_push_scratch(ctx, pid)) {
                    ctx->scratch_used = scratch_base;
                    ctx_recursion_leave(ctx);
                    return false;
                }
                if (!ctx_match(ctx, PARSE_TOK_COMMA)) break;
                if (!ctx_refuse_trailing_comma(ctx, false)) {
                    ctx->scratch_used = scratch_base;
                    ctx_recursion_leave(ctx);
                    return false;
                }
            }
        }
        struct ParseSpan rp_span = ctx_peek_span(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_FUNCPTR_PARAMS_RPAREN)) {
            ctx->scratch_used = scratch_base;
            ctx_recursion_leave(ctx);
            return false;
        }
        uint32_t list_start = 0U;
        uint32_t list_count = 0U;
        ok = ctx_commit_scratch_to_type_ids(ctx, scratch_base, &list_start, &list_count);
        ctx->scratch_used = scratch_base;
        if (ok) {
            ok = ctx_make_type_func_ptr(ctx, ty, rp_span, fp_const, fp_volatile, fp_nullable, fp_noescape,
                                        list_start, list_count, out_id);
        }
        ctx_recursion_leave(ctx);
        return ok;
    }

    if (want_name) {
        *out_name = 0U;
        if (ctx_peek_kind(ctx) == PARSE_TOK_IDENT) *out_name = ctx_advance_sym(ctx);
    }

    /* Trailing array or slice brackets: `int a[10]` or `int s[_Slice]`. */
    uint32_t parent_id = PARSE_NONE;
    uint32_t target_id = ty;
    while (ctx_match(ctx, PARSE_TOK_LBRACKET)) {
        uint32_t node_id = PARSE_NONE;
        if (ctx_match(ctx, PARSE_TOK_KW_SLICE)) {
            struct ParseSpan dummy = {};
            if (!ctx_expect_rbracket(ctx, &dummy, PARSE_ERR_SLICE_RBRACKET)) {
                ctx_recursion_leave(ctx);
                return false;
            }
            bool owned = ctx_match(ctx, PARSE_TOK_KW_OWNED);
            if (!ctx_make_type_trailing_slice(ctx, target_id, owned, &node_id)) {
                ctx_recursion_leave(ctx);
                return false;
            }
        } else {
            uint32_t len_expr = PARSE_NONE;
            if (ctx_peek_kind(ctx) != PARSE_TOK_RBRACKET) {
                if (!ctx_parse_assign(ctx, &len_expr)) {
                    ctx_recursion_leave(ctx);
                    return false;
                }
            }
            struct ParseSpan dummy = {};
            if (!ctx_expect_rbracket(ctx, &dummy, PARSE_ERR_ARRAY_RBRACKET) ||
                !ctx_make_type_trailing_array(ctx, target_id, len_expr, &node_id)) {
                ctx_recursion_leave(ctx);
                return false;
            }
        }
        if (parent_id == PARSE_NONE) ty = node_id;
        else ctx_link_type_inner(ctx, parent_id, node_id);
        parent_id = node_id;
    }

    *out_id = ty;
    ctx_recursion_leave(ctx);
    return true;
}

/* ---- Domain 3: Expressions & Initializers (slim single-pointer recursive frames) ---- */

static bool ctx_parse_init_list(struct ParseCtx *ctx, uint32_t cast_type_id,
                                struct ParseSpan start, uint32_t *out_id) {
    if (!ctx_expect(ctx, PARSE_TOK_LBRACE, PARSE_ERR_INIT_LBRACE)) return false;

    uint32_t scratch_base = ctx->scratch_used;
    while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
        struct ParseSpan item_span = ctx_peek_span(ctx);
        uint32_t field_name = 0U;
        if (ctx_match(ctx, PARSE_TOK_DOT)) {
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_INIT_FIELD_NAME, ctx_peek_span(ctx));
                ctx->scratch_used = scratch_base;
                return false;
            }
            field_name = ctx_advance_sym(ctx);
            if (!ctx_expect(ctx, PARSE_TOK_EQ, PARSE_ERR_INIT_EQ)) {
                ctx->scratch_used = scratch_base;
                return false;
            }
        }
        uint32_t val_id = PARSE_NONE;
        uint32_t iid = PARSE_NONE;
        if (!ctx_parse_assign(ctx, &val_id) ||
            !ctx_push_init_item(ctx, field_name, val_id, item_span, &iid) ||
            !ctx_push_scratch(ctx, iid)) {
            ctx->scratch_used = scratch_base;
            return false;
        }
        if (!ctx_match(ctx, PARSE_TOK_COMMA)) break;
    }

    struct ParseSpan rb_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_INIT_RBRACE)) {
        ctx->scratch_used = scratch_base;
        return false;
    }

    uint32_t list_start = 0U;
    uint32_t list_count = 0U;
    bool committed = ctx_commit_scratch_to_expr_ids(ctx, scratch_base, &list_start, &list_count);
    ctx->scratch_used = scratch_base;
    if (!committed) return false;
    return ctx_make_expr_init_list(ctx, cast_type_id, list_start, list_count, start, rb_span, out_id);
}

static bool ctx_parse_generic(struct ParseCtx *ctx, uint32_t *out_id) {
    struct ParseSpan start_span = ctx_peek_span(ctx);
    (void)ctx_advance_idx(ctx); /* _Generic */
    if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_GENERIC_LPAREN)) return false;
    uint32_t control = PARSE_NONE;
    if (!ctx_parse_assign(ctx, &control)) return false;
    if (!ctx_expect(ctx, PARSE_TOK_COMMA, PARSE_ERR_GENERIC_COMMA)) return false;
    if (ctx_expr_is_bare_init(ctx, control)) {
        ctx_set_error(ctx, PARSE_ERR_GENERIC_CONTROL, ctx_expr_span(ctx, control));
        return false;
    }

    uint32_t scratch_base = ctx->scratch_used;
    do {
        struct ParseSpan aspan = ctx_peek_span(ctx);
        uint32_t ty_id = PARSE_NONE;
        if (!ctx_match(ctx, PARSE_TOK_KW_DEFAULT)) {
            uint32_t unused = 0U;
            if (!ctx_parse_type_with_declarator(ctx, &ty_id, &unused, false)) {
                ctx->scratch_used = scratch_base;
                return false;
            }
        }
        uint32_t val_id = PARSE_NONE;
        if (!ctx_expect(ctx, PARSE_TOK_COLON, PARSE_ERR_GENERIC_COLON) ||
            !ctx_parse_assign(ctx, &val_id)) {
            ctx->scratch_used = scratch_base;
            return false;
        }
        if (ctx_expr_is_bare_init(ctx, val_id)) {
            ctx_set_error(ctx, PARSE_ERR_GENERIC_ASSOC_EXPR, ctx_expr_span(ctx, val_id));
            ctx->scratch_used = scratch_base;
            return false;
        }
        uint32_t aid = PARSE_NONE;
        if (!ctx_push_generic_assoc(ctx, ty_id, val_id, aspan, &aid) ||
            !ctx_push_scratch(ctx, aid)) {
            ctx->scratch_used = scratch_base;
            return false;
        }
    } while (ctx_match(ctx, PARSE_TOK_COMMA));

    struct ParseSpan end_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_GENERIC_RPAREN)) {
        ctx->scratch_used = scratch_base;
        return false;
    }

    uint32_t list_start = 0U;
    uint32_t list_count = 0U;
    bool committed = ctx_commit_scratch_to_expr_ids(ctx, scratch_base, &list_start, &list_count);
    ctx->scratch_used = scratch_base;
    if (!committed) return false;
    return ctx_make_expr_generic(ctx, control, list_start, list_count, start_span, end_span, out_id);
}

static bool ctx_parse_primary(struct ParseCtx *ctx, uint32_t *out_id);

static bool ctx_parse_nested_primary(struct ParseCtx *ctx, uint32_t *out_id) {
    if (!ctx_recursion_enter(ctx, ctx_peek_span(ctx))) return false;
    bool ok = ctx_parse_primary(ctx, out_id);
    ctx_recursion_leave(ctx);
    return ok;
}

static bool ctx_parse_primary(struct ParseCtx *ctx, uint32_t *out_id) {
    enum ParseTokKind tk = ctx_peek_kind(ctx);
    if (tk == PARSE_TOK_INT_LIT || tk == PARSE_TOK_FLOAT_LIT ||
        tk == PARSE_TOK_KW_TRUE || tk == PARSE_TOK_KW_FALSE ||
        tk == PARSE_TOK_CHAR_LIT || tk == PARSE_TOK_STR_LIT ||
        tk == PARSE_TOK_KW_NULLPTR) {
        return ctx_make_expr_leaf_tok(ctx, tk, out_id);
    }
    if (tk == PARSE_TOK_IDENT) {
        if (ctx_tok_is_arena_alloc_call(ctx)) {
            struct ParseSpan start_span = ctx_peek_span(ctx);
            (void)ctx_advance_idx(ctx); /* arena_alloc */
            (void)ctx_advance_idx(ctx); /* ( */
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_ARENA_ALLOC_NAME, ctx_peek_span(ctx));
                return false;
            }
            uint32_t aname = ctx_advance_sym(ctx);
            if (!ctx_expect(ctx, PARSE_TOK_COMMA, PARSE_ERR_ARENA_ALLOC_COMMA)) return false;
            uint32_t aty = PARSE_NONE;
            uint32_t unused = 0U;
            if (!ctx_parse_type_with_declarator(ctx, &aty, &unused, false)) return false;
            struct ParseSpan rp_span = ctx_peek_span(ctx);
            if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_ARENA_ALLOC_RPAREN)) return false;
            return ctx_make_expr_arena_alloc(ctx, aname, aty, start_span, rp_span, out_id);
        }
        return ctx_make_expr_leaf_tok(ctx, tk, out_id);
    }
    if (tk == PARSE_TOK_LPAREN) {
        struct ParseSpan lp_span = ctx_peek_span(ctx);
        (void)ctx_advance_idx(ctx);
        if (ctx_starts_type(ctx)) {
            uint32_t ty = PARSE_NONE;
            uint32_t unused = 0U;
            if (!ctx_parse_type_with_declarator(ctx, &ty, &unused, false)) return false;
            if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_TYPE_RPAREN)) return false;
            if (ctx_peek_kind(ctx) == PARSE_TOK_LBRACE) {
                return ctx_parse_init_list(ctx, ty, lp_span, out_id);
            }
            uint32_t operand = PARSE_NONE;
            if (!ctx_parse_nested_primary(ctx, &operand)) return false;
            return ctx_make_expr_cast_like(ctx, PARSE_EXPR_CAST, ty, operand,
                                           lp_span, ctx_expr_span(ctx, operand), out_id);
        }
        uint32_t inner = PARSE_NONE;
        if (!ctx_parse_assign(ctx, &inner)) return false;
        if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_EXPR_RPAREN)) return false;
        *out_id = inner;
        return true;
    }
    if (tk == PARSE_TOK_LBRACE) {
        return ctx_parse_init_list(ctx, PARSE_NONE, ctx_peek_span(ctx), out_id);
    }
    if (tk == PARSE_TOK_KW_GENERIC) {
        return ctx_parse_generic(ctx, out_id);
    }
    if (tk == PARSE_TOK_KW_TAKE) {
        struct ParseSpan start_span = ctx_peek_span(ctx);
        (void)ctx_advance_idx(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_TAKE_LPAREN)) return false;
        uint32_t place = PARSE_NONE;
        if (!ctx_parse_assign(ctx, &place)) return false;
        struct ParseSpan rp_span = ctx_peek_span(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_TAKE_RPAREN)) return false;
        return ctx_make_expr_take(ctx, place, start_span, rp_span, out_id);
    }
    if (tk == PARSE_TOK_KW_BIT_CAST) {
        struct ParseSpan start_span = ctx_peek_span(ctx);
        (void)ctx_advance_idx(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_BITCAST_LPAREN)) return false;
        uint32_t target = PARSE_NONE;
        uint32_t unused = 0U;
        if (!ctx_parse_type_with_declarator(ctx, &target, &unused, false)) return false;
        if (!ctx_expect(ctx, PARSE_TOK_COMMA, PARSE_ERR_BITCAST_COMMA)) return false;
        uint32_t val = PARSE_NONE;
        if (!ctx_parse_assign(ctx, &val)) return false;
        struct ParseSpan rp_span = ctx_peek_span(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_BITCAST_RPAREN)) return false;
        return ctx_make_expr_cast_like(ctx, PARSE_EXPR_BIT_CAST, target, val, start_span, rp_span, out_id);
    }
    ctx_set_error(ctx, PARSE_ERR_EXPECTED_EXPR, ctx_peek_span(ctx));
    return false;
}

static bool ctx_omitted_bound(struct ParseCtx *ctx, enum ParseExprKind kind, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_expr(ctx, &id)) return false;
    ctx->exprs[(size_t)id] = (struct ParseExprNode){
        .kind = kind,
        .span = ctx_peek_span(ctx),
        .flag1 = (kind == PARSE_EXPR_INT),
        .lhs = PARSE_NONE,
        .rhs = PARSE_NONE,
        .extra = PARSE_NONE,
        .type_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_parse_suffixes(struct ParseCtx *ctx, uint32_t expr, uint32_t *out_id) {
    while (true) {
        enum ParseTokKind tk = ctx_peek_kind(ctx);
        if (ctx_match(ctx, PARSE_TOK_LPAREN)) {
            uint32_t scratch_base = ctx->scratch_used;
            while (ctx_peek_kind(ctx) != PARSE_TOK_RPAREN && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
                uint32_t arg = PARSE_NONE;
                if (!ctx_parse_assign(ctx, &arg) || !ctx_push_scratch(ctx, arg)) {
                    ctx->scratch_used = scratch_base;
                    return false;
                }
                if (!ctx_match(ctx, PARSE_TOK_COMMA)) break;
                if (!ctx_refuse_trailing_comma(ctx, true)) {
                    ctx->scratch_used = scratch_base;
                    return false;
                }
            }
            struct ParseSpan rp_span = ctx_peek_span(ctx);
            if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_CALL_RPAREN)) {
                ctx->scratch_used = scratch_base;
                return false;
            }
            uint32_t list_start = 0U;
            uint32_t list_count = 0U;
            bool committed = ctx_commit_scratch_to_expr_ids(ctx, scratch_base, &list_start, &list_count);
            ctx->scratch_used = scratch_base;
            if (!committed || !ctx_make_expr_call(ctx, expr, list_start, list_count, rp_span, &expr)) {
                return false;
            }
        } else if (ctx_match(ctx, PARSE_TOK_LBRACKET)) {
            uint32_t first = PARSE_NONE;
            if (ctx_peek_kind(ctx) == PARSE_TOK_DOTDOT) {
                if (!ctx_omitted_bound(ctx, PARSE_EXPR_INT, &first)) return false;
            } else {
                if (!ctx_parse_assign(ctx, &first)) return false;
            }
            if (ctx_match(ctx, PARSE_TOK_DOTDOT)) {
                enum ParseTokKind after = ctx_peek_kind(ctx);
                bool open = (after == PARSE_TOK_RBRACKET || after == PARSE_TOK_RBRACKET2);
                uint32_t hi = PARSE_NONE;
                if (open) {
                    if (!ctx_omitted_bound(ctx, PARSE_EXPR_SIZEOF_EXPR, &hi)) return false;
                } else {
                    if (!ctx_parse_assign(ctx, &hi)) return false;
                }
                struct ParseSpan rb = {};
                if (!ctx_expect_rbracket(ctx, &rb, PARSE_ERR_SUBSLICE_RBRACKET) ||
                    !ctx_make_expr_subslice(ctx, expr, first, hi, rb, &expr)) return false;
            } else {
                struct ParseSpan rb = {};
                if (!ctx_expect_rbracket(ctx, &rb, PARSE_ERR_INDEX_RBRACKET) ||
                    !ctx_make_expr_index(ctx, expr, first, rb, &expr)) return false;
            }
        } else if (tk == PARSE_TOK_DOT || tk == PARSE_TOK_ARROW) {
            (void)ctx_advance_idx(ctx);
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_MEMBER_FIELD, ctx_peek_span(ctx));
                return false;
            }
            struct ParseSpan fspan = ctx_peek_span(ctx);
            uint32_t fsym = ctx_advance_sym(ctx);
            if (!ctx_make_expr_member(ctx, expr, fsym, tk == PARSE_TOK_ARROW, fspan, &expr)) return false;
        } else if (tk == PARSE_TOK_PLUSPLUS || tk == PARSE_TOK_MINUSMINUS) {
            struct ParseSpan op_span = ctx_peek_span(ctx);
            (void)ctx_advance_idx(ctx);
            if (!ctx_make_expr_unary(ctx, tk, true, expr, ctx_expr_span(ctx, expr), op_span, &expr)) return false;
        } else {
            break;
        }
    }
    *out_id = expr;
    return true;
}

static bool ctx_parse_unary(struct ParseCtx *ctx, uint32_t *out_id);

static bool ctx_parse_nested_unary(struct ParseCtx *ctx, uint32_t *out_id) {
    if (!ctx_recursion_enter(ctx, ctx_peek_span(ctx))) return false;
    bool ok = ctx_parse_unary(ctx, out_id);
    ctx_recursion_leave(ctx);
    return ok;
}

static bool ctx_parse_unary(struct ParseCtx *ctx, uint32_t *out_id) {
    enum ParseTokKind tk = ctx_peek_kind(ctx);
    struct ParseSpan start_span = ctx_peek_span(ctx);

    if (tk == PARSE_TOK_KW_SIZEOF || tk == PARSE_TOK_KW_ALIGNOF) {
        bool alignment = (tk == PARSE_TOK_KW_ALIGNOF);
        (void)ctx_advance_idx(ctx);
        if (ctx_peek_kind(ctx) == PARSE_TOK_LPAREN && ctx_peek_at_kind(ctx, 1U) != PARSE_TOK_EOF) {
            size_t saved_pos = ctx->pos;
            size_t saved_hc = ctx->half_closed;
            (void)ctx_advance_idx(ctx);
            if (ctx_starts_type(ctx)) {
                uint32_t ty = PARSE_NONE;
                uint32_t unused = 0U;
                bool ty_ok = ctx_parse_type_with_declarator(ctx, &ty, &unused, false);
                struct ParseSpan rp_span = ctx_peek_span(ctx);
                if (ty_ok && ctx_expect(ctx, PARSE_TOK_RPAREN,
                                        alignment ? PARSE_ERR_ALIGNOF_TYPE_RPAREN : PARSE_ERR_SIZEOF_TYPE_RPAREN)) {
                    if (!alignment && ctx_peek_kind(ctx) == PARSE_TOK_LBRACE) {
                        uint32_t init = PARSE_NONE;
                        uint32_t lit = PARSE_NONE;
                        if (!ctx_parse_init_list(ctx, ty, rp_span, &init) ||
                            !ctx_parse_suffixes(ctx, init, &lit)) return false;
                        return ctx_make_expr_sizeof(ctx, lit, start_span, out_id);
                    }
                    return ctx_make_expr_type_query(ctx, ty, alignment, start_span, rp_span, out_id);
                }
                return false;
            }
            ctx->pos = saved_pos;
            ctx->half_closed = saved_hc;
        }
        if (alignment) {
            ctx_set_error(ctx, PARSE_ERR_ALIGNOF_REQUIRES_TYPE, ctx_peek_span(ctx));
            return false;
        }
        uint32_t sub = PARSE_NONE;
        if (!ctx_parse_nested_unary(ctx, &sub)) return false;
        return ctx_make_expr_sizeof(ctx, sub, start_span, out_id);
    }

    if (parse_is_unary_prefix_tok(tk)) {
        (void)ctx_advance_idx(ctx);
        uint32_t operand = PARSE_NONE;
        if (!ctx_parse_nested_unary(ctx, &operand)) return false;
        return ctx_make_expr_unary(ctx, tk, false, operand, start_span, ctx_expr_span(ctx, operand), out_id);
    }

    /* Cast expression `(Type) unary` or compound literal `(Type){ ... }` */
    if (tk == PARSE_TOK_LPAREN) {
        size_t saved_pos = ctx->pos;
        size_t saved_hc = ctx->half_closed;
        (void)ctx_advance_idx(ctx);
        if (ctx_starts_type(ctx)) {
            uint32_t ty = PARSE_NONE;
            uint32_t unused = 0U;
            if (!ctx_parse_type_with_declarator(ctx, &ty, &unused, false)) return false;
            if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_CAST_RPAREN)) return false;
            if (ctx_peek_kind(ctx) == PARSE_TOK_LBRACE) {
                uint32_t init = PARSE_NONE;
                if (!ctx_parse_init_list(ctx, ty, start_span, &init)) return false;
                return ctx_parse_suffixes(ctx, init, out_id);
            }
            uint32_t operand = PARSE_NONE;
            if (!ctx_parse_nested_unary(ctx, &operand)) return false;
            return ctx_make_expr_cast_like(ctx, PARSE_EXPR_CAST, ty, operand,
                                           start_span, ctx_expr_span(ctx, operand), out_id);
        }
        ctx->pos = saved_pos;
        ctx->half_closed = saved_hc;
    }

    uint32_t prim = PARSE_NONE;
    if (!ctx_parse_primary(ctx, &prim)) return false;
    return ctx_parse_suffixes(ctx, prim, out_id);
}

static bool ctx_parse_binary(struct ParseCtx *ctx, int32_t min_prec, uint32_t *out_id) {
    uint32_t lhs = PARSE_NONE;
    if (!ctx_parse_unary(ctx, &lhs)) return false;

    while (true) {
        enum ParseTokKind op = ctx_peek_kind(ctx);
        int32_t prec = parse_binop_prec(op);
        if (prec < min_prec || prec == 0) break;
        (void)ctx_advance_idx(ctx);
        uint32_t rhs = PARSE_NONE;
        if (!ctx_parse_binary(ctx, prec + 1, &rhs) ||
            !ctx_make_expr_binary(ctx, op, lhs, rhs, &lhs)) return false;
    }
    *out_id = lhs;
    return true;
}

static bool ctx_parse_assign(struct ParseCtx *ctx, uint32_t *out_id) {
    if (!ctx_recursion_enter(ctx, ctx_peek_span(ctx))) return false;

    uint32_t lhs = PARSE_NONE;
    if (!ctx_parse_binary(ctx, 1, &lhs)) {
        ctx_recursion_leave(ctx);
        return false;
    }

    if (ctx_match(ctx, PARSE_TOK_QUESTION)) {
        uint32_t then_e = PARSE_NONE;
        uint32_t else_e = PARSE_NONE;
        bool ok = ctx_parse_assign(ctx, &then_e) &&
                  ctx_expect(ctx, PARSE_TOK_COLON, PARSE_ERR_TERNARY_COLON) &&
                  ctx_parse_assign(ctx, &else_e) &&
                  ctx_make_expr_ternary(ctx, lhs, then_e, else_e, out_id);
        ctx_recursion_leave(ctx);
        return ok;
    }

    enum ParseTokKind op = ctx_peek_kind(ctx);
    if (parse_is_assign_tok(op)) {
        (void)ctx_advance_idx(ctx);
        uint32_t rhs = PARSE_NONE;
        bool ok = ctx_parse_assign(ctx, &rhs) &&
                  ctx_make_expr_binary(ctx, op, lhs, rhs, out_id);
        ctx_recursion_leave(ctx);
        return ok;
    }

    *out_id = lhs;
    ctx_recursion_leave(ctx);
    return true;
}

/* ========================================================================= */
/* Domain 4: Statements, Blocks, Switches & Nested Local-Tag Scoping         */
/* ========================================================================= */

/* Non-recursive leaf helpers for statement construction and token inspection
 * (keep ParseStmtNode, ParseAttrs, and ParseTok off recursive stack frames). */

static struct ParseSpan ctx_stmt_span(const struct ParseCtx *ctx, uint32_t id) {
    return ctx->stmts[(size_t)id].span;
}

static bool ctx_type_is_const(const struct ParseCtx *ctx, uint32_t ty_id) {
    return ctx->types[(size_t)ty_id].is_const;
}

static bool ctx_is_local_record_fwd(const struct ParseCtx *ctx) {
    return parse_is_local_record_fwd(ctx_peek_kind(ctx), ctx_peek_at_kind(ctx, 1U), ctx_peek_at_kind(ctx, 2U));
}

static bool ctx_is_fallthrough_attr(const struct ParseCtx *ctx) {
    if (ctx_peek_kind(ctx) != PARSE_TOK_LBRACKET2) return false;
    size_t i1 = parse_peek_at_idx(ctx->toks.len, ctx->pos, 1U);
    return ctx->toks[i1].kind == PARSE_TOK_IDENT &&
           ctx->toks[i1].special_ident == PARSE_IDENT_FALLTHROUGH &&
           ctx_peek_at_kind(ctx, 2U) == PARSE_TOK_RBRACKET2;
}

static uint32_t ctx_tok_sym(const struct ParseCtx *ctx, size_t idx) {
    if (ctx->toks.len == 0U) return 0U;
    return ctx->toks[idx].sym;
}

static enum ParseSpecialIdent ctx_tok_special_ident(const struct ParseCtx *ctx, size_t idx) {
    if (ctx->toks.len == 0U) return PARSE_IDENT_NONE;
    return ctx->toks[idx].special_ident;
}

static bool ctx_parse_stmt_attrs(struct ParseCtx *ctx) {
    if (ctx_peek_kind(ctx) != PARSE_TOK_LBRACKET2) return true;
    struct ParseAttrs sattrs = {};
    if (!ctx_parse_attributes(ctx, &sattrs, true)) return false;
    return ctx_validate_attrs(ctx, &sattrs, ctx_peek_span(ctx), false, false, false, false, false);
}

static bool ctx_make_stmt_block(struct ParseCtx *ctx, uint32_t list_start, uint32_t list_count,
                                struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_BLOCK,
        .span = parse_span_merge(a, b),
        .type_id = PARSE_NONE,
        .expr0 = PARSE_NONE,
        .expr1 = PARSE_NONE,
        .stmt0 = PARSE_NONE,
        .stmt1 = PARSE_NONE,
        .list_start = list_start,
        .list_count = list_count,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_var(struct ParseCtx *ctx, uint32_t name, uint32_t ty, uint32_t init,
                              bool is_static, struct ParseSpan a, struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    bool is_const = ctx_type_is_const(ctx, ty);
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_VAR,
        .flag0 = is_const,
        .flag1 = is_static,
        .span = parse_span_merge(a, b),
        .sym = name,
        .type_id = ty,
        .expr0 = init,
        .expr1 = PARSE_NONE,
        .stmt0 = PARSE_NONE,
        .stmt1 = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_expr(struct ParseCtx *ctx, uint32_t expr, struct ParseSpan a,
                               struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_EXPR,
        .span = parse_span_merge(a, b),
        .type_id = PARSE_NONE,
        .expr0 = expr,
        .expr1 = PARSE_NONE,
        .stmt0 = PARSE_NONE,
        .stmt1 = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_if(struct ParseCtx *ctx, uint32_t cond, uint32_t then_br, uint32_t else_br,
                             struct ParseSpan start, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    struct ParseSpan end_sp = else_br != PARSE_NONE ? ctx_stmt_span(ctx, else_br) : ctx_stmt_span(ctx, then_br);
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_IF,
        .span = parse_span_merge(start, end_sp),
        .type_id = PARSE_NONE,
        .expr0 = cond,
        .expr1 = PARSE_NONE,
        .stmt0 = then_br,
        .stmt1 = else_br,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_loop(struct ParseCtx *ctx, enum ParseStmtKind kind, uint32_t cond, uint32_t body,
                               struct ParseSpan start, struct ParseSpan end_sp, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = kind,
        .span = parse_span_merge(start, end_sp),
        .type_id = PARSE_NONE,
        .expr0 = cond,
        .expr1 = PARSE_NONE,
        .stmt0 = body,
        .stmt1 = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_for(struct ParseCtx *ctx, uint32_t init, uint32_t cond, uint32_t step,
                              uint32_t body, struct ParseSpan start, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    struct ParseSpan end_sp = ctx_stmt_span(ctx, body);
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_FOR,
        .span = parse_span_merge(start, end_sp),
        .type_id = PARSE_NONE,
        .expr0 = cond,
        .expr1 = step,
        .stmt0 = init,
        .stmt1 = body,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_simple(struct ParseCtx *ctx, enum ParseStmtKind kind, uint32_t sym,
                                 uint32_t expr0, uint32_t stmt0, struct ParseSpan a,
                                 struct ParseSpan b, uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = kind,
        .span = parse_span_merge(a, b),
        .sym = sym,
        .type_id = PARSE_NONE,
        .expr0 = expr0,
        .expr1 = PARSE_NONE,
        .stmt0 = stmt0,
        .stmt1 = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_switch(struct ParseCtx *ctx, uint32_t cond, uint32_t list_start,
                                 uint32_t list_count, struct ParseSpan a, struct ParseSpan b,
                                 uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_SWITCH,
        .span = parse_span_merge(a, b),
        .type_id = PARSE_NONE,
        .expr0 = cond,
        .expr1 = PARSE_NONE,
        .stmt0 = PARSE_NONE,
        .stmt1 = PARSE_NONE,
        .list_start = list_start,
        .list_count = list_count,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_stmt_static_assert(struct ParseCtx *ctx, uint32_t cond, uint32_t msg_start,
                                        uint32_t msg_count, struct ParseSpan a, struct ParseSpan b,
                                        uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_stmt(ctx, &id)) return false;
    ctx->stmts[(size_t)id] = (struct ParseStmtNode){
        .kind = PARSE_STMT_STATIC_ASSERT,
        .span = parse_span_merge(a, b),
        .type_id = PARSE_NONE,
        .expr0 = cond,
        .expr1 = PARSE_NONE,
        .stmt0 = PARSE_NONE,
        .stmt1 = PARSE_NONE,
        .list_start = msg_start,
        .list_count = msg_count,
    };
    *out_id = id;
    return true;
}

static bool ctx_parse_local_tag_fwd(struct ParseCtx *ctx, uint32_t *out_id) {
    struct ParseSpan kind_span = ctx_peek_span(ctx);
    bool is_union = (ctx_peek_kind(ctx) == PARSE_TOK_KW_UNION);
    (void)ctx_advance_idx(ctx); /* struct/union */
    struct ParseSpan name_span = ctx_peek_span(ctx);
    uint32_t name_sym = ctx_advance_sym(ctx);
    struct ParseSpan semi_span = ctx_peek_span(ctx);
    (void)ctx_advance_idx(ctx); /* ; */

    uint32_t prior = ctx_find_local_tag(ctx, name_sym, ctx->local_tag_block_head);
    if (prior != PARSE_NONE && ctx->local_tags[(size_t)prior].is_union != is_union) {
        ctx_set_error(ctx, PARSE_ERR_LOCAL_TAG_CONFLICT, name_span);
        return false;
    }
    if (prior == PARSE_NONE) {
        if (!ctx_push_local_tag(ctx, name_sym, name_span, is_union)) return false;
    }
    return ctx_make_stmt_block(ctx, 0U, 0U, kind_span, semi_span, out_id);
}

static bool ctx_parse_static_assert(struct ParseCtx *ctx, uint32_t *out_cond,
                                    uint32_t *out_msg_start, uint32_t *out_msg_count,
                                    struct ParseSpan *out_end) {
    *out_msg_start = 0U;
    *out_msg_count = 0U;
    if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_SA_LPAREN)) return false;
    if (!ctx_parse_assign(ctx, out_cond)) return false;
    if (ctx_match(ctx, PARSE_TOK_COMMA)) {
        if (!ctx_parse_message(ctx, PARSE_ERR_SA_MSG_STRING, out_msg_start, out_msg_count)) return false;
    }
    if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_SA_RPAREN)) return false;
    *out_end = ctx_peek_span(ctx);
    return ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_SA_SEMI);
}

static bool ctx_parse_var_decl(struct ParseCtx *ctx, bool require_semi, uint32_t *out_id) {
    struct ParseSpan start = ctx_peek_span(ctx);
    bool is_static = ctx_match(ctx, PARSE_TOK_KW_STATIC);
    uint32_t ty = PARSE_NONE;
    uint32_t name = 0U;
    if (!ctx_parse_type_with_declarator(ctx, &ty, &name, true)) return false;
    if (name == 0U) {
        ctx_set_error(ctx, PARSE_ERR_VAR_NAME, ctx_peek_span(ctx));
        return false;
    }
    uint32_t init = PARSE_NONE;
    if (ctx_match(ctx, PARSE_TOK_EQ)) {
        if (!ctx_parse_assign(ctx, &init)) return false;
    }
    struct ParseSpan end_span = ctx_peek_span(ctx);
    if (require_semi && !ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_VAR_SEMI)) return false;
    return ctx_make_stmt_var(ctx, name, ty, init, is_static, start, end_span, out_id);
}

static bool ctx_parse_stmt(struct ParseCtx *ctx, uint32_t *out_id);

static bool ctx_parse_block(struct ParseCtx *ctx, uint32_t *out_id) {
    struct ParseSpan lb_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_LBRACE, PARSE_ERR_INIT_LBRACE)) return false;

    uint32_t outer_block = ctx->local_tag_block_head;
    ctx->local_tag_block_head = ctx->local_tag_scope_head;
    uint32_t scratch_base = ctx->scratch_used;
    bool ok = true;

    while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
        size_t before = ctx->pos;
        uint32_t st = PARSE_NONE;
        bool item_ok = ctx_is_local_record_fwd(ctx)
            ? ctx_parse_local_tag_fwd(ctx, &st)
            : ctx_parse_stmt(ctx, &st);
        if (!item_ok || ctx->pos <= before) {
            if (item_ok && ctx->status == PARSE_OK) {
                ctx_set_error(ctx, PARSE_ERR_NO_PROGRESS, ctx_peek_span(ctx));
            }
            ok = false;
            break;
        }
        if (!ctx_push_scratch(ctx, st)) {
            ok = false;
            break;
        }
    }

    struct ParseSpan rb_span = ctx_peek_span(ctx);
    ctx->local_tag_scope_head = ctx->local_tag_block_head;
    ctx->local_tag_block_head = outer_block;

    if (ok) {
        ok = ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_INIT_RBRACE);
    }
    uint32_t list_start = 0U;
    uint32_t list_count = 0U;
    if (ok) {
        ok = ctx_commit_scratch_to_stmt_ids(ctx, scratch_base, &list_start, &list_count);
    }
    ctx->scratch_used = scratch_base;
    if (!ok) return false;
    return ctx_make_stmt_block(ctx, list_start, list_count, lb_span, rb_span, out_id);
}

static bool ctx_parse_switch(struct ParseCtx *ctx, struct ParseSpan start_span, uint32_t *out_id) {
    if (!ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_SWITCH_LPAREN)) return false;
    uint32_t cond = PARSE_NONE;
    if (!ctx_parse_assign(ctx, &cond)) return false;
    if (!ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_SWITCH_RPAREN)) return false;
    if (!ctx_expect(ctx, PARSE_TOK_LBRACE, PARSE_ERR_SWITCH_LBRACE)) return false;

    uint32_t outer_block = ctx->local_tag_block_head;
    ctx->local_tag_block_head = ctx->local_tag_scope_head;
    uint32_t cases_base = ctx->scratch_used;
    bool ok = true;

    while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
        struct ParseSpan cspan = ctx_peek_span(ctx);
        bool is_default = false;
        bool fallthrough = false;
        uint32_t label = PARSE_NONE;

        if (ctx_match(ctx, PARSE_TOK_KW_CASE)) {
            if (!ctx_parse_assign(ctx, &label) ||
                !ctx_expect(ctx, PARSE_TOK_COLON, PARSE_ERR_CASE_COLON)) {
                ok = false;
                break;
            }
        } else if (ctx_match(ctx, PARSE_TOK_KW_DEFAULT)) {
            is_default = true;
            if (!ctx_expect(ctx, PARSE_TOK_COLON, PARSE_ERR_DEFAULT_COLON)) {
                ok = false;
                break;
            }
        } else {
            ctx_set_error(ctx, PARSE_ERR_SWITCH_LABEL, ctx_peek_span(ctx));
            ok = false;
            break;
        }

        uint32_t stmts_base = ctx->scratch_used;
        while (ctx_peek_kind(ctx) != PARSE_TOK_KW_CASE &&
               ctx_peek_kind(ctx) != PARSE_TOK_KW_DEFAULT &&
               ctx_peek_kind(ctx) != PARSE_TOK_RBRACE &&
               ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
            if (ctx_is_fallthrough_attr(ctx)) {
                struct ParseSpan marker = ctx_peek_span(ctx);
                (void)ctx_advance_idx(ctx); /* [[ */
                (void)ctx_advance_idx(ctx); /* fallthrough */
                (void)ctx_advance_idx(ctx); /* ]] */
                if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_FALLTHROUGH_SEMI)) {
                    ok = false;
                    break;
                }
                enum ParseTokKind next = ctx_peek_kind(ctx);
                if (next != PARSE_TOK_KW_CASE && next != PARSE_TOK_KW_DEFAULT) {
                    ctx_set_error(ctx, PARSE_ERR_FALLTHROUGH_PLACE, marker);
                    ok = false;
                    break;
                }
                fallthrough = true;
                break;
            }
            size_t before = ctx->pos;
            uint32_t st = PARSE_NONE;
            bool item_ok = ctx_is_local_record_fwd(ctx)
                ? ctx_parse_local_tag_fwd(ctx, &st)
                : ctx_parse_stmt(ctx, &st);
            if (!item_ok || ctx->pos <= before) {
                if (item_ok && ctx->status == PARSE_OK) {
                    ctx_set_error(ctx, PARSE_ERR_NO_PROGRESS, ctx_peek_span(ctx));
                }
                ok = false;
                break;
            }
            if (!ctx_push_scratch(ctx, st)) {
                ok = false;
                break;
            }
        }

        uint32_t stmt_start = 0U;
        uint32_t stmt_count = 0U;
        if (ok) {
            ok = ctx_commit_scratch_to_stmt_ids(ctx, stmts_base, &stmt_start, &stmt_count);
        }
        ctx->scratch_used = stmts_base;
        if (!ok) break;

        uint32_t cid = PARSE_NONE;
        if (!ctx_push_switch_case(ctx, is_default, fallthrough, label, stmt_start, stmt_count, cspan, &cid) ||
            !ctx_push_scratch(ctx, cid)) {
            ok = false;
            break;
        }
    }

    struct ParseSpan rb_span = ctx_peek_span(ctx);
    ctx->local_tag_scope_head = ctx->local_tag_block_head;
    ctx->local_tag_block_head = outer_block;

    if (ok) {
        ok = ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_SWITCH_RBRACE);
    }
    uint32_t case_start = 0U;
    uint32_t case_count = 0U;
    if (ok) {
        ok = ctx_commit_scratch_to_stmt_ids(ctx, cases_base, &case_start, &case_count);
    }
    ctx->scratch_used = cases_base;
    if (!ok) return false;
    return ctx_make_stmt_switch(ctx, cond, case_start, case_count, start_span, rb_span, out_id);
}

static bool ctx_parse_stmt(struct ParseCtx *ctx, uint32_t *out_id) {
    if (!ctx_recursion_enter(ctx, ctx_peek_span(ctx))) return false;

    bool ok = false;
    if (ctx_parse_stmt_attrs(ctx)) {
        enum ParseTokKind tk = ctx_peek_kind(ctx);
        struct ParseSpan start = ctx_peek_span(ctx);

        if (tk == PARSE_TOK_LBRACE) {
            ok = ctx_parse_block(ctx, out_id);
        } else if (tk == PARSE_TOK_KW_STATIC_ASSERT) {
            (void)ctx_advance_idx(ctx);
            uint32_t cond = PARSE_NONE;
            uint32_t mstart = 0U;
            uint32_t mcount = 0U;
            struct ParseSpan end_sp = {};
            ok = ctx_parse_static_assert(ctx, &cond, &mstart, &mcount, &end_sp) &&
                 ctx_make_stmt_static_assert(ctx, cond, mstart, mcount, start, end_sp, out_id);
        } else if (tk == PARSE_TOK_KW_ARENA) {
            (void)ctx_advance_idx(ctx);
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_ARENA_NAME, ctx_peek_span(ctx));
            } else {
                size_t ai = ctx_advance_idx(ctx);
                uint32_t aname = ctx_tok_sym(ctx, ai);
                enum ParseSpecialIdent aop = ctx_tok_special_ident(ctx, ai);
                if (ctx_peek_kind(ctx) == PARSE_TOK_IDENT &&
                    (aop == PARSE_IDENT_RESET || aop == PARSE_IDENT_FREE)) {
                    uint32_t name = ctx_advance_sym(ctx);
                    struct ParseSpan end_sp = ctx_peek_span(ctx);
                    enum ParseStmtKind sk = aop == PARSE_IDENT_RESET ? PARSE_STMT_ARENA_RESET : PARSE_STMT_ARENA_FREE;
                    ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_ARENA_OP_SEMI) &&
                         ctx_make_stmt_simple(ctx, sk, name, PARSE_NONE, PARSE_NONE, start, end_sp, out_id);
                } else {
                    uint32_t body = PARSE_NONE;
                    ok = ctx_parse_block(ctx, &body) &&
                         ctx_make_stmt_simple(ctx, PARSE_STMT_ARENA, aname, PARSE_NONE, body,
                                              start, ctx_stmt_span(ctx, body), out_id);
                }
            }
        } else if (tk == PARSE_TOK_KW_SWITCH) {
            (void)ctx_advance_idx(ctx);
            ok = ctx_parse_switch(ctx, start, out_id);
        } else if (tk == PARSE_TOK_KW_IF) {
            (void)ctx_advance_idx(ctx);
            uint32_t cond = PARSE_NONE;
            uint32_t then_br = PARSE_NONE;
            uint32_t else_br = PARSE_NONE;
            if (ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_IF_LPAREN) &&
                ctx_parse_assign(ctx, &cond) &&
                ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_IF_RPAREN) &&
                ctx_parse_stmt(ctx, &then_br)) {
                bool else_ok = true;
                if (ctx_match(ctx, PARSE_TOK_KW_ELSE)) {
                    else_ok = ctx_parse_stmt(ctx, &else_br);
                }
                ok = else_ok && ctx_make_stmt_if(ctx, cond, then_br, else_br, start, out_id);
            }
        } else if (tk == PARSE_TOK_KW_DO) {
            (void)ctx_advance_idx(ctx);
            uint32_t body = PARSE_NONE;
            uint32_t cond = PARSE_NONE;
            if (ctx_parse_stmt(ctx, &body) &&
                ctx_expect(ctx, PARSE_TOK_KW_WHILE, PARSE_ERR_DO_WHILE_KW) &&
                ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_WHILE_LPAREN) &&
                ctx_parse_assign(ctx, &cond) &&
                ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_DO_WHILE_RPAREN)) {
                struct ParseSpan end_sp = ctx_peek_span(ctx);
                ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_DO_WHILE_SEMI) &&
                     ctx_make_stmt_loop(ctx, PARSE_STMT_DO_WHILE, cond, body, start, end_sp, out_id);
            }
        } else if (tk == PARSE_TOK_KW_WHILE) {
            (void)ctx_advance_idx(ctx);
            uint32_t cond = PARSE_NONE;
            uint32_t body = PARSE_NONE;
            ok = ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_WHILE_LPAREN) &&
                 ctx_parse_assign(ctx, &cond) &&
                 ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_WHILE_RPAREN) &&
                 ctx_parse_stmt(ctx, &body) &&
                 ctx_make_stmt_loop(ctx, PARSE_STMT_WHILE, cond, body, start, ctx_stmt_span(ctx, body), out_id);
        } else if (tk == PARSE_TOK_KW_FOR) {
            (void)ctx_advance_idx(ctx);
            uint32_t init = PARSE_NONE;
            uint32_t cond = PARSE_NONE;
            uint32_t step = PARSE_NONE;
            uint32_t body = PARSE_NONE;
            if (ctx_expect(ctx, PARSE_TOK_LPAREN, PARSE_ERR_FOR_LPAREN)) {
                bool init_ok = true;
                if (ctx_peek_kind(ctx) != PARSE_TOK_SEMI) {
                    if (ctx_starts_type(ctx)) {
                        init_ok = ctx_parse_var_decl(ctx, true, &init);
                    } else {
                        uint32_t ie = PARSE_NONE;
                        init_ok = ctx_parse_assign(ctx, &ie) &&
                                  ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_FOR_INIT_SEMI) &&
                                  ctx_make_stmt_expr(ctx, ie, ctx_expr_span(ctx, ie), ctx_expr_span(ctx, ie), &init);
                    }
                } else {
                    (void)ctx_advance_idx(ctx);
                }
                bool cond_ok = init_ok;
                if (cond_ok && ctx_peek_kind(ctx) != PARSE_TOK_SEMI) {
                    cond_ok = ctx_parse_assign(ctx, &cond);
                }
                bool step_ok = cond_ok && ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_FOR_COND_SEMI);
                if (step_ok && ctx_peek_kind(ctx) != PARSE_TOK_RPAREN) {
                    step_ok = ctx_parse_assign(ctx, &step);
                }
                ok = step_ok &&
                     ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_FOR_RPAREN) &&
                     ctx_parse_stmt(ctx, &body) &&
                     ctx_make_stmt_for(ctx, init, cond, step, body, start, out_id);
            }
        } else if (tk == PARSE_TOK_KW_RETURN) {
            (void)ctx_advance_idx(ctx);
            uint32_t val = PARSE_NONE;
            bool val_ok = true;
            if (ctx_peek_kind(ctx) != PARSE_TOK_SEMI) {
                val_ok = ctx_parse_assign(ctx, &val);
            }
            if (val_ok) {
                struct ParseSpan semi_sp = ctx_peek_span(ctx);
                ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_RETURN_SEMI) &&
                     ctx_make_stmt_simple(ctx, PARSE_STMT_RETURN, 0U, val, PARSE_NONE, start, semi_sp, out_id);
            }
        } else if (tk == PARSE_TOK_KW_BREAK) {
            (void)ctx_advance_idx(ctx);
            struct ParseSpan semi_sp = ctx_peek_span(ctx);
            ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_BREAK_SEMI) &&
                 ctx_make_stmt_simple(ctx, PARSE_STMT_BREAK, 0U, PARSE_NONE, PARSE_NONE, start, semi_sp, out_id);
        } else if (tk == PARSE_TOK_KW_CONTINUE) {
            (void)ctx_advance_idx(ctx);
            struct ParseSpan semi_sp = ctx_peek_span(ctx);
            ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_CONTINUE_SEMI) &&
                 ctx_make_stmt_simple(ctx, PARSE_STMT_CONTINUE, 0U, PARSE_NONE, PARSE_NONE, start, semi_sp, out_id);
        } else if (tk == PARSE_TOK_KW_GOTO) {
            (void)ctx_advance_idx(ctx);
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_GOTO_LABEL, ctx_peek_span(ctx));
            } else {
                struct ParseSpan lbl_sp = ctx_peek_span(ctx);
                uint32_t lbl = ctx_advance_sym(ctx);
                ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_GOTO_SEMI) &&
                     ctx_make_stmt_simple(ctx, PARSE_STMT_GOTO, lbl, PARSE_NONE, PARSE_NONE, start, lbl_sp, out_id);
            }
        } else if (tk == PARSE_TOK_KW_DEFER) {
            (void)ctx_advance_idx(ctx);
            uint32_t body = PARSE_NONE;
            ok = ctx_parse_stmt(ctx, &body) &&
                 ctx_make_stmt_simple(ctx, PARSE_STMT_DEFER, 0U, PARSE_NONE, body,
                                      start, ctx_stmt_span(ctx, body), out_id);
        } else if (tk == PARSE_TOK_IDENT && ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_COLON) {
            uint32_t lbl = ctx_advance_sym(ctx);
            (void)ctx_advance_idx(ctx); /* : */
            uint32_t inner = PARSE_NONE;
            ok = ctx_parse_stmt(ctx, &inner) &&
                 ctx_make_stmt_simple(ctx, PARSE_STMT_LABEL, lbl, PARSE_NONE, inner,
                                      start, ctx_stmt_span(ctx, inner), out_id);
        } else if (tk == PARSE_TOK_KW_STATIC || ctx_starts_type(ctx)) {
            ok = ctx_parse_var_decl(ctx, true, out_id);
        } else {
            uint32_t e = PARSE_NONE;
            if (ctx_parse_assign(ctx, &e)) {
                struct ParseSpan semi_sp = ctx_peek_span(ctx);
                ok = ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_EXPR_SEMI) &&
                     ctx_make_stmt_expr(ctx, e, ctx_expr_span(ctx, e), semi_sp, out_id);
            }
        }
    }

    ctx_recursion_leave(ctx);
    return ok;
}

/* ========================================================================= */
/* Domain 5: Top-Level Declarations & Whole-TU Checked Entry                 */
/* ========================================================================= */

static bool ctx_make_decl_record(struct ParseCtx *ctx, uint32_t name, struct ParseSpan a,
                                 struct ParseSpan b, bool is_union, bool is_forward,
                                 const struct ParseAttrs *attrs, uint32_t field_start,
                                 uint32_t field_count, uint32_t lt_start, uint32_t lt_count,
                                 uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_decl(ctx, &id)) return false;
    ctx->decls[(size_t)id] = (struct ParseDeclNode){
        .kind = PARSE_DECL_STRUCT,
        .flag0 = is_union,
        .flag1 = is_forward,
        .flag2 = is_forward ? false : attrs->is_cell,
        .flag3 = is_forward ? false : attrs->is_packed,
        .span = parse_span_merge(a, b),
        .name = name,
        .type_id = PARSE_NONE,
        .expr_id = PARSE_NONE,
        .stmt_id = PARSE_NONE,
        .sym0 = is_forward ? 0U : attrs->tagged_by,
        .sym1 = is_forward ? 0U : attrs->drop_fn,
        .sym2 = is_forward ? 0U : attrs->drop_ptr_fn,
        .list_start = field_start,
        .list_count = field_count,
        .lt_start = lt_start,
        .lt_count = lt_count,
    };
    *out_id = id;
    return true;
}

static bool ctx_parse_record_decl(struct ParseCtx *ctx, bool is_union, struct ParseSpan start,
                                  const struct ParseAttrs *attrs, uint32_t *out_id) {
    if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
        ctx_set_error(ctx, PARSE_ERR_RECORD_NAME, ctx_peek_span(ctx));
        return false;
    }
    uint32_t name = ctx_advance_sym(ctx);
    uint32_t lt_start = ctx->lifetimes_used;
    if (!ctx_parse_lifetime_params(ctx, true)) return false;
    uint32_t lt_count = ctx->lifetimes_used - lt_start;

    struct ParseSpan semi_span = ctx_peek_span(ctx);
    if (ctx_match(ctx, PARSE_TOK_SEMI)) {
        if (!ctx_validate_attrs(ctx, attrs, (struct ParseSpan){}, true, false, false, false, false)) {
            return false;
        }
        if (!parse_record_fwd_attrs_ok(attrs->is_cell, attrs->is_packed, attrs->tagged_by != 0U,
                                       attrs->drop_fn != 0U, attrs->drop_ptr_fn != 0U, (size_t)lt_count)) {
            ctx_set_error(ctx, PARSE_ERR_RECORD_FWD_ATTRS, start);
            return false;
        }
        return ctx_make_decl_record(ctx, name, start, semi_span, is_union, true, attrs, 0U, 0U, 0U, 0U, out_id);
    }
    if (!ctx_validate_attrs(ctx, attrs, (struct ParseSpan){}, true, true, false, false, false)) {
        return false;
    }
    if (!ctx_expect(ctx, PARSE_TOK_LBRACE, PARSE_ERR_RECORD_LBRACE)) return false;

    uint32_t field_start = ctx->fields_used;
    while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
        struct ParseAttrs fattr = {};
        if (!ctx_parse_attributes(ctx, &fattr, true)) return false;
        if (!ctx_validate_attrs(ctx, &fattr, ctx_peek_span(ctx), false, false, false, false, false)) return false;

        if (!is_union && ctx_peek_kind(ctx) == PARSE_TOK_KW_UNION &&
            ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_LBRACE) {
            (void)ctx_advance_idx(ctx); /* union */
            (void)ctx_advance_idx(ctx); /* { */
            while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
                struct ParseAttrs vattr = {};
                if (!ctx_parse_attributes(ctx, &vattr, true)) return false;
                if (!ctx_validate_attrs(ctx, &vattr, (struct ParseSpan){}, true, false, false, false, false)) {
                    return false;
                }
                struct ParseSpan vstart = ctx_peek_span(ctx);
                uint32_t vty = PARSE_NONE;
                uint32_t vname = 0U;
                if (!ctx_parse_type_with_declarator(ctx, &vty, &vname, true)) return false;
                struct ParseSpan vsemi = ctx_peek_span(ctx);
                if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_UNION_VARIANT_SEMI)) return false;
                if (!ctx_push_field(ctx, vname, vty, parse_span_merge(vstart, vsemi),
                                    true, vattr.when_variant, 0U, 0U, PARSE_NONE)) return false;
            }
            if (!ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_UNION_RBRACE)) return false;
            if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_UNION_SEMI)) return false;
            continue;
        }

        struct ParseSpan fstart = ctx_peek_span(ctx);
        uint32_t fty = PARSE_NONE;
        uint32_t fname = 0U;
        if (!ctx_parse_type_with_declarator(ctx, &fty, &fname, true)) return false;
        uint32_t bw = PARSE_NONE;
        if (!is_union && ctx_match(ctx, PARSE_TOK_COLON)) {
            if (!ctx_parse_assign(ctx, &bw)) return false;
        }
        if (fname == 0U && bw == PARSE_NONE) {
            ctx_set_error(ctx, PARSE_ERR_FIELD_NAME, ctx_peek_span(ctx));
            return false;
        }
        struct ParseSpan fsemi = ctx_peek_span(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_STRUCT_FIELD_SEMI)) return false;
        if (!ctx_push_field(ctx, fname, fty, parse_span_merge(fstart, fsemi),
                            false, 0U, fattr.counted_by, fattr.sized_by, bw)) return false;
    }

    struct ParseSpan rb_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_INIT_RBRACE)) return false;
    if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_STRUCT_SEMI)) return false;
    uint32_t field_count = ctx->fields_used - field_start;
    return ctx_make_decl_record(ctx, name, start, rb_span, is_union, false, attrs,
                                field_start, field_count, lt_start, lt_count, out_id);
}

static bool ctx_parse_enum_literal(struct ParseCtx *ctx, size_t *out_tok_idx, int64_t *out_val) {
    bool neg = ctx_match(ctx, PARSE_TOK_MINUS);
    if (ctx_peek_kind(ctx) != PARSE_TOK_INT_LIT) {
        ctx_set_error(ctx, PARSE_ERR_ENUM_INT_LIT, ctx_peek_span(ctx));
        return false;
    }
    size_t li = ctx_advance_idx(ctx);
    struct ParseEnumVal r = parse_enum_literal_val(ctx->toks[li].int_val, neg);
    if (!r.ok) {
        ctx_set_error(ctx, PARSE_ERR_ENUM_RANGE, ctx->toks[li].span);
        return false;
    }
    *out_tok_idx = li;
    *out_val = r.value;
    return true;
}

static bool ctx_parse_enum_value(struct ParseCtx *ctx, int64_t *out_val) {
    bool parens = ctx_match(ctx, PARSE_TOK_LPAREN);
    size_t li = 0U;
    if (!ctx_parse_enum_literal(ctx, &li, out_val)) return false;
    if (!parens) return true;
    if (ctx_match(ctx, PARSE_TOK_MINUS)) {
        size_t si = 0U;
        int64_t amount = 0;
        if (!ctx_parse_enum_literal(ctx, &si, &amount)) return false;
        struct ParseEnumVal diff = parse_enum_diff_val(
            *out_val, ctx->toks[li].int_val, ctx->toks[li].int_long_count, ctx->toks[li].int_is_unsigned,
            amount, ctx->toks[si].int_val, ctx->toks[si].int_long_count, ctx->toks[si].int_is_unsigned);
        if (!diff.ok) {
            ctx_set_error(ctx, PARSE_ERR_ENUM_DIFF_RANGE, ctx->toks[li].span);
            return false;
        }
        *out_val = diff.value;
    }
    return ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_ENUM_RPAREN);
}

static bool ctx_parse_enum_decl(struct ParseCtx *ctx, struct ParseSpan start, uint32_t *out_id) {
    if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
        ctx_set_error(ctx, PARSE_ERR_ENUM_NAME, ctx_peek_span(ctx));
        return false;
    }
    uint32_t name = ctx_advance_sym(ctx);
    uint32_t underlying = PARSE_NONE;
    if (ctx_match(ctx, PARSE_TOK_COLON)) {
        if (!ctx_parse_base_type(ctx, &underlying)) return false;
    }
    if (!ctx_expect(ctx, PARSE_TOK_LBRACE, PARSE_ERR_ENUM_LBRACE)) return false;

    uint32_t var_start = ctx->enum_variants_used;
    int64_t next_val = 0;
    bool next_val_overflow = false;
    while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
        if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
            ctx_set_error(ctx, PARSE_ERR_ENUM_VARIANT_NAME, ctx_peek_span(ctx));
            return false;
        }
        struct ParseSpan vspan = ctx_peek_span(ctx);
        uint32_t vsym = ctx_advance_sym(ctx);
        int64_t val = next_val;
        if (ctx_match(ctx, PARSE_TOK_EQ)) {
            if (!ctx_parse_enum_value(ctx, &val)) return false;
        } else if (next_val_overflow) {
            ctx_set_error(ctx, PARSE_ERR_ENUM_IMPLICIT_OVERFLOW, vspan);
            return false;
        }
        struct ParseEnumVal step = parse_enum_next_val(val);
        next_val = step.value;
        next_val_overflow = !step.ok;
        if (!ctx_push_enum_variant(ctx, vsym, val, vspan)) return false;
        if (!ctx_match(ctx, PARSE_TOK_COMMA)) break;
    }

    struct ParseSpan rb_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_ENUM_RBRACE)) return false;
    if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_ENUM_SEMI)) return false;

    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_decl(ctx, &id)) return false;
    ctx->decls[(size_t)id] = (struct ParseDeclNode){
        .kind = PARSE_DECL_ENUM,
        .span = parse_span_merge(start, rb_span),
        .name = name,
        .type_id = underlying,
        .expr_id = PARSE_NONE,
        .stmt_id = PARSE_NONE,
        .list_start = var_start,
        .list_count = ctx->enum_variants_used - var_start,
    };
    *out_id = id;
    return true;
}

static bool ctx_parse_typedef_decl(struct ParseCtx *ctx, struct ParseSpan start,
                                   const struct ParseAttrs *attrs, uint32_t *out_id) {
    enum ParseTokKind t0 = ctx_peek_kind(ctx);
    enum ParseTokKind t1 = ctx_peek_at_kind(ctx, 1U);
    enum ParseTokKind t2 = ctx_peek_at_kind(ctx, 2U);
    if ((t0 == PARSE_TOK_KW_STRUCT || t0 == PARSE_TOK_KW_UNION) &&
        (t1 == PARSE_TOK_LBRACE || (t1 == PARSE_TOK_IDENT && t2 == PARSE_TOK_LBRACE))) {
        if (!ctx_validate_attrs(ctx, attrs, (struct ParseSpan){}, true, true, false, false, false)) {
            return false;
        }
        bool is_union = (ctx_peek_kind(ctx) == PARSE_TOK_KW_UNION);
        (void)ctx_advance_idx(ctx);
        uint32_t tag = 0U;
        if (ctx_peek_kind(ctx) == PARSE_TOK_IDENT) tag = ctx_advance_sym(ctx);
        if (ctx_match(ctx, PARSE_TOK_LBRACE)) {
            uint32_t field_start = ctx->fields_used;
            while (ctx_peek_kind(ctx) != PARSE_TOK_RBRACE && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
                struct ParseAttrs fattr = {};
                if (!ctx_parse_attributes(ctx, &fattr, true)) return false;
                if (!ctx_validate_attrs(ctx, &fattr, ctx_peek_span(ctx), false, false, false, false, false)) {
                    return false;
                }
                struct ParseSpan fstart = ctx_peek_span(ctx);
                uint32_t fty = PARSE_NONE;
                uint32_t fname = 0U;
                if (!ctx_parse_type_with_declarator(ctx, &fty, &fname, true)) return false;
                uint32_t bw = PARSE_NONE;
                if (!is_union && ctx_match(ctx, PARSE_TOK_COLON)) {
                    if (!ctx_parse_assign(ctx, &bw)) return false;
                }
                if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_TYPEDEF_FIELD_SEMI)) return false;
                if (!ctx_push_field(ctx, fname, fty, fstart, false, 0U, 0U, 0U, bw)) return false;
            }
            if (!ctx_expect(ctx, PARSE_TOK_RBRACE, PARSE_ERR_INIT_RBRACE)) return false;
            if (ctx_peek_kind(ctx) != PARSE_TOK_IDENT) {
                ctx_set_error(ctx, PARSE_ERR_TYPEDEF_NAME, ctx_peek_span(ctx));
                return false;
            }
            struct ParseSpan alias_span = ctx_peek_span(ctx);
            uint32_t alias = ctx_advance_sym(ctx);
            if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_TYPEDEF_SEMI)) return false;
            if (!ctx_register_typedef(ctx, alias)) return false;
            uint32_t field_count = ctx->fields_used - field_start;
            return ctx_make_decl_record(ctx, tag != 0U ? tag : alias, start, alias_span,
                                        is_union, false, attrs, field_start, field_count, 0U, 0U, out_id);
        }
    }

    if (!ctx_validate_attrs(ctx, attrs, start, false, false, false, false, false)) return false;
    uint32_t ty = PARSE_NONE;
    uint32_t alias = 0U;
    if (!ctx_parse_type_with_declarator(ctx, &ty, &alias, true)) return false;
    if (alias == 0U) {
        ctx_set_error(ctx, PARSE_ERR_TYPEDEF_NAME, ctx_peek_span(ctx));
        return false;
    }
    struct ParseSpan semi_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_TYPEDEF_SEMI)) return false;
    if (!ctx_register_typedef(ctx, alias)) return false;

    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_decl(ctx, &id)) return false;
    ctx->decls[(size_t)id] = (struct ParseDeclNode){
        .kind = PARSE_DECL_TYPEDEF,
        .span = parse_span_merge(start, semi_span),
        .name = alias,
        .type_id = ty,
        .expr_id = PARSE_NONE,
        .stmt_id = PARSE_NONE,
    };
    *out_id = id;
    return true;
}

static bool ctx_make_decl_func(struct ParseCtx *ctx, uint32_t name, uint32_t ret_ty, uint32_t body,
                               uint32_t list_start, uint32_t list_count,
                               bool is_extern, bool is_static, bool is_variadic,
                               const struct ParseAttrs *attrs, struct ParseSpan a, struct ParseSpan b,
                               uint32_t *out_id) {
    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_decl(ctx, &id)) return false;
    struct ParseDeclNode d = {
        .kind = PARSE_DECL_FUNC,
        .flag0 = is_extern,
        .flag1 = attrs->is_filc_extern,
        .flag2 = is_static,
        .flag3 = is_variadic,
        .requires_lock_count = attrs->requires_lock_count,
        .span = parse_span_merge(a, b),
        .name = name,
        .type_id = ret_ty,
        .expr_id = PARSE_NONE,
        .stmt_id = body,
        .list_start = list_start,
        .list_count = list_count,
    };
    for (uint8_t li = 0U; li < attrs->requires_lock_count; ++li) {
        d.requires_locks[(size_t)li] = attrs->requires_locks[(size_t)li];
    }
    ctx->decls[(size_t)id] = d;
    *out_id = id;
    return true;
}

static bool ctx_parse_func_decl(struct ParseCtx *ctx, struct ParseSpan start,
                                const struct ParseAttrs *attrs, bool is_extern, bool is_static,
                                bool is_atomic, bool is_thread_local, uint32_t ret_ty, uint32_t name,
                                uint32_t *out_id) {
    if (!ctx_validate_attrs(ctx, attrs, (struct ParseSpan){}, true, false, false, true, true)) {
        return false;
    }
    if (is_atomic || is_thread_local) {
        ctx_set_error(ctx, PARSE_ERR_FUNC_ATOMIC_TL, start);
        return false;
    }

    uint32_t scratch_base = ctx->scratch_used;
    bool is_variadic = false;
    bool ok = true;

    if (ctx_peek_kind(ctx) == PARSE_TOK_KW_VOID && ctx_peek_at_kind(ctx, 1U) == PARSE_TOK_RPAREN) {
        (void)ctx_advance_idx(ctx);
    } else {
        while (ctx_peek_kind(ctx) != PARSE_TOK_RPAREN && ctx_peek_kind(ctx) != PARSE_TOK_EOF) {
            if (ctx_match(ctx, PARSE_TOK_ELLIPSIS)) {
                is_variadic = true;
                break;
            }
            struct ParseSpan pstart = ctx_peek_span(ctx);
            uint32_t pty = PARSE_NONE;
            uint32_t pname = 0U;
            uint32_t pid = PARSE_NONE;
            if (!ctx_parse_type_with_declarator(ctx, &pty, &pname, true) ||
                !ctx_push_param(ctx, pname, pty, pstart, &pid) ||
                !ctx_push_scratch(ctx, pid)) {
                ok = false;
                break;
            }
            if (!ctx_match(ctx, PARSE_TOK_COMMA)) break;
            if (!ctx_refuse_trailing_comma(ctx, false)) {
                ok = false;
                break;
            }
        }
    }

    struct ParseSpan rp_span = ctx_peek_span(ctx);
    if (ok) {
        ok = ctx_expect(ctx, PARSE_TOK_RPAREN, PARSE_ERR_FUNC_PARAMS_RPAREN);
    }
    uint32_t list_start = 0U;
    uint32_t list_count = 0U;
    if (ok) {
        ok = ctx_commit_scratch_to_type_ids(ctx, scratch_base, &list_start, &list_count);
    }
    ctx->scratch_used = scratch_base;
    if (!ok) return false;

    uint32_t body = PARSE_NONE;
    struct ParseSpan end_span = rp_span;
    if (ctx_peek_kind(ctx) == PARSE_TOK_LBRACE) {
        if (!ctx_parse_block(ctx, &body)) return false;
        end_span = ctx_stmt_span(ctx, body);
    } else {
        end_span = ctx_peek_span(ctx);
        if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_FUNC_SIG_END)) return false;
    }

    if (attrs->is_filc_extern) {
        if (body != PARSE_NONE) {
            ctx_set_error(ctx, PARSE_ERR_ATTR_MISPLACED_FILC_EXTERN, attrs->filc_extern_span);
            return false;
        }
        if (is_static) {
            ctx_set_error(ctx, PARSE_ERR_FILC_EXTERN_STATIC, attrs->filc_extern_span);
            return false;
        }
    }

    return ctx_make_decl_func(ctx, name, ret_ty, body, list_start, list_count,
                              is_extern, is_static, is_variadic, attrs, start, end_span, out_id);
}

static bool ctx_parse_top_decl(struct ParseCtx *ctx, uint32_t *out_id) {
    struct ParseAttrs attrs = {};
    if (!ctx_parse_attributes(ctx, &attrs, true)) return false;

    struct ParseSpan start = ctx_peek_span(ctx);
    enum ParseTokKind t0 = ctx_peek_kind(ctx);
    if (attrs.is_packed && t0 != PARSE_TOK_KW_STRUCT &&
        t0 != PARSE_TOK_KW_UNION && t0 != PARSE_TOK_KW_TYPEDEF) {
        if (!ctx_validate_attrs(ctx, &attrs, start, false, true, true, true, true)) return false;
    }

    if (t0 == PARSE_TOK_KW_STATIC_ASSERT) {
        if (!ctx_validate_attrs(ctx, &attrs, (struct ParseSpan){}, true, false, false, false, false)) {
            return false;
        }
        (void)ctx_advance_idx(ctx);
        uint32_t cond = PARSE_NONE;
        uint32_t mstart = 0U;
        uint32_t mcount = 0U;
        struct ParseSpan end_sp = {};
        if (!ctx_parse_static_assert(ctx, &cond, &mstart, &mcount, &end_sp)) return false;
        uint32_t id = PARSE_NONE;
        if (!ctx_alloc_decl(ctx, &id)) return false;
        ctx->decls[(size_t)id] = (struct ParseDeclNode){
            .kind = PARSE_DECL_STATIC_ASSERT,
            .span = parse_span_merge(start, end_sp),
            .type_id = PARSE_NONE,
            .expr_id = cond,
            .stmt_id = PARSE_NONE,
            .list_start = mstart,
            .list_count = mcount,
        };
        *out_id = id;
        return true;
    }

    if (parse_is_standalone_enum_start(t0, ctx_peek_at_kind(ctx, 1U), ctx_peek_at_kind(ctx, 2U))) {
        if (!ctx_validate_attrs(ctx, &attrs, (struct ParseSpan){}, true, false, false, false, false)) {
            return false;
        }
        (void)ctx_advance_idx(ctx);
        return ctx_parse_enum_decl(ctx, start, out_id);
    }

    if (ctx_match(ctx, PARSE_TOK_KW_TYPEDEF)) {
        return ctx_parse_typedef_decl(ctx, start, &attrs, out_id);
    }

    if (parse_is_top_record_start(t0, ctx_peek_at_kind(ctx, 1U),
                                  ctx_peek_at_kind(ctx, 2U), ctx_peek_at_kind(ctx, 3U))) {
        bool is_union = (t0 == PARSE_TOK_KW_UNION);
        (void)ctx_advance_idx(ctx);
        return ctx_parse_record_decl(ctx, is_union, start, &attrs, out_id);
    }

    if (attrs.is_packed) {
        if (!ctx_validate_attrs(ctx, &attrs, start, false, true, true, true, true)) return false;
    }

    bool is_extern = false;
    bool is_static = false;
    bool is_atomic = false;
    bool is_thread_local = false;
    while (true) {
        if (ctx_match(ctx, PARSE_TOK_KW_EXTERN))            is_extern = true;
        else if (ctx_match(ctx, PARSE_TOK_KW_STATIC))       is_static = true;
        else if (ctx_match(ctx, PARSE_TOK_KW_INLINE))       { /* accepted */ }
        else if (ctx_match(ctx, PARSE_TOK_KW_ATOMIC))       is_atomic = true;
        else if (ctx_match(ctx, PARSE_TOK_KW_THREAD_LOCAL)) is_thread_local = true;
        else if (ctx_peek_kind(ctx) == PARSE_TOK_LBRACKET2) {
            if (!ctx_parse_attributes(ctx, &attrs, true)) return false;
        } else {
            break;
        }
    }

    uint32_t ret_or_var_ty = PARSE_NONE;
    uint32_t name = 0U;
    if (!ctx_parse_type_with_declarator(ctx, &ret_or_var_ty, &name, true)) return false;
    if (name == 0U) {
        ctx_set_error(ctx, PARSE_ERR_DECL_NAME, ctx_peek_span(ctx));
        return false;
    }

    if (ctx_match(ctx, PARSE_TOK_LPAREN)) {
        return ctx_parse_func_decl(ctx, start, &attrs, is_extern, is_static,
                                   is_atomic, is_thread_local, ret_or_var_ty, name, out_id);
    }

    if (!ctx_validate_attrs(ctx, &attrs, (struct ParseSpan){}, true, false, true, false, false)) {
        return false;
    }
    uint32_t init = PARSE_NONE;
    if (ctx_match(ctx, PARSE_TOK_EQ)) {
        if (!ctx_parse_assign(ctx, &init)) return false;
    }
    struct ParseSpan semi_span = ctx_peek_span(ctx);
    if (!ctx_expect(ctx, PARSE_TOK_SEMI, PARSE_ERR_GLOBAL_SEMI)) return false;

    uint32_t id = PARSE_NONE;
    if (!ctx_alloc_decl(ctx, &id)) return false;
    bool is_const = ctx_type_is_const(ctx, ret_or_var_ty);
    ctx->decls[(size_t)id] = (struct ParseDeclNode){
        .kind = PARSE_DECL_GLOBAL,
        .flag0 = is_const,
        .flag1 = is_static,
        .flag2 = is_atomic,
        .flag3 = is_thread_local,
        .span = parse_span_merge(start, semi_span),
        .name = name,
        .type_id = ret_or_var_ty,
        .expr_id = init,
        .stmt_id = PARSE_NONE,
        .sym0 = attrs.guarded_by,
    };
    *out_id = id;
    return true;
}

static void ctx_set_decl_tokens(struct ParseCtx *ctx, uint32_t decl_id,
                                size_t tok_start, size_t tok_len) {
    enum ParseDeclKind k = ctx->decls[(size_t)decl_id].kind;
    if (k == PARSE_DECL_STRUCT || k == PARSE_DECL_ENUM) {
        ctx->decls[(size_t)decl_id].tok_start = tok_start;
        ctx->decls[(size_t)decl_id].tok_len = tok_len;
    }
}

struct ParseResult parse_translation_unit(struct ParsePools *pools, struct ParseInput in) {
    struct ParseCtx ctx = {};
    ctx_init(&ctx, pools, in);

    while (ctx_peek_kind(&ctx) != PARSE_TOK_EOF) {
        size_t start = ctx.pos;
        uint32_t decl_id = PARSE_NONE;
        if (!ctx_parse_top_decl(&ctx, &decl_id) || ctx.preset_exceeded || ctx.pos <= start) {
            if (ctx.status == PARSE_OK) {
                if (ctx.preset_exceeded) {
                    ctx.status = PARSE_RECURSION_SUPPRESSED;
                } else if (ctx.pos <= start) {
                    ctx_set_error(&ctx, PARSE_ERR_NO_PROGRESS, ctx_peek_span(&ctx));
                }
            }
            break;
        }
        ctx_set_decl_tokens(&ctx, decl_id, start, ctx.pos - start);
        if (!ctx_push_decl_id(&ctx, decl_id)) break;
    }

    return ctx_finish(&ctx);
}
