/*
 * The self-hosting gate. The compiler modules written in Safe C23 are the rows of MODULES
 * below: build/safec23-stage0 emits them and build/safec23 links the results.
 *
 *   1. Fixed point: the finished compiler emits the same bytes as stage 0, for the
 *      host and for each target.
 *   2. Each module gives the same answers on both backends and through the C API
 *      the compiler itself uses. Where stage 0 has its own C23 module, NAME.c beside
 *      NAME_host.c, that is compared with the .sc module too.
 *   3. `emit-c --lib` units compile, link together and keep their run-time
 *      checks, their headers show only types that exported signatures reach and
 *      can share one C file, and library mode rejects everything ordinary
 *      compilation does.
 *   4. String literals become const uint8_t[_Slice] values with the same bytes
 *      and traps on both backends and in library units.
 *
 * Usage: selfhost_wf_test COMPILER, with the bootstrap outputs beside it.
 * Outputs go under build/, since /tmp may be mounted noexec.
 */

#define _XOPEN_SOURCE 700

#include "backend/sha256.h"
#include "common/diag.h"
#include "common/target.h"
#include "pkg/semver.h"
#include "pkg/toml.h"
#include "selfhost_ast_query.h"
#include "selfhost_bitset.h"
#include "selfhost_checks.h"
#include "selfhost_contract_cases.h"
#include "selfhost_ctype.h"
#include "selfhost_diag.h"
#include "selfhost_exits.h"
#include "selfhost_flowck.h"
#include "selfhost_index.h"
#include "selfhost_intern.h"
#include "selfhost_layout.h"
#include "selfhost_lex.h"
#include "selfhost_lockck.h"
#include "selfhost_lower.h"
#include "selfhost_parse.h"
#include "selfhost_pp.h"
#include "selfhost_pp_eval.h"
#include "selfhost_pp_expand.h"
#include "selfhost_resolve.h"
#include "selfhost_span.h"
#include "selfhost_target.h"
#include "selfhost_typeck.h"
#include "target_sc.h" /* For enum TgTarget. */
#include "test_process.h"
#include "toml_sc.h" /* For enum TmStatus. */

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define SEMVER_HARNESS "tests/selfhost/semver_harness.sc"
#define SHA256_HARNESS "tests/selfhost/sha256_harness.sc"
#define TOML_HARNESS "tests/selfhost/toml_harness.sc"
#define INDEX_HARNESS "tests/selfhost/index_harness.sc"
#define RESOLVE_HARNESS "tests/selfhost/resolve_harness.sc"
#define TARGET_HARNESS "tests/selfhost/target_harness.sc"
#define BITSET_HARNESS "tests/selfhost/bitset_harness.sc"
#define LEX_HARNESS "tests/selfhost/lex_harness.sc"
#define PP_EVAL_HARNESS "tests/selfhost/pp_eval_harness.sc"
#define PP_EXPAND_HARNESS "tests/selfhost/pp_expand_harness.sc"
#define SPAN_HARNESS "tests/selfhost/span_harness.sc"
#define DIAG_HARNESS "tests/selfhost/diag_harness.sc"
#define PP_HARNESS "tests/selfhost/pp_harness.sc"
#define PARSE_HARNESS "tests/selfhost/parse_harness.sc"
#define LAYOUT_HARNESS "tests/selfhost/layout_harness.sc"
#define CTYPE_HARNESS "tests/selfhost/ctype_harness.sc"
#define AST_QUERY_HARNESS "tests/selfhost/ast_query_harness.sc"
#define CHECKS_HARNESS "tests/selfhost/checks_harness.sc"
#define EXITS_HARNESS "tests/selfhost/exits_harness.sc"
#define TYPECK_HARNESS "tests/selfhost/typeck_harness.sc"
#define LOWER_HARNESS "tests/selfhost/lower_harness.sc"
#define FLOWCK_HARNESS "tests/selfhost/flowck_harness.sc"
#define LOCKCK_HARNESS "tests/selfhost/lockck_harness.sc"
#define BYTE_LITERALS "tests/selfhost/byte_literals.sc"
#define FILCC "/opt/fil/bin/filcc"

static constexpr size_t PATH_SIZE = 512;
static constexpr unsigned SECONDS = 120;

typedef struct Setup {
    const char *compiler;
    char stage0[PATH_SIZE];
    char generated[PATH_SIZE]; /* The directory of the units the compiler links. */
    char work[PATH_SIZE];
} Setup;

static void path_in(char out[static PATH_SIZE], const char *dir, const char *name) {
    int n = snprintf(out, PATH_SIZE, "%s/%s", dir, name);
    REQUIRE(n > 0 && (size_t)n < PATH_SIZE);
}

static void require_success(const char *const argv[]) {
    Result r = run_command_timeout(argv, SECONDS);
    if (r.status != 0) fprintf(stderr, "%s", r.err.data);
    REQUIRE(r.status == 0);
    free_result(r);
}

static void remove_file(const Setup *s, const char *name) {
    char path[PATH_SIZE];
    path_in(path, s->work, name);
    REQUIRE(unlink(path) == 0);
}

/* ------------------------------------------------------------------------- */

typedef void ModuleTest(const Setup *s);
static ModuleTest test_semver, test_sha256, test_toml, test_index, test_resolve, test_target, test_bitset, test_lex, test_pp_eval, test_pp_expand, test_span, test_diag, test_pp, test_parse, test_layout, test_ctype, test_ast_query, test_checks, test_exits, test_typeck, test_lower, test_flowck, test_lockck;

/* One row holds everything this file needs to know about a module. */
typedef struct Module {
    const char *source;
    const char *unit;
    const char *header;
    ModuleTest *test; /* Its answers, on both backends and through the compiler's own C. */
    const char *shown[12]; /* In the header, */
    const char *hidden[6]; /* and not in it. Both end with a null pointer. */
    const char *use; /* C that uses the types and functions of the header. */
} Module;

static const Module MODULES[] = {
    { "src/pkg/semver.sc", "semver_sc.c", "semver_sc.h",
      test_semver,
      { "enum SvStatus : uint8_t {", "enum SvOp : uint8_t {", "struct SvIdent {", "struct SvParsedClause {" },
      { "sync.h" },
      "bool use_semver(sc_slice_c_uint8_t text, struct SvParsed *out) { return sc_semver_core_parse(text, out) == SV_OK; }\n" },
    { "src/backend/sha256.sc", "sha256_sc.c", "sha256_sc.h",
      test_sha256,
      { "struct ShaState {", "} sc_slice_c_uint8_t;" },
      { "sc_slice_uint32_t" },
      "void use_sha256(sc_slice_c_uint8_t text, sc_slice_uint8_t digest) { sc_sha256_core_digest(text, digest); }\n" },
    { "src/pkg/toml.sc", "toml_sc.c", "toml_sc.h",
      test_toml,
      { "enum TmStatus : uint8_t {", "enum TmKind : uint8_t {", "struct TmNode {", "struct TmReport {" },
      { "TmParser", "TmLimit", "TM_MAX_" },
      "bool use_toml(sc_slice_c_uint8_t text, sc_slice_struct_TmNode nodes, sc_slice_uint8_t bytes) {\n"
      "    struct TmReport report = {};\n"
      "    return sc_toml_core_parse(text, nodes, bytes, &report) == TM_OK;\n"
      "}\n" },
    { "src/pkg/index.sc", "index_sc.c", "index_sc.h",
      test_index,
      { "enum IxStatus : uint8_t {", "enum IxKind : uint8_t {", "enum IxTier : uint8_t {", "struct IxNode {",
        "struct IxEntry {", "struct IxDep {", "struct IxLines {" },
      { "IxParser", "IxWriter", "IxLimit", "IX_MAX_" },
      "size_t use_index(sc_slice_c_uint8_t text, sc_slice_struct_IxNode nodes, sc_slice_uint8_t bytes) {\n"
      "    size_t at = 0;\n"
      "    return sc_index_core_parse(text, nodes, bytes, &at) == IX_OK ? nodes.ptr[0].text.len : at;\n"
      "}\n" },
    { "src/pkg/resolve.sc", "resolve_sc.c", "resolve_sc.h",
      test_resolve,
      { "enum RsStatus : uint8_t {", "enum RsBlock : uint8_t {", "enum RsReason : uint8_t {", "enum RsPhase : uint8_t {",
        "struct RsTables {", "struct RsSearch {", "struct RsBlame {" },
      { "RsLimit", "RS_MAX_", "sync.h" },
      "bool use_resolve(struct RsSearch *search, sc_slice_c_uint8_t name, sc_slice_size_t active) {\n"
      "    const struct RsPackage package = { .name = name };\n"
      "    const struct RsTables tables = { .packages = { &package, 1 }, .active = active };\n"
      "    return sc_resolve_core_run(search, &tables) == RS_SOLVED;\n"
      "}\n" },
    { "src/common/target.sc", "target_sc.c", "target_sc.h",
      test_target,
      { "enum TgTarget : uint8_t {", "enum TgArch : uint8_t {", "enum TgOs : uint8_t {", "enum TgObjFormat : uint8_t {",
        "enum TgCallConv : uint8_t {", "struct TgInfo {", "} sc_slice_c_uint8_t;" },
      { "TG_COUNT", "TARGETS", "same", "avx2", "sync.h" },
      "size_t use_target(sc_slice_c_uint8_t name, enum TgTarget *found) {\n"
      "    return sc_target_core_find(name, found) ? sc_target_core_info(*found).ptr_size : 0;\n"
      "}\n" },
    { "src/common/bitset.sc", "bitset_sc.c", "bitset_sc.h",
      test_bitset,
      { "} sc_slice_uint64_t;", "} sc_slice_c_uint64_t;" },
      { "mask_of", "shorter", "ScBitSet", "struct Sc", "sync.h" },
      "bool use_bitset(sc_slice_uint64_t set, sc_slice_c_uint64_t other) {\n"
      "    sc_bitset_core_set(set, 64, 3);\n"
      "    return sc_bitset_core_union_with(set, other) && sc_bitset_core_test(other, 64, 3);\n"
      "}\n" },
    { "src/front/lex.sc", "lex_sc.c", "lex_sc.h",
      test_lex,
      { "enum LxKind : uint16_t {", "enum LxStatus : uint8_t {", "enum LxText : uint8_t {", "struct LxSpan {", "struct LxCursor {",
        "struct LxToken {", "} sc_slice_uint8_t;" },
      { "keyword(", "digit_value", "byte_at", "pp_number_end", "sync.h" },
      "size_t use_lex(sc_slice_c_uint8_t text, sc_slice_uint8_t out) {\n"
      "    struct LxCursor cursor = { .at_bol = true };\n"
      "    struct LxToken token;\n"
      "    if (sc_lex_core_next(text, &cursor, &token) != LX_OK || token.kind != LX_STR_LIT) return 0;\n"
      "    return sc_lex_core_unescape(text, out);\n"
      "}\n" },
    { "src/front/pp_eval.sc", "pp_eval_sc.c", "pp_eval_sc.h",
      test_pp_eval,
      { "enum PxKind : uint8_t {", "enum PxStatus : uint8_t {", "struct PxToken {", "struct PxResult {",
        "} sc_slice_c_struct_PxToken;" },
      { "PxExpr", "PxValue", "PX_MAX_DEPTH", "apply", "sync.h" },
      "uint64_t use_pp_eval(sc_slice_c_struct_PxToken tokens) {\n"
      "    const struct PxResult r = sc_pp_eval_core_run(tokens, 128);\n"
      "    return r.status == PX_OK && tokens.ptr[r.fault].kind == PX_INT ? r.bits : 0;\n"
      "}\n" },
    { "src/front/pp_expand.sc", "pp_expand_sc.c", "pp_expand_sc.h",
      test_pp_expand,
      { "enum PmKind : uint16_t {", "enum PmPhase : uint8_t {", "enum PmPool : uint8_t {", "enum PmStatus : uint8_t {",
        "struct PmToken {", "struct PmHide {", "struct PmFrame {", "struct PmTables {", "struct PmRun {",
        "} sc_slice_struct_PmMacro;", "} sc_slice_c_uint32_t;" },
      { "NONE", "is_hidden", "start_call", "rescan", "sync.h" },
      "size_t use_pp_expand(struct PmRun *run, sc_slice_struct_PmMacro macros, struct PmMacro macro, sc_slice_struct_PmToken work) {\n"
      "    const size_t count = sc_pp_expand_core_define(macros, 0, macro);\n"
      "    const struct PmTables tables = { .macros = { macros.ptr, count }, .work = work };\n"
      "    return sc_pp_expand_core_run(run, &tables) == PM_GROW ? run->room : sc_pp_expand_core_find(tables.macros, macro.name);\n"
      "}\n" },
    { "src/common/span.sc", "span_sc.c", "span_sc.h",
      test_span,
      { "struct SpanCore {", "struct SpanLineCol {", "struct SpanLineRange {",
        "} sc_slice_c_uint8_t;", "} sc_slice_uint32_t;", "} sc_slice_c_uint32_t;" },
      { "SPAN_FILE_NONE", "SPAN_U32_MAX", "span_end_sat", "span_bytes_equal", "sync.h" },
      "struct SpanCore use_span(sc_slice_c_uint8_t text, sc_slice_uint32_t starts, struct SpanCore a, struct SpanCore b) {\n"
      "    const uint32_t n = span_count_lines(text);\n"
      "    if (n > 0 && n <= starts.len) (void)span_fill_line_starts(text, starts);\n"
      "    const sc_slice_c_uint32_t ro = { starts.ptr, starts.len };\n"
      "    (void)span_line_col(ro, text.len, a.offset);\n"
      "    (void)span_line_range(text, ro, 1);\n"
      "    (void)span_grow_files_cap(1, 8);\n"
      "    return span_same_source(text, text, text, text) ? span_merge(a, b) : a;\n"
      "}\n" },
    { "src/common/diag.sc", "diag_sc.c", "diag_sc.h",
      test_diag,
      { "enum DiagSeverity : uint8_t {", "enum DiagRecursionStep : uint8_t {",
        "struct DiagEmitState {", "struct DiagEmitFlags {", "struct DiagEmitPlan {", "struct DiagCaretPlan {",
        "} sc_slice_c_uint8_t;", "} sc_slice_uint8_t;" },
      { "DIAG_FILE_NONE", "DIAG_U32_MAX", "sync.h" },
      "bool use_diag(sc_slice_c_uint8_t line, sc_slice_uint8_t buf) {\n"
      "    const struct DiagEmitState st = { .warnings_as_errors = true };\n"
      "    const struct DiagEmitFlags fl = { .severity = (uint8_t)DIAG_SEV_WARNING, .has_out = true };\n"
      "    const struct DiagEmitPlan p = diag_plan_emit(st, fl);\n"
      "    const struct DiagCaretPlan c = diag_plan_caret(2, line.len, 1, true);\n"
      "    (void)diag_severity_name((uint8_t)p.display_severity);\n"
      "    if (c.indent_len <= buf.len) (void)diag_fill_indent(line, buf, c.col0);\n"
      "    if (buf.len >= 64) (void)diag_format_recursion_limit(128, buf);\n"
      "    return diag_has_errors(p.error_count) && diag_should_suggest_edit(true, 1, 0) &&\n"
      "           diag_recursion_step(false, 0, 128) == DIAG_RECURSION_ALLOW;\n"
      "}\n" },
    { "src/front/pp.sc", "pp_sc.c", "pp_sc.h",
      test_pp,
      { "enum PpTokKind : uint16_t {", "enum PpEvalKind : uint8_t {", "enum PpDirectiveKind : uint8_t {",
        "enum PpCondStatus : uint8_t {", "enum PpMacroErr : uint8_t {", "struct PpTok {", "struct PpCondStack {",
        "struct PpDefineResult {", "} sc_slice_c_struct_PpTok;", "} sc_slice_c_uint8_t;", "} sc_slice_uint8_t;" },
      { "PP_MAX_INCLUDE_DEPTH", "PP_MAX_IF_DEPTH", "PP_MAX_EMBED_BYTES", "pp_bytes_eq", "sync.h" },
      "bool use_pp(sc_slice_c_uint8_t name, sc_slice_uint8_t buf, sc_slice_c_struct_PpTok toks) {\n"
      "    struct PpCondStack st = {};\n"
      "    const struct PpReservedSyms syms = { 1, 2, 3 };\n"
      "    const enum PpDirectiveKind dk = pp_classify_directive(PP_TOK_IDENT, name);\n"
      "    const struct PpDefineResult def = pp_parse_define(toks, syms);\n"
      "    const struct PpPathResult pr = pp_join_path(buf, name, name);\n"
      "    return dk != PP_DIR_UNKNOWN && def.err == PP_MACRO_OK && pr.ok &&\n"
      "           pp_cond_push(&st, true, true) == PP_COND_OK && pp_include_depth_ok(0);\n"
      "}\n" },
    { "src/front/parse.sc", "parse_sc.c", "parse_sc.h",
      test_parse,
      { "enum ParseTokKind : uint16_t {", "enum ParseStmtKind : uint8_t {",
        "enum ParseDeclKind : uint8_t {", "enum ParseStatus : uint8_t {",
        "enum ParsePoolId : uint8_t {", "enum ParseErrKind : uint8_t {",
        "struct ParseStmtNode {", "struct ParseDeclNode {",
        "struct ParsePools {", "struct ParseResult {", "} sc_slice_struct_ParseDeclNode;" },
      { "ParseCtx", "ParseAttrs", "PARSE_U32_MAX", "ctx_parse_stmt", "sync.h" },
      "bool use_parse(sc_slice_c_uint8_t name, sc_slice_uint8_t buf, sc_slice_c_uint32_t locks, struct ParsePools *pools) {\n"
      "    const struct ParseGrowPlan g = parse_plan_grow(0, 8, 4);\n"
      "    const struct ParseEnumVal e = parse_enum_literal_val(1, false);\n"
      "    const struct ParseFormatResult f = parse_format_local_tag(1, 0, buf);\n"
      "    const struct ParseInput in = { .recursion_limit = 16 };\n"
      "    const struct ParseResult r = parse_translation_unit(pools, in);\n"
      "    return parse_stream_valid(true, 1, PARSE_TOK_EOF) && g.ok && e.ok && f.ok &&\n"
      "           r.status != PARSE_RECURSION_LIMIT &&\n"
      "           parse_binop_prec(PARSE_TOK_STAR) == 10 && parse_is_assign_tok(PARSE_TOK_EQ) &&\n"
      "           parse_sc_attr_kind(name) != PARSE_SC_ATTR_UNKNOWN &&\n"
      "           parse_special_ident_kind(name) != PARSE_IDENT_SC &&\n"
      "           parse_lock_list_contains(locks, 0, 0);\n"
      "}\n" },
    { "src/sema/layout.sc", "layout_sc.c", "layout_sc.h",
      test_layout,
      { "enum LayArch : uint8_t {", "enum LayOs : uint8_t {", "enum LayPrimKind : uint8_t {",
        "struct LayTarget {", "struct LayResult {", "struct LayFieldIn {",
        "struct LayFieldOut {", "struct LayRecordFlags {",
        "} sc_slice_c_struct_LayFieldIn;", "} sc_slice_struct_LayFieldOut;" },
      { "lay_align_up_u64", "lay_record_bitfield", "ScLayout", "ScStructInfo", "sync.h" },
      "bool use_layout(struct LayTarget target, struct LayRecordFlags flags, sc_slice_c_struct_LayFieldIn in, sc_slice_struct_LayFieldOut out) {\n"
      "    const struct LayResult p = lay_prim(target, LAY_PRIM_LONG);\n"
      "    const struct LayResult b = lay_bitint(65);\n"
      "    const struct LayResult s = lay_slice(target);\n"
      "    const struct LayResult a = lay_array(lay_ptr(target), 2);\n"
      "    const struct LayResult r = lay_record(target, flags, in, out);\n"
      "    return p.size > 0 && b.size == 16 && s.size == a.size &&\n"
      "           lay_prim_bit_cast_valid(LAY_PRIM_U64) && lay_record_bit_cast_valid(flags, r, in);\n"
      "}\n" },
    { "src/sema/ctype.sc", "ctype_sc.c", "ctype_sc.h",
      test_ctype,
      { "enum CtKind : uint8_t {", "enum CtPrimKind : uint8_t {", "enum CtTypeKind : uint8_t {",
        "struct CtTarget {", "struct CtScalar {", "struct CtMatchRules {", "struct CtRefRelation {",
        "struct CtTypeNode {", "struct CtRecordNode {", "struct CtExprNode {", "struct CtValResult {" },
      { "CT_NONE", "CtQuals", "CtMatchFrame", "CtSeenRecords", "sync.h" },
      "bool use_ctype(struct CtTarget target, sc_slice_c_struct_CtTypeNode nodes, sc_slice_c_struct_CtParamNode params,\n"
      "               sc_slice_c_uint32_t locks, sc_slice_c_struct_CtRecordNode recs, sc_slice_c_struct_CtFieldNode flds,\n"
      "               sc_slice_c_struct_CtExprNode exprs, sc_slice_struct_CtValResult scratch) {\n"
      "    const struct CtScalar s = ct_of_prim_or_bitint(target, CT_TY_PRIM, CT_PRIM_U8, false, CT_PRIM_VOID, 0, false);\n"
      "    const struct CtScalar p = ct_promote(s);\n"
      "    const struct CtScalar c = ct_common(p, s);\n"
      "    const struct CtScalar cf = ct_common_float(s, c);\n"
      "    const struct CtScalar bf = ct_bitfield_place_type(p, true, 5);\n"
      "    const struct CtMatchRules r = { .target = target, .use_target = true };\n"
      "    const struct CtRefRelation rr = ct_ref_relation(nodes, params, locks, recs, flds, 0, 0);\n"
      "    const struct CtValResult vr = ct_eval_expr_type(target, exprs, 0, scratch);\n"
      "    return ct_is_int(p) && ct_is_unsigned(target, CT_TY_PRIM, CT_PRIM_U8, false, CT_PRIM_VOID, false) &&\n"
      "           cf.kind == CT_OTHER && bf.bits == 5 && ct_generic_primitive(target, CT_PRIM_I64) != CT_PRIM_VOID &&\n"
      "           ct_integer_rank(target, CT_TY_PRIM, CT_PRIM_I32, p) > 0 &&\n"
      "           ct_common_arithmetic_prim(target, CT_PRIM_LONG) == CT_PRIM_ULONG &&\n"
      "           ct_func_locks_equal(locks, locks) && ct_types_match(r, nodes, params, locks, 0, 0) &&\n"
      "           rr.copied && vr.kind != CT_TY_ERROR;\n"
      "}\n" },
    { "src/sema/ast_query.sc", "ast_query_sc.c", "ast_query_sc.h",
      test_ast_query,
      { "enum AqExprKind : uint8_t {", "enum AqStmtKind : uint8_t {", "enum AqTypeKind : uint8_t {",
        "enum AqOperandSlot : uint8_t {", "enum AqPartSlot : uint8_t {", "struct AqCallDesc {",
        "struct AqExprDesc {", "struct AqStmtDesc {", "struct AqSwitchCase {",
        "struct AqPartCursor {", "struct AqPartStep {" },
      { "AQ_NONE", "AQ_SYM_NONE", "AQ_BUILTIN_NONE", "aq_is_direct_call", "sync.h" },
      "bool use_ast_query(struct AqCallDesc cd, struct AqExprDesc ed, struct AqStmtDesc sd,\n"
      "                   sc_slice_c_uint32_t cases, sc_slice_enum_AqOperandSlot slots) {\n"
      "    const struct AqPartCursor cur = {};\n"
      "    const struct AqPartStep step = aq_next_part(sd, cases, cur);\n"
      "    const size_t n = aq_operand_count(ed);\n"
      "    if (n <= slots.len) (void)aq_fill_operand_slots(ed, slots);\n"
      "    const struct AqSwitchCase sc = { .stmt_count = 1U };\n"
      "    return aq_call_target_sym(cd) == 0U && aq_call_builtin_id(cd) == 58U &&\n"
      "           aq_operand_slot(ed, 0U) != AQ_OP_NONE && aq_switch_case_stmts(sc) == 1U &&\n"
      "           step.has_part;\n"
      "}\n" },
    { "src/sema/checks.sc", "checks_sc.c", "checks_sc.h",
      test_checks,
      { "enum CkExprKind : uint8_t {", "enum CkTypeKind : uint8_t {", "enum CkPrimKind : uint8_t {",
        "enum CkTokKind : uint16_t {", "enum CkIndexKind : uint8_t {", "enum CkArithCheck : uint8_t {",
        "enum CkScalarKind : uint8_t {", "struct CkIndexPlan {", "struct CkCallPlan {",
        "struct CkByteCallPlan {", "struct CkArithPlan {" },
      { "CK_NONE", "CK_BUILTIN_MAX_PARAMS", "ck_is_assign_tok", "ck_index_check", "sync.h" },
      "bool use_checks(struct CkIndexDesc id, struct CkCallDesc cd, struct CkScalar sc,\n"
      "                sc_slice_c_struct_CkEffectNode effs, sc_slice_c_struct_CkPlaceStep place,\n"
      "                sc_slice_c_uint8_t arg_eff, sc_slice_c_struct_CkExtentArgDesc eargs,\n"
      "                sc_slice_c_struct_CkExtentBufferPlan bufs) {\n"
      "    const struct CkIndexPlan ip = ck_index_plan(id, place, place.len, true);\n"
      "    const struct CkCallPlan cp = ck_call_plan(cd);\n"
      "    const struct CkExtentPlan ep = ck_extent_check(0, -1, 1, eargs.len, eargs);\n"
      "    const struct CkByteCallPlan bp = ck_byte_call_plan(true, 1, 2U, bufs.len, bufs);\n"
      "    const struct CkArithPlan ap = ck_arith_plan(CK_TOK_PLUS, sc, sc, sc, sc, true);\n"
      "    const struct CkArithPlan inc = ck_arith_plan_incdec(CK_TOK_PLUSPLUS, sc, sc, sc, true);\n"
      "    const struct CkArithPlan neg = ck_arith_plan_negate(sc, sc, true);\n"
      "    return ip.kind != CK_INDEX_RAW && cp.has_signature && ep.length_arg == 1 &&\n"
      "           bp.step_count <= 5U && ap.wraps && inc.wraps && neg.wraps &&\n"
      "           ck_has_effects(effs, effs.len) && ck_is_fixed_place(place, place.len) &&\n"
      "           ck_assign_target_first(false, false, true) &&\n"
      "           ck_assign_value_first(false, true, place, place.len) &&\n"
      "           ck_call_param(cd, 1U, 0U) && ck_call_holds_arg(CK_TY_SLICE, 0U, arg_eff.len, arg_eff) &&\n"
      "           ck_arith_check(CK_TOK_SLASH) == CK_ARITH_DIVISOR &&\n"
      "           ck_arith_base_op(CK_TOK_PLUS_EQ) == CK_TOK_PLUS && ck_arith_traps(sc, true);\n"
      "}\n" },
    { "src/sema/exits.sc", "exits_sc.c", "exits_sc.h",
      test_exits,
      { "enum ExKind : uint8_t {", "enum ExOwns : uint8_t {", "enum ExDropGuard : uint8_t {",
        "enum ExShortDrop : uint8_t {", "enum ExTypeKind : uint8_t {", "struct ExEntry {",
        "struct ExLenPlan {", "struct ExDropIn {", "struct ExDropOut {", "struct ExGrowPlan {",
        "} sc_slice_c_struct_ExEntry;" },
      { "ScExitStack", "ScDropPlan", "SC_EXIT_", "sync.h" },
      "bool use_exits(sc_slice_c_uint8_t base, sc_slice_uint8_t dst, sc_slice_c_struct_ExEntry entries, sc_slice_uint32_t out) {\n"
      "    const struct ExLenPlan lp = ex_drop_flag_len(base.len);\n"
      "    if (lp.ok && lp.len <= dst.len) (void)ex_format_drop_flag(base, dst);\n"
      "    const struct ExDropIn in = { .owns = EX_OWNS_YES, .ty_kind = EX_TY_PTR, .ty_owned = true };\n"
      "    const struct ExDropOut d = ex_drop_plan(in);\n"
      "    const struct ExGrowPlan g = ex_plan_grow(0U, 0U, 8U);\n"
      "    const size_t first = ex_plan_first(entries, 0U);\n"
      "    const size_t keep = ex_pop_count(entries, 1U);\n"
      "    uint32_t n = 0U;\n"
      "    if (entries.len - first <= out.len) n = ex_plan_order(entries, first, true, out);\n"
      "    return lp.ok && d.guard == EX_GUARD_ALWAYS && g.ok && keep <= entries.len && n <= entries.len;\n"
      "}\n" },
    { "src/sema/typeck.sc", "typeck_sc.c", "typeck_sc.h",
      test_typeck,
      { "enum TcCKind : uint8_t {", "enum TcPrimKind : uint8_t {", "enum TcTypeKind : uint8_t {",
        "enum TcFoldMode : uint8_t {", "enum TcWriteErr : uint8_t {", "enum TcTagMergeFlag : uint8_t {",
        "enum TcGenericAssocErr : uint8_t {", "struct TcTypeDesc {", "struct TcJoinPtrPlan {",
        "struct TcGenericPlan {", "} sc_slice_c_struct_TcSwitchCase;" },
      { "TC_SIZE_MAX", "tc_s64_lt", "ScTypeChecker", "SC_FOLD_", "sync.h" },
      "bool use_typeck(sc_slice_c_uint8_t mod, sc_slice_c_uint8_t raw, sc_slice_uint8_t dst,\n"
      "                sc_slice_c_struct_TcSwitchCase cases) {\n"
      "    const struct TcLenPlan mp = tc_mangle_mod_len(mod.len, raw.len);\n"
      "    if (mp.ok && mp.len <= dst.len) (void)tc_format_mangle_mod(mod, raw, dst);\n"
      "    const struct TcLenPlan tp = tc_mangle_tu_len(1U, raw.len);\n"
      "    if (tp.ok && tp.len <= dst.len) (void)tc_format_mangle_tu(1U, raw, dst);\n"
      "    const struct TcScalar i32 = { .kind = TC_C_INT, .bits = 32U };\n"
      "    const struct TcIntVal v = { .v = 1U, .t = i32 };\n"
      "    const struct TcFoldOut u = tc_fold_unary_int(TC_UOP_MINUS, v, i32, TC_FOLD_INTEGER_CONSTANT);\n"
      "    const struct TcFoldOut b = tc_fold_binary_int(TC_BOP_PLUS, v, v, i32, TC_FOLD_INTEGER_CONSTANT);\n"
      "    const struct TcGrowPlan g = tc_plan_grow(0U, 0U, 16U, 8U);\n"
      "    const struct TcBitfieldIn bf = { .type_bits = 32U, .width_is_const_int = true, .width = 4, .has_name = true };\n"
      "    const struct TcEqIn eq = { .a_kind = TC_TY_PRIM, .b_kind = TC_TY_PRIM, .a_arith = true, .b_arith = true };\n"
      "    return mp.ok && tp.ok && tc_fold_strict(TC_FOLD_INTEGER_CONSTANT) && !tc_fold_is_min(0U, i32) &&\n"
      "           !tc_fold_narrows_int(v, v) && u.ok && b.ok && !tc_is_banned_unsafe_libc(raw) &&\n"
      "           tc_is_stdckdint_prim(TC_PRIM_I32) && tc_bitfield_type_bits(TC_TY_PRIM, TC_PRIM_I32, 0U, 4U) == 32U &&\n"
      "           tc_check_bitfield_decl(bf) == TC_BF_OK && tc_int_literal_prim(1U, false, 0U, true, true) == TC_PRIM_I32 &&\n"
      "           tc_check_cast_rule(TC_TY_PRIM, false, true, TC_TY_PRIM, true) == TC_CAST_OK &&\n"
      "           tc_check_operand_rule(TC_BOP_PLUS, TC_TY_PRIM, TC_C_INT) == TC_OP_OK &&\n"
      "           tc_check_truth_rule(TC_TY_PRIM, true) == TC_TRUTH_OK && tc_check_equality_rule(eq) == TC_EQ_OK &&\n"
      "           !tc_check_switch_dup(cases, (struct TcSwitchCase){ .valid_value = true, .value = 1 }) &&\n"
      "           tc_check_nesting_depth(1U, 64U) && tc_array_bytes_fit(4U, 4U) && g.ok;\n"
      "}\n" },
    { "src/mir/lower.sc", "lower_sc.c", "lower_sc.h",
      test_lower,
      { "enum MirTermKind : uint8_t {", "enum MirLockKind : uint8_t {", "enum MirExprKind : uint8_t {",
        "enum MirTypeKind : uint8_t {", "enum MirTokKind : uint16_t {", "enum MirBuiltinKind : uint8_t {",
        "enum MirMoveReject : uint8_t {", "struct MirTermDesc {", "struct MirPlaceCore {",
        "struct MirBorrowThroughIn {", "} sc_slice_c_struct_MirTermDesc;" },
      { "MIR_NONE_VAL", "MIR_PLACE_DEPTH_MAX", "mir_is_assign_op", "ScLowerCtx", "sync.h" },
      "bool use_lower(sc_slice_c_struct_MirTermDesc terms, sc_slice_uint8_t seen, sc_slice_uint32_t queue,\n"
      "               sc_slice_c_struct_MirEnumValDesc evals, sc_slice_c_struct_MirVariantDesc vfields,\n"
      "               sc_slice_c_struct_MirPlaceStep steps, sc_slice_c_uint32_t pf, sc_slice_uint32_t of) {\n"
      "    const size_t n = (terms.len <= seen.len && terms.len <= queue.len)\n"
      "        ? mir_check_fallthrough_bfs(terms, 0U, seen, queue) : 0U;\n"
      "    const struct MirNullCmpOut nc = mir_match_null_cmp_plan((struct MirNullCmpIn){ .has_cond = true });\n"
      "    const struct MirTagCmpOut tc = mir_match_tag_cmp_plan((struct MirTagCmpIn){ .has_cond = true }, evals, evals.len);\n"
      "    const struct MirBorrowThroughOut bt = (pf.len >= 8U && of.len >= 8U)\n"
      "        ? mir_borrow_through_project((struct MirBorrowThroughIn){ .local_count = 1U }, pf, of)\n"
      "        : (struct MirBorrowThroughOut){};\n"
      "    const struct MirPlaceCore p = mir_computed_place((struct MirPlaceCore){ .local = 1U });\n"
      "    const struct MirLockCallOut lc = mir_lock_call_plan((struct MirLockCallIn){ .builtin = MIR_BI_NONE });\n"
      "    const struct MirLockStepsOut ls = mir_lock_steps_plan((struct MirLockStepsIn){ .expr_kind = MIR_EXPR_INT });\n"
      "    return n <= terms.len && !nc.matched && !tc.matched && !bt.valid && !lc.emit &&\n"
      "           ls.action == MIR_LOCK_ACT_NONE && mir_is_compound_assign(MIR_TOK_PLUS_EQ) &&\n"
      "           mir_guarded_root_peel(MIR_EXPR_INDEX, false, MIR_TY_ARRAY) &&\n"
      "           mir_guarded_root_ok(MIR_EXPR_IDENT, 1U, 4294967295U) &&\n"
      "           mir_find_variant_idx(vfields, vfields.len, 1U) <= 4294967295U &&\n"
      "           mir_reject_move_plan(false, false, false, false, steps, steps.len) == MIR_MOVE_OK &&\n"
      "           mir_expect_selects_plan((struct MirExpectSelectsIn){ .expr_kind = MIR_EXPR_TAKE }) == MIR_EXPECT_TAKE_PLACE &&\n"
      "           mir_rewrites_place_plan(MIR_EXPR_IDENT, 1U, 1U, 1U, true) &&\n"
      "           mir_same_span((struct MirSpanCore){ 1U, 2U, 3U }, (struct MirSpanCore){ 1U, 2U, 3U }) &&\n"
      "           mir_place_conflicts_core(p, p) && mir_loan_object_core(0U, false) == 1U;\n"
      "}\n" },
    { "src/check/flowck.sc", "flowck_sc.c", "flowck_sc.h",
      test_flowck,
      { "enum FlowNullState : uint8_t {", "enum FlowStmtKind : uint8_t {",
        "enum FlowTypeKind : uint8_t {", "enum FlowDiagKind : uint8_t {",
        "struct FlowSlot {", "struct FlowLocalDesc {", "struct FlowPlaceDesc {",
        "struct FlowStmtDesc {", "struct FlowBlockDesc {", "struct FlowDiagEvent {",
        "} sc_slice_struct_FlowSlot;" },
      { "flow_slot_equal", "ScNullState", "ScFlowSlot", "ScMirFunc", "sync.h" },
      "size_t use_flowck(sc_slice_c_struct_FlowLocalDesc locals, sc_slice_c_struct_FlowBlockDesc blocks,\n"
      "                  sc_slice_c_uint32_t preds, sc_slice_c_struct_FlowStmtDesc stmts,\n"
      "                  sc_slice_struct_FlowSlot in_st, sc_slice_struct_FlowSlot out_st,\n"
      "                  sc_slice_struct_FlowSlot tmp, sc_slice_struct_FlowDiagEvent diags) {\n"
      "    const struct FlowSlot a = { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 1 };\n"
      "    const struct FlowSlot b = flow_join(a, (struct FlowSlot){ .null_st = FLOW_NULL_NULL });\n"
      "    const struct FlowLocalDesc d = { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_is_nullable = true };\n"
      "    const struct FlowPlaceDesc p = { .local = 0U };\n"
      "    if (locals.len <= tmp.len) flow_forget_pointer_tags(locals, tmp);\n"
      "    const size_t n = (blocks.len == 0U || locals.len == 0U)\n"
      "        ? flow_solve_func(locals, blocks, preds, stmts, in_st, out_st, tmp, false, diags)\n"
      "        : (stmts.len == 0U ? flow_transfer_block(locals, stmts, 0U, 0U, 0U, tmp, false, diags, 0U) : 0U);\n"
      "    return b.null_st == flow_initial_null_state(d) && flow_whole_local(1U, p) && flow_local_forgets_tag(d) ? n : 1U;\n"
      "}\n" },
    { "src/check/lockck.sc", "lockck_sc.c", "lockck_sc.h",
      test_lockck,
      { "enum LockSetKind : uint8_t {", "enum LockStmtKind : uint8_t {",
        "enum LockRefKind : uint8_t {", "enum LockDropPhase : uint8_t {",
        "enum LockTermKind : uint8_t {", "enum LockStepKind : uint8_t {",
        "enum LockDiagKind : uint8_t {", "struct LockLocalDesc {",
        "struct LockFuncDesc {", "struct LockScratch {",
        "} sc_slice_struct_LockDiagEvent;" },
      { "LOCK_UNTRACKED", "lock_fn_off", "lock_release_lent", "ScLockCheck", "sync.h" },
      "size_t use_lockck(const struct LockFuncDesc *fn, struct LockScratch *sc, sc_slice_uint64_t set,\n"
      "                  sc_slice_c_struct_LockLocalDesc locals, sc_slice_c_struct_LockStmtDesc stmts,\n"
      "                  sc_slice_uint32_t tracked, sc_slice_uint8_t exposed) {\n"
      "    const struct LockLocalDesc l = { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true };\n"
      "    const struct LockPlaceDesc p = { .local = 0U };\n"
      "    if (set.len > 0U) { lock_set_add(set, 0U); lock_set_remove(set, 0U); }\n"
      "    const uint32_t tc = (locals.len <= tracked.len && locals.len <= exposed.len)\n"
      "        ? lock_prepare_locals(locals, stmts, tracked, exposed) : 0U;\n"
      "    const size_t n = (fn->blocks.len == 0U || fn->words == 0U) ? lock_solve_func(fn, sc, false) : (size_t)tc;\n"
      "    return lock_place_is_whole(p) && lock_may_hold(l, false, l) && (set.len == 0U || !lock_set_has((sc_slice_c_uint64_t){ set.ptr, set.len }, 0U)) ? n : 1U;\n"
      "}\n" },
};
static constexpr size_t MODULE_COUNT = sizeof MODULES / sizeof *MODULES;

#define STORAGE_ARENA "src/common/arena.sc"
#define STORAGE_INTERN "src/common/intern.sc"

/* Every standalone module has a row. The compiler also links the two
 * checked storage partitions, qualified together in test_storage_bundle. */
static void test_every_module(void) {
    glob_t found;
    REQUIRE(glob("src/*/*.sc", 0, nullptr, &found) == 0);
    size_t bundled = 0;
    for (size_t i = 0; i < found.gl_pathc; ++i) {
        if (!strcmp(found.gl_pathv[i], STORAGE_ARENA) || !strcmp(found.gl_pathv[i], STORAGE_INTERN)) {
            ++bundled;
            continue;
        }
        size_t row = 0;
        while (row < MODULE_COUNT && strcmp(MODULES[row].source, found.gl_pathv[i]) != 0) ++row;
        if (row == MODULE_COUNT) fprintf(stderr, "%s has no row in MODULES\n", found.gl_pathv[i]);
        REQUIRE(row < MODULE_COUNT);
    }
    REQUIRE(bundled == 2 && found.gl_pathc == MODULE_COUNT + bundled);
    globfree(&found);
}

/* What a stage emits for a module, for one target or, with a null option, the host. */
typedef struct Emitted {
    Blob unit, header;
} Emitted;

/* Keep the test-only bundle separate from the production module inventory. */
typedef struct Library {
    const char *unit, *header;
    const char *root, *exports;
    const char *const *sources;
    size_t count;
    void (*inspect)(const Setup *, const Emitted *, const char *target);
} Library;

static bool same_blob(Blob a, Blob b) {
    return a.size == b.size && memcmp(a.data, b.data, a.size) == 0;
}

static bool same_emitted(const Emitted *a, const Emitted *b) {
    return same_blob(a->unit, b->unit) && same_blob(a->header, b->header);
}

static void free_emitted(Emitted e) {
    free(e.unit.data);
    free(e.header.data);
}

/* Compare fresh outputs at the same paths. Inspect the Stage 1 files only
 * after byte equality, before retiring them. A null target selects the host. */
static Emitted check_emission(const Setup *s, const Library *lib, const char *target) {
    char unit[PATH_SIZE], header[PATH_SIZE], header_option[PATH_SIZE + 16], option[64];
    path_in(unit, s->work, lib->unit);
    path_in(header, s->work, lib->header);
    snprintf(header_option, sizeof header_option, "--lib-header=%s", header);
    const char *const stages[] = { s->stage0, s->compiler };
    const char **args = calloc(lib->count + 10, sizeof *args);
    REQUIRE(args != nullptr);
    size_t n = 1; /* args[0] selects the stage. */
    args[n++] = "emit-c";
    args[n++] = "--lib";
    args[n++] = header_option;
    if (lib->root) args[n++] = lib->root;
    if (lib->exports) args[n++] = lib->exports;
    args[n++] = "-o";
    args[n++] = unit;
    for (size_t j = 0; j < lib->count; ++j) args[n++] = lib->sources[j];
    if (target != nullptr) {
        snprintf(option, sizeof option, "--target=%s", target);
        args[n++] = option;
    }
    args[n] = nullptr;
    Emitted pair[2];
    for (size_t k = 0; k < 2; ++k) {
        args[0] = stages[k];
        require_success(args);
        pair[k] = (Emitted){ read_file(unit), read_file(header) };
        REQUIRE(pair[k].unit.size > 0 && pair[k].header.size > 0);
        REQUIRE(strstr(pair[k].unit.data, "stdbool.h") == nullptr && strstr(pair[k].unit.data, " main(") == nullptr);
        if (k == 1) {
            if (!same_emitted(&pair[0], &pair[1])) {
                fprintf(stderr, "stage mismatch for %s on %s\n", lib->unit, target ? target : "host");
                REQUIRE(false);
            }
            if (lib->inspect != nullptr) lib->inspect(s, &pair[1], target);
        }
        remove_file(s, lib->unit);
        remove_file(s, lib->header);
    }
    free(args);
    free_emitted(pair[0]);
    return pair[1];
}

/* Only the production modules have an additional, already linked copy. */
static size_t check_fixed_point(const Setup *s, const Library *lib, const Emitted *linked) {
    Emitted host = check_emission(s, lib, nullptr);
    if (linked != nullptr) REQUIRE(same_emitted(&host, linked));
    size_t others = 0;
    for (size_t i = 0; i < SELFHOST_TARGET_COUNT; ++i) {
        const char *triple = SELFHOST_TRIPLES[i];
        Emitted explicit_target = check_emission(s, lib, triple);
        bool as_host = same_emitted(&host, &explicit_target);
        REQUIRE(as_host || strcmp(triple, sc_target_default().triple) != 0);
        others += !as_host;
        free_emitted(explicit_target);
    }
    free_emitted(host);
    printf("PASS self-host fixed point: stage 0 and stage 1 emit identical %s and %s for the host and with each of %zu --target "
           "values, %zu of which change them\n", lib->unit, lib->header, SELFHOST_TARGET_COUNT, others);
    return others;
}

static size_t shared_header_workers(void);

static size_t test_fixed_point(const Setup *s, const Module *m) {
    char unit[PATH_SIZE], header[PATH_SIZE];
    path_in(unit, s->generated, m->unit);
    path_in(header, s->generated, m->header);
    Emitted linked = { read_file(unit), read_file(header) };
    const Library lib = { .unit = m->unit, .header = m->header, .sources = &m->source, .count = 1 };
    size_t others = check_fixed_point(s, &lib, &linked);
    free_emitted(linked);
    return others;
}

typedef struct FixedPointWorker {
    pid_t pid;
    size_t module_index;
    char dir_path[PATH_SIZE];
    char out_path[PATH_SIZE];
    char err_path[PATH_SIZE];
    char res_path[PATH_SIZE];
} FixedPointWorker;

static bool reap_fixed_point_worker(FixedPointWorker *workers, size_t worker_count,
                                    Blob *outs, Blob *errs, size_t *others_arr, size_t *active) {
    int status = 0;
    pid_t done;
    do {
        done = waitpid(-1, &status, 0);
    } while (done < 0 && errno == EINTR);
    REQUIRE(done > 0);
    size_t slot = worker_count;
    for (size_t i = 0; i < worker_count; ++i) {
        if (workers[i].pid == done) {
            slot = i;
            break;
        }
    }
    REQUIRE(slot < worker_count);
    FixedPointWorker *w = &workers[slot];
    const size_t idx = w->module_index;
    w->pid = 0;
    --*active;

    FILE *of = fopen(w->out_path, "rb");
    if (of != nullptr) {
        outs[idx] = read_stream(of);
        REQUIRE(fclose(of) == 0);
    }
    FILE *ef = fopen(w->err_path, "rb");
    if (ef != nullptr) {
        errs[idx] = read_stream(ef);
        REQUIRE(fclose(ef) == 0);
    }
    bool parsed_res = false;
    FILE *rf = fopen(w->res_path, "rb");
    if (rf != nullptr) {
        size_t val = 0;
        if (fscanf(rf, "%zu", &val) == 1) {
            others_arr[idx] = val;
            parsed_res = true;
        }
        REQUIRE(fclose(rf) == 0);
    }

    /* Clean up isolated temp directory and worker sidecars on both pass and fail. */
    char leftover[PATH_SIZE];
    path_in(leftover, w->dir_path, MODULES[idx].unit);
    (void)unlink(leftover);
    path_in(leftover, w->dir_path, MODULES[idx].header);
    (void)unlink(leftover);
    const int rm_dir = rmdir(w->dir_path);
    const int rm_out = unlink(w->out_path);
    const int rm_err = unlink(w->err_path);
    const int rm_res = unlink(w->res_path);

    const bool ok = of != nullptr && ef != nullptr && parsed_res &&
                    WIFEXITED(status) && WEXITSTATUS(status) == 0 && errs[idx].size == 0;
    if (!ok) {
        fprintf(stderr, "FAIL self-host fixed point [%s]", MODULES[idx].source);
        if (WIFEXITED(status)) fprintf(stderr, ": exit %d\n", WEXITSTATUS(status));
        else if (WIFSIGNALED(status)) fprintf(stderr, ": signal %d\n", WTERMSIG(status));
        else fprintf(stderr, ": status %d\n", status);
        if (errs[idx].size > 0) fwrite(errs[idx].data, 1, errs[idx].size, stderr);
        if (outs[idx].size > 0) fwrite(outs[idx].data, 1, outs[idx].size, stderr);
    }
    REQUIRE(rm_dir == 0 && (rm_out == 0 || errno == ENOENT) &&
            (rm_err == 0 || errno == ENOENT) && (rm_res == 0 || errno == ENOENT));
    return ok;
}

/* Bounded worker pool for per-module Stage 0/1 x (host + 5 targets) fixed-point checks.
 * Each worker uses an isolated temp directory; PASS lines print in deterministic module order. */
static size_t run_fixed_point_modules(const Setup *s) {
    const size_t worker_count = shared_header_workers();
    FixedPointWorker *workers = calloc(worker_count, sizeof *workers);
    Blob *outs = calloc(MODULE_COUNT, sizeof *outs);
    Blob *errs = calloc(MODULE_COUNT, sizeof *errs);
    size_t *others_arr = calloc(MODULE_COUNT, sizeof *others_arr);
    REQUIRE(workers != nullptr && outs != nullptr && errs != nullptr && others_arr != nullptr);
    const long parent_pid = (long)getpid();

    size_t next_mod = 0, active = 0;
    bool failed = false;
    while ((next_mod < MODULE_COUNT && !failed) || active > 0) {
        while (next_mod < MODULE_COUNT && !failed && active < worker_count) {
            size_t slot = worker_count;
            for (size_t i = 0; i < worker_count; ++i) {
                if (workers[i].pid == 0) {
                    slot = i;
                    break;
                }
            }
            REQUIRE(slot < worker_count);
            FixedPointWorker *w = &workers[slot];
            char name[64];
            snprintf(name, sizeof name, "fp_%ld_%zu_%zu", parent_pid, slot, next_mod);
            path_in(w->dir_path, s->work, name);
            snprintf(name, sizeof name, "fp_%ld_%zu_%zu.out", parent_pid, slot, next_mod);
            path_in(w->out_path, s->work, name);
            snprintf(name, sizeof name, "fp_%ld_%zu_%zu.err", parent_pid, slot, next_mod);
            path_in(w->err_path, s->work, name);
            snprintf(name, sizeof name, "fp_%ld_%zu_%zu.res", parent_pid, slot, next_mod);
            path_in(w->res_path, s->work, name);
            REQUIRE(mkdir(w->dir_path, 0700) == 0);
            w->module_index = next_mod;

            fflush(stdout);
            fflush(stderr);
            const pid_t pid = fork();
            if (pid < 0) {
                (void)rmdir(w->dir_path);
                REQUIRE(pid >= 0);
            }
            if (pid == 0) {
                const int out_fd = open(w->out_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                const int err_fd = open(w->err_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (out_fd < 0 || err_fd < 0 ||
                    dup2(out_fd, STDOUT_FILENO) < 0 || dup2(err_fd, STDERR_FILENO) < 0) {
                    _exit(126);
                }
                if (out_fd != STDOUT_FILENO && out_fd != STDERR_FILENO) close(out_fd);
                if (err_fd != STDOUT_FILENO && err_fd != STDERR_FILENO) close(err_fd);
                Setup sub = *s;
                snprintf(sub.work, sizeof sub.work, "%s", w->dir_path);
                const size_t others = test_fixed_point(&sub, &MODULES[w->module_index]);
                fflush(stdout);
                fflush(stderr);
                FILE *rf = fopen(w->res_path, "wb");
                if (rf == nullptr || fprintf(rf, "%zu\n", others) <= 0 || fclose(rf) != 0) _exit(125);
                _exit(0);
            }
            w->pid = pid;
            ++active;
            ++next_mod;
        }
        if (active > 0) {
            if (!reap_fixed_point_worker(workers, worker_count, outs, errs, others_arr, &active)) {
                failed = true;
            }
        }
    }

    size_t total_others = 0;
    for (size_t i = 0; i < MODULE_COUNT; ++i) {
        if (!failed && outs[i].size > 0) fwrite(outs[i].data, 1, outs[i].size, stdout);
        total_others += others_arr[i];
        free(outs[i].data);
        free(errs[i].data);
    }
    free(workers);
    free(outs);
    free(errs);
    free(others_arr);
    REQUIRE(!failed);
    return total_others;
}

/* ------------------------------------------------------------------------- */

typedef struct Case {
    const char *query;
    const char *answer;
} Case;

/* What SEMVER_HARNESS prints for its own string-literal arguments, before any query. */
static const char LITERAL_ANSWERS[] =
    "0 1 2 3 -6:5 -12:1 +14:7\n1\n2\n" /* "1.2.3-alpha.1+build.7", "", "1.2.3\0" */
    "-1\n1\n";

/* Numbers after "p", and after "e", are enum SvStatus values. */
static const Case PARSE_CASES[] = {
    { "p\t0.0.0", "0 0 0 0" },
    { "p\t1.2.3", "0 1 2 3" },
    { "p\t18446744073709551615.0.0", "0 18446744073709551615 0 0" },
    { "p\t1.2.3-alpha.1", "0 1 2 3 -6:5 -12:1" },
    { "p\t1.2.3-0", "0 1 2 3 -6:1" },
    { "p\t1.2.3-0a.-", "0 1 2 3 -6:2 -9:1" },
    { "p\t1.2.3+001.b-7", "0 1 2 3 +6:7" },
    { "p\t1.2.3-rc.1+b", "0 1 2 3 -6:2 -9:1 +11:1" },
    { "p\t", "1" },
    { "p\t1", "2" },
    { "p\t1.2", "2" },
    { "p\t1.2.", "2" },
    { "p\t1.2.3.4", "2" },
    { "p\t01.2.3", "2" },
    { "p\t1.02.3", "2" },
    { "p\t1.2.03", "2" },
    { "p\tv1.2.3", "2" },
    { "p\t 1.2.3", "2" },
    { "p\t1.2.3 ", "2" },
    { "p\t-1.2.3", "2" },
    { "p\t18446744073709551616.0.0", "2" },
    { "p\t1.2.3-a_b", "2" },
    { "p\t1.2.3-", "4" },
    { "p\t1.2.3-a..b", "4" },
    { "p\t1.2.3-a.", "4" },
    { "p\t1.2.3-01", "4" },
    { "p\t1.2.3+", "5" },
    { "p\t1.2.3+a..b", "5" },
    { "p\t1.2.3-1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1", "3" },
};

/* Ascending SemVer 2.0.0 section 11 precedence; every pair is compared. */
static const char *const PRECEDENCE[] = {
    "0.0.1", "0.1.0", "1.0.0-0", "1.0.0-2", "1.0.0-10", "1.0.0-99999999999999999999", "1.0.0--", "1.0.0-0a",
    "1.0.0-A", "1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-alphabet", "1.0.0-beta", "1.0.0-beta.2",
    "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0", "1.0.1", "1.2.0", "1.10.0", "2.0.0", "10.0.0",
};
static constexpr size_t PRECEDENCE_COUNT = sizeof PRECEDENCE / sizeof *PRECEDENCE;

static const Case ORDER_CASES[] = {
    { "c\t1.0.0+a\t1.0.0+b", "0" },
    { "c\t1.0.0-x+a\t1.0.0-x", "0" },
    { "c\t1.0.0+z\t1.0.1", "-1" },
};

static const Case MATCH_CASES[] = {
    /* Caret keeps the leftmost nonzero part given; a bare version is a caret. */
    { "m\t^1.2.3\t1.2.3", "1" }, { "m\t^1.2.3\t1.9.0", "1" }, { "m\t^1.2.3\t1.2.2", "0" }, { "m\t^1.2.3\t2.0.0", "0" },
    { "m\t1.2.3\t1.9.0", "1" }, { "m\t1.2.3\t2.0.0", "0" }, { "m\t^0.2.3\t0.2.9", "1" }, { "m\t^0.2.3\t0.3.0", "0" },
    { "m\t^0.0.3\t0.0.3", "1" }, { "m\t^0.0.3\t0.0.4", "0" }, { "m\t^0.0\t0.0.9", "1" }, { "m\t^0.0\t0.1.0", "0" },
    { "m\t^0\t0.9.9", "1" }, { "m\t^0\t1.0.0", "0" }, { "m\t^1\t1.99.0", "1" },
    /* Tilde keeps MAJOR.MINOR, or MAJOR alone. */
    { "m\t~1.2.3\t1.2.9", "1" }, { "m\t~1.2.3\t1.3.0", "0" }, { "m\t~1.2.3\t1.2.2", "0" }, { "m\t~1.2\t1.2.0", "1" },
    { "m\t~1.2\t1.3.0", "0" }, { "m\t~1\t1.9.0", "1" }, { "m\t~1\t2.0.0", "0" },
    { "m\t=1.2.3\t1.2.3", "1" }, { "m\t=1.2.3\t1.2.3+b", "1" }, { "m\t=1.2.3\t1.2.4", "0" }, { "m\t=1.2\t1.2.9", "1" },
    { "m\t=1\t1.7.0", "1" }, { "m\t=1\t2.0.0", "0" },
    { "m\t>1.2.3\t1.2.4", "1" }, { "m\t>1.2.3\t1.2.3", "0" }, { "m\t>1.2\t1.2.9", "0" }, { "m\t>1.2\t1.3.0", "1" },
    { "m\t>1\t1.9.9", "0" }, { "m\t>1\t2.0.0", "1" },
    { "m\t>=1.2.3\t1.2.3", "1" }, { "m\t>=1.2.3\t1.2.2", "0" }, { "m\t>=1.2\t1.2.0", "1" }, { "m\t>=1.2\t1.1.9", "0" },
    { "m\t<1.2.3\t1.2.2", "1" }, { "m\t<1.2.3\t1.2.3", "0" }, { "m\t<1.2\t1.1.9", "1" }, { "m\t<1.2\t1.2.0", "0" },
    { "m\t<=1.2.3\t1.2.3", "1" }, { "m\t<=1.2.3\t1.2.4", "0" }, { "m\t<=1.2\t1.2.9", "1" }, { "m\t<=1\t1.9.9", "1" },
    { "m\t<=1\t2.0.0", "0" }, { "m\t*\t0.0.1", "1" }, { "m\t *  \t9.9.9", "1" },
    /* Every clause must hold. */
    { "m\t>=1.2.0, <2.0.0\t1.9.9", "1" }, { "m\t>=1.2.0, <2.0.0\t2.0.0", "0" }, { "m\t>= 1.2 ,< 1.5,>1.3\t1.4.0", "1" },
    { "m\t>= 1.2 ,< 1.5,>1.3\t1.3.9", "0" }, { "m\t*,=1\t2.0.0", "0" },
    /* A prerelease needs a clause that names one of the same release. */
    { "m\t*\t1.0.0-a", "0" }, { "m\t^1.2.3\t1.2.4-a", "0" }, { "m\t>=1.2.3-a\t1.2.3-b", "1" },
    { "m\t>=1.2.3-b\t1.2.3-a", "0" }, { "m\t>=1.2.3-a\t1.2.4-a", "0" }, { "m\t^1.2.3-a\t1.2.3", "1" },
    { "m\t>=1.0.0, <1.2.3-c\t1.2.3-b", "1" },
    /* Bad requirements: status, then the clause at fault. */
    { "m\t\t1.0.0", "e6 0:0" }, { "m\t \t1.0.0", "e7 1:0" }, { "m\t^1,\t1.0.0", "e7 3:0" }, { "m\t!1\t1.0.0", "e8 0:2" },
    { "m\t^1, **\t1.0.0", "e8 4:2" }, { "m\t^x\t1.0.0", "e9 0:2" }, { "m\t^1.x\t1.0.0", "e10 0:4" },
    { "m\t^1.*\t1.0.0", "e10 0:4" }, { "m\t^1.2.x\t1.0.0", "e11 0:6" }, { "m\t^1.2.3-\t1.0.0", "e4 0:7" },
    { "m\t^1.2.3 4\t1.0.0", "e12 0:8" }, { "m\t1.2-a\t1.0.0", "e12 0:5" }, { "m\t^01\t1.0.0", "e9 0:3" },
    { "m\t*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*\t1.0.0", "1" },
    { "m\t*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*\t1.0.0", "e13 0:65" },
};

/* The same query through semver.h. */
static void check_c_api(const char *query, const char *answer) {
    char text[1024];
    snprintf(text, sizeof text, "%s", query + 2);
    char *second = strchr(text, '\t');
    if (second != nullptr) *second++ = '\0';
    char err[128];
    ScSemver a = {}, b = {};
    if (query[0] == 'p') {
        bool parsed = sc_semver_parse(text, &a, err, sizeof err);
        REQUIRE(parsed == (strncmp(answer, "0 ", 2) == 0) && (err[0] == '\0') == parsed);
    } else if (query[0] == 'c') {
        REQUIRE(second != nullptr && sc_semver_parse(text, &a, err, sizeof err) &&
                sc_semver_parse(second, &b, err, sizeof err));
        REQUIRE(sc_semver_cmp(&a, &b) == atoi(answer));
    } else {
        ScSemverReq req = {};
        REQUIRE(second != nullptr && sc_semver_parse(second, &b, err, sizeof err));
        bool parsed = sc_semver_req_parse(text, &req, err, sizeof err);
        REQUIRE(parsed == (answer[0] != 'e') && (err[0] == '\0') == parsed);
        if (parsed) REQUIRE(sc_semver_req_matches(&req, &b) == (answer[0] == '1'));
        sc_semver_req_destroy(&req);
    }
    sc_semver_destroy(&a);
    sc_semver_destroy(&b);
}

static size_t ask(FILE *queries, FILE *answers, const char *query, const char *answer) {
    check_c_api(query, answer);
    REQUIRE(fprintf(queries, "%s\n", query) > 0 && fprintf(answers, "%s\n", answer) > 0);
    return 1;
}

static size_t ask_all(FILE *queries, FILE *answers, const Case *cases, size_t count) {
    for (size_t i = 0; i < count; ++i) ask(queries, answers, cases[i].query, cases[i].answer);
    return count;
}

static void test_semver(const Setup *s) {
    char query_path[PATH_SIZE], answer_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "queries");
    path_in(answer_path, s->work, "answers");
    path_in(binary, s->work, "harness");
    FILE *queries = fopen(query_path, "wb"), *answers = fopen(answer_path, "wb");
    REQUIRE(queries != nullptr && answers != nullptr);
    REQUIRE(fputs(LITERAL_ANSWERS, answers) >= 0);
    size_t count = ask_all(queries, answers, PARSE_CASES, sizeof PARSE_CASES / sizeof *PARSE_CASES);
    count += ask_all(queries, answers, ORDER_CASES, sizeof ORDER_CASES / sizeof *ORDER_CASES);
    count += ask_all(queries, answers, MATCH_CASES, sizeof MATCH_CASES / sizeof *MATCH_CASES);
    for (size_t i = 0; i < PRECEDENCE_COUNT; ++i) {
        for (size_t j = 0; j < PRECEDENCE_COUNT; ++j) {
            char query[128];
            snprintf(query, sizeof query, "c\t%s\t%s", PRECEDENCE[i], PRECEDENCE[j]);
            count += ask(queries, answers, query, i == j ? "0" : i < j ? "-1" : "1");
        }
    }
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);
    Blob expected = read_file(answer_path);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               SEMVER_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (strcmp(got.data, expected.data) != 0) fprintf(stderr, "wrong answers with %s:\n%s", backends[i], got.data);
        REQUIRE(got.size == expected.size && memcmp(got.data, expected.data, got.size) == 0);
        free(got.data);
        remove_file(s, "harness");
    }
    free(expected.data);
    remove_file(s, "queries");
    remove_file(s, "answers");
    printf("PASS self-host backends: %zu SemVer queries answered alike by filcc, native and the C API\n", count);
}

/* ------------------------------------------------------------------------- */

typedef struct Digest {
    size_t length;
    const char *hex;
    const char *text; /* Null for a prefix of the pattern i * 7 + 3. */
} Digest;

/* The NIST examples and the lengths around the padding boundaries, whose
 * digests came from another implementation (GNU coreutils sha256sum). */
static const Digest DIGESTS[] = {
    { 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "" },
    { 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc" },
    { 56, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
      "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" },
    { 55, "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b", nullptr },
    { 56, "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27", nullptr },
    { 63, "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055", nullptr },
    { 64, "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241", nullptr },
    { 65, "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e", nullptr },
    { 119, "9ce7368e4daf32341631b492e80359dc9f594b48453cd0dd5bf0b19279cc177e", nullptr },
    { 120, "7836b787757e95e58b3ca5aec90b1b004e8deba1e50e9675af9cabf1a13a04b5", nullptr },
    { 128, "d2742f1f4ac6bb7ca2b239ee18402ba8b3f9f8e652d2a72973c2b9ba11c08cf6", nullptr },
};
static constexpr size_t DIGEST_COUNT = sizeof DIGESTS / sizeof *DIGESTS;
static constexpr size_t TEXT_COUNT = 3; /* They come first. */
static constexpr size_t MILLION = 1'000'000;
static const char MILLION_HEX[] = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";

static void check_sha256_api(const uint8_t *data, size_t length, const char *hex) {
    uint8_t digest[32];
    char got[65];
    sc_sha256(data, length, digest);
    for (size_t i = 0; i < 32; ++i) snprintf(got + 2 * i, 3, "%02x", digest[i]);
    REQUIRE(strcmp(got, hex) == 0);
}

static void test_sha256(const Setup *s) {
    static constexpr size_t STEPS = 6; /* Chunk sizes SHA256_HARNESS tries after each first piece. */
    uint8_t pattern[128];
    for (size_t i = 0; i < sizeof pattern; ++i) pattern[i] = (uint8_t)(i * 7 + 3);
    char expected[2048];
    size_t used = 0, splits = 0;
    for (size_t i = 0; i < TEXT_COUNT; ++i) {
        const Digest *d = &DIGESTS[i];
        check_sha256_api((const uint8_t *)d->text, d->length, d->hex);
        used += (size_t)snprintf(expected + used, sizeof expected - used, "%s\n", d->hex);
    }
    used += (size_t)snprintf(expected + used, sizeof expected - used, "%s\n", MILLION_HEX);
    for (size_t i = TEXT_COUNT; i < DIGEST_COUNT; ++i) {
        const Digest *d = &DIGESTS[i];
        size_t ways = (d->length + 1) * STEPS;
        check_sha256_api(pattern, d->length, d->hex);
        used += (size_t)snprintf(expected + used, sizeof expected - used, "%zu %s %zu\n", d->length, d->hex, ways);
        REQUIRE(used < sizeof expected);
        splits += ways;
    }
    check_sha256_api(nullptr, 0, DIGESTS[0].hex);
    uint8_t *million = malloc(MILLION);
    REQUIRE(million != nullptr);
    memset(million, 'a', MILLION);
    check_sha256_api(million, MILLION, MILLION_HEX);
    free(million);

    char binary[PATH_SIZE];
    path_in(binary, s->work, "sha256");
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               SHA256_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, nullptr });
        if (strcmp(got.data, expected) != 0) fprintf(stderr, "wrong digests with %s:\n%s", backends[i], got.data);
        REQUIRE(strcmp(got.data, expected) == 0);
        free(got.data);
        Result trap = run_command_timeout((const char *const[]){ binary, "short", nullptr }, SECONDS);
        REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
        free_result(trap);
        remove_file(s, "sha256");
    }
    printf("PASS self-host backends: %zu SHA-256 digests and %zu streamed splits alike on filcc and native, "
           "the digests also through the C API\n", DIGEST_COUNT + 1, splits);
}

/* ------------------------------------------------------------------------- */

/* Valid documents, and their trees as TOML_HARNESS prints them. */
static const Case DOCUMENTS[] = {
    { "", "t{}" },
    { " \t\r\n# only a comment", "t{}" },
    { "\n# c\n\r\n  a=1 # c\r\n\t'b' = 2\n\"c\"=3", "t{\"a\"=1,\"b\"=2,\"c\"=3}" },
    { "a-b_9 = true\n0 = false", "t{\"a-b_9\"=true,\"0\"=false}" },
    { "\"\" = ''\n'k k' = \"\"", "t{\"\"=\"\",\"k k\"=\"\"}" },
    /* Integers. */
    { "a = [0, +1, -0, -17, 1_000_000]", "t{\"a\"=[0,1,0,-17,1000000]}" },
    { "a = 9223372036854775807\nb = -9223372036854775808", "t{\"a\"=9223372036854775807,\"b\"=-9223372036854775808}" },
    /* Strings and escapes. */
    { "a = \"\\b\\t\\n\\f\\r\\\"\\\\\t'\"", "t{\"a\"=\"\\08\\09\\0a\\0c\\0d\\22\\5c\\09'\"}" },
    { "a = \"\\u0041\\u007F\\u0080\\u07ff\\u0800\\uFFFF\\U00010000\\U0010ffff\"",
      "t{\"a\"=\"A\\7f\\c2\\80\\df\\bf\\e0\\a0\\80\\ef\\bf\\bf\\f0\\90\\80\\80\\f4\\8f\\bf\\bf\"}" },
    { "a = \"\\uD7FF\\uE000\"", "t{\"a\"=\"\\ed\\9f\\bf\\ee\\80\\80\"}" },
    { "a = \"\xc3\xa9\xff\"", "t{\"a\"=\"\\c3\\a9\\ff\"}" },
    { "a = 'C:\\n\"\t'", "t{\"a\"=\"C:\\5cn\\22\\09\"}" },
    /* U+0001 is the first character an escape may give. */
    { "a = \"x\\u0001y\\U00000001\"", "t{\"a\"=\"x\\01y\\01\"}" },
    { "\"a\\u0001b\" = 1\na = 2\n[\"a\\u0001\"]", "t{\"a\\01b\"=1,\"a\"=2,\"a\\01\"=h{}}" },
    /* Arrays and inline tables. */
    { "a = [ # c\n  1 , # c\n\r\n  [ ], [[2]],\n]", "t{\"a\"=[1,[],[[2]]]}" },
    { "a = {}\nb = { c = 1, 'd' = {e = [true]} }", "t{\"a\"=i{},\"b\"=i{\"c\"=1,\"d\"=i{\"e\"=[true]}}}" },
    /* Tables. */
    { "[a.b]\nx = 1\n[a]\ny = 2\n[a.c]", "t{\"a\"=h{\"b\"=h{\"x\"=1},\"y\"=2,\"c\"=h{}}}" },
    { "[ a . 'b c' ] # c", "t{\"a\"=t{\"b c\"=h{}}}" },
    { "[[a]]\nx = 1\n[a.b]\ny = 2\n[[a]]\n[a.b]\n[[a.c]]", "t{\"a\"=a[h{\"x\"=1,\"b\"=h{\"y\"=2}},h{\"b\"=h{},\"c\"=a[h{}]}]}" },
};

typedef struct Failure {
    const char *text;
    const char *message; /* What toml.h gives after "line LINE: ". */
    enum TmStatus status;
    size_t line;
    const char *about; /* The byte or name reported, as printed, or null. */
} Failure;

static const Failure FAILURES[] = {
    /* Integers. */
    { "a = [0, +1, -0, -17, 1_000_000, 0_]", "trailing underscore in integer literal", TM_TRAILING_UNDERSCORE, 1, nullptr },
    { "a = 9223372036854775808", "integer literal out of int64_t range", TM_INT_RANGE, 1, nullptr },
    { "a = -9223372036854775809", "negative integer literal out of int64_t range", TM_NEGATIVE_RANGE, 1, nullptr },
    { "a = -18446744073709551616", "integer literal out of int64_t range", TM_INT_RANGE, 1, nullptr },
    { "a = 01", "leading zeroes are not permitted in TOML integers", TM_LEADING_ZERO, 1, nullptr },
    { "a = 0_1", "leading zeroes are not permitted in TOML integers", TM_LEADING_ZERO, 1, nullptr },
    { "a = 1__0", "invalid underscore in integer literal", TM_BAD_UNDERSCORE, 1, nullptr },
    { "a = _1", "invalid value token", TM_BAD_VALUE, 1, nullptr },
    { "a = +", "invalid value token", TM_BAD_VALUE, 1, nullptr },
    { "a = truer", "invalid value token", TM_BAD_VALUE, 1, nullptr },
    { "a = 1.5", "unexpected trailing token '.'", TM_TRAILING_TOKEN, 1, "\".\"" },
    /* Strings and escapes. */
    { "a = \"\\uD800\"", "invalid unicode scalar value in string escape", TM_BAD_SCALAR, 1, nullptr },
    { "a = \"\\uDFFF\"", "invalid unicode scalar value in string escape", TM_BAD_SCALAR, 1, nullptr },
    { "a = \"\\U00110000\"", "invalid unicode scalar value in string escape", TM_BAD_SCALAR, 1, nullptr },
    { "a = \"\\UFFFFFFFF\"", "invalid unicode scalar value in string escape", TM_BAD_SCALAR, 1, nullptr },
    { "a = \"\\u12G4\"", "invalid hex digit in unicode escape", TM_BAD_HEX, 1, nullptr },
    { "a = \"\\u12", "incomplete unicode escape", TM_SHORT_UNICODE, 1, nullptr },
    { "a = \"\\x41\"", "unknown escape sequence '\\x'", TM_BAD_ESCAPE, 1, "\"x\"" },
    { "a = \"\\", "unterminated escape sequence", TM_OPEN_ESCAPE, 1, nullptr },
    { "a = \"b", "unterminated string literal", TM_OPEN_STRING, 1, nullptr },
    { "a = \"b\n\"", "unterminated or invalid control character in string", TM_STRING_CONTROL, 1, nullptr },
    { "a = \"\x7f\"", "unterminated or invalid control character in string", TM_STRING_CONTROL, 1, nullptr },
    { "a = 'b", "unterminated literal string", TM_OPEN_LITERAL, 1, nullptr },
    { "\n\na = '\x1f'", "invalid control character in literal string", TM_LITERAL_CONTROL, 3, nullptr },
    { "a = \"\"\"b\"\"\"", "multiline strings are not supported in strict TOML subset", TM_MULTILINE_STRING, 1, nullptr },
    { "a = '''b'''", "multiline literal strings are not supported in strict TOML subset", TM_MULTILINE_LITERAL, 1, nullptr },
    /* A NUL would end the C string early, so that "a\u0000b" read as a. */
    { "a = 1\n\"a\\u0000b\" = 2", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 2, nullptr },
    { "\"a\\u0000b\" = 1", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    { "\"\\U00000000\" = 1", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    { "a = \"x\\u0000y\"", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    { "a = \"x\\U00000000\"", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    { "\na = [\"b\", \"\\u0000\"]", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 2, nullptr },
    { "a = { \"b\\u0000\" = 1 }", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    { "[a.\"b\\u0000c\"]", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    { "[[\"a\\u0000\"]]", "NUL escape is not permitted in strings or keys", TM_NUL_ESCAPE, 1, nullptr },
    /* Arrays and inline tables. */
    { "a = [1\n\n", "expected ',' or ']' in array", TM_BAD_ARRAY, 3, nullptr },
    { "a = [1,\n", "unterminated array", TM_OPEN_ARRAY, 2, nullptr },
    { "a = [1 2]", "expected ',' or ']' in array", TM_BAD_ARRAY, 1, nullptr },
    { "a = [,]", "invalid value token", TM_BAD_VALUE, 1, nullptr },
    { "a = {b = 1,}", "expected key near '}'", TM_BAD_KEY, 1, "\"}\"" },
    { "a = {b = 1\n}", "expected ',' or '}' in inline table", TM_BAD_INLINE_TABLE, 1, nullptr },
    { "a = {b 1}", "expected '=' in inline table", TM_NO_INLINE_EQUALS, 1, nullptr },
    { "a = {b = 1, b = 2}", "duplicate key 'b'", TM_DUPLICATE_KEY, 1, "\"b\"" },
    { "a = {b = 1,", "expected key", TM_NO_KEY, 1, nullptr },
    /* Lines. */
    { "a", "expected '=' after key", TM_NO_EQUALS, 1, nullptr },
    { "a.b = 1", "expected '=' after key", TM_NO_EQUALS, 1, nullptr },
    { "a = ", "expected value", TM_NO_VALUE, 1, nullptr },
    { "a =\n1", "invalid value token", TM_BAD_VALUE, 1, nullptr },
    { "a = 1 b = 2", "unexpected trailing token 'b'", TM_TRAILING_TOKEN, 1, "\"b\"" },
    { "a = 1\r", "bare carriage return", TM_BARE_CR, 1, nullptr },
    { "a = 1\rb = 2", "bare carriage return", TM_BARE_CR, 1, nullptr },
    { "\xc3\xa9 = 1", "expected key near '\xc3'", TM_BAD_KEY, 1, "\"\\c3\"" },
    /* Tables. */
    { "[a]\n[b]\n[a]", "duplicate or conflicting table header '[a]'", TM_HEADER_CONFLICT, 3, "\"a\"" },
    { "a = {}\n[a]", "duplicate or conflicting table header '[a]'", TM_HEADER_CONFLICT, 2, "\"a\"" },
    { "[[a]]\n[a]\n", "duplicate or conflicting table header '[a]'", TM_HEADER_CONFLICT, 3, "\"a\"" },
    { "a = {}\n[a.b]", "table path segment 'a' conflicts with existing non-table key", TM_PATH_CONFLICT, 2, "\"a\"" },
    { "[t]\na = [{}]\n[t.a.b]", "table path segment 'a' conflicts with existing non-table key", TM_PATH_CONFLICT, 3, "\"a\"" },
    { "a = []\n[[a]]", "array-of-tables header conflicts with existing non-table-array key", TM_ARRAY_HEADER_CONFLICT, 2, nullptr },
    { "[a]\nb = 1\nb = 2", "duplicate key 'b'", TM_DUPLICATE_KEY, 3, "\"b\"" },
    { "[a", "expected ']' closing table header", TM_OPEN_HEADER, 1, nullptr },
    { "[[a]", "expected ']]' closing array-of-tables header", TM_OPEN_ARRAY_HEADER, 1, nullptr },
    { "[[a] ]", "expected ']]' closing array-of-tables header", TM_OPEN_ARRAY_HEADER, 1, nullptr },
    { "[]", "expected key near ']'", TM_BAD_KEY, 1, "\"]\"" },
    { "[a.]", "expected key near ']'", TM_BAD_KEY, 1, "\"]\"" },
    { "[a] b", "unexpected trailing token 'b'", TM_TRAILING_TOKEN, 1, "\"b\"" },
};

/* A document of `before`, `count` copies of `item`, `middle` and `count` copies
 * of `closing`. With a suffix, each item is followed by its number and that. */
typedef struct Limit {
    const char *before, *item, *suffix, *middle, *closing;
    size_t count;  /* The largest that parses; one more fails. */
    size_t values; /* In the largest tree, the root included. */
    enum TmStatus status;
    size_t line;
    const char *message;
} Limit;

static const Limit LIMITS[] = {
    { "a = \"", "v", nullptr, "\"", "", 4096, 2, TM_LONG_STRING, 1, "string exceeds max length (4096)" },
    { "a = \"v", "\\u20ac", nullptr, "\"", "", 1365, 2, TM_LONG_STRING, 1, "string exceeds max length (4096)" },
    { "a = '", "v", nullptr, "'", "", 4096, 2, TM_LONG_STRING, 1, "string exceeds max length (4096)" },
    { "", "k", nullptr, " = 1", "", 4096, 2, TM_LONG_KEY, 1, "key exceeds max length" },
    { "", "k", "=1\n", "", "", 4096, 4097, TM_TOO_MANY_KEYS, 4097, "TOML key limit exceeded (max 4096)" },
    { "a = [", "0,", nullptr, "]", "", 1024, 1026, TM_LONG_ARRAY, 1, "TOML array element limit exceeded (max 1024)" },
    { "a = [", "{},", nullptr, "]", "", 512, 514, TM_TOO_MANY_INLINE_TABLES, 1, "TOML table limit exceeded (max 512)" },
    { "", "[t", "]\n", "", "", 512, 513, TM_TOO_MANY_TABLES, 514, "TOML table limit exceeded" },
    { "", "[[t]]\n", nullptr, "", "", 512, 514, TM_TOO_MANY_TABLES, 514, "TOML table limit exceeded" },
    { "[a", ".a", nullptr, "]", "", 15, 17, TM_DEEP_HEADER, 1, "table header depth exceeded" },
    { "a = ", "[", nullptr, "", "]", 16, 17, TM_TOO_DEEP, 1, "TOML nesting depth exceeded (max 16)" },
    { "a = ", "{b = ", nullptr, "1", "}", 16, 18, TM_TOO_DEEP, 1, "TOML nesting depth exceeded (max 16)" },
};

static Blob limit_document(const Limit *l, size_t count) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr);
    fputs(l->before, out);
    for (size_t i = 0; i < count; ++i) {
        fputs(l->item, out);
        if (l->suffix != nullptr) fprintf(out, "%zu%s", i, l->suffix);
    }
    fputs(l->middle, out);
    for (size_t i = 0; i < count; ++i) fputs(l->closing, out);
    REQUIRE(fclose(out) == 0);
    return text;
}

/* The tree of a parsed document as TOML_HARNESS prints it. */
static void print_quoted(FILE *out, const char *text) {
    putc('"', out);
    for (const unsigned char *c = (const unsigned char *)text; *c != '\0'; ++c) {
        if (*c >= 0x20 && *c < 0x7f && *c != '"' && *c != '\\') putc(*c, out);
        else fprintf(out, "\\%02x", *c);
    }
    putc('"', out);
}

static void print_value(FILE *out, const ScTomlValue *v) {
    switch (v->kind) {
    case SC_TOML_STRING: print_quoted(out, v->str); return;
    case SC_TOML_BOOL: fputs(v->boolean ? "true" : "false", out); return;
    case SC_TOML_INT: fprintf(out, "%lld", (long long)v->integer); return;
    case SC_TOML_ARRAY:
        fputs(v->is_aot ? "a[" : "[", out);
        for (size_t i = 0; i < v->array.count; ++i) {
            if (i > 0) putc(',', out);
            print_value(out, v->array.items[i]);
        }
        putc(']', out);
        return;
    case SC_TOML_TABLE:
        fputs(v->table.inline_closed ? "i{" : v->table.explicit_header ? "h{" : "t{", out);
        for (size_t i = 0; i < v->table.count; ++i) {
            if (i > 0) putc(',', out);
            print_quoted(out, v->table.entries[i].key);
            putc('=', out);
            print_value(out, v->table.entries[i].val);
            REQUIRE(sc_toml_table_get(&v->table, v->table.entries[i].key) == v->table.entries[i].val);
        }
        putc('}', out);
        return;
    }
}

static size_t count_values(const ScTomlValue *v) {
    size_t total = 1;
    if (v->kind == SC_TOML_ARRAY) {
        for (size_t i = 0; i < v->array.count; ++i) total += count_values(v->array.items[i]);
    } else if (v->kind == SC_TOML_TABLE) {
        for (size_t i = 0; i < v->table.count; ++i) total += count_values(v->table.entries[i].val);
    }
    return total;
}

static void require_message(const char *text, size_t length, const char *expected) {
    char err[256];
    ScTomlValue *root = nullptr;
    REQUIRE(!sc_toml_parse(text, length, &root, err, sizeof err) && root == nullptr);
    if (strcmp(err, expected) != 0) fprintf(stderr, "expected \"%s\", got \"%s\"\n", expected, err);
    REQUIRE(strcmp(err, expected) == 0);
    char cut[8];
    REQUIRE(!sc_toml_parse(text, length, &root, cut, sizeof cut));
    REQUIRE(strlen(cut) == sizeof cut - 1 && memcmp(cut, expected, sizeof cut - 1) == 0);
    REQUIRE(!sc_toml_parse(text, length, &root, nullptr, 0));
}

/* What the harness should print for a document that fails, after checking that
 * toml.h gives the message. */
static void expect_failure(FILE *answers, const char *text, size_t length, enum TmStatus status, size_t line,
                           const char *message, const char *about) {
    char expected[256];
    snprintf(expected, sizeof expected, "line %zu: %s", line, message);
    require_message(text, length, expected);
    fprintf(answers, "!%d %zu%s%s\n", (int)status, line, about != nullptr ? " " : "", about != nullptr ? about : "");
}

static void ask_document(FILE *queries, char kind, const char *text, size_t length) {
    REQUIRE(fprintf(queries, "%c %zu\n", kind, length) > 0 && fwrite(text, 1, length, queries) == length);
}

/* Every kind of key and string. No byte of it may be replaced by a NUL. */
static const char NUL_TARGET[] = "bare = \"basic\" # c\n\"quoted\" = 'literal'\n'k' = { i = [\"x\"] }\n[t.\"u\"]\n";

/* Limits too large for the harness, and input toml.sc rejects before reading it. */
static void check_toml_api(void) {
    char err[64];
    ScTomlValue *root = nullptr;
    REQUIRE(!sc_toml_parse(nullptr, 0, &root, err, sizeof err) && strcmp(err, "null TOML input") == 0);
    char cut[sizeof NUL_TARGET];
    for (size_t i = 0; i < sizeof NUL_TARGET - 1; ++i) {
        memcpy(cut, NUL_TARGET, sizeof cut);
        cut[i] = '\0';
        require_message(cut, sizeof cut - 1, "TOML input contains NUL byte");
    }

    char *text = malloc(SC_TOML_MAX_FILE_BYTES + 1);
    REQUIRE(text != nullptr);
    memset(text, '\n', SC_TOML_MAX_FILE_BYTES + 1);
    REQUIRE(sc_toml_parse(text, SC_TOML_MAX_FILE_BYTES, &root, err, sizeof err) && root->table.count == 0);
    sc_toml_free(root);
    require_message(text, SC_TOML_MAX_FILE_BYTES + 1, "TOML input exceeds max size (1048576 bytes)");

    /* No document has more values for its length, so the parser's nodes suffice. */
    size_t used = 0;
    memcpy(text, "a=[", used = 3);
    for (size_t i = 0; i < SC_TOML_MAX_ARRAY_ELEMS - 2; ++i) {
        text[used++] = '[';
        for (size_t k = 0; k < 511; ++k) {
            text[used++] = '0';
            text[used++] = k < 510 ? ',' : ']';
        }
        text[used++] = ',';
    }
    text[used - 1] = ']';
    REQUIRE(used < SC_TOML_MAX_FILE_BYTES && sc_toml_parse(text, used, &root, err, sizeof err));
    REQUIRE(count_values(root) == 2 + (SC_TOML_MAX_ARRAY_ELEMS - 2) * 512);
    sc_toml_free(root);
    free(text);
}

static void test_toml(const Setup *s) {
    static constexpr size_t DOCUMENT_COUNT = sizeof DOCUMENTS / sizeof *DOCUMENTS;
    static constexpr size_t FAILURE_COUNT = sizeof FAILURES / sizeof *FAILURES;
    static constexpr size_t LIMIT_COUNT = sizeof LIMITS / sizeof *LIMITS;
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "documents");
    path_in(binary, s->work, "toml");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    for (size_t i = 0; i < DOCUMENT_COUNT; ++i) {
        const Case *d = &DOCUMENTS[i];
        size_t length = strlen(d->query);
        char err[256];
        ScTomlValue *root = nullptr;
        bool parsed = sc_toml_parse(d->query, length, &root, err, sizeof err);
        if (!parsed) fprintf(stderr, "%s: %s\n", d->query, err);
        REQUIRE(parsed && err[0] == '\0');
        Blob tree = {};
        FILE *out = open_memstream(&tree.data, &tree.size);
        REQUIRE(out != nullptr);
        print_value(out, root);
        REQUIRE(fclose(out) == 0);
        if (strcmp(tree.data, d->answer) != 0) fprintf(stderr, "expected %s, got %s\n", d->answer, tree.data);
        REQUIRE(strcmp(tree.data, d->answer) == 0);
        free(tree.data);
        sc_toml_free(root);
        ask_document(queries, 'd', d->query, length);
        ask_document(queries, 'r', d->query, length);
        fprintf(answers, "%s\nroom\n", d->answer);
    }
    for (size_t i = 0; i < FAILURE_COUNT; ++i) {
        const Failure *f = &FAILURES[i];
        size_t length = strlen(f->text);
        ask_document(queries, 'd', f->text, length);
        expect_failure(answers, f->text, length, f->status, f->line, f->message, f->about);
    }
    for (size_t i = 0; i < LIMIT_COUNT; ++i) {
        const Limit *l = &LIMITS[i];
        Blob text = limit_document(l, l->count);
        char err[256];
        ScTomlValue *root = nullptr;
        REQUIRE(sc_toml_parse(text.data, text.size, &root, err, sizeof err) && count_values(root) == l->values);
        sc_toml_free(root);
        ask_document(queries, 'n', text.data, text.size);
        fprintf(answers, "%zu\n", l->values);
        free(text.data);
        text = limit_document(l, l->count + 1);
        ask_document(queries, 'n', text.data, text.size);
        expect_failure(answers, text.data, text.size, l->status, l->line, l->message, nullptr);
        free(text.data);
    }
    ask_document(queries, 'z', NUL_TARGET, sizeof NUL_TARGET - 1);
    fputs("nul bytes rejected\n", answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);
    check_toml_api();

    char trap_path[PATH_SIZE];
    path_in(trap_path, s->work, "trap");
    FILE *trap_query = fopen(trap_path, "wb");
    REQUIRE(trap_query != nullptr);
    ask_document(trap_query, 'd', "a = 1\nb = 2", 11);
    REQUIRE(fclose(trap_query) == 0);
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               TOML_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (strcmp(got.data, expected.data) != 0) fprintf(stderr, "wrong trees with %s:\n%s", backends[i], got.data);
        REQUIRE(got.size == expected.size && memcmp(got.data, expected.data, got.size) == 0);
        free(got.data);
        Result trap = run_command_timeout((const char *const[]){ binary, trap_path, "short", nullptr }, SECONDS);
        REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "t{\"a\"=1,") == 0);
        free_result(trap);
        remove_file(s, "toml");
    }
    free(expected.data);
    remove_file(s, "documents");
    remove_file(s, "trap");
    printf("PASS self-host backends: %zu TOML trees with their buffer sizes, %zu errors and %zu limits alike on "
           "filcc, native and the C API\n", DOCUMENT_COUNT, FAILURE_COUNT, LIMIT_COUNT);
}

/* ------------------------------------------------------------------------- */

static void test_index(const Setup *s) {
    char query_path[PATH_SIZE], file[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "texts");
    path_in(file, s->work, "index-file");
    path_in(binary, s->work, "index");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    IndexCounts counts = selfhost_index_cases(file, queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    /* A tree that is one node short, a dependency whose "registry" is the node that is
     * missing, and a package name too short for its path. */
    char short_path[PATH_SIZE], dep_path[PATH_SIZE], name_path[PATH_SIZE], dep[512];
    path_in(short_path, s->work, "short");
    path_in(dep_path, s->work, "dep");
    path_in(name_path, s->work, "name");
    write_file(short_path, "j 13\n{\"a\":1,\"b\":2}");
    static const char DEP[] = "{\"name\":\"demo\",\"vers\":\"1.0.0\",\"cksum\":\"0000000000000000000000000000000000000000000000000000000000000000\","
                              "\"safety_tier\":\"pure\",\"deps\":[{\"name\":\"a\",\"req\":\"1\",\"kind\":null,\"registry\":null}]}";
    snprintf(dep, sizeof dep, "p %zu\n%s", sizeof DEP - 1, DEP);
    write_file(dep_path, dep);
    write_file(name_path, "b 0\n");
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               INDEX_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (strcmp(got.data, expected.data) != 0) fprintf(stderr, "wrong answers with %s:\n%s", backends[i], got.data);
        REQUIRE(got.size == expected.size && memcmp(got.data, expected.data, got.size) == 0);
        free(got.data);
        Result trap = run_command_timeout((const char *const[]){ binary, short_path, "short", nullptr }, SECONDS);
        REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "{\"a\":1,") == 0);
        free_result(trap);
        trap = run_command_timeout((const char *const[]){ binary, dep_path, "short", nullptr }, SECONDS);
        REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "dep ") == 0);
        free_result(trap);
        trap = run_command_timeout((const char *const[]){ binary, name_path, nullptr }, SECONDS);
        REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && trap.out.size == 0);
        free_result(trap);
        remove_file(s, "index");
    }
    free(expected.data);
    static const char *const files[] = { "texts", "index-file", "short", "dep", "name" };
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) remove_file(s, files[i]);
    printf("PASS self-host backends: %zu JSON trees with their buffer sizes, %zu JSON errors, %zu limits, %zu index files "
           "and %zu URLs, paths and ETags alike on filcc, native and the C API\n",
           counts.trees, counts.json_errors, counts.limits, counts.files, counts.urls);
}

/* ------------------------------------------------------------------------- */

static void test_resolve(const Setup *s) {
    char query_path[PATH_SIZE], dir[PATH_SIZE], binary[PATH_SIZE], short_path[PATH_SIZE];
    path_in(query_path, s->work, "registries");
    path_in(dir, s->work, "resolve-files");
    path_in(binary, s->work, "resolve");
    path_in(short_path, s->work, "short");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    ResolveCounts counts = selfhost_resolve_cases(dir, queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    /* Arrays that end before the last match or requirement that the search reads, also
     * where that is a requirement on a package that another registry was asked for. */
    static const struct { const char *text, *answer, *trapped[2]; } SHORT[] = {
        { "r|a|^1|0|pure\nr|b|*|0|pure\np|a|0\nv|1.0.0|-\nv|0.9.0|-\np|b|0\nv|1.0.0|-\n.\n", "a b > a=1.0.0 b=1.0.0\n", { "a b ", "a " } },
        { "r|a|*|0|pure\nr|b|*|1|pure\np|a|0\nv|1.0.0|-\nd|b|*\np|b|1\nv|1.0.0|-\n.\n", "a > !registries b 1 0\n", { "a ", "a " } },
    };
    static const char *const ARRAYS[] = { "matches", "requirements" };
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               RESOLVE_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (strcmp(got.data, expected.data) != 0) fprintf(stderr, "wrong answers with %s:\n%s", backends[i], got.data);
        REQUIRE(got.size == expected.size && memcmp(got.data, expected.data, got.size) == 0);
        free(got.data);
        for (size_t c = 0; c < sizeof SHORT / sizeof *SHORT; ++c) {
            write_file(short_path, SHORT[c].text);
            got = command_output((const char *const[]){ binary, short_path, nullptr });
            REQUIRE(strcmp(got.data, SHORT[c].answer) == 0);
            free(got.data);
            for (size_t t = 0; t < sizeof ARRAYS / sizeof *ARRAYS; ++t) {
                Result trap = run_command_timeout((const char *const[]){ binary, short_path, ARRAYS[t], nullptr }, SECONDS);
                REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, SHORT[c].trapped[t]) == 0);
                free_result(trap);
            }
        }
        remove_file(s, "resolve");
    }
    free(expected.data);
    remove_file(s, "registries");
    remove_file(s, "short");
    printf("PASS self-host backends: %zu solved registries, %zu errors and %zu limits of the dependency solver alike on "
           "filcc, native and the C API\n", counts.solved, counts.failed, counts.limits);
}

/* ------------------------------------------------------------------------- */

/* Which target each table takes for the host, on hosts this gate does not run on. The
 * macros come after every header, so that only the tables see them. */
static void check_hosts(const Setup *s) {
    static const struct { const char *macros; size_t target; } HOSTS[] = {
        { "", TG_X86_64_LINUX_GNU },
        { "#define __aarch64__ 1\n", TG_AARCH64_LINUX_GNU },
        { "#define _WIN32 1\n", TG_X86_64_WINDOWS_MSVC },
        { "#define __APPLE__ 1\n#define __aarch64__ 1\n", TG_AARCH64_MACOS },
        { "#define __APPLE__ 1\n", TG_X86_64_MACOS },
    };
    static_assert(sizeof HOSTS / sizeof *HOSTS == SELFHOST_TARGET_COUNT);
    char program[PATH_SIZE], binary[PATH_SIZE], unit[PATH_SIZE], include[PATH_SIZE + 2];
    path_in(program, s->work, "host.c");
    path_in(binary, s->work, "host");
    path_in(unit, s->generated, "target_sc.c");
    snprintf(include, sizeof include, "-I%s", s->generated);
    for (size_t i = 0; i < sizeof HOSTS / sizeof *HOSTS; ++i) {
        char text[2048];
        int n = snprintf(text, sizeof text,
                         "#include \"common/target.h\"\n#include \"target_sc.h\"\n#include <stddef.h>\n#include <string.h>\n"
                         "#undef _WIN32\n#undef __APPLE__\n#undef __aarch64__\n%s"
                         "#include \"common/target_host.c\"\n"
                         "#define sc_target_default stage0_target_default\n"
                         "#define sc_target_parse stage0_target_parse\n"
                         "#define sc_target_list_help stage0_target_list_help\n"
                         "#include \"common/target.c\"\n"
                         "#undef sc_target_default\n"
                         "int main(void) {\n"
                         "    const ScTargetInfo shipped = sc_target_default(), stage0 = stage0_target_default();\n"
                         "    return strcmp(shipped.triple, \"%s\") == 0 && strcmp(stage0.triple, \"%s\") == 0 ? 0 : 1;\n"
                         "}\n", HOSTS[i].macros, SELFHOST_TRIPLES[HOSTS[i].target], SELFHOST_TRIPLES[HOSTS[i].target]);
        REQUIRE(n > 0 && (size_t)n < sizeof text);
        write_file(program, text);
        require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Isrc",
                                               "-Iinclude", "-Istdlib", include, "-o", binary, program, unit, nullptr });
        require_success((const char *const[]){ binary, nullptr });
    }
    remove_file(s, "host.c");
    remove_file(s, "host");
}

/* Stage 0's target.c against target_host.c and target.sc, which the compiler links. */
static void test_target(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "names");
    path_in(binary, s->work, "target");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    TargetCounts counts = selfhost_target_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);
    check_hosts(s);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "info", "triple" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               TARGET_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "target");
    }
    free(expected.data);
    remove_file(s, "names");

    /* The strings as the command line shows them, which both stages take from their own table. */
    static const char *const SHOWN[][4] = { { "--help" }, { "emit-c", "--lib", "--target=x86_64-linux", "none.sc" } };
    for (size_t i = 0; i < sizeof SHOWN / sizeof *SHOWN; ++i) {
        const char *const *a = SHOWN[i];
        Result stage0 = run_command_timeout((const char *const[]){ s->stage0, a[0], a[1], a[2], a[3], nullptr }, SECONDS);
        Result shipped = run_command_timeout((const char *const[]){ s->compiler, a[0], a[1], a[2], a[3], nullptr }, SECONDS);
        REQUIRE(stage0.status == shipped.status && same_blob(stage0.out, shipped.out) && same_blob(stage0.err, shipped.err));
        REQUIRE(strstr(i == 0 ? shipped.out.data : shipped.err.data, sc_target_list_help()) != nullptr);
        free_result(stage0);
        free_result(shipped);
    }
    printf("PASS self-host target table: %zu fields of %zu targets, the host on each of them, the help text and %zu refused "
           "names alike in stage 0's target.c, the shipped target.sc and both backends, and 2 traps\n",
           counts.fields, SELFHOST_TARGET_COUNT, counts.rejected);
}

/* ------------------------------------------------------------------------- */

/* Stage 0's bitset.c against bitset_host.c and bitset.sc, which the compiler links. */
static void test_bitset(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "sets");
    path_in(binary, s->work, "bitset");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    BitsetCounts counts = selfhost_bitset_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "set", "clear", "test" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               BITSET_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "bitset");
    }
    free(expected.data);
    remove_file(s, "sets");

    /* C may pass one set twice to an operation that changes it. Safe C23 may not. */
    static const char *const UPDATES[] = { "union_with", "intersect_with", "diff_with", "copy" };
    char source[PATH_SIZE], unit[PATH_SIZE];
    path_in(source, s->work, "alias.sc");
    path_in(unit, s->work, "alias.c");
    for (size_t i = 0; i < sizeof UPDATES / sizeof *UPDATES; ++i) {
        char text[256];
        snprintf(text, sizeof text, "#include \"common/bitset.sc\"\nvoid twice(uint64_t[_Slice] s) { (void)sc_bitset_core_%s(s, s); }\n",
                 UPDATES[i]);
        write_file(source, text);
        Result r = run_command_timeout((const char *const[]){ s->compiler, "emit-c", "--lib", "-I", "src", "-o", unit, source,
                                                              nullptr }, SECONDS);
        if (strstr(r.err.data, "error[SC0401]") == nullptr) fprintf(stderr, "expected SC0401 for:\n%s%s", text, r.err.data);
        REQUIRE(r.status == 1 && strstr(r.err.data, "error[SC0401]") != nullptr && access(unit, F_OK) != 0);
        free_result(r);
    }
    remove_file(s, "alias.sc");
    printf("PASS self-host bit sets: %zu comparisons at %zu widths alike in stage 0's bitset.c and the shipped bitset.sc, a set "
           "with itself included, a fault in each of %zu operations found, %zu queries alike on filcc and native, and 3 traps\n",
           counts.comparisons, counts.widths, counts.faults, counts.queries);
}

/* ------------------------------------------------------------------------- */

/* Stage 0's lex.c against lex_host.c and lex.sc, which the compiler links. */
static void test_lex(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE], source[PATH_SIZE], unit[PATH_SIZE];
    path_in(query_path, s->work, "texts");
    path_in(binary, s->work, "lex");
    path_in(source, s->work, "error.sc");
    path_in(unit, s->work, "error.c");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    LexCounts counts = selfhost_lex_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "strip", "unescape" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               LEX_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong tokens with %s\n", backends[i]);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        got = command_output((const char *const[]){ binary, query_path, "next", nullptr });
        REQUIRE(strcmp(got.data, "past end\n") == 0);
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "lex");
    }
    free(expected.data);
    remove_file(s, "texts");

    /* The errors as both compilers print them. */
    for (size_t i = 0; i < sizeof SELFHOST_LEX_ERRORS / sizeof *SELFHOST_LEX_ERRORS; ++i) {
        static const char *const CODES[] = { "error[SC0101]", "error[SC0102]", "error[SC0103]", "error[SC0104]", "error[SC0105]",
                                             "error[SC0105]" };
        static_assert(sizeof CODES / sizeof *CODES == sizeof SELFHOST_LEX_ERRORS / sizeof *SELFHOST_LEX_ERRORS);
        write_file(source, SELFHOST_LEX_ERRORS[i]);
        Result stage0 = run_command_timeout((const char *const[]){ s->stage0, "emit-c", "--lib", "-o", unit, source, nullptr }, SECONDS);
        Result shipped = run_command_timeout((const char *const[]){ s->compiler, "emit-c", "--lib", "-o", unit, source, nullptr }, SECONDS);
        REQUIRE(stage0.status == 1 && shipped.status == 1 && same_blob(stage0.err, shipped.err));
        REQUIRE(strstr(shipped.err.data, CODES[i]) != nullptr && access(unit, F_OK) != 0);
        free_result(stage0);
        free_result(shipped);
    }
    /* A warning does not stop either compiler, unless --Werror makes it an error. */
    write_file(source, "// takes in the next line \\\nint32_t x;\n#include <stdint.h>\nint32_t f(void) { return 0; }\n");
    for (size_t i = 0; i < 2; ++i) {
        const char *const last = i == 0 ? nullptr : "--Werror";
        Result stage0 = run_command_timeout((const char *const[]){ s->stage0, "emit-c", "--lib", "-o", unit, source, last, nullptr }, SECONDS);
        if (i == 0) REQUIRE(unlink(unit) == 0);
        Result shipped = run_command_timeout((const char *const[]){ s->compiler, "emit-c", "--lib", "-o", unit, source, last, nullptr }, SECONDS);
        REQUIRE(stage0.status == (int)i && shipped.status == (int)i && same_blob(stage0.err, shipped.err));
        REQUIRE(strstr(shipped.err.data, i == 0 ? "warning[SC0106]" : "error[SC0106]") != nullptr && (access(unit, F_OK) == 0) == (i == 0));
        if (i == 0) REQUIRE(unlink(unit) == 0);
        free_result(stage0);
        free_result(shipped);
    }
    remove_file(s, "error.sc");
    printf("PASS self-host lexer: %zu tokens and %zu errors alike in stage 0's lex.c and the shipped lex.sc, from %zu edge cases, "
           "%zu line splices in them, %zu long comments, %zu short strings, %zu source files and %zu mutations, all %zu fields and %zu kinds, %zu texts alike on filcc and native, "
           "and 2 traps\n", counts.tokens, counts.errors, counts.cases, counts.splices, counts.comments, counts.strings, counts.files, counts.mutations, counts.fields,
           counts.kinds, counts.queries);
}

/* ------------------------------------------------------------------------- */

/* The compiler on a source whose #if nests this deep, with this much stack in all. A null
 * option leaves the default limit. */
static Result nest(const char *compiler, const char *source, size_t shape, size_t depth, const char *option, size_t stack) {
    char *text = selfhost_pp_eval_nested(shape, depth);
    write_file(source, text);
    free(text);
    struct rlimit whole;
    REQUIRE(getrlimit(RLIMIT_STACK, &whole) == 0);
    const struct rlimit part = { .rlim_cur = stack < whole.rlim_cur ? stack : whole.rlim_cur, .rlim_max = whole.rlim_max };
    REQUIRE(setrlimit(RLIMIT_STACK, &part) == 0);
    Result r = run_command_timeout((const char *const[]){ compiler, "check", "--no-review", source, option, nullptr }, SECONDS);
    REQUIRE(setrlimit(RLIMIT_STACK, &whole) == 0);
    return r;
}

/* With any stack the deepest #if is either right or refused for want of stack. Returns how
 * many sizes were tried, and the smallest that was enough in KiB. */
static size_t test_small_stack(const Setup *s, const char *source, size_t *enough) {
    static constexpr size_t FIRST = 128, LAST = 2048, STEP = 64;
    size_t sizes = 0;
    *enough = 0;
    for (size_t kib = FIRST; kib <= LAST; kib += STEP, ++sizes) {
        Result r = nest(s->compiler, source, sizes % SELFHOST_PP_EVAL_SHAPES, SC_MAX_RECURSION_LIMIT, "--recursion-limit=256", kib * 1024);
        const bool refused = r.status == 1 && strstr(r.err.data, "error[SC0011]: compiler recursion exhausted the available stack space") != nullptr;
        if (r.status != 0 && !refused) fprintf(stderr, "with %zu KiB of stack: status %d\n%s", kib, r.status, r.err.data);
        REQUIRE((r.status == 0 && r.err.size == 0) || refused);
        REQUIRE(!refused || *enough == 0); /* More stack is never worse. */
        if (r.status == 0 && *enough == 0) *enough = kib;
        free_result(r);
    }
    REQUIRE(*enough > FIRST && *enough < LAST);
    return sizes;
}

/* Stage 0's pp_eval.c against pp_eval_host.c and pp_eval.sc, which the compiler links. */
static void test_pp_eval(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE], source[PATH_SIZE], unit[PATH_SIZE];
    path_in(query_path, s->work, "tokens");
    path_in(binary, s->work, "pp_eval");
    path_in(source, s->work, "if.sc");
    path_in(unit, s->work, "if.c");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    const PpEvalCounts counts = selfhost_pp_eval_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "apply", "shift", "divide" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               PP_EVAL_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong values with %s\n", backends[i]);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        got = command_output((const char *const[]){ binary, query_path, "end", nullptr });
        REQUIRE(strcmp(got.data, "past end\n") == 0);
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "pp_eval");
    }
    free(expected.data);
    remove_file(s, "tokens");

    /* The errors as both compilers print them. */
    for (size_t i = 0; i < SELFHOST_PP_EVAL_ERROR_COUNT; ++i) {
        write_file(source, SELFHOST_PP_EVAL_ERRORS[i].source);
        Result stage0 = run_command_timeout((const char *const[]){ s->stage0, "emit-c", "--lib", "-o", unit, source, nullptr }, SECONDS);
        Result shipped = run_command_timeout((const char *const[]){ s->compiler, "emit-c", "--lib", "-o", unit, source, nullptr }, SECONDS);
        REQUIRE(stage0.status == 1 && shipped.status == 1 && same_blob(stage0.err, shipped.err));
        REQUIRE(strstr(shipped.err.data, SELFHOST_PP_EVAL_ERRORS[i].message) != nullptr && access(unit, F_OK) != 0);
        free_result(stage0);
        free_result(shipped);
    }

    /* The limits as the compiler sets them, with the stack it is given. */
    static const struct { const char *option; size_t depth; } LIMITS[] = {
        { nullptr, SC_DEFAULT_RECURSION_LIMIT }, { "--recursion-limit=256", SC_MAX_RECURSION_LIMIT }, { "--recursion-limit=16", 16 },
    };
    for (size_t i = 0; i < sizeof LIMITS / sizeof *LIMITS; ++i) for (size_t shape = 0; shape < SELFHOST_PP_EVAL_SHAPES; ++shape) {
        Result r = nest(s->compiler, source, shape, LIMITS[i].depth, LIMITS[i].option, SIZE_MAX);
        REQUIRE(r.status == 0 && r.err.size == 0);
        free_result(r);
        r = nest(s->compiler, source, shape, LIMITS[i].depth + 1, LIMITS[i].option, SIZE_MAX);
        char message[96];
        snprintf(message, sizeof message, "error[SC0011]: compiler recursion depth limit exceeded (limit %zu)", LIMITS[i].depth);
        REQUIRE(r.status == 1 && strstr(r.err.data, message) != nullptr);
        free_result(r);
    }
    size_t enough;
    const size_t sizes = test_small_stack(s, source, &enough);
    remove_file(s, "if.sc");
    printf("PASS self-host #if evaluator: %zu evaluations, %zu of them errors, alike in stage 0's pp_eval.c and the shipped pp_eval.sc: "
           "%zu written cases, %zu characters on %zu targets, %zu boundary operations, %zu short sequences, %zu random expressions and "
           "%zu nestings, all %zu statuses, %zu lines alike on filcc and native, and 3 traps\n",
           counts.compared, counts.errors, counts.cases, counts.chars, SELFHOST_TARGET_COUNT, counts.arithmetic, counts.sequences,
           counts.random, counts.depths, counts.statuses, counts.queries);
    printf("PASS self-host #if stack: depth %u right or refused with each of %zu stack sizes, and right from %zu KiB\n",
           SC_MAX_RECURSION_LIMIT, sizes, enough);
}

/* ------------------------------------------------------------------------- */

/* A source for each error of a macro body or an expansion, and what the compiler says about it. */
static const struct { const char *source, *message; } EXPAND_ERRORS[] = {
    { "#define F(x) x\nint32_t F(a, b);\n", "wrong number of macro arguments" },
    { "#define F(x) x\nint32_t F(a;\n", "unterminated function-like macro invocation" },
    { "#define C(a, b) a##b\nint32_t C(+, ;)\n", "'##' must produce a single valid token" },
    { "#define C(a) a ## ## a\nint32_t C(b);\n", "'##' requires tokens on both sides" },
    { "#define S(x) #y\nint32_t S(b);\n", "'#' requires a macro parameter" },
    { "#define V(...) __VA_OPT__\nint32_t V(b);\n", "expected '(' after __VA_OPT__" },
    { "#define V(...) __VA_OPT__(__VA_OPT__(a))\nint32_t V(b);\n", "__VA_OPT__ cannot contain another __VA_OPT__" },
    { "#define V(...) __VA_OPT__(a\nint32_t V(b);\n", "unterminated __VA_OPT__" },
    { "#define A B B B B B B B B B B\n#define B C C C C C C C C C C\n#define C D D D D D D D D D D\n#define D E E E E E E E E E E\n"
      "#define E F F F F F F F F F F\n#define F G G G G G G G G G G\n#define G 1\nint32_t A;\n",
      "macro expansion exceeds the preprocessing token limit" },
};

/* Stage 0's pp_expand.c against pp_expand_host.c and pp_expand.sc, which the compiler links. */
static void test_pp_expand(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE], source[PATH_SIZE], unit[PATH_SIZE];
    path_in(query_path, s->work, "lines");
    path_in(binary, s->work, "pp_expand");
    path_in(source, s->work, "macro.sc");
    path_in(unit, s->work, "macro.c");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    const PpExpandCounts counts = selfhost_pp_expand_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "define", "tokens", "params", "input", "hides" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               PP_EXPAND_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong expansions with %s\n", backends[i]);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        got = command_output((const char *const[]){ binary, query_path, "good", nullptr });
        REQUIRE(strcmp(got.data, "past good\n") == 0);
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "pp_expand");
    }
    free(expected.data);
    remove_file(s, "lines");

    /* The errors as both compilers print them. */
    for (size_t i = 0; i < sizeof EXPAND_ERRORS / sizeof *EXPAND_ERRORS; ++i) {
        write_file(source, EXPAND_ERRORS[i].source);
        Result stage0 = run_command_timeout((const char *const[]){ s->stage0, "emit-c", "--lib", "-o", unit, source, nullptr }, SECONDS);
        Result shipped = run_command_timeout((const char *const[]){ s->compiler, "emit-c", "--lib", "-o", unit, source, nullptr }, SECONDS);
        REQUIRE(stage0.status == 1 && shipped.status == 1 && same_blob(stage0.err, shipped.err));
        REQUIRE(strstr(shipped.err.data, EXPAND_ERRORS[i].message) != nullptr && access(unit, F_OK) != 0);
        free_result(stage0);
        free_result(shipped);
    }
    remove_file(s, "macro.sc");
    printf("PASS self-host macro expander: %zu lines and %zu tokens, %zu of the lines errors, alike in stage 0's pp_expand.c and the shipped "
           "pp_expand.sc: %zu written cases, %zu limits, %zu random sources and %zu files, all %zu messages, %zu lines and %zu limits "
           "on them alike on filcc and native, and %zu traps\n", counts.lines, counts.tokens, counts.errors, counts.cases, counts.limits,
           counts.random, counts.files, counts.messages, counts.queries, counts.runs, sizeof PAST / sizeof *PAST);
}

/* ------------------------------------------------------------------------- */

/* Stage 0's span.c against span_host.c and span.sc, which the compiler links. */
static void test_span(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "spans");
    path_in(binary, s->work, "span");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    const SpanCounts counts = selfhost_span_cases(s->work, queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "fill_empty", "fill_short", "range_oob" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               SPAN_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong span answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "span");
    }
    free(expected.data);
    remove_file(s, "spans");
    printf("PASS self-host spans: %zu edge-case families (%zu buffers, %zu comparisons, %zu merges, %zu planted faults detected) "
           "alike in stage 0's span.c and the shipped span.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.buffers, counts.comparisons, counts.merges, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

/* Stage 0's diag.c against diag_host.c and diag.sc, which the compiler links. */
static void test_diag(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "diags");
    path_in(binary, s->work, "diag");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    const DiagCounts counts = selfhost_diag_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "indent_empty", "indent_short", "limit_short", "limit_no_nul" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               DIAG_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong diag answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "diag");
    }
    free(expected.data);
    remove_file(s, "diags");
    printf("PASS self-host diags: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's diag.c and the shipped diag.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

/* Stage 0's pp.c against pp_host.c and pp.sc, which the compiler links. */
static void test_pp(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "pps");
    path_in(binary, s->work, "pp");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    const PpCounts counts = selfhost_pp_cases(s->work, queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = { "splice_empty", "splice_short", "angle_oob", "defined_oob" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               PP_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong pp answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "pp");
    }
    free(expected.data);
    remove_file(s, "pps");
    printf("PASS self-host pp: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's pp.c and the shipped pp.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_parse(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "parses");
    path_in(binary, s->work, "parse");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    const ParseCounts counts = selfhost_parse_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "tag_empty", "tag_short", "locks_oob", "tail_oob", "typedef_oob",
        "type_pool_oob", "expr_pool_oob", "stmt_pool_oob", "decl_pool_oob",
        "field_pool_oob", "enum_pool_oob", "switch_pool_oob", "starts_type_oob",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               PARSE_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong parse answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "parse");
    }
    free(expected.data);
    remove_file(s, "parses");
    printf("PASS self-host parse: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's parse.c and the shipped parse.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_layout(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "layouts");
    path_in(binary, s->work, "layout");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    LayoutCounts counts;
    selfhost_layout_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "rec_out_empty", "rec_out_short", "bf_out_empty", "bf_out_short", "ms_bf_out_short", "tagged_out_short",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               LAYOUT_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong layout answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "layout");
    }
    free(expected.data);
    remove_file(s, "layouts");
    printf("PASS self-host layout: %zu targets x %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's layout.c and the shipped layout.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.targets, counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_ctype(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "ctypes");
    path_in(binary, s->work, "ctype");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    CtypeCounts counts;
    selfhost_ctype_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "match_node_oob", "match_param_oob", "match_lock_oob",
        "ref_rec_oob", "ref_field_oob", "eval_scratch_short", "eval_root_oob",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               CTYPE_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong ctype answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "ctype");
    }
    free(expected.data);
    remove_file(s, "ctypes");
    printf("PASS self-host ctype: %zu targets x %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's ctype.c and the shipped ctype.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.targets, counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_ast_query(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "ast_queries");
    path_in(binary, s->work, "ast_query");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    AstQueryCounts counts;
    selfhost_ast_query_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "switch_empty_slice", "switch_short_slice", "switch_skip_past_end",
        "operand_out_empty", "operand_out_short",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               AST_QUERY_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong ast_query answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "ast_query");
    }
    free(expected.data);
    remove_file(s, "ast_queries");
    printf("PASS self-host ast_query: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's ast_query.c and the shipped ast_query.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_checks(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "checks_queries");
    path_in(binary, s->work, "checks");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    ChecksCounts counts;
    selfhost_checks_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "effects_short_slice", "place_short_slice", "holds_short_slice",
        "extent_short_slice", "byte_call_short_slice",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               CHECKS_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong checks answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "checks");
    }
    free(expected.data);
    remove_file(s, "checks_queries");
    printf("PASS self-host checks: %zu targets, %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's checks.c and the shipped checks.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.targets, counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_exits(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "exits_queries");
    path_in(binary, s->work, "exits");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    ExitsCounts counts;
    selfhost_exits_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "format_short_prefix", "format_short_body", "order_short_out", "order_short_out_no_arena",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               EXITS_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong exits answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "exits");
    }
    free(expected.data);
    remove_file(s, "exits_queries");
    printf("PASS self-host exits: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's exits.c and the shipped exits.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_typeck(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "typeck_queries");
    path_in(binary, s->work, "typeck");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    TypeckCounts counts;
    selfhost_typeck_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "mangle_mod_short_prefix", "mangle_mod_short_body",
        "mangle_tu_short_prefix", "mangle_tu_short_body",
        "omitted_fields_short_out", "tagged_verify_bad_field",
        "merge_tags_short_flags", "merge_tags_bad_tok_off",
        "generic_short_matrix",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               TYPECK_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong typeck answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "typeck");
    }
    free(expected.data);
    remove_file(s, "typeck_queries");
    printf("PASS self-host typeck: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's typeck.c and the shipped typeck.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_lower(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "lower_queries");
    path_in(binary, s->work, "lower");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    LowerCounts counts;
    selfhost_lower_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "bfs_short_seen", "bfs_short_queue",
        "borrow_short_place", "borrow_short_out",
        "enum_short_slice", "variant_short_slice",
        "move_short_steps",
        "rewrite_short_visited", "rewrite_short_worklist",
        "owner_short_stack", "drop_short_steps",
        "collect_short_out", "borrow_sel_short_out",
        "hold_short_out", "finish_short_out",
        "tu_short_plans",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               LOWER_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong lower answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "lower");
    }
    free(expected.data);
    remove_file(s, "lower_queries");
    printf("PASS self-host lower: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's lower.c and the shipped lower.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_flowck(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "flowck_queries");
    path_in(binary, s->work, "flowck");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    FlowckCounts counts;
    selfhost_flowck_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "forget_short_st", "transfer_short_stmts", "transfer_short_st", "transfer_short_diags",
        "solve_short_in_st", "solve_short_out_st", "solve_short_preds", "solve_short_diags",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               FLOWCK_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong flowck answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "flowck");
    }
    free(expected.data);
    remove_file(s, "flowck_queries");
    printf("PASS self-host flowck: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's flowck.c and the shipped flowck.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

static void test_lockck(const Setup *s) {
    char query_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "lockck_queries");
    path_in(binary, s->work, "lockck");
    Blob expected = {};
    FILE *queries = fopen(query_path, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    LockckCounts counts;
    selfhost_lockck_cases(queries, answers, &counts);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static const char *const PAST[] = {
        "set_has_oob", "set_add_oob", "compute_held_short_held", "join_short_from",
        "prepare_short_exposed", "step_short_reported", "step_short_diags", "solve_short_block_in",
    };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               LOCKCK_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (!same_blob(got, expected)) fprintf(stderr, "wrong lockck answers with %s:\n%s", backends[i], got.data);
        REQUIRE(same_blob(got, expected));
        free(got.data);
        for (size_t p = 0; p < sizeof PAST / sizeof *PAST; ++p) {
            Result trap = run_command_timeout((const char *const[]){ binary, query_path, PAST[p], nullptr }, SECONDS);
            REQUIRE((trap.status == -SIGILL || trap.status == -SIGTRAP) && strcmp(trap.out.data, "past ") == 0);
            free_result(trap);
        }
        remove_file(s, "lockck");
    }
    free(expected.data);
    remove_file(s, "lockck_queries");
    printf("PASS self-host lockck: %zu edge-case families (%zu comparisons, %zu planted faults detected) "
           "alike in stage 0's lockck.c and the shipped lockck.sc, %zu harness queries alike on filcc and native, and %zu traps\n",
           counts.families, counts.comparisons, counts.faults, counts.queries,
           sizeof PAST / sizeof *PAST);
}

/* ------------------------------------------------------------------------- */

static void emit_library(const Setup *s, const char *source_text, const char *name) {
    char source[PATH_SIZE], unit[PATH_SIZE], object[PATH_SIZE], header[PATH_SIZE], file[64], option[PATH_SIZE + 16];
    snprintf(file, sizeof file, "%s.sc", name);
    path_in(source, s->work, file);
    write_file(source, source_text);
    snprintf(file, sizeof file, "%s.c", name);
    path_in(unit, s->work, file);
    snprintf(file, sizeof file, "%s.o", name);
    path_in(object, s->work, file);
    snprintf(file, sizeof file, "%s.h", name);
    path_in(header, s->work, file);
    snprintf(option, sizeof option, "--lib-header=%s", header);
    require_success((const char *const[]){ s->compiler, "emit-c", "--lib", option, "-o", unit, source, nullptr });
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Iinclude",
                                           "-Istdlib", "-c", "-o", object, unit, nullptr });
}

/* Two units with the same private names and unused statics, one with drop glue,
 * linked into a C program that reaches each through its header. */
static void test_library_link(const Setup *s) {
    emit_library(s,
                 "#include <stdint.h>\n#include <stddef.h>\n"
                 "static const uint32_t scale = 2;\n"
                 "static uint32_t helper(uint32_t x) { return x * scale; }\n"
                 "static uint32_t unused(uint32_t x) { return x; }\n"
                 "uint32_t first_at(const uint32_t[_Slice] v, size_t i) { return helper(v[i]); }\n",
                 "first");
    emit_library(s,
                 "#include <stdint.h>\n#include <stdlib.h>\n"
                 "struct Box { uint32_t *_Owned _Nullable value; };\n"
                 "static uint32_t helper(uint32_t x) { return x + 1; }\n"
                 "uint32_t second(uint32_t x) {\n"
                 "    struct Box box = {};\n"
                 "    return box.value == nullptr ? helper(x) : 0;\n"
                 "}\n",
                 "second");
    char program[PATH_SIZE], binary[PATH_SIZE], first[PATH_SIZE], second[PATH_SIZE], include[PATH_SIZE + 2];
    path_in(program, s->work, "program.c");
    path_in(binary, s->work, "program");
    path_in(first, s->work, "first.o");
    path_in(second, s->work, "second.o");
    snprintf(include, sizeof include, "-I%s", s->work);
    write_file(program,
               "#include \"first.h\"\n"
               "uint32_t second(uint32_t x);\n"
               "int main(int argc, char **argv) {\n"
               "    (void)argv;\n"
               "    static const uint32_t values[8] = { 1, 2, 3 };\n"
               "    const sc_slice_c_uint32_t slice = { .ptr = values, .len = 3 };\n"
               "    if (argc > 1) return (int)first_at(slice, 3);\n"
               "    return first_at(slice, 2) == 6 && second(4) == 5 ? 0 : 1;\n"
               "}\n");
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                           include, "-o", binary, program, first, second, nullptr });
    require_success((const char *const[]){ binary, nullptr });
    /* The slice ends inside the array, so only the emitted check can stop this. */
    Result trap = run_command_timeout((const char *const[]){ binary, "x", nullptr }, SECONDS);
    REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
    free_result(trap);

    static const char *const files[] = { "first.sc", "first.c", "first.o", "first.h", "second.sc", "second.c", "second.o",
                                         "second.h", "program.c", "program" };
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) remove_file(s, files[i]);
    puts("PASS self-host library units: strict object builds, two linked units, retained bounds trap");
}

/* A type is named in the header if and only if an exported signature reaches it. */
static void require_header(const char *header, const char *const *shown, const char *const *hidden) {
    Blob text = read_file(header);
    for (; *shown != nullptr; ++shown) {
        if (strstr(text.data, *shown) == nullptr) fprintf(stderr, "%s lacks \"%s\":\n%s", header, *shown, text.data);
        REQUIRE(strstr(text.data, *shown) != nullptr);
    }
    for (; *hidden != nullptr; ++hidden) {
        if (strstr(text.data, *hidden) != nullptr) fprintf(stderr, "%s leaks \"%s\":\n%s", header, *hidden, text.data);
        REQUIRE(strstr(text.data, *hidden) == nullptr);
    }
    free(text.data);
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Iinclude",
                                           "-Istdlib", "-fsyntax-only", "-include", header, "-x", "c", "/dev/null", nullptr });
}

static void test_library_header(const Setup *s) {
    for (size_t i = 0; i < MODULE_COUNT; ++i) {
        char header[PATH_SIZE];
        path_in(header, s->generated, MODULES[i].header);
        require_header(header, MODULES[i].shown, MODULES[i].hidden);
    }

    /* Reached through pointers, arrays, slices, fields, a function pointer and an
     * opaque tag. Every Hidden name is used, but only inside the unit. */
    emit_library(s,
                 "#include <stddef.h>\n#include <stdint.h>\n"
                 "enum HiddenMode : uint8_t { HIDDEN_OFF, HIDDEN_ON };\n"
                 "enum Shade : uint8_t { DARK, LIGHT };\n"
                 "struct Opaque;\n"
                 "struct HiddenPair { int32_t a; enum HiddenMode mode; };\n"
                 "struct HiddenOuter { struct HiddenPair pair; const uint16_t[_Slice] words; const struct Shape *shape; };\n"
                 "struct Leaf { int64_t weight; };\n"
                 "struct Point { int32_t x; enum Shade shade; };\n"
                 "struct Shape { struct Point corners[2]; const struct Leaf[_Slice] leaves; };\n"
                 "struct Event { int32_t code; };\n"
                 "typedef int32_t (*Visit)(const struct Event *e);\n"
                 "static int32_t hidden_sum(const struct HiddenPair *p) { return p->mode == HIDDEN_ON ? p->a : 0; }\n"
                 "int32_t measure(const struct Shape *shape) {\n"
                 "    const uint16_t words[2] = { 3, 4 };\n"
                 "    struct HiddenOuter o = { { shape->corners[0].x, HIDDEN_ON }, words[..], shape };\n"
                 "    int32_t total = hidden_sum(&o.pair) + (int32_t)o.words[1];\n"
                 "    for (size_t i = 0; i < shape->leaves.len; ++i) total += (int32_t)shape->leaves[i].weight;\n"
                 "    return shape->corners[1].shade == LIGHT ? total : 0;\n"
                 "}\n"
                 "int32_t visit(Visit v, int32_t code) { struct Event e = { code }; return v(&e); }\n"
                 "bool given(const struct Opaque *_Nullable o) { return o != nullptr; }\n",
                 "shown");
    emit_library(s,
                 "#include <stdint.h>\n"
                 "struct HiddenState { int32_t count; };\n"
                 "static int32_t hidden_bump(struct HiddenState *s) { s->count = s->count + 1; return s->count; }\n"
                 "static void hidden_lock(struct ScMutex *m) { (void)m; }\n"
                 "int32_t bump(int32_t from) { struct HiddenState s = { from }; return hidden_bump(&s); }\n",
                 "plain");
    char header[PATH_SIZE], unit[PATH_SIZE];
    path_in(header, s->work, "shown.h");
    path_in(unit, s->work, "shown.c");
    require_header(header,
                   (const char *const[]){ "enum Shade : uint8_t {", "struct Opaque;\n", "struct Leaf {", "struct Point {",
                                          "struct Shape {", "struct Event {", "} sc_slice_c_struct_Leaf;", nullptr },
                   (const char *const[]){ "Hidden", "HIDDEN_", "hidden_", "sc_slice_c_uint16_t", "sync.h", nullptr });
    Blob text = read_file(header);
    REQUIRE(strstr(text.data, "enum Shade :") < strstr(text.data, "struct Leaf {") &&
            strstr(text.data, "struct Leaf {") < strstr(text.data, "struct Point {") &&
            strstr(text.data, "struct Point {") < strstr(text.data, "struct Shape {") &&
            strstr(text.data, "struct Shape {") < strstr(text.data, "struct Event {"));
    free(text.data);
    text = read_file(unit); /* The unit itself still defines them. */
    REQUIRE(strstr(text.data, "struct HiddenOuter {") != nullptr && strstr(text.data, "enum HiddenMode :") != nullptr);
    free(text.data);
    path_in(header, s->work, "plain.h");
    require_header(header, (const char *const[]){ "int32_t bump(", nullptr },
                   (const char *const[]){ "Hidden", "hidden_", "struct ", "enum ", "typedef", "sync.h", nullptr });

    char program[PATH_SIZE], binary[PATH_SIZE], shown[PATH_SIZE], plain[PATH_SIZE], include[PATH_SIZE + 2];
    path_in(program, s->work, "program.c");
    path_in(binary, s->work, "program");
    path_in(shown, s->work, "shown.o");
    path_in(plain, s->work, "plain.o");
    snprintf(include, sizeof include, "-I%s", s->work);
    write_file(program,
               "#include \"plain.h\"\n"
               "#include \"shown.h\"\n"
               "/* The names are free for the program to use. */\n"
               "struct HiddenPair { double d; };\n"
               "enum { HIDDEN_ON = 9 };\n"
               "static int32_t twice(const struct Event *e) { return 2 * e->code; }\n"
               "int main(void) {\n"
               "    struct HiddenPair mine = { HIDDEN_ON };\n"
               "    static const struct Leaf leaves[2] = { { 10 }, { 20 } };\n"
               "    const struct Shape shape = { { { 5, DARK }, { 0, LIGHT } }, { leaves, 2 } };\n"
               "    return measure(&shape) == 39 && visit(twice, 4) == 8 && !given(nullptr) && bump(6) == 7 && mine.d == 9 ? 0 : 1;\n"
               "}\n");
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                           include, "-o", binary, program, shown, plain, nullptr });
    require_success((const char *const[]){ binary, nullptr });
    static const char *const files[] = { "shown.sc", "shown.c", "shown.o", "shown.h", "plain.sc", "plain.c", "plain.o",
                                         "plain.h", "program.c", "program" };
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) remove_file(s, files[i]);
    puts("PASS self-host library headers: only types that exported signatures reach, in order, in headers that compile alone");
}

/* Whether filcc accepts these lines as one C file. A failure must give `message`. */
static void check_program(const Setup *s, const char *include, const char *text, const char *message) {
    char program[PATH_SIZE], object[PATH_SIZE], option[PATH_SIZE + 2];
    path_in(program, s->work, "program.c");
    path_in(object, s->work, "program.o");
    snprintf(option, sizeof option, "-I%s", include);
    write_file(program, text);
    Result r = run_command_timeout((const char *const[]){ FILCC, "-std=c23", "-O2", "-fwrapv", "-Wall", "-Wextra", "-Werror",
                                                          "-Iinclude", "-Istdlib", option, "-c", "-o", object, program, nullptr },
                                   SECONDS);
    bool as_expected = message == nullptr ? r.status == 0 && r.err.size == 0
                                          : r.status == 1 && strstr(r.err.data, message) != nullptr;
    if (!as_expected) fprintf(stderr, "unexpected result for:\n%s%s", text, r.err.data);
    REQUIRE(as_expected);
    free_result(r);
    remove_file(s, "program.c");
    if (message == nullptr) remove_file(s, "program.o");
}

/* The definition of a slice type with its guard. */
static const char SLICE_GUARD[] = "#ifndef SC_SLICE_";
static Blob slice_block(const char *at) {
    const char *end = strstr(at, "\n#endif\n");
    REQUIRE(end != nullptr);
    return (Blob){ .data = (char *)at, .size = (size_t)(end - at) + strlen("\n#endif\n") };
}

/* Whether the slices that both headers define are the same bytes. Adds how many there are. */
static bool same_slices(const char *a, const char *b, size_t *shared) {
    for (const char *p = strstr(a, SLICE_GUARD); p != nullptr; p = strstr(p + 1, SLICE_GUARD)) {
        const size_t name = strcspn(p, "\n") + 1;
        for (const char *q = strstr(b, SLICE_GUARD); q != nullptr; q = strstr(q + 1, SLICE_GUARD)) {
            if (strncmp(p, q, name) != 0) continue;
            ++*shared;
            if (!same_blob(slice_block(p), slice_block(q))) return false;
        }
    }
    return true;
}

/* One slice type under one guard is one text in every module header. */
static size_t test_shared_slices(const Setup *s) {
    Blob headers[MODULE_COUNT];
    size_t shared = 0, changes = 0;
    for (size_t i = 0; i < MODULE_COUNT; ++i) {
        char path[PATH_SIZE];
        path_in(path, s->generated, MODULES[i].header);
        headers[i] = read_file(path);
        for (size_t k = 0; k < i; ++k) REQUIRE(same_slices(headers[k].data, headers[i].data, &shared));
    }
    REQUIRE(shared > 0);
    /* A change to any byte of a block after its guard is seen. */
    char *copy = strdup(headers[0].data);
    REQUIRE(copy != nullptr);
    char *first = strstr(copy, SLICE_GUARD);
    REQUIRE(first != nullptr);
    const size_t size = slice_block(first).size;
    for (size_t i = strcspn(first, "\n") + 1; i < size - strlen("\n#endif\n"); ++i, ++changes) {
        size_t ignored = 0;
        first[i] ^= 1;
        REQUIRE(!same_slices(copy, headers[0].data, &ignored));
        first[i] ^= 1;
    }
    REQUIRE(changes > 0);
    free(copy);
    for (size_t i = 0; i < MODULE_COUNT; ++i) free(headers[i].data);
    return shared;
}

typedef struct HeaderOrderJob {
    size_t indices[MODULE_COUNT];
    size_t count;
    const char *more;
} HeaderOrderJob;

typedef struct HeaderWorker {
    pid_t pid;
    size_t job_index;
    char src_path[PATH_SIZE];
    char err_path[PATH_SIZE];
} HeaderWorker;

static size_t shared_header_workers(void) {
    static constexpr size_t DEFAULT_MAX = 4;
    static constexpr size_t ENV_MAX = 8;
    const char *override = getenv("SELFHOST_JOBS");
    if (override != nullptr && override[0] != '\0') {
        char *end = nullptr;
        unsigned long parsed = strtoul(override, &end, 10);
        if (end != override && *end == '\0' && parsed > 0) {
            return parsed > ENV_MAX ? ENV_MAX : (size_t)parsed;
        }
    }
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    size_t workers = ncpu > 1 ? (size_t)ncpu : 1;
    return workers > DEFAULT_MAX ? DEFAULT_MAX : workers;
}

static constexpr size_t HEADER_ORDER_BUF = 32768;

static void format_header_order(char text[static HEADER_ORDER_BUF], const HeaderOrderJob *job) {
    size_t n = 0;
    for (size_t i = 0; i < job->count; ++i) {
        n += (size_t)snprintf(text + n, HEADER_ORDER_BUF - n, "#include \"%s\"\n", MODULES[job->indices[i]].header);
        REQUIRE(n < HEADER_ORDER_BUF);
    }
    for (size_t i = 0; i < job->count; ++i) {
        n += (size_t)snprintf(text + n, HEADER_ORDER_BUF - n, "%s", MODULES[job->indices[i]].use);
        REQUIRE(n < HEADER_ORDER_BUF);
    }
    n += (size_t)snprintf(text + n, HEADER_ORDER_BUF - n, "%s", job->more);
    REQUIRE(n < HEADER_ORDER_BUF);
}

static void print_header_order(FILE *out, const HeaderOrderJob *job) {
    for (size_t i = 0; i < job->count; ++i) {
        fprintf(out, "%s%s", i == 0 ? "" : ", ", MODULES[job->indices[i]].header);
    }
}

static bool reap_header_worker(HeaderWorker *workers, size_t worker_count, const HeaderOrderJob *jobs, size_t *active) {
    int status = 0;
    pid_t done;
    do {
        done = waitpid(-1, &status, 0);
    } while (done < 0 && errno == EINTR);
    REQUIRE(done > 0);
    size_t slot = worker_count;
    for (size_t i = 0; i < worker_count; ++i) {
        if (workers[i].pid == done) {
            slot = i;
            break;
        }
    }
    REQUIRE(slot < worker_count);
    HeaderWorker *w = &workers[slot];
    w->pid = 0;
    --*active;

    Blob err = {};
    FILE *err_file = fopen(w->err_path, "rb");
    if (err_file != nullptr) {
        err = read_stream(err_file);
        REQUIRE(fclose(err_file) == 0);
    }
    const int rm_src = unlink(w->src_path);
    const int rm_err = unlink(w->err_path);
    const bool ok = err_file != nullptr && WIFEXITED(status) && WEXITSTATUS(status) == 0 && err.size == 0;
    if (!ok) {
        fprintf(stderr, "FAIL shared header order [");
        print_header_order(stderr, &jobs[w->job_index]);
        if (WIFEXITED(status)) fprintf(stderr, "]: exit %d\n", WEXITSTATUS(status));
        else if (WIFSIGNALED(status)) fprintf(stderr, "]: signal %d\n", WTERMSIG(status));
        else fprintf(stderr, "]: status %d\n", status);
        if (err.size > 0) fwrite(err.data, 1, err.size, stderr);
    }
    free(err.data);
    REQUIRE(rm_src == 0 && (rm_err == 0 || errno == ENOENT));
    return ok;
}

static void run_header_orders(const Setup *s, const HeaderOrderJob *jobs, size_t job_count) {
    const size_t worker_count = shared_header_workers();
    HeaderWorker *workers = calloc(worker_count, sizeof *workers);
    REQUIRE(workers != nullptr);
    char include_opt[PATH_SIZE + 2];
    const int inc_len = snprintf(include_opt, sizeof include_opt, "-I%s", s->generated);
    REQUIRE(inc_len > 0 && (size_t)inc_len < sizeof include_opt);
    const long parent_pid = (long)getpid();

    size_t next_job = 0, active = 0;
    bool failed = false;
    while ((next_job < job_count && !failed) || active > 0) {
        while (next_job < job_count && !failed && active < worker_count) {
            size_t slot = worker_count;
            for (size_t i = 0; i < worker_count; ++i) {
                if (workers[i].pid == 0) {
                    slot = i;
                    break;
                }
            }
            REQUIRE(slot < worker_count);
            HeaderWorker *w = &workers[slot];
            char src_name[64], err_name[64], text[HEADER_ORDER_BUF];
            snprintf(src_name, sizeof src_name, "hdr_%ld_%zu.c", parent_pid, slot);
            snprintf(err_name, sizeof err_name, "hdr_%ld_%zu.err", parent_pid, slot);
            path_in(w->src_path, s->work, src_name);
            path_in(w->err_path, s->work, err_name);
            format_header_order(text, &jobs[next_job]);
            write_file(w->src_path, text);
            w->job_index = next_job;

            fflush(stdout);
            fflush(stderr);
            const pid_t pid = fork();
            if (pid < 0) {
                (void)unlink(w->src_path);
                REQUIRE(pid >= 0);
            }
            if (pid == 0) {
                const int err_fd = open(w->err_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (err_fd < 0 || dup2(err_fd, STDOUT_FILENO) < 0 || dup2(err_fd, STDERR_FILENO) < 0) _exit(126);
                if (err_fd != STDOUT_FILENO && err_fd != STDERR_FILENO) close(err_fd);
                alarm(SECONDS);
                const char *const argv[] = {
                    FILCC, "-std=c23", "-Wall", "-Wextra", "-Werror",
                    "-Iinclude", "-Istdlib", include_opt, "-fsyntax-only", w->src_path, nullptr,
                };
                execv(FILCC, (char *const *)argv);
                _exit(127);
            }
            w->pid = pid;
            ++active;
            ++next_job;
        }
        if (active > 0) {
            if (!reap_header_worker(workers, worker_count, jobs, &active)) failed = true;
        }
    }
    free(workers);
    REQUIRE(!failed);
}

/* The module headers alone, in both orders of each pair, and all of them forward and in
 * reverse. A header can only conflict with one that comes before it, so the pairs show
 * what every longer order would. Then small units that share slice names with each other. */
static void test_shared_headers(const Setup *s) {
    const size_t shared = test_shared_slices(s);
    /* A slice made once goes to every module that takes text. */
    static const char ALL[] =
        "bool use_all(sc_slice_c_uint8_t text, sc_slice_uint8_t digest, struct SvParsed *version, enum TgTarget *target) {\n"
        "    sc_sha256_core_digest(text, digest);\n"
        "    const struct RsPackage package = { .name = text };\n"
        "    return sc_semver_core_parse(text, version) == SV_OK && sc_index_core_is_version(package.name) &&\n"
        "           sc_target_core_find(text, target) && sc_lex_core_is_pp_number(text);\n"
        "}\n";
    const size_t job_count = MODULE_COUNT + MODULE_COUNT * (MODULE_COUNT - 1) + 2;
    HeaderOrderJob *jobs = calloc(job_count, sizeof *jobs);
    REQUIRE(jobs != nullptr);
    size_t j = 0, orders = 0;
    for (size_t i = 0; i < MODULE_COUNT; ++i) {
        jobs[j++] = (HeaderOrderJob){ .indices = { i }, .count = 1, .more = "" };
        for (size_t k = 0; k < MODULE_COUNT; ++k) {
            if (i == k) continue;
            jobs[j++] = (HeaderOrderJob){ .indices = { i, k }, .count = 2, .more = "" };
            ++orders;
        }
    }
    HeaderOrderJob fwd = { .count = MODULE_COUNT, .more = ALL };
    HeaderOrderJob rev = { .count = MODULE_COUNT, .more = ALL };
    for (size_t i = 0; i < MODULE_COUNT; ++i) {
        fwd.indices[i] = i;
        rev.indices[i] = MODULE_COUNT - 1 - i;
    }
    jobs[j++] = fwd;
    jobs[j++] = rev;
    orders += 2;
    REQUIRE(j == job_count && orders == MODULE_COUNT * (MODULE_COUNT - 1) + 2);
    run_header_orders(s, jobs, job_count);
    free(jobs);

    /* Tags that differ in case only, and elements that once shared the name `any`:
     * enums, _BitInt, pointers and slices, beside integers spelled with several words. */
    static const char *const UNITS[][2] = {
        { "upper", "#include <stddef.h>\n#include <stdint.h>\n"
                   "struct Item { int32_t wide; };\n"
                   "int32_t upper(const struct Item[_Slice] v) { return v[0].wide; }\n" },
        { "lower", "#include <stddef.h>\n#include <stdint.h>\n"
                   "struct item { int64_t tall; };\n"
                   "int64_t lower(const struct item[_Slice] v) { return v[0].tall; }\n" },
        { "bits", "#include <stddef.h>\n#include <stdint.h>\n"
                  "int64_t bits(const _BitInt(7)[_Slice] v) { return (int64_t)v[0]; }\n"
                  "void set_bits(_BitInt(7)[_Slice] v) { v[0] = 1; }\n" },
        { "again", "#include <stddef.h>\n#include <stdint.h>\n"
                   "size_t again(const _BitInt(7)[_Slice] v) { return v.len; }\n" },
        { "wider", "#include <stddef.h>\n#include <stdint.h>\n"
                   "uint64_t wider(const unsigned _BitInt(7)[_Slice] v, const _BitInt(17)[_Slice] w) {\n"
                   "    return (uint64_t)v[0] + w.len;\n"
                   "}\n" },
        { "shades", "#include <stddef.h>\n#include <stdint.h>\n"
                    "enum Shade : uint32_t { DARK, LIGHT };\n"
                    "enum HiddenTone : uint8_t { HIDDEN_TONE };\n"
                    "static size_t hidden_tones(const enum HiddenTone[_Slice] v) { return v.len; }\n"
                    "size_t shades(const enum Shade[_Slice] v, const unsigned long[_Slice] n, const long long[_Slice] m) {\n"
                    "    const enum HiddenTone tones[2] = { HIDDEN_TONE, HIDDEN_TONE };\n"
                    "    return v.len + (size_t)n[0] + m.len + hidden_tones(tones[..]);\n"
                    "}\n"
                    "void lighten(enum Shade[_Slice] v, unsigned long[_Slice] n) { v[0] = LIGHT; n[0] = 9; }\n" },
        { "levels", "#include <stddef.h>\n#include <stdint.h>\n"
                    "enum shade : uint8_t { LOW, HIGH };\n"
                    "enum Level : uint8_t { FIRST, LAST };\n"
                    "struct Row { const enum Level[_Slice] cells; };\n"
                    "size_t levels(const enum shade[_Slice] v, struct Row r, const unsigned long[_Slice] n, const unsigned long long[_Slice] m) {\n"
                    "    return v.len + r.cells.len + (size_t)n[0] + m.len;\n"
                    "}\n"
                    "void raise(enum shade[_Slice] v, long long[_Slice] n) { v[0] = HIGH; n[0] = -9; }\n" },
        { "views", "#include <stddef.h>\n#include <stdint.h>\n"
                   "typedef const uint8_t[_Slice] Text;\n"
                   "int32_t views(const int32_t *p[_Slice], const uint8_t *q[_Slice], const Text[_Slice] t) {\n"
                   "    return *p[0] + *q[0] + t[0][0];\n"
                   "}\n" },
        /* Two names that agree in their first 130 characters. */
#define LONG "Tag_0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890_"
        { "lengthy", "#include <stddef.h>\n#include <stdint.h>\n"
                     "enum " LONG "A : uint8_t { IN_A };\n"
                     "struct " LONG "B { int64_t in_b; };\n"
                     "struct " LONG "C { int32_t in_c; };\n"
                     "int64_t lengthy(const enum " LONG "A[_Slice] a, const struct " LONG "B[_Slice] b, const struct " LONG "C[_Slice] c) {\n"
                     "    return (a[0] == IN_A ? 1 : 0) + b[0].in_b + c[0].in_c;\n"
                     "}\n" },
#undef LONG
        { "nulls", "#include <stddef.h>\n#include <stdint.h>\n"
                   "size_t nulls(const typeof(nullptr)[_Slice] v) { return v.len; }\n" },
    };
    static constexpr size_t UNIT_COUNT = sizeof UNITS / sizeof *UNITS;
    for (size_t i = 0; i < UNIT_COUNT; ++i) emit_library(s, UNITS[i][1], UNITS[i][0]);
    static const char USE[] = "int64_t use(sc_slice_c_struct_Item a, sc_slice_c_struct_item b);\n"
                              "int64_t use(sc_slice_c_struct_Item a, sc_slice_c_struct_item b) { return a.ptr->wide + b.ptr->tall; }\n";
    /* One slice goes to both modules. The elements are read through the types the names promise. */
    static const char USE_ENUMS[] =
        "size_t use(sc_slice_enum_Shade a, sc_slice_enum_shade b, sc_slice_unsigned_long n, sc_slice_long_long m);\n"
        "size_t use(sc_slice_enum_Shade a, sc_slice_enum_shade b, sc_slice_unsigned_long n, sc_slice_long_long m) {\n"
        "    lighten(a, n);\n"
        "    raise(b, m);\n"
        "    const sc_slice_c_unsigned_long shared = { n.ptr, n.len };\n"
        "    return a.ptr[0] == LIGHT && b.ptr[0] == HIGH\n"
        "               ? shades((sc_slice_c_enum_Shade){ a.ptr, a.len }, shared, (sc_slice_c_long_long){ m.ptr, m.len }) +\n"
        "                     levels((sc_slice_c_enum_shade){ b.ptr, b.len }, (struct Row){ (sc_slice_c_enum_Level){} }, shared,\n"
        "                            (sc_slice_c_unsigned_long_long){})\n"
        "               : 0;\n"
        "}\n";
    static const char USE_BITS[] =
        "uint64_t use(sc_slice_c_bitint_7 a, sc_slice_c_ubitint_7 b, sc_slice_c_bitint_17 c);\n"
        "uint64_t use(sc_slice_c_bitint_7 a, sc_slice_c_ubitint_7 b, sc_slice_c_bitint_17 c) {\n"
        "    return (uint64_t)bits(a) + wider(b, c);\n"
        "}\n";
    static const char USE_VIEWS[] =
        "int32_t use(sc_slice_ptr_c_int32_t p, sc_slice_ptr_c_uint8_t q, sc_slice_c_slice_c_uint8_t t);\n"
        "int32_t use(sc_slice_ptr_c_int32_t p, sc_slice_ptr_c_uint8_t q, sc_slice_c_slice_c_uint8_t t) {\n"
        "    return views(p, q, t) + (int32_t)again((sc_slice_c_bitint_7){});\n"
        "}\n";
    static const char OTHER[] = "sc_slice_c_any has other elements in an earlier header";
    static const struct { const char *first, *second, *use, *message; } PAIRS[] = {
        { "upper.h", "lower.h", USE, nullptr },
        { "lower.h", "upper.h", USE, nullptr },
        { "bits.h", "again.h", "", nullptr },
        { "bits.h", "wider.h", USE_BITS, nullptr },
        { "wider.h", "bits.h", USE_BITS, nullptr },
        { "shades.h", "levels.h", USE_ENUMS, nullptr },
        { "levels.h", "shades.h", USE_ENUMS, nullptr },
        { "views.h", "again.h", USE_VIEWS, nullptr },
        { "again.h", "views.h", USE_VIEWS, nullptr },
        /* The guards are the same in the units. */
        { "upper.h", "lower.c", USE, nullptr },
        { "bits.c", "again.c", "", nullptr },
        { "bits.c", "shades.h", "", nullptr },
        { "shades.c", "levels.c", USE_ENUMS, nullptr },
        /* nullptr_t still has no name of its own, so its slice must be the same type in every header. */
        { "nulls.h", "nulls.c", "", nullptr },
        { "other.h", "nulls.h", "", OTHER },
    };
    char other[PATH_SIZE];
    path_in(other, s->work, "other.h");
    write_file(other, "#include <stddef.h>\n#define SC_SLICE_c_any_DEFINED\n"
                      "typedef struct sc_slice_c_any { const int *ptr; size_t len; } sc_slice_c_any;\n");
    for (size_t i = 0; i < sizeof PAIRS / sizeof *PAIRS; ++i) {
        char text[2048];
        int n = snprintf(text, sizeof text, "#include \"%s\"\n#include \"%s\"\n%s", PAIRS[i].first, PAIRS[i].second, PAIRS[i].use);
        REQUIRE(n > 0 && (size_t)n < sizeof text);
        check_program(s, s->work, text, PAIRS[i].message);
    }
    REQUIRE(unlink(other) == 0);

    /* Each header has the enums its slices reach, and no other. */
    char header[PATH_SIZE];
    path_in(header, s->work, "shades.h");
    require_header(header,
                   (const char *const[]){ "enum Shade : uint32_t {", "} sc_slice_c_enum_Shade;", "} sc_slice_enum_Shade;",
                                          "#ifndef SC_SLICE_c_unsigned_long_DEFINED\n#define SC_SLICE_c_unsigned_long_DEFINED\n"
                                          "typedef struct sc_slice_c_unsigned_long { const unsigned long *ptr; size_t len; } sc_slice_c_unsigned_long;\n"
                                          "#endif\n",
                                          nullptr },
                   (const char *const[]){ "Hidden", "HIDDEN_", "hidden_", "_any", "static_assert", nullptr });
    path_in(header, s->work, "levels.h");
    require_header(header,
                   (const char *const[]){ "enum shade : uint8_t {", "enum Level : uint8_t {", "} sc_slice_c_enum_shade;",
                                          "} sc_slice_c_enum_Level;", "} sc_slice_c_unsigned_long_long;", nullptr },
                   (const char *const[]){ "enum Shade", "_any", nullptr });

    char source[PATH_SIZE], unit[PATH_SIZE];
    path_in(source, s->work, "upper.sc");
    path_in(unit, s->work, "upper.c");
    Blob text = read_file(unit);
    REQUIRE(strstr(text.data, "#ifndef SC_SLICE_c_struct_Item_DEFINED\n#define SC_SLICE_c_struct_Item_DEFINED\n"
                              "typedef struct sc_slice_c_struct_Item { const struct Item *ptr; size_t len; } sc_slice_c_struct_Item;\n"
                              "#endif\n") != nullptr);
    free(text.data);
    /* A program is one C file, so its types need no guards. */
    require_success((const char *const[]){ s->compiler, "emit-c", "-o", unit, source, nullptr });
    text = read_file(unit);
    REQUIRE(strstr(text.data, "} sc_slice_c_struct_Item;") != nullptr && strstr(text.data, "SC_SLICE_") == nullptr);
    free(text.data);

    static const char *const suffixes[] = { "sc", "c", "o", "h" };
    for (size_t i = 0; i < UNIT_COUNT; ++i) {
        for (size_t k = 0; k < sizeof suffixes / sizeof *suffixes; ++k) {
            char name[32];
            snprintf(name, sizeof name, "%s.%s", UNITS[i][0], suffixes[k]);
            remove_file(s, name);
        }
    }
    printf("PASS self-host shared headers: %zu orders of the %zu module headers in one C file, all of them and every pair, %zu shared slice definitions with the same bytes, slices of different enums, _BitInt and integers in either order, and conflicting slices refused\n",
           orders, MODULE_COUNT, shared);
}

typedef struct Rejection {
    const char *code;
    const char *source;
} Rejection;

static const Rejection REJECTIONS[] = {
    { "SC0016", "int main(void) { return 0; }\n" },
    { "SC0241", "int f(void) { __unsafe { return 1; } }\n" },
    { "SC0226", "int foreign(int x);\nint f(void) { return foreign(1); }\n" },
    { "SC0226", "[[sc::filc_extern]] int foreign(int x);\nint f(void) { return foreign(1); }\n" },
    { "SC0205", "int f(int n, ...) { return n; }\n" },
    { "SC0601", "int f(void) { int a[4] = {}; return a[4]; }\n" },
    { "SC0302", "void eat(int *_Owned p) {}\n"
                "void f(int *_Owned p) { eat(p); eat(p); }\n" },
    { "SC0401", "int f(void) {\n    int x = 1;\n    const int *p = &x;\n    int *q = &x;\n    *q = 2;\n    return *p;\n}\n" },
    { "SC0501", "int f(const int *_Nullable p) { return *p; }\n" },
};

/* Two checked translation units, outside the production module inventory. */
#define ARENA_SOURCE "tests/selfhost/arena.sc"
#define INTERN_SOURCE "tests/selfhost/intern.sc"
#define INTERN_HARNESS "tests/selfhost/intern_harness.sc"

static void require_one_definition(const char *header, const char *definition) {
    const char *first = strstr(header, definition);
    REQUIRE(first != nullptr && strstr(first + 1, definition) == nullptr);
}

static void inspect_bundle(const Setup *s, const Emitted *pair, const char *target) {
    require_one_definition(pair->header.data, "struct ArenaResult {");
    require_one_definition(pair->header.data, "enum ArenaStatus : uint8_t {");
    REQUIRE(strstr(pair->unit.data, "arena_append(bytes, (*used), text)") != nullptr);
    static const char consumer[] =
        "#include \"bundle.h\"\n"
        "int main(void) {\n"
        "    uint8_t bytes[5] = { 9, 9, 9, 9, 9 };\n"
        "    const uint8_t key[] = { 'a', 0, 'b' };\n"
        "    size_t ends[1] = {}, count = 0, used = 0;\n"
        "    sc_slice_uint8_t b = { bytes, 5 };\n"
        "    sc_slice_size_t e = { ends, 1 };\n"
        "    sc_slice_c_uint8_t text = { key, 3 };\n"
        "    struct ArenaResult r = intern(b, &used, e, &count, text);\n"
        "    if (r.status != ARENA_OK || r.id != 1 || r.offset || r.used != 4 || ends[0] != 4) return 1;\n"
        "    r = intern(b, &used, e, &count, text);\n"
        "    if (r.status != ARENA_OK || r.id != 1 || used != 4 || count != 1) return 2;\n"
        "    r = arena_append(b, used, (sc_slice_c_uint8_t){ key, 0 });\n"
        "    if (r.status != ARENA_OK || r.offset != 4 || r.used != 5) return 3;\n"
        "    return bytes[0] != 'a' || bytes[1] || bytes[2] != 'b' || bytes[3] || bytes[4];\n"
        "}\n";
    check_program(s, s->work, consumer, nullptr);
    if (target == nullptr) {
        char program[PATH_SIZE], unit[PATH_SIZE], binary[PATH_SIZE];
        path_in(program, s->work, "consumer.c");
        path_in(unit, s->work, "bundle.c");
        path_in(binary, s->work, "consumer");
        write_file(program, consumer);
        require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-Wall", "-Wextra", "-Werror",
                                               "-Iinclude", "-Istdlib", "-o", binary, program, unit, nullptr });
        require_success((const char *const[]){ binary, nullptr });
        remove_file(s, "consumer");
        remove_file(s, "consumer.c");
        puts("PASS checked bundle: linked host consumer ran against the emitted library");
    }
    printf("PASS checked bundle: identical stage 0/1 C and header, strict C23 consumer (%s)\n", target ? target : "host");
}

static void test_bundle_emission(const Setup *s) {
    static const char *const sources[] = { ARENA_SOURCE, INTERN_SOURCE };
    const Library lib = { .unit = "bundle.c", .header = "bundle.h", .sources = sources,
                          .count = sizeof sources / sizeof *sources, .inspect = inspect_bundle };
    char unit[PATH_SIZE];
    path_in(unit, s->work, lib.unit);
    const char *const stages[] = { s->stage0, s->compiler };
    for (size_t k = 0; k < 2; ++k) {
        require_success((const char *const[]){ stages[k], "emit-c", "--lib", "-o", unit, ARENA_SOURCE, nullptr });
        remove_file(s, lib.unit);
    }
    (void)check_fixed_point(s, &lib, nullptr);
}

static void inspect_filtered(const Setup *s, const Emitted *pair, const char *target) {
    require_one_definition(pair->header.data, "struct ArenaResult {");
    require_one_definition(pair->header.data, "enum ArenaStatus : uint8_t {");
    require_one_definition(pair->header.data, " intern(");
    REQUIRE(!strstr(pair->header.data, "arena_append"));
    REQUIRE(strstr(pair->unit.data, "arena_append(bytes, (*used), text)"));
    check_program(s, s->work, "#include \"filtered.h\"\nvoid use(void) { (void)&intern; }\n", nullptr);
    printf("PASS filtered bundle: stage 0/1 and strict C23 header (%s)\n", target ? target : "host");
}

static void test_filtered_bundle(const Setup *s) {
    char path[PATH_SIZE], exports[PATH_SIZE + 16];
    path_in(path, s->work, "exports");
    snprintf(exports, sizeof exports, "--lib-exports=%s", path);
    const char *sources[] = { INTERN_SOURCE, ARENA_SOURCE };
    Library lib = { .unit = "filtered.c", .header = "filtered.h", .sources = sources, .count = 2,
                    .root = "--lib-root=tests/selfhost", .exports = exports, .inspect = inspect_filtered };
    write_file(path, "intern\n");
    (void)check_fixed_point(s, &lib, nullptr);
    lib.root = nullptr;
    sources[0] = ARENA_SOURCE;
    sources[1] = INTERN_SOURCE;
    Emitted filtered = check_emission(s, &lib, nullptr);
    lib.inspect = nullptr;
    write_file(path, "intern\r\narena_append");
    Emitted both = check_emission(s, &lib, nullptr);
    REQUIRE(same_blob(filtered.unit, both.unit));
    free_emitted(filtered);
    write_file(path, "arena_append\nintern\n");
    Emitted reversed = check_emission(s, &lib, nullptr);
    REQUIRE(same_emitted(&both, &reversed));
    free_emitted(reversed);
    lib.exports = nullptr;
    Emitted unfiltered = check_emission(s, &lib, nullptr);
    REQUIRE(same_emitted(&both, &unfiltered));
    free_emitted(unfiltered);
    free_emitted(both);
    remove_file(s, "exports");
}

static void reject_contract(const Setup *s, const char *code, const char *option,
                            const char *a, const char *b) {
    char unit[PATH_SIZE], header[PATH_SIZE], header_arg[PATH_SIZE + 16];
    path_in(unit, s->work, "reject.c");
    path_in(header, s->work, "reject.h");
    snprintf(header_arg, sizeof header_arg, "--lib-header=%s", header);
    const char *stages[] = { s->stage0, s->compiler };
    for (size_t i = 0; i < 2; ++i) {
        Result r = run_command_timeout((const char *const[]){ stages[i], "emit-c", "--lib", header_arg,
                                       "-o", unit, option, a, b, nullptr }, SECONDS);
        if (r.status != 1 || !strstr(r.err.data, code))
            fprintf(stderr, "%s %s expected %s, got %d\n%s", option, a, code, r.status, r.err.data);
        REQUIRE(r.status == 1 && strstr(r.err.data, code));
        REQUIRE(access(unit, F_OK) != 0 && access(header, F_OK) != 0);
        free_result(r);
    }
}

static void test_module_ids(const Setup *s) {
    TestDir first = make_test_dir("root"), other = make_test_dir("relocated");
    TestPath x = test_path(&first, "x.sc"), y = test_path(&first, "Y.sc"), a = test_path(&first, "A.sc");
    TestPath copy = test_path(&other, "x.sc"), second = test_path(&other, "Y.sc");
    static const char left[] = "static const int g = 4;\nstatic int f(void) { return g; }\nint x(void) { return f(); }\n";
    static const char right[] = "static int f(void) { return 2; }\nint y(void) { return f(); }\n";
    write_file(x.text, left);
    write_file(copy.text, left);
    write_file(y.text, right);
    write_file(second.text, right);
    write_file(a.text, "int earlier(void) { return 1; }\n");
    char root[PATH_SIZE], relocated[PATH_SIZE];
    snprintf(root, sizeof root, "--lib-root=%s/.", first.path);
    snprintf(relocated, sizeof relocated, "--lib-root=%s", other.path);
    const char *inputs[] = { x.text, y.text, a.text };
    Library lib = { .unit = "id.c", .header = "id.h", .sources = inputs, .count = 2, .root = root };
    Emitted original = check_emission(s, &lib, nullptr);
    REQUIRE(strstr(original.unit.data, "msc11_tu_782e7363_n_66("));
    REQUIRE(strstr(original.unit.data, "msc11_tu_782e7363_n_67"));
    REQUIRE(strstr(original.unit.data, "msc11_tu_592e7363_n_66("));
    REQUIRE(!strstr(original.unit.data, "__sc_tu") && !strstr(original.unit.data, first.path));
    check_program(s, s->work, original.unit.data, nullptr);
    inputs[0] = y.text;
    inputs[1] = x.text;
    Emitted reversed = check_emission(s, &lib, nullptr);
    REQUIRE(same_emitted(&original, &reversed));
    free_emitted(reversed);
    lib.count = 3;
    Emitted larger = check_emission(s, &lib, nullptr);
    REQUIRE(strstr(larger.unit.data, "msc11_tu_782e7363_n_66(") &&
            strstr(larger.unit.data, "msc11_tu_592e7363_n_66("));
    free_emitted(larger);
    lib.count = 2;
    lib.root = relocated;
    inputs[0] = second.text;
    TestPath sub = test_path(&other, "sub");
    REQUIRE(mkdir(sub.text, 0700) == 0);
    TestPath alias = test_path(&other, ".//sub\\../x.sc");
    inputs[1] = alias.text;
    Emitted moved = check_emission(s, &lib, nullptr);
    REQUIRE(same_emitted(&original, &moved));
    free_emitted(original);
    free_emitted(moved);
    reject_contract(s, "duplicate library module", relocated, alias.text, copy.text);
    REQUIRE(rmdir(sub.text) == 0);
    const char *base = strrchr(other.path, '/');
    REQUIRE(base);
    char reentry[PATH_SIZE];
    snprintf(reentry, sizeof reentry, "%s/..%s/x.sc", other.path, base);
    reject_contract(s, "within --lib-root", relocated, reentry, nullptr);
    reject_contract(s, "within --lib-root", root, copy.text, nullptr);
    TestPath link = test_path(&first, "link.sc");
    char *outside = realpath(copy.text, nullptr);
    REQUIRE(outside && symlink(outside, link.text) == 0);
    free(outside);
    reject_contract(s, "within --lib-root", root, link.text, nullptr);
    REQUIRE(unlink(link.text) == 0);
    /* The encoded symbol alone exceeds the legacy stack buffer. */
    char filename[164], expected[360] = "msc11_tu_";
    memset(filename, 'a', 160);
    memcpy(filename + 160, ".sc", sizeof ".sc");
    char *digits = expected + strlen(expected);
    for (size_t i = 0; i < 160; ++i) memcpy(digits + i * 2, "61", 2);
    memcpy(digits + 320, "2e7363_n_66(", sizeof "2e7363_n_66(");
    TestPath long_path = test_path(&other, filename);
    write_file(long_path.text, right);
    inputs[0] = long_path.text;
    lib.count = 1;
    Emitted wide = check_emission(s, &lib, nullptr);
    REQUIRE(strstr(wide.unit.data, expected));
    check_program(s, s->work, wide.unit.data, nullptr);
    free_emitted(wide);
    write_file(copy.text, "static int f(void) { return 1; }\nint x(int msc11_tu_782e7363_n_66) { return f(); }\n");
    reject_contract(s, "collides with a source identifier", relocated, copy.text, nullptr);
    remove_test_dir(&first);
    remove_test_dir(&other);
    puts("PASS canonical module IDs: reorder, relocation, insertion, duplicate, escape and collision controls");
}

static void test_export_contract(const Setup *s) {
    TestDir dir = make_test_dir("exports");
    TestPath src = test_path(&dir, "api.sc"), other = test_path(&dir, "other.sc");
    TestPath list = test_path(&dir, "names"), api = test_path(&dir, "api.h");
    char option[PATH_SIZE];
    snprintf(option, sizeof option, "--lib-exports=%s", list.text);
    write_file(src.text, "struct Tag { int n; };\nstatic const int value = 1;\n"
                         "int proto(void);\nextern int foreign(void);\n"
                         "static int local(void) { return value; }\nint entry(void) { return local(); }\n");
    reject_contract(s, "unreadable", option, src.text, nullptr);
    static const char *const invalid[] = {
        "", "missing", "entry\nentry\n", "local", "Tag", "value", "proto", "foreign", "__sc_drop_Tag",
        "entry ", " entry", "entry\n\n", "entry()", "entry,proto", "1abc", "#comment",
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        write_file(list.text, invalid[i]);
        reject_contract(s, "error[SC0016]", option, src.text, nullptr);
    }
    FILE *f = fopen(list.text, "wb");
    REQUIRE(f && fwrite("entry\0bad", 1, 9, f) == 9 && fclose(f) == 0);
    reject_contract(s, "expected one function identifier", option, src.text, nullptr);
    write_file(list.text, "entry\n");
    write_file(other.text, "static int entry(void) { return 3; }\n");
    reject_contract(s, "unique non-static", option, src.text, other.text);
    write_file(other.text, "int entry(void) { return 3; }\n");
    reject_contract(s, "error[SC0227]", option, src.text, other.text);
    write_file(src.text, "[[sc::filc_extern]] int entry(void);\n");
    reject_contract(s, "error[SC0226]", option, src.text, nullptr);
    write_file(list.text, "arena_append\n");
    reject_contract(s, "error[SC0226]", option, INTERN_SOURCE, nullptr);
    write_file(src.text, "void keep(const int **out, const int *input) { *out = input; }\n");
    write_file(other.text, "void keep(const int **out, const int *input);\n"
                           "int entry(void) { int x = 1; const int *p = &x; keep(&p, &x); return *p; }\n");
    write_file(list.text, "entry\n");
    reject_contract(s, "error[SC0405]", option, src.text, other.text);
    REQUIRE(unlink(list.text) == 0);
    reject_contract(s, "error[SC0405]", option, other.text, src.text);

    write_file(list.text, "entry\n");
    write_file(src.text, "struct Secret { int n; };\nstruct Secret entry(void) { struct Secret x = { 1 }; return x; }\n");
    reject_contract(s, "private type 'Secret'", option, src.text, nullptr);
    /* Only the inner type is private. Reaching the public wrapper alone
     * cannot detect a leak through any of these fields. */
    static const char *const fields[] = {
        "struct Secret rows[2];", "const struct Secret[_Slice] items;", "Visit visit;", "enum Private mode;",
        "enum Kind tag; union { [[sc::when(A)]] int n; [[sc::when(B)]] struct Secret payload; };",
    };
    write_file(src.text, "#include <stdint.h>\nstruct Secret { int n; };\nenum Private : uint8_t { HIDDEN };\n"
                         "typedef int (*Visit)(const struct Secret *s);\n#include \"api.h\"\n"
                         "int entry(const struct Outer *o) { return 0; }\n");
    for (size_t i = 0; i < sizeof fields / sizeof *fields; ++i) {
        char text[512];
        snprintf(text, sizeof text, "enum Kind : uint8_t { A, B };\n%sstruct Outer { %s };\n"
                 "int entry(const struct Outer *o);\n", i == 4 ? "[[sc::tagged_by(tag)]] " : "", fields[i]);
        write_file(api.text, text);
        reject_contract(s, i == 3 ? "private type 'Private'" : "private type 'Secret'", option, src.text, nullptr);
    }
    remove_test_dir(&dir);
    puts("PASS library exports: exact names, definitions, SC0226, SC0405 and transitive private types");
}

static void test_library_options(const Setup *s) {
    static const char *const bad[][4] = {
        { "--lib-root=" }, { "--lib-exports=" }, { "--lib-root" }, { "--lib-exports" },
        { "--lib-root=.", "--lib-root=." }, { "--lib-exports=x", "--lib-exports=y" },
        { "--lib-root==." }, { "--lib-exports=--lib" }, { "--lib-split=" }, { "--lib-split" },
        { "--lib-split==x" }, { "--lib-split=--lib" }, { "--lib-split=x", "--lib-split=y" },
        { "--lib-split=x", "--lib-header=y" }, { "-o", "y", "--lib-split=x" },
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        Result r = run_command((const char *const[]){ s->compiler, "emit-c", "--lib", ARENA_SOURCE,
                                                      bad[i][0], bad[i][1], bad[i][2], nullptr });
        REQUIRE(r.status == 2);
        free_result(r);
    }
    const char *options[] = { "--lib-root=.", "--lib-exports=x", "--lib-split=x" };
    const char *commands[] = { "check", "emit-c", "build" };
    for (size_t i = 0; i < sizeof options / sizeof *options; ++i) {
        for (size_t j = 0; j < 3; ++j) {
            Result r = run_command((const char *const[]){ s->compiler, commands[j], options[i], ARENA_SOURCE, nullptr });
            REQUIRE(r.status == 2);
            free_result(r);
        }
    }
}

static void test_bundle_rejections(const Setup *s) {
    static const Rejection cases[] = {
        { "SC0226", nullptr }, /* Omit the definition of arena_append. */
        { "SC0227", "#include <stddef.h>\n#include <stdint.h>\n"
                    "struct ArenaResult;\n"
                    "struct ArenaResult arena_append(uint8_t[_Slice] _Owned b, size_t used, const uint8_t[_Slice] t);\n" },
        { "SC0227", "struct ArenaResult { int offset; };\n" },
        { "SC0401", "#include \"arena_api.h\"\n"
                    "uint8_t overlap(void) {\n"
                    "    uint8_t b[2] = { 1, 2 };\n"
                    "    const uint8_t[_Slice] live = b[..2];\n"
                    "    (void)arena_append(b[..2], 0, \"x\");\n"
                    "    return live[0];\n}\n" },
        { "SC0402", "#include \"arena_api.h\"\n"
                    "const uint8_t[_Slice] escape(void) {\n"
                    "    uint8_t b[2] = { 1, 2 };\n"
                    "    struct ArenaResult r = arena_append(b[..2], 0, \"x\");\n"
                    "    return b[..r.used];\n}\n" },
    };
    char source[PATH_SIZE], unit[PATH_SIZE], header[PATH_SIZE], option[PATH_SIZE + 16];
    path_in(source, s->work, "bad.sc");
    path_in(unit, s->work, "bad.c");
    path_in(header, s->work, "bad.h");
    snprintf(option, sizeof option, "--lib-header=%s", header);
    const char *const stages[] = { s->stage0, s->compiler };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const Rejection *c = &cases[i];
        if (c->source != nullptr) write_file(source, c->source);
        char code[32];
        snprintf(code, sizeof code, "error[%s]", c->code);
        for (size_t k = 0; k < 2; ++k) {
            Result r = run_command_timeout((const char *const[]){ stages[k], "emit-c", "--lib", option, "-o", unit,
                                           "-I", "tests/selfhost", INTERN_SOURCE, c->source ? ARENA_SOURCE : nullptr,
                                           source, nullptr }, SECONDS);
            if (r.status != 1 || !strstr(r.err.data, code)) fprintf(stderr, "bundle case %zu expected %s:\n%s", i, code, r.err.data);
            REQUIRE(r.status == 1 && strstr(r.err.data, code) != nullptr);
            REQUIRE(access(unit, F_OK) != 0 && access(header, F_OK) != 0);
            free_result(r);
        }
        if (c->source != nullptr) remove_file(s, "bad.sc");
        printf("PASS checked bundle: both stages rejected case %zu with %s\n", i + 1, c->code);
    }
}

/* A safe direct caller must not change the contract of an exported store.
 * The same store is permitted in a private helper or a complete program. */
static void test_export_outlives(const Setup *s) {
    static const char store[] = "void keep(const int **out, const int *input) { *out = input; }\n";
    static const char caller[] =
        "void keep(const int **out, const int *input);\n"
        "int use(void) { int x = 1; const int *p = &x; keep(&p, &x); return *p; }\n";
    static const char private_store[] =
        "static void keep(const int **out, const int *input) { *out = input; }\n"
        "int use(void) { int x = 1; const int *p = &x; keep(&p, &x); return *p; }\n";
    static const char explicit_store[] =
        "void keep(const int *'a *out, const int *'a input) { *out = input; }\n";
    char provider[PATH_SIZE], user[PATH_SIZE], unit[PATH_SIZE], header[PATH_SIZE], option[PATH_SIZE + 16];
    path_in(provider, s->work, "store.sc");
    path_in(user, s->work, "caller.sc");
    path_in(unit, s->work, "store.c");
    path_in(header, s->work, "store.h");
    snprintf(option, sizeof option, "--lib-header=%s", header);
    const char *const stages[] = { s->stage0, s->compiler };
    write_file(user, caller);
    for (size_t k = 0; k < 2; ++k) {
        write_file(provider, store);
        const char *const inputs[][2] = { { provider, nullptr }, { provider, user }, { user, provider } };
        for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
            Result r = run_command_timeout((const char *const[]){ stages[k], "emit-c", "--lib", option, "-o", unit,
                                                                  inputs[i][0], inputs[i][1], nullptr }, SECONDS);
            if (r.status != 1 || !strstr(r.err.data, "error[SC0405]")) fprintf(stderr, "export case %zu:\n%s", i, r.err.data);
            REQUIRE(r.status == 1 && strstr(r.err.data, "error[SC0405]") != nullptr);
            REQUIRE(access(unit, F_OK) != 0 && access(header, F_OK) != 0);
            free_result(r);
        }
        const char *const valid[] = { private_store, explicit_store };
        for (size_t i = 0; i < sizeof valid / sizeof *valid; ++i) {
            write_file(provider, valid[i]);
            require_success((const char *const[]){ stages[k], "emit-c", "--lib", option, "-o", unit, provider, nullptr });
            Blob public = read_file(header);
            REQUIRE((strstr(public.data, " keep(") != nullptr) == (valid[i] == explicit_store));
            free(public.data);
            remove_file(s, "store.c");
            remove_file(s, "store.h");
        }
    }
    write_file(provider, store);
    require_success((const char *const[]){ s->compiler, "check", provider, user, nullptr });
    write_file(user, "void keep(const int **out, const int *input);\n"
                     "int main(void) { int x = 1; const int *p = &x; keep(&p, &x); return *p - 1; }\n");
    require_success((const char *const[]){ s->compiler, "check", provider, user, nullptr });
    remove_file(s, "store.sc");
    remove_file(s, "caller.sc");
    puts("PASS checked bundle: SC0405 with or without callers, private, explicit, fragment and complete-program controls accepted");
}

static void test_intern_harness(const Setup *s) {
    static const char expected[] = "empty\nordinary\nembedded NUL\nduplicate\nfull\nexact fit\ninvalid usage\n";
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    char binary[PATH_SIZE], input[PATH_SIZE];
    path_in(binary, s->work, "intern");
    path_in(input, s->work, "spellings");
    Blob reference = {};
    FILE *queries = fopen(input, "wb"), *answers = open_memstream(&reference.data, &reference.size);
    REQUIRE(queries != nullptr && answers != nullptr);
    size_t operations = selfhost_intern_cases(queries, answers);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-o", binary,
                                               ARENA_SOURCE, INTERN_SOURCE, INTERN_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, nullptr });
        REQUIRE(got.size == sizeof expected - 1 && memcmp(got.data, expected, got.size) == 0);
        free(got.data);
        got = command_output((const char *const[]){ binary, input, nullptr });
        if (!same_blob(got, reference)) {
            size_t line = 1;
            for (size_t j = 0; j < got.size && j < reference.size && got.data[j] == reference.data[j]; ++j)
                line += got.data[j] == '\n';
            fprintf(stderr, "interner differs at spelling %zu with %s\n", line, backends[i]);
            REQUIRE(false);
        }
        free(got.data);
        remove_file(s, "intern");
    }
    free(reference.data);
    remove_file(s, "spellings");
    puts("PASS checked bundle: seven arena and interner cases agree on Fil-C and native");
    printf("PASS checked bundle: %zu operations agree on IDs, counts, lengths and bytes in C, Fil-C and native\n", operations);
}

static void test_rejections(const Setup *s) {
    char source[PATH_SIZE], unit[PATH_SIZE], header[PATH_SIZE], option[PATH_SIZE + 16];
    path_in(source, s->work, "reject.sc");
    path_in(unit, s->work, "reject.c");
    path_in(header, s->work, "reject.h");
    snprintf(option, sizeof option, "--lib-header=%s", header);
    const char *const stages[] = { s->stage0, s->compiler };
    static constexpr size_t COUNT = sizeof REJECTIONS / sizeof *REJECTIONS;
    for (size_t i = 0; i < COUNT; ++i) {
        write_file(source, REJECTIONS[i].source);
        for (size_t k = 0; k < 2; ++k) {
            Result r = run_command_timeout((const char *const[]){ stages[k], "emit-c", "--lib", option, "-o", unit, source,
                                                                  nullptr }, SECONDS);
            char code[32];
            snprintf(code, sizeof code, "error[%s]", REJECTIONS[i].code);
            if (strstr(r.err.data, code) == nullptr) fprintf(stderr, "expected %s:\n%s", code, r.err.data);
            REQUIRE(r.status == 1 && strstr(r.err.data, code) != nullptr);
            REQUIRE(access(unit, F_OK) != 0 && access(header, F_OK) != 0);
            free_result(r);
        }
    }

    /* Stage 0 has no other mode, and the option belongs to emit-c alone. */
    write_file(source, "int main(void) { return 0; }\n");
    const char *const usage[][6] = {
        { s->stage0, "build", source, nullptr },
        { s->stage0, "check", source, nullptr },
        { s->stage0, "emit-c", source, nullptr },
        { s->compiler, "check", "--lib", source, nullptr },
        { s->compiler, "emit-c", option, source, nullptr },
    };
    for (size_t i = 0; i < sizeof usage / sizeof *usage; ++i) {
        Result r = run_command_timeout(usage[i], SECONDS);
        REQUIRE(r.status == 2 && r.out.size == 0 && r.err.size > 0);
        free_result(r);
    }
    /* Without --lib a program with main is still emitted. */
    require_success((const char *const[]){ s->compiler, "emit-c", "-o", unit, source, nullptr });
    remove_file(s, "reject.sc");
    remove_file(s, "reject.c");
    printf("PASS self-host safety: %zu unsafe units rejected by both stages in library mode\n", COUNT);
}

/* ------------------------------------------------------------------------- */

/* What BYTE_LITERALS prints: each value's length, then its bytes. */
static const char BYTE_LITERAL_ANSWERS[] =
    "0\n3 97 98 99\n5 10 9 13 34 92\n3 97 0 98\n3 0 127 255\n6 108 105 110 101 49 10\n6 7 8 12 11 63 39\n"
    "0\n3 97 98 99\n3 97 0 98\n"
    "3 111 110 101\n3 116 119 111\n2 113 114\n"
    "3 50 51 52\n0\n3 121 101 115\n4 116 101 120 116\n2 1 2\n"
    "4 97 117 116 111\n2 101 108\n3 0\n97\n1\n"
    "1 5 2 100\n3 0 97\n";

static const Rejection BYTE_LITERAL_REJECTIONS[] = {
    /* A literal never becomes a mutable or owned slice. */
    { "SC0214", "void f(void) { uint8_t[_Slice] s = \"abc\"; }\n" },
    { "SC0214", "void f(uint8_t[_Slice] s) { s = \"abc\"; }\n" },
    { "SC0214", "void g(uint8_t[_Slice] s) {}\nvoid f(void) { g(\"abc\"); }\n" },
    { "SC0214", "uint8_t[_Slice] f(void) { return \"abc\"; }\n" },
    { "SC0214", "struct S { uint8_t[_Slice] s; };\nvoid f(void) { struct S v = { .s = \"abc\" }; }\n" },
    { "SC0214", "void f(void) { uint8_t[_Slice] s = sc_bytes(\"abc\"); }\n" },
    { "SC0214", "void f(void) { const uint8_t[_Slice] _Owned s = \"abc\"; }\n" },
    { "SC0214", "void f(const char[_Slice] s) { s = \"abc\"; }\n" },
    /* Nor through a conditional, whose result is read-only if either arm is. */
    { "SC0214", "void f(bool c, uint8_t[_Slice] m) { uint8_t[_Slice] s = c ? m : \"abc\"; }\n" },
    { "SC0214", "void f(bool c, uint8_t[_Slice] m, const uint8_t[_Slice] r) { uint8_t[_Slice] s = c ? m : r; }\n" },
    { "SC0214", "void f(bool c, const uint8_t[_Slice] r) { const uint8_t[_Slice] s = c ? r : 5; }\n" },
    { "SC0229", "void f(void) { const uint8_t[_Slice] s = \"abc\"; s[0] = 1; }\n" },
    { "SC0229", "void f(void) { sc_bytes(\"abc\")[0] = 1; }\n" },
    { "SC0229", "void f(void) { const uint8_t[_Slice] *p = &sc_bytes(\"abc\"); }\n" },
    { "SC0225", "void f(const char *p) { const uint8_t[_Slice] s = sc_bytes(p); }\n" },
    { "SC0225", "void f(void) { const uint8_t[_Slice] s = sc_bytes(\"a\", \"b\"); }\n" },
    /* Escapes this compiler does not decode as C would, and static storage. */
    { "SC0214", "void f(void) { const uint8_t[_Slice] s = \"\\101\"; }\n" },
    { "SC0214", "void f(void) { const uint8_t[_Slice] s = \"\\x123\"; }\n" },
    { "SC0214", "static const uint8_t[_Slice] s = \"abc\";\n" },
    { "SC0214", "void f(void) { static const uint8_t[_Slice] s = \"abc\"; }\n" },
    /* Only the literal is static: the other arm still points into the frame. */
    { "SC0402", "const uint8_t[_Slice] f(bool c) { uint8_t b[2] = { 1, 2 }; return c ? \"abc\" : b[0..2]; }\n" },
};

static void test_byte_literals(const Setup *s) {
    char binary[PATH_SIZE], source[PATH_SIZE], unit[PATH_SIZE];
    path_in(binary, s->work, "literals");
    path_in(source, s->work, "reject.sc");
    path_in(unit, s->work, "reject.out");
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static constexpr size_t TRAPS = 4;
    static constexpr size_t REJECTED = sizeof BYTE_LITERAL_REJECTIONS / sizeof *BYTE_LITERAL_REJECTIONS;
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-o", binary,
                                               BYTE_LITERALS, nullptr });
        Blob got = command_output((const char *const[]){ binary, nullptr });
        if (strcmp(got.data, BYTE_LITERAL_ANSWERS) != 0) fprintf(stderr, "wrong bytes with %s:\n%s", backends[i], got.data);
        REQUIRE(strcmp(got.data, BYTE_LITERAL_ANSWERS) == 0);
        free(got.data);
        for (size_t count = 1; count <= TRAPS; ++count) {
            const char *argv[TRAPS + 2] = { binary };
            for (size_t a = 1; a <= count; ++a) argv[a] = "x";
            Result trap = run_command_timeout(argv, SECONDS);
            REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
            free_result(trap);
        }
        remove_file(s, "literals");
    }

    for (size_t i = 0; i < REJECTED; ++i) {
        const Rejection *c = &BYTE_LITERAL_REJECTIONS[i];
        char text[512], code[32];
        int n = snprintf(text, sizeof text, "#include <stddef.h>\n#include <stdint.h>\n%s", c->source);
        REQUIRE(n > 0 && (size_t)n < sizeof text);
        write_file(source, text);
        snprintf(code, sizeof code, "error[%s]", c->code);
        const char *const modes[][7] = {
            { s->stage0, "emit-c", "--lib", "-o", unit, source, nullptr },
            { s->compiler, "emit-c", "--lib", "-o", unit, source, nullptr },
            { s->compiler, "build", backends[0], "-o", unit, source, nullptr },
            { s->compiler, "build", backends[1], "-o", unit, source, nullptr },
        };
        for (size_t m = 0; m < sizeof modes / sizeof *modes; ++m) {
            Result r = run_command_timeout(modes[m], SECONDS);
            if (r.status != 1 || strstr(r.err.data, code) == nullptr) {
                fprintf(stderr, "expected %s for:\n%s%s", code, c->source, r.err.data);
            }
            REQUIRE(r.status == 1 && strstr(r.err.data, code) != nullptr && access(unit, F_OK) != 0);
            free_result(r);
        }
    }
    remove_file(s, "reject.sc");
    printf("PASS byte-string literals: exact bytes and %zu traps alike on both backends, %zu misuses rejected\n", TRAPS, REJECTED);
}

/* Two units that hold the same literals, linked into one C program. */
static void test_byte_literal_library(const Setup *s) {
    emit_library(s,
                 "#include <stddef.h>\n#include <stdint.h>\n"
                 "struct Named { const uint8_t[_Slice] name; uint32_t id; };\n"
                 "const uint8_t[_Slice] word(uint32_t n) { return n == 0 ? \"\" : n == 1 ? \"abc\" : \"a\\0b\"; }\n"
                 "struct Named named(void) { struct Named v = { .name = \"\\x00\\x7f\\xff\", .id = 7 }; return v; }\n",
                 "words");
    emit_library(s,
                 "#include <stddef.h>\n#include <stdint.h>\n"
                 "uint8_t letter(size_t i) { const uint8_t[_Slice] s = \"abc\"; return s[i]; }\n"
                 "size_t empty(void) { return sc_bytes(\"\").len; }\n",
                 "letters");
    /* Both stages must agree on the new arrays too. */
    char source[PATH_SIZE], unit[PATH_SIZE], again[PATH_SIZE];
    path_in(source, s->work, "words.sc");
    path_in(unit, s->work, "words.c");
    path_in(again, s->work, "words0.c");
    require_success((const char *const[]){ s->stage0, "emit-c", "--lib", "-o", again, source, nullptr });
    Blob one = read_file(unit), zero = read_file(again);
    REQUIRE(one.size == zero.size && memcmp(one.data, zero.data, one.size) == 0);
    REQUIRE(strstr(one.data, "static const uint8_t _sc_bytes_0[1] = { 0 };") != nullptr);
    free(one.data);
    free(zero.data);

    char program[PATH_SIZE], binary[PATH_SIZE], words[PATH_SIZE], letters[PATH_SIZE], include[PATH_SIZE + 2];
    path_in(program, s->work, "program.c");
    path_in(binary, s->work, "program");
    path_in(words, s->work, "words.o");
    path_in(letters, s->work, "letters.o");
    snprintf(include, sizeof include, "-I%s", s->work);
    write_file(program,
               "#include \"words.h\"\n"
               "#include <string.h>\n"
               "uint8_t letter(size_t i);\n"
               "size_t empty(void);\n"
               "int main(int argc, char **argv) {\n"
               "    (void)argv;\n"
               "    if (argc > 1) return letter(3);\n"
               "    sc_slice_c_uint8_t none = word(0), abc = word(1), nul = word(2);\n"
               "    struct Named v = named();\n"
               "    if (none.len != 0 || none.ptr == nullptr || empty() != 0) return 1;\n"
               "    if (abc.len != 3 || memcmp(abc.ptr, \"abc\", 3) != 0) return 2;\n"
               "    if (nul.len != 3 || memcmp(nul.ptr, \"a\\0b\", 3) != 0) return 3;\n"
               "    if (v.name.len != 3 || memcmp(v.name.ptr, \"\\x00\\x7f\\xff\", 3) != 0 || v.id != 7) return 4;\n"
               "    return letter(2) == 'c' && word(1).ptr == abc.ptr ? 0 : 5;\n"
               "}\n");
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                           include, "-o", binary, program, words, letters, nullptr });
    require_success((const char *const[]){ binary, nullptr });
    Result trap = run_command_timeout((const char *const[]){ binary, "x", nullptr }, SECONDS);
    REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
    free_result(trap);

    static const char *const files[] = { "words.sc", "words.c", "words0.c", "words.o", "words.h", "letters.sc", "letters.c",
                                         "letters.o", "letters.h", "program.c", "program" };
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) remove_file(s, files[i]);
    puts("PASS byte-string library units: static literals returned to C, two linked units, both stages alike");
}

#define STRICT_C FILCC, "-std=c23", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib"

static const char *const split_files[] = {
    "selfhost_types.h", "selfhost_internal.h", "arena_sc.h", "intern_sc.h", "arena_sc.c", "intern_sc.c"
};
static constexpr size_t SPLIT_FILES = sizeof split_files / sizeof *split_files;

static TestPath split_option(const char *prefix, const char *path) {
    TestPath opt;
    int n = snprintf(opt.text, sizeof opt.text, "%s%s", prefix, path);
    REQUIRE(n > 0 && (size_t)n < sizeof opt.text);
    return opt;
}

static void same_split_tree(const TestDir *a, const TestDir *b) {
    for (size_t i = 0; i < SPLIT_FILES; ++i) {
        Blob x = read_file(test_path(a, split_files[i]).text), y = read_file(test_path(b, split_files[i]).text);
        REQUIRE(x.size && same_blob(x, y));
        free(x.data);
        free(y.data);
    }
}

static void split_matrix(const Setup *s, const TestDir *dir, bool filtered) {
    char text[512];
    for (size_t i = 0; i < 4; ++i) {
        snprintf(text, sizeof text, "#include \"%s\"\n", split_files[i]);
        check_program(s, dir->path, text, nullptr);
        for (size_t j = 0; j < 4; ++j) {
            snprintf(text, sizeof text, "#include \"%s\"\n#include \"%s\"\n", split_files[i], split_files[j]);
            check_program(s, dir->path, text, nullptr);
        }
    }
    for (size_t reverse = 0; reverse < 2; ++reverse) {
        size_t offset = 0;
        for (size_t i = 0; i < 4; ++i)
            offset += snprintf(text + offset, sizeof text - offset, "#include \"%s\"\n", split_files[reverse ? 3-i : i]);
        check_program(s, dir->path, text, nullptr);
    }
    if (filtered) check_program(s, dir->path,
        "#include \"selfhost_types.h\"\n#include \"arena_sc.h\"\n#include \"intern_sc.h\"\n"
        "void probe(void) { (void)&arena_append; }\n", "undeclared identifier 'arena_append'");
    puts("PASS split headers: four standalone, four doubled, twelve ordered pairs and both full orders");
}

static void compile_partition(const char *source, const char *object) {
    require_success((const char *const[]){ STRICT_C, "-fPIC", "-fvisibility=hidden", "-c", source, "-o", object, nullptr });
}

static void run_intern_consumer(const char *exe, const char *input, Blob reference) {
    Blob got = command_output((const char *const[]){ exe, input, nullptr });
    REQUIRE(same_blob(got, reference));
    free(got.data);
}

/* Discover actual strong text definitions in the owning object. The map
 * contains only exact spellings, never a pattern for signature aliases. */
static void split_visibility(const TestDir *dir, const char *arena, const char *intern, const char *consumer,
                             const char *input, Blob reference) {
    TestPath map = test_path(dir, "exports.map"), so = test_path(dir, "libchecked.so"), exe = test_path(dir, "dynamic");
    TestPath script = split_option("-Wl,--version-script=", map.text);
    Blob symbols = command_output((const char *const[]){ "nm", "-P", "-g", "--defined-only", intern, nullptr });
    FILE *file = fopen(map.text, "w");
    REQUIRE(file);
    fputs("{ global:\n", file);
    const char *allowed[32];
    size_t count = 0;
    char *next = nullptr;
    for (char *line = strtok_r(symbols.data, "\n", &next); line; line = strtok_r(nullptr, "\n", &next)) {
        char *end = strchr(line, ' ');
        REQUIRE(end);
        if (end[1] != 'T') continue;
        *end = 0;
        if (strlen(line) < 7 || strcmp(end - 7, "_intern") != 0) continue;
        REQUIRE(count < sizeof allowed / sizeof *allowed && !strpbrk(line, "*?[];\""));
        allowed[count++] = line;
        fprintf(file, "  \"%s\";\n", line);
    }
    REQUIRE(count > 1);
    fputs("local: *; };\n", file);
    REQUIRE(fclose(file) == 0);
    require_success((const char *const[]){ STRICT_C, "-shared", arena, intern, script.text, "-o", so.text, nullptr });
    Blob dyn = command_output((const char *const[]){ "nm", "-D", "-P", "--defined-only", so.text, nullptr });
    Blob elf = command_output((const char *const[]){ "readelf", "--dyn-syms", "-W", so.text, nullptr });
    Blob all = command_output((const char *const[]){ "nm", "--defined-only", so.text, nullptr });
    REQUIRE(strstr(all.data, "_arena_append") && !strstr(elf.data, "arena_append"));
    size_t found = 0;
    for (char *line = strtok_r(dyn.data, "\n", &next); line; line = strtok_r(nullptr, "\n", &next)) {
        char *end = strchr(line, ' ');
        REQUIRE(end && end[1] == 'T');
        *end = 0;
        size_t i = 0;
        while (i < count && (!allowed[i] || strcmp(allowed[i], line))) ++i;
        REQUIRE(i < count && strstr(elf.data, line));
        allowed[i] = nullptr;
        ++found;
    }
    REQUIRE(found == count);
    require_success((const char *const[]){ STRICT_C, consumer, split_option("-L", dir->path).text, "-lchecked",
                                           "-Wl,-rpath,$ORIGIN", "-o", exe.text, nullptr });
    run_intern_consumer(exe.text, input, reference);
    printf("PASS split ELF: %zu exact public aliases, zero helpers, dynamic consumer ran\n", count);
    free(symbols.data);
    free(dyn.data);
    free(elf.data);
    free(all.data);
}

static void split_differential(const Setup *s, const TestDir *dir, const char *exports) {
    static const char consumer[] =
        "#include \"intern_sc.h\"\n#include <stdio.h>\n"
        "int main(int argc, char **argv) {\n"
        "    FILE *f = argc == 2 ? fopen(argv[1], \"rb\") : nullptr;\n"
        "    if (!f) return 1;\n"
        "    uint8_t bytes[1024] = {}, key[256]; size_t ends[128], count = 0, used = 0;\n"
        "    for (int n; (n = fgetc(f)) != EOF;) {\n"
        "        if (fread(key, 1, (size_t)n, f) != (size_t)n) return 2;\n"
        "        struct ArenaResult r = intern((sc_slice_uint8_t){bytes, sizeof bytes}, &used,\n"
        "            (sc_slice_size_t){ends,128}, &count, (sc_slice_c_uint8_t){key,(size_t)n});\n"
        "        if (r.status != ARENA_OK || !r.id || r.id > count || r.used != used ||\n"
        "            r.offset + n + 1 != ends[r.id-1] || ends[r.id-1] > used) return 3;\n"
        "        printf(\"%zu %zu %d\", r.id, count, n);\n"
        "        for (int j=0; j<=n; ++j) printf(\" %u\", (unsigned)bytes[r.offset+j]);\n"
        "        putchar('\\n');\n"
        "    }\n"
        "    return ferror(f) || fclose(f);\n}\n";
    TestDir unified = make_test_dir("unified"), work = make_test_dir("consumer");
    TestPath source = test_path(&work, "consumer.c"), object = test_path(&work, "consumer.o");
    TestPath unit = test_path(&unified, "unified.c"), header = test_path(&unified, "intern_sc.h");
    TestPath exe = test_path(&work, "consumer"), input = test_path(&work, "queries");
    TestPath a = test_path(&work, "arena.o"), b = test_path(&work, "intern.o");
    write_file(source.text, consumer);
    Blob expected = {};
    FILE *queries = fopen(input.text, "wb"), *answers = open_memstream(&expected.data, &expected.size);
    REQUIRE(queries && answers && selfhost_intern_cases(queries, answers) == 136);
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);
    require_success((const char *const[]){ s->compiler, "emit-c", "--lib", "--lib-root=tests/selfhost",
        "-o", unit.text, split_option("--lib-header=", header.text).text, ARENA_SOURCE, INTERN_SOURCE, exports, nullptr });
    require_success((const char *const[]){ STRICT_C, "-I", unified.path, source.text, unit.text, "-o", exe.text, nullptr });
    run_intern_consumer(exe.text, input.text, expected);
    compile_partition(test_path(dir, "arena_sc.c").text, a.text);
    compile_partition(test_path(dir, "intern_sc.c").text, b.text);
    require_success((const char *const[]){ STRICT_C, "-I", dir->path, "-c", source.text, "-o", object.text, nullptr });
    require_success((const char *const[]){ STRICT_C, object.text, a.text, b.text, "-o", exe.text, nullptr });
    run_intern_consumer(exe.text, input.text, expected);
    if (exports) split_visibility(&work, a.text, b.text, object.text, input.text, expected);
    printf("PASS split interner: unified and split match all 136 C operations (%s)\n", exports ? "filtered" : "default");
    free(expected.data);
    remove_test_dir(&work);
    remove_test_dir(&unified);
}

static void test_split_fixed_point(const Setup *s) {
    TestDir copy = make_test_dir("copy");
    TestPath list = test_path(&copy, "exports"), opt = split_option("--lib-exports=", list.text);
    write_file(list.text, "intern\n");
    const char *names[] = { "arena.sc", "intern.sc", "arena_api.h" };
    for (size_t i = 0; i < 3; ++i) {
        char path[PATH_SIZE];
        path_in(path, "tests/selfhost", names[i]);
        Blob source = read_file(path);
        write_file(test_path(&copy, names[i]).text, source.data);
        free(source.data);
    }
    for (size_t filtered = 0; filtered < 2; ++filtered) {
        const char *exports = filtered ? opt.text : nullptr;
        for (size_t i = 0; i <= SELFHOST_TARGET_COUNT; ++i) {
            TestDir a = make_test_dir("split0"), b = make_test_dir("split1"), c = make_test_dir("relocated");
            TestPath target = split_option("--target=", i ? SELFHOST_TRIPLES[i-1] : "");
            const char *triple = i ? target.text : nullptr;
            const char *filter = exports ? exports : triple;
            const char *last = exports ? triple : nullptr;
            require_success((const char *const[]){ s->stage0, "emit-c", "--lib", "--lib-root=tests/selfhost",
                split_option("--lib-split=", a.path).text, ARENA_SOURCE, INTERN_SOURCE, filter, last, nullptr });
            require_success((const char *const[]){ s->compiler, "emit-c", "--lib", "--lib-root=tests/selfhost",
                split_option("--lib-split=", b.path).text, INTERN_SOURCE, ARENA_SOURCE, filter, last, nullptr });
            require_success((const char *const[]){ s->compiler, "emit-c", "--lib", split_option("--lib-root=", copy.path).text,
                split_option("--lib-split=", c.path).text, test_path(&copy, "arena.sc").text, test_path(&copy, "intern.sc").text,
                filter, last, nullptr });
            same_split_tree(&a, &b);
            same_split_tree(&b, &c);
            if (!i) {
                split_matrix(s, &b, filtered);
                split_differential(s, &b, exports);
            }
            printf("PASS split stage 0/1: six identical files, reversed and relocated (%s, %s)\n",
                   i ? SELFHOST_TRIPLES[i-1] : "host", filtered ? "filtered" : "default");
            remove_test_dir(&a);
            remove_test_dir(&b);
            remove_test_dir(&c);
        }
    }
    remove_test_dir(&copy);
}

/* Same Group 8 fixtures as multi_tu_wf_test. Filtering to run also checks
 * that omitted definitions still have the full open-library obligations. */
static void split_contract(const Setup *s, const char *name, const char *first, const char *second,
                           const char *error, const char *expected) {
    TestDir dir = make_test_dir("partitions");
    TestPath a = test_path(&dir, "a.sc"), b = test_path(&dir, "b.sc"), list = test_path(&dir, "list");
    TestPath unit = test_path(&dir, "unit.c"), exe = test_path(&dir, "run"), main_c = test_path(&dir, "main.c");
    TestPath root = split_option("--lib-root=", dir.path), filter = split_option("--lib-exports=", list.text);
    TestPath split = split_option("--lib-split=", dir.path);
    write_file(a.text, first);
    write_file(b.text, second);
    write_file(list.text, "run\n");
    const char *stages[] = { s->stage0, s->compiler };
    for (size_t k = 0; k < 2; ++k) {
        Result ref = run_command_timeout((const char *const[]){ stages[k], "emit-c", "--lib", root.text, filter.text,
                                                                 "-o", unit.text, a.text, b.text, nullptr }, SECONDS);
        Result got = run_command_timeout((const char *const[]){ stages[k], "emit-c", "--lib", root.text, filter.text,
                                                                 split.text, a.text, b.text, nullptr }, SECONDS);
        if (ref.status != (error ? 1 : 0) || got.status != ref.status || !same_blob(ref.err, got.err))
            fprintf(stderr, "%s\nunified: %s\nsplit: %s\n", name, ref.err.data, got.err.data);
        REQUIRE(ref.status == (error ? 1 : 0) && got.status == ref.status && same_blob(ref.err, got.err));
        const char *codes = error ? error : "";
        for (const char *at = got.err.data; (at = strstr(at, "error["));) {
            at += strlen("error[");
            size_t n = strcspn(codes, " ");
            REQUIRE(n && !strncmp(codes, at, n) && at[n] == ']');
            codes += n;
            if (*codes) ++codes;
        }
        REQUIRE(!*codes);
        if (error) REQUIRE(access(test_path(&dir, "selfhost_types.h").text, F_OK) != 0);
        free_result(ref);
        free_result(got);
    }
    if (!error) {
        TestPath x = test_path(&dir, "a_sc.c"), y = test_path(&dir, "b_sc.c");
        TestPath xo = test_path(&dir, "a.o"), yo = test_path(&dir, "b.o");
        write_file(main_c.text, "#include \"b_sc.h\"\nint main(void) { return run(); }\n");
        compile_partition(x.text, xo.text);
        compile_partition(y.text, yo.text);
        require_success((const char *const[]){ STRICT_C, main_c.text, xo.text, yo.text, "-pthread", "-o", exe.text, nullptr });
        Blob result = command_output((const char *const[]){ exe.text, nullptr });
        REQUIRE(!strcmp(result.data, expected));
        require_success((const char *const[]){ STRICT_C, main_c.text, unit.text, "-pthread", "-o", exe.text, nullptr });
        Blob reference = command_output((const char *const[]){ exe.text, nullptr });
        REQUIRE(same_blob(result, reference));
        free(result.data);
        free(reference.data);
        if (*expected) {
            Blob left = read_file(x.text), right = read_file(y.text);
            Blob internal = read_file(test_path(&dir, "selfhost_internal.h").text);
            require_one_definition(left.data, "const uint8_t _sc_bytes_");
            REQUIRE(!strstr(right.data, "const uint8_t _sc_bytes_"));
            require_one_definition(internal.data, "extern const uint8_t _sc_bytes_");
            require_one_definition(left.data, "void _sc_drop_struct_Pair(");
            require_one_definition(internal.data, "void _sc_drop_struct_Pair(");
            REQUIRE(!strstr(right.data, "void _sc_drop_struct_Pair("));
            require_one_definition(left.data, "void _sc_forward_");
            REQUIRE(strstr(left.data, "static void msc11_tu_") && strstr(right.data, "_sc_forward_"));
            REQUIRE(!strstr(internal.data, "_sc_drop_temporary_") && !strstr(left.data, "_sc_drop_temporary_"));
            REQUIRE(strstr(right.data, "static void _sc_drop_temporary_"));
            free(internal.data);
            free(left.data);
            free(right.data);
        }
    }
    remove_test_dir(&dir);
}

static void test_split_contracts(const Setup *s) {
    size_t count;
    const ContractCase *cases = group8_cases(&count);
    for (size_t i = 0; i < count; ++i)
        split_contract(s, cases[i].name, cases[i].first, cases[i].second, cases[i].error, "");
    split_contract(s, "missing checked definition", "int missing(void);\n",
                   "int run(void) { return missing(); }\n", "SC0226", "");
    split_contract(s, "partial move and shared bytes",
        "#include <stdint.h>\n"
        "[[sc::drop(clean)]] struct W { int v; };\n"
        "static void clean(struct W *w) { sc_print_i64(w->v); }\n"
        "struct Pair { struct W x; struct W y; };\n"
        "struct Pair pair(int n) { return (struct Pair){ { n }, { n+1 } }; }\n"
        "const uint8_t[_Slice] first(void) { return \"same\"; }\n",
        "#include <stdint.h>\n"
        "int run(void) { { struct Pair w=pair(1); (void)w; }"
        " { struct W x=pair(3).x; (void)x; }"
        " const uint8_t[_Slice] word=\"same\"; return first()[0]!=word[0]; }\n", nullptr, "2143");
    split_contract(s, "mutually recursive glue",
        "struct B; struct A { struct B *_Owned _Nullable b; };\n",
        "struct B { struct A *_Owned _Nullable a; };\n"
        "int run(void) { struct A x={nullptr}; struct B y={nullptr}; (void)x; (void)y; return 0; }\n", nullptr, "");
    printf("PASS split contracts: %zu Group 8 cases, SC0226, recursive glue, partial move, private destructor and literals\n", count);
}

typedef struct SplitSnapshot {
    Blob bytes;
    struct stat info;
} SplitSnapshot;

static void snapshot_split(const TestDir *out, SplitSnapshot *before) {
    /* Make changes observable even on a fast, same-clock-tick rebuild. */
    const struct timespec past[] = { { 1000000000, 0 }, { 1000000000, 123456789 } };
    for (size_t i = 0; i < SPLIT_FILES; ++i) {
        TestPath file = test_path(out, split_files[i]);
        REQUIRE(utimensat(AT_FDCWD, file.text, past, 0) == 0);
        REQUIRE(stat(file.text, &before[i].info) == 0);
        before[i].bytes = read_file(file.text);
    }
}

static void check_snapshot(const TestDir *out, const SplitSnapshot *before, size_t changed) {
    for (size_t i = 0; i < SPLIT_FILES; ++i) {
        TestPath file = test_path(out, split_files[i]);
        struct stat now;
        REQUIRE(stat(file.text, &now) == 0);
        const struct stat *old = &before[i].info;
        Blob bytes = read_file(file.text);
        REQUIRE(same_blob(bytes, before[i].bytes) == (i != changed));
        REQUIRE((old->st_ino == now.st_ino) == (i != changed));
        REQUIRE((old->st_mtim.tv_sec == now.st_mtim.tv_sec && old->st_mtim.tv_nsec == now.st_mtim.tv_nsec) == (i != changed));
        free(bytes.data);
    }
}

static void test_split_incremental(const Setup *s) {
    TestDir src = make_test_dir("inputs"), out = make_test_dir("incremental"), other = make_test_dir("other");
    TestPath a = test_path(&src, "arena.sc"), b = test_path(&src, "intern.sc"), early = test_path(&src, "a.sc");
    TestPath option = split_option("--lib-split=", out.path), list = test_path(&src, "list");
    write_file(a.text, "static int f(void) { return 1; }\nint read_a(void) { return f(); }\n");
    write_file(b.text, "static int f(void) { return 2; }\nint read_b(void) { return f(); }\n");
    write_file(early.text, "static int f(void) { return 0; }\n");
    const char *cmd[] = { s->compiler, "emit-c", "--lib", option.text, b.text, a.text, nullptr, nullptr };
    require_success(cmd);
    SplitSnapshot before[SPLIT_FILES];
    snapshot_split(&out, before);
    REQUIRE(strstr(before[4].bytes.data, "msc11_tu_") && strstr(before[5].bytes.data, "msc11_tu_"));
    TestPath recipe = test_path(&out, "rebuild.mk");
    write_file(recipe.text,
        "all: arena.o intern.o\n"
        "%.o: %_sc.c arena_sc.h intern_sc.h selfhost_types.h selfhost_internal.h\n"
        "\t/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror -I../../../include -I../../../stdlib -c $< -o $@\n");
    const char *make[] = { "env", "-u", "MAKEFLAGS", "make", "-rR", "--no-print-directory", "-C", out.path, "-f", "rebuild.mk", nullptr };
    require_success(make);
    require_success(cmd);
    check_snapshot(&out, before, SPLIT_FILES);
    Blob noop = command_output(make);
    REQUIRE(!strstr(noop.data, "filcc"));
    free(noop.data);

    write_file(list.text, "absent\n");
    TestPath filter = split_option("--lib-exports=", list.text);
    cmd[6] = filter.text;
    Result bad = run_command(cmd);
    REQUIRE(bad.status == 1 && strstr(bad.err.data, "SC0016"));
    free_result(bad);
    check_snapshot(&out, before, SPLIT_FILES);

    TestPath duplicate = test_path(&other, "arena.sc");
    write_file(duplicate.text, "int second(void) { return 1; }\n");
    cmd[6] = duplicate.text;
    bad = run_command(cmd);
    REQUIRE(bad.status == 1 && strstr(bad.err.data, "duplicate"));
    free_result(bad);
    check_snapshot(&out, before, SPLIT_FILES);

    cmd[6] = nullptr;
    write_file(a.text, "static int f(void) { return 3; }\nint read_a(void) { return f(); }\n");
    TestPath last = test_path(&out, "intern_sc.c"), saved = test_path(&out, "saved");
    REQUIRE(rename(last.text, saved.text) == 0 && symlink("saved", last.text) == 0);
    bad = run_command(cmd);
    REQUIRE(bad.status == 1 && strstr(bad.err.data, "SC0006"));
    free_result(bad);
    REQUIRE(unlink(last.text) == 0 && rename(saved.text, last.text) == 0);
    check_snapshot(&out, before, SPLIT_FILES);
    TestPath link = test_path(&src, "link");
    char *absolute = realpath(out.path, nullptr);
    REQUIRE(absolute && symlink(absolute, link.text) == 0);
    free(absolute);
    TestPath escape = split_option("--lib-split=", link.text);
    cmd[3] = escape.text;
    bad = run_command(cmd);
    REQUIRE(bad.status == 1 && strstr(bad.err.data, "SC0006"));
    free_result(bad);
    check_snapshot(&out, before, SPLIT_FILES);
    cmd[3] = option.text;
    require_success(cmd);
    check_snapshot(&out, before, 4);
    Blob rebuilt = command_output(make);
    require_one_definition(rebuilt.data, "filcc");
    REQUIRE(strstr(rebuilt.data, "arena_sc.c") && !strstr(rebuilt.data, "intern_sc.c"));
    free(rebuilt.data);
    for (size_t i = 0; i < SPLIT_FILES; ++i) free(before[i].bytes.data);
    snapshot_split(&out, before);
    cmd[6] = early.text;
    require_success(cmd);
    for (size_t i = 0; i < SPLIT_FILES; ++i) {
        Blob after = read_file(test_path(&out, split_files[i]).text);
        if (i != 1) REQUIRE(same_blob(before[i].bytes, after));
        free(before[i].bytes.data);
        free(after.data);
    }
    remove_test_dir(&other);
    remove_test_dir(&src);
    remove_test_dir(&out);
    puts("PASS split incremental: stable private names, preserved bytes/inodes/mtime, 0 then 1 recompile, atomic failure");
}

static void test_split_layouts(const Setup *s) {
    TestDir src = make_test_dir("layout"), out = make_test_dir("api");
    TestPath a = test_path(&src, "tag-a.sc"), b = test_path(&src, "tag_a.sc");
    TestPath list = test_path(&src, "names"), split = split_option("--lib-split=", out.path);
    TestPath filter = split_option("--lib-exports=", list.text);
    write_file(test_path(&src, "api.h").text,
        "#include <stdint.h>\n"
        "enum Kind : uint8_t { SMALL, LARGE };\n"
        "[[sc::tagged_by(tag)]] struct Choice { enum Kind tag; union {"
        " [[sc::when(SMALL)]] int32_t small; [[sc::when(LARGE)]] int64_t large; }; };\n"
        "int inspect(struct Choice value);\nint other(void);\n");
    write_file(a.text,
        "#include \"api.h\"\n"
        "const int shared_value = 7;\n"
        "struct Secret { int value; };\n"
        "struct Secret reveal(void) { struct Secret s={1}; return s; }\n"
        "int length(const uint8_t[_Slice] text) { return (int)text.len; }\n"
        "int inspect(struct Choice value) { (void)value; return shared_value; }\n");
    write_file(b.text, "#include \"api.h\"\nint other(void) { return shared_value; }\n");
    write_file(list.text, "inspect\nother\n");
    const char *args[] = { s->compiler, "emit-c", "--lib", split.text, b.text, a.text, nullptr, nullptr };
    Result bad = run_command(args);
    REQUIRE(bad.status == 1 && strstr(bad.err.data, "private type 'Secret'"));
    REQUIRE(access(test_path(&out, "selfhost_types.h").text, F_OK) != 0);
    free_result(bad);
    args[6] = filter.text;
    require_success(args);
    Blob types = read_file(test_path(&out, "selfhost_types.h").text);
    Blob internal = read_file(test_path(&out, "selfhost_internal.h").text);
    require_one_definition(types.data, "struct Choice {");
    require_one_definition(types.data, "enum Kind : uint8_t");
    require_one_definition(types.data, "union {");
    REQUIRE(strstr(types.data, "static_assert(offsetof(struct Choice, large)") && !strstr(types.data, "Secret"));
    REQUIRE(!strstr(types.data, "sc_slice_") && strstr(internal.data, "sc_slice_c_uint8_t"));
    require_one_definition(internal.data, "struct Secret {");
    REQUIRE(strstr(internal.data, "extern ") && strstr(internal.data, "shared_value;"));
    free(internal.data);
    free(types.data);
    check_program(s, out.path, "#include \"tag-a_sc.h\"\n#include \"tag_a_sc.h\"\n"
                  "int use(struct Choice c) { return inspect(c) + other(); }\n", nullptr);
    TestPath x = test_path(&out, "a.o"), y = test_path(&out, "b.o");
    compile_partition(test_path(&out, "tag-a_sc.c").text, x.text);
    compile_partition(test_path(&out, "tag_a_sc.c").text, y.text);
    TestPath main_c = test_path(&out, "main.c"), exe = test_path(&out, "check");
    write_file(main_c.text, "#include \"tag_a_sc.h\"\nint main(void) { return other() != 7; }\n");
    require_success((const char *const[]){ STRICT_C, main_c.text, x.text, y.text, "-o", exe.text, nullptr });
    require_success((const char *const[]){ exe.text, nullptr });
    remove_test_dir(&out);
    remove_test_dir(&src);
    puts("PASS split layouts: tagged union ABI, private types and slices, distinct guards, shared global");
}

#define STORAGE_EXPORTS "--lib-exports=src/common/storage.exports"
#define STORAGE_C STRICT_C, "-fwrapv", "-fvisibility=hidden", "-O2", "-Isrc", "-Itests"

static void storage_object(const TestDir *dir, const char *src, const char *obj, bool faults, bool intercept) {
    require_success((const char *const[]){ STORAGE_C, "-I", dir->path, "-c", src, "-o", test_path(dir, obj).text,
        faults ? "-DSC_STORAGE_TEST" : nullptr, "-Dmalloc=storage_malloc", "-Dcalloc=storage_calloc",
        "-Drealloc=storage_realloc", intercept ? "-Dsc_arena_strndup=reference_copy" : nullptr, nullptr });
}

/* Run the identical consumer against one implementation at a time. Even in
 * fault mode, interception is confined to the two allocator objects. */
static Blob storage_run(const TestDir *dir, bool checked, bool split, bool faults) {
    TestPath exe = test_path(dir, "consumer");
    TestPath arena = test_path(dir, "arena.o"), intern = test_path(dir, "intern.o");
    TestPath core = test_path(dir, "core.o"), probe = test_path(dir, "probe.o");
    storage_object(dir, checked ? "src/common/arena_host.c" : "src/common/arena.c", "arena.o", faults, false);
    storage_object(dir, checked ? "src/common/intern_host.c" : "src/common/intern.c", "intern.o", faults, !checked);
    const char *args[40] = { STORAGE_C, "-I", dir->path, "-o", exe.text, "tests/selfhost/storage_consumer.c",
        "tests/selfhost_intern.c", "tests/test_process.c", arena.text, intern.text };
    size_t n = 0;
    while (args[n]) ++n;
    if (faults) args[n++] = "-DSC_STORAGE_TEST";
    if (checked) {
        args[n++] = "-DSC_STORAGE_CHECKED";
        args[n++] = core.text;
        if (split) args[n++] = probe.text;
    }
    require_success(args);
    Blob output = command_output((const char *const[]){ exe.text, nullptr });
    REQUIRE(output.size > 0);
    if (faults) {
        const char *modes[] = { "multiply", "terminator", "round", "slab", "limit", "maximum", "threshold",
                                "wrap", "init", "entries", "buckets" };
        for (size_t i = 0; i < sizeof modes / sizeof *modes; ++i) {
            Result r = run_command_timeout((const char *const[]){ exe.text, modes[i], nullptr }, SECONDS);
            const char *message = i < 4 ? "safec23: fatal: out of memory in arena allocator\n"
                                        : "safec23: fatal: out of memory in string interner\n";
            if (r.status != target_trap_status(TEST_RUN_FILC) || !strstr(r.err.data, message))
                fprintf(stderr, "storage %s: status %d, %s\n", modes[i], r.status, r.err.data);
            REQUIRE(r.status == target_trap_status(TEST_RUN_FILC) && strstr(r.err.data, message));
            free_result(r);
        }
    }
    return output;
}

static void storage_growth(const Setup *s, const TestDir *split) {
    TestDir dir = make_test_dir("storage-growth");
    const char *backends[] = { "--backend=filcc", "--backend=native" };
    Blob traces[2];
    for (unsigned i = 0; i < 2; ++i) {
        TestPath exe = test_path(&dir, i ? "native" : "filcc");
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i],
            "-I", "src/common", "-o", exe.text, STORAGE_ARENA, STORAGE_INTERN,
            "tests/selfhost/storage_growth.sc", nullptr });
        traces[i] = command_output((const char *const[]){ exe.text, nullptr });
    }
    REQUIRE(same_blob(traces[0], traces[1]) && strstr(traces[0].data, "80 keys, 80 hits, 3240 bytes\n"));
    free(traces[0].data);
    free(traces[1].data);
    puts("PASS growing checked storage: identical Fil-C and native hash, placement and hit traces");

    TestPath stress = test_path(&dir, "stress");
    require_success((const char *const[]){ STORAGE_C, "-I", split->path, "-o", stress.text,
        "tests/selfhost/storage_stress.c", test_path(split, "core.o").text,
        test_path(split, "probe.o").text, nullptr });
    const char *args[] = { stress.text, "100000", nullptr };
    Blob first = command_output(args), second = command_output(args);
    REQUIRE(first.size && same_blob(first, second));
    printf("PASS repeated storage model and 12 lifetime cycles: %s", first.data);
    free(first.data);
    free(second.data);
    remove_test_dir(&dir);
}

static void storage_differential(const Setup *s, const TestDir *split) {
    TestDir ref = make_test_dir("storage-ref"), unified = make_test_dir("storage-unified");
    const char *sources[] = { STORAGE_ARENA, STORAGE_INTERN };
    const Library library = { .unit = "storage.c", .header = "intern_sc.h", .root = "--lib-root=.",
                              .exports = STORAGE_EXPORTS, .sources = sources, .count = 2 };
    Emitted pair = check_emission(s, &library, nullptr);
    REQUIRE(!strstr(pair.header.data, "arena_append"));
    write_file(test_path(&unified, "storage.c").text, pair.unit.data);
    write_file(test_path(&unified, "intern_sc.h").text, pair.header.data);
    write_file(test_path(&unified, "arena_sc.h").text, "#include \"intern_sc.h\"\n");
    free_emitted(pair);
    storage_object(&unified, test_path(&unified, "storage.c").text, "core.o", false, false);
    storage_object(split, test_path(split, "arena_sc.c").text, "core.o", false, false);
    storage_object(split, test_path(split, "intern_sc.c").text, "probe.o", false, false);
    storage_growth(s, split);
    for (unsigned faults = 0; faults < 2; ++faults) {
        Blob original = storage_run(&ref, false, false, faults);
        Blob a = storage_run(split, true, true, faults);
        Blob b = storage_run(&unified, true, false, faults);
        REQUIRE(same_blob(original, a) && same_blob(original, b));
        free(original.data);
        free(a.data);
        free(b.data);
    }
    remove_test_dir(&ref);
    remove_test_dir(&unified);
    puts("PASS storage C/split/unified: arena, 136 operations, 2600 stable spellings, collisions, duplicate rehash");
    puts("PASS storage publication: four interrupted appends, all prior IDs, eleven fatal boundaries per implementation");
}

static void storage_rejections(const Setup *s) {
    reject_contract(s, "error[SC0226]", STORAGE_EXPORTS, STORAGE_INTERN, nullptr);
    TestDir dir = make_test_dir("storage-reject");
    TestPath bad = test_path(&dir, "store.sc");
    write_file(bad.text, "void keep(const int **out, const int *input) { *out = input; }\n");
    const char *stages[] = { s->stage0, s->compiler };
    for (size_t i = 0; i < 2; ++i) {
        for (size_t j = 0; j < 2; ++j) {
            Result r = run_command_timeout((const char *const[]){ stages[i], "emit-c", "--lib", "--lib-root=.",
                STORAGE_EXPORTS, split_option("--lib-split=", dir.path).text, STORAGE_INTERN,
                j ? STORAGE_ARENA : nullptr, bad.text, nullptr }, SECONDS);
            REQUIRE(r.status == 1 && strstr(r.err.data, j ? "error[SC0405]" : "error[SC0226]"));
            free_result(r);
            for (size_t k = 0; k < SPLIT_FILES; ++k)
                REQUIRE(access(test_path(&dir, split_files[k]).text, F_OK) != 0);
        }
    }
    remove_test_dir(&dir);
    puts("PASS storage SC0226 and SC0405 before emission on both stages");
}

/* Fil-C emits a named entry and a signature-specific alias per
 * definition. The hidden cross-partition entry must be local. Neither
 * spelling of an internal helper may reach the dynamic export table. */
static void storage_symbols(const Setup *s) {
    static const char *const names[] = {
        "arena_append", "storage_plan", "storage_copy", "storage_init", "storage_rehash", "storage_intern",
        "sc_storage_add_slab", "sc_storage_arena_oom", "sc_arena_init", "sc_arena_destroy", "sc_arena_reset",
        "sc_arena_alloc_aligned", "sc_arena_calloc_aligned", "sc_arena_strdup", "sc_arena_strndup",
        "sc_intern_init", "sc_intern_destroy", "sc_intern_n", "sc_intern", "sc_intern_str", "sc_intern_len"
    };
    unsigned seen[sizeof names / sizeof *names][2] = {};
    Blob symbols = command_output((const char *const[]){ "nm", "-P", "--defined-only", s->compiler, nullptr });
    Blob dyn = command_output((const char *const[]){ "readelf", "--dyn-syms", "-W", s->compiler, nullptr });
    REQUIRE(!strstr(dyn.data, "arena_append") && !strstr(dyn.data, "msc11_tu_") && !strstr(dyn.data, "sc_storage_"));
    REQUIRE(!strstr(symbols.data, "_sc_arena_oom ") && !strstr(symbols.data, "_sc_intern_oom "));
    char *next = nullptr;
    for (char *line = strtok_r(symbols.data, "\n", &next); line; line = strtok_r(nullptr, "\n", &next)) {
        char *end = strchr(line, ' ');
        REQUIRE(end);
        *end = 0;
        const bool alias = !strncmp(line, "pizlonatedFIP", 13);
        const char *name = line;
        if (alias) {
            name += 13;
            size_t digits = strspn(name, "0123456789");
            REQUIRE(digits && name[digits] == '_');
            name += digits + 1;
        } else if (!strncmp(line, "pizlonated_", 11)) name += 11;
        if (!strncmp(name, "msc11_tu_", 9)) REQUIRE(end[1] == 't' || end[1] == 'r');
        if (strncmp(name, "storage_", 8) && strncmp(name, "sc_storage_", 11) &&
            strncmp(name, "sc_arena_", 9) && strncmp(name, "sc_intern", 9) && strcmp(name, "arena_append")) continue;
        size_t i = 0;
        while (i < sizeof names / sizeof *names && strcmp(name,names[i])) ++i;
        REQUIRE(i < sizeof names / sizeof *names && end[1] == (!i && !alias ? 't' : 'T'));
        REQUIRE(++seen[i][alias] == 1);
    }
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i) REQUIRE(seen[i][0] == 1 && seen[i][1] == 1);
    free(dyn.data);
    free(symbols.data);
    puts("PASS production storage symbols: unique host and partition definitions, no dynamic helpers");
}

static void storage_rebuild(const TestDir *work, bool emit, const char *only) {
    const char *args[] = { "env", "-u", "MAKEFLAGS", "-u", "MFLAGS", "make", "--no-print-directory",
                           "-j4", "-C", work->path, "release", nullptr };
    Result r = run_command_timeout(args, 600);
    if (r.status) fprintf(stderr,"%s\n%s",r.out.data,r.err.data);
    REQUIRE(!r.status);
    unsigned splits = 0, compiles = 0, preprocess = 0, links = 0;
    char *next = nullptr;
    for (char *p = strtok_r(r.out.data, "\n", &next); p; p = strtok_r(nullptr, "\n", &next)) {
        if (strstr(p, " emit-c --lib --lib-root=. ")) ++splits;
        if (strncmp(p,FILCC " ",strlen(FILCC " "))) continue;
        if (strstr(p," -c ")) {
            if (only) REQUIRE(strstr(p,only));
            ++compiles;
        } else if (strstr(p," -E ")) ++preprocess;
        else if (strstr(p," -o build/safec23.new.")) ++links;
        else REQUIRE(!only);
    }
    REQUIRE(splits == (unsigned)emit);
    if (only) {
        const unsigned count = *only ? 1 : 0;
        REQUIRE(compiles == count && preprocess == count && links == count);
    } else REQUIRE(compiles && links == 1);
    free_result(r);
}

/* Exercise the shipped rules with private inputs and a completely
 * independent build directory. No changes to the caller's checkout. */
static void production_incremental(const TestDir *linked) {
    TestDir work = make_test_dir("storage-make"), out;
    int n = snprintf(out.path,sizeof out.path,"%s/build/selfhost/storage",work.path);
    REQUIRE(n > 0 && (size_t)n < sizeof out.path);
    require_success((const char *const[]){ "cp", "-R", "Makefile", "src", "include", "stdlib", "verification", work.path, nullptr });
    storage_rebuild(&work,true,nullptr);
    same_split_tree(linked,&out);
    storage_rebuild(&work,false,"");
    TestPath source = test_path(&work,STORAGE_INTERN);
    Blob original = read_file(source.text);
    char *prime = strstr(original.data,"1099511628211ULL");
    REQUIRE(prime);
    prime[12] = '3';
    write_file(source.text,original.data);
    const char *partition = " -c -o build/obj-release/selfhost/storage/intern_sc.o build/obj-release/selfhost/storage/intern_sc.i";
    storage_rebuild(&work,true,partition);
    storage_rebuild(&work,false,"");
    prime[12] = '1';
    write_file(source.text,original.data);
    free(original.data);
    storage_rebuild(&work,true,partition);
    same_split_tree(linked,&out);
    for (size_t i = 0; i < SPLIT_FILES; ++i) {
        REQUIRE(unlink(test_path(&out,split_files[i]).text) == 0);
        storage_rebuild(&work,true,nullptr);
        same_split_tree(linked,&out);
        storage_rebuild(&work,false,"");
    }
    require_success((const char *const[]){ "rm", "-rf", "--", work.path, nullptr });
    puts("PASS production Makefile: 0 no-op compiles, 1 private partition, 6 missing outputs regenerated");
}

static void test_storage_bundle(const Setup *s) {
    TestDir linked;
    int n = snprintf(linked.path,sizeof linked.path,"%s/storage",s->generated);
    REQUIRE(n > 0 && (size_t)n < sizeof linked.path);
    storage_symbols(s);
    production_incremental(&linked);
    storage_rejections(s);
    TestDir copy = make_test_dir("storage-root");
    TestPath src = test_path(&copy, "src"), common = test_path(&copy, "src/common");
    REQUIRE(!mkdir(src.text, 0700) && !mkdir(common.text, 0700));
    const char *inputs[] = { STORAGE_ARENA, STORAGE_INTERN, "src/common/storage_api.h", "src/common/storage.exports" };
    for (size_t i = 0; i < 4; ++i) {
        Blob file = read_file(inputs[i]);
        write_file(test_path(&copy, inputs[i]).text, file.data);
        free(file.data);
    }
    for (size_t i = 0; i <= SELFHOST_TARGET_COUNT; ++i) {
        TestPath target = split_option("--target=", i ? SELFHOST_TRIPLES[i - 1] : "");
        TestDir baseline = make_test_dir("storage0");
        for (unsigned variant = 0; variant < 4; ++variant) {
            bool relocated = variant == 3, reverse = variant == 2;
            TestDir dir = variant ? make_test_dir("storage1") : baseline;
            TestPath root = split_option("--lib-root=", relocated ? copy.path : ".");
            TestPath filter = split_option("--lib-exports=", test_path(&copy, inputs[3]).text);
            require_success((const char *const[]){ variant ? s->compiler : s->stage0, "emit-c", "--lib", root.text,
                relocated ? filter.text : STORAGE_EXPORTS, split_option("--lib-split=", dir.path).text,
                relocated ? test_path(&copy, inputs[0]).text : inputs[reverse],
                relocated ? test_path(&copy, inputs[1]).text : inputs[!reverse], i ? target.text : nullptr, nullptr });
            if (!variant) continue;
            same_split_tree(&baseline, &dir);
            if (!i && variant == 1) {
                same_split_tree(&linked,&baseline);
                Blob intern = read_file(test_path(&dir, "intern_sc.c").text);
                REQUIRE(strstr(intern.data, "r.append = arena_append(") && !strstr(intern.data, "sc_arena_"));
                free(intern.data);
                split_matrix(s, &dir, true);
                storage_differential(s, &dir);
            }
            remove_test_dir(&dir);
        }
        remove_test_dir(&baseline);
        printf("PASS storage stage 0/1: six identical files, reversed and relocated (%s)\n",
               i ? SELFHOST_TRIPLES[i - 1] : "host");
    }
    for (size_t i = 0; i < 4; ++i) REQUIRE(!unlink(test_path(&copy, inputs[i]).text));
    REQUIRE(!rmdir(common.text) && !rmdir(src.text));
    remove_test_dir(&copy);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    const char *slash = strrchr(argv[1], '/');
    REQUIRE(slash != nullptr);
    char build[PATH_SIZE];
    int n = snprintf(build, sizeof build, "%.*s", (int)(slash - argv[1]), argv[1]);
    REQUIRE(n > 0 && (size_t)n < sizeof build);

    Setup s = { .compiler = argv[1] };
    path_in(s.stage0, build, "safec23-stage0");
    path_in(s.generated, build, "selfhost");
    path_in(s.work, build, "selfhost-wf.XXXXXX");
    REQUIRE(mkdtemp(s.work) != nullptr);
    test_bundle_emission(&s);
    test_library_options(&s);
    test_split_layouts(&s);
    test_split_fixed_point(&s);
    test_storage_bundle(&s);
    test_split_contracts(&s);
    test_split_incremental(&s);
    test_module_ids(&s);
    test_filtered_bundle(&s);
    test_export_contract(&s);
    test_bundle_rejections(&s);
    test_export_outlives(&s);
    test_intern_harness(&s);

    test_every_module();
    const size_t others = run_fixed_point_modules(&s);
    REQUIRE(others > 0); /* Otherwise the targets show nothing that the host does not. */
    for (size_t i = 0; i < MODULE_COUNT; ++i) MODULES[i].test(&s);
    test_library_link(&s);
    test_library_header(&s);
    test_shared_headers(&s);
    test_rejections(&s);
    test_byte_literals(&s);
    test_byte_literal_library(&s);
    REQUIRE(rmdir(s.work) == 0);
    /* verification/report.c looks for this line, so it does not name the modules. */
    puts("PASS [selfhost_wf_test] stage 0/1 byte fixed point, dual-backend parity of every Safe C23 module, emit-c --lib linking & safety gates");
    return 0;
}
