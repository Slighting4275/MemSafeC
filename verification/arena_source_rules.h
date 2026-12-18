#ifndef MSC_VERIFICATION_ARENA_SOURCE_RULES_H
#define MSC_VERIFICATION_ARENA_SOURCE_RULES_H

#include "arena_rules.h"
#include "arena_chain_rules.h"

static bool verify_c_arena(const char *unit) {
    const char *start = strstr(unit, "static inline size_t sc_os_page_size");
    if (start == nullptr) return false;
    Source s = { .next = start };
    uint64_t page, limit;
    if (!need(&s, "static inline size_t sc_os_page_size ( void ) { return") ||
        !word_literal(&s, &page) || (page != 4096 && page != 16384)) return false;
    if (!need(&s,
        "; } typedef struct ScRtArenaChunk { struct ScRtArenaChunk * next ; uint8_t * data ;"
        "size_t cap ; size_t used ; } ScRtArenaChunk ;"
        "typedef struct ScRtArena { ScRtArenaChunk * head ; size_t chunk_size ; } ScRtArena ;"
        "static inline ScRtArena sc_rt_arena_new ( size_t chunk_size ) { size_t ps = sc_os_page_size ( ) ;"
        "return ( ScRtArena ) { . head = nullptr , . chunk_size = chunk_size >= ps ? chunk_size : ps , } ; }"
        "static inline size_t sc_rt_arena_padding ( const uint8_t * base , size_t used , size_t align ) {"
        "return ( size_t ) ( 0 - ( ( uintptr_t ) base + used ) ) & ( align - 1 ) ; }"
        "static inline void * sc_rt_arena_alloc ( ScRtArena * a , size_t size , size_t align ) {"
        "if ( align == 0 ) align = alignof ( max_align_t ) ; if ( size == 0 ) size = 1 ;"
        "if ( ( align & ( align - 1 ) ) != 0 ) abort ( ) ;"
        "ScRtArenaChunk * head = a -> head ;"
        "if ( head != nullptr ) { size_t pad = sc_rt_arena_padding ( head -> data , head -> used , align ) ;"
        "size_t remaining = head -> cap - head -> used ;"
        "if ( pad <= remaining && size <= remaining - pad ) { size_t off = head -> used + pad ;"
        "void * p = head -> data + off ; memset ( p , 0 , size ) ; head -> used = off + size ; return p ; } }"
        "size_t cap = a -> chunk_size >= size ? a -> chunk_size : size ;"
        "const size_t slack = align > alignof ( max_align_t ) ? align - 1 : 0 ; if ( slack >") ||
        !word_literal(&s, &limit) || limit != UINT64_MAX) return false;
    return need(&s,
        "- cap ) abort ( ) ; cap + = slack ;"
        "ScRtArenaChunk * c = malloc ( sizeof ( ScRtArenaChunk ) ) ; if ( c == nullptr ) abort ( ) ;"
        "c -> data = malloc ( cap ) ; if ( c -> data == nullptr ) { free ( c ) ; abort ( ) ; }"
        "const size_t off = sc_rt_arena_padding ( c -> data , 0 , align ) ;"
        "c -> next = a -> head ; c -> cap = cap ; c -> used = off + size ;"
        "void * p = c -> data + off ; memset ( p , 0 , size ) ; a -> head = c ; return p ; }"
        "static inline void sc_rt_arena_free ( ScRtArena * a ) { while ( a -> head != nullptr ) {"
        "ScRtArenaChunk * cur = a -> head ; ScRtArenaChunk * next = cur -> next ;"
        "free ( cur -> data ) ; free ( cur ) ; a -> head = next ; } }");
}

static bool verify_native_entry(const char *unit) {
    const char *start = strstr(unit, "void lir_trap_unless(ScLirLower *lc, uint32_t ok) {");
    const char *constants = strstr(unit, "enum ScNativeStorage");
    const char *region = strstr(unit, "typedef struct ScLirArenaRegion");
    if (start == nullptr || constants == nullptr || region == nullptr) return false;
    Source s = { .next = start }, layout = { .next = constants }, binding = { .next = region };
    if (!need(&layout, "enum ScNativeStorage { SC_NATIVE_ARENA_HEADER = 16 , SC_NATIVE_ARENA_MIN = 65536 } ;") ||
        !need(&binding, "typedef struct ScLirArenaRegion { const ScStmt * stmt ; const struct ScLirArenaRegion * prev ;"
                        "uint32_t base_slot ; uint32_t off_slot ; uint32_t cap_slot ; } ScLirArenaRegion ;")) return false;
    return need(&s,
        "void lir_trap_unless ( ScLirLower * lc , uint32_t ok ) {"
        "uint32_t ok_bb = lir_add_bb ( lc -> fn ) ; uint32_t trap_bb = lir_add_bb ( lc -> fn ) ;"
        "lir_jnz ( lc , ok , ok_bb , trap_bb ) ; lc -> cur_bb = trap_bb ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_TRAP } ) ;"
        "lir_jmp ( lc , ok_bb ) ; lc -> cur_bb = ok_bb ; }"
        "static uint32_t lir_arena_map ( ScLirLower * lc , uint32_t len ) {"
        "uint32_t base = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_SYSCALL_MMAP , . dst = base , . a = len } ) ;"
        "uint32_t page_mask = lir_k ( lc , ( int64_t ) lc -> target -> page_size - 1 ) ;"
        "uint32_t residue = lir_op2 ( lc , LIR_AND , base , page_mask ) ;"
        "uint32_t aligned = lir_op2 ( lc , LIR_CMP_EQ , residue , lir_k ( lc , 0 ) ) ;"
        "uint32_t nonzero = lir_op2 ( lc , LIR_CMP_NE , base , lir_k ( lc , 0 ) ) ;"
        "uint32_t last_base = lir_op2 ( lc , LIR_SUB , lir_k ( lc , - 1 ) , len ) ;"
        "uint32_t fits = lir_op2 ( lc , LIR_UCMP_LE , base , last_base ) ;"
        "lir_trap_unless ( lc , lir_op2 ( lc , LIR_AND , aligned , lir_op2 ( lc , LIR_AND , nonzero , fits ) ) ) ;"
        "return base ; }");
}

static bool verify_native_pop(const char *unit) {
    const char *start = strstr(unit, "static void lir_free_arena_chain(ScLirLower *lc, const ScLirArenaRegion *region) {");
    if (start == nullptr) return false;
    Source s = { .next = start };
    return need(&s,
        "static void lir_free_arena_chain ( ScLirLower * lc , const ScLirArenaRegion * region ) {"
        "if ( lc -> fn -> blocks [ lc -> cur_bb ] . term . kind != LIR_TERM_NONE ) return ;"
        "uint32_t head_bb = lir_add_bb ( lc -> fn ) ; uint32_t body_bb = lir_add_bb ( lc -> fn ) ;"
        "uint32_t done_bb = lir_add_bb ( lc -> fn ) ; lir_jmp ( lc , head_bb ) ; lc -> cur_bb = head_bb ;"
        "uint32_t c = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = c , . a = region -> base_slot , . size_bytes = 8 } ) ;"
        "lir_jnz ( lc , lir_op2 ( lc , LIR_CMP_NE , c , lir_k ( lc , 0 ) ) , body_bb , done_bb ) ;"
        "lc -> cur_bb = body_bb ; uint32_t c2 = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = c2 , . a = region -> base_slot , . size_bytes = 8 } ) ;"
        "uint32_t next = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = next , . a = c2 , . size_bytes = 8 } ) ;"
        "uint32_t csz = lir_new_vreg ( lc -> fn ) ; lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = csz ,"
        ". a = lir_op2 ( lc , LIR_ADD , c2 , lir_k ( lc , 8 ) ) , . size_bytes = 8 } ) ;"
        "uint32_t rc = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_SYSCALL_MUNMAP , . dst = rc , . a = c2 , . b = csz } ) ;"
        "lir_trap_unless ( lc , lir_op2 ( lc , LIR_CMP_EQ , rc , lir_k ( lc , 0 ) ) ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = region -> base_slot , . b = next , . size_bytes = 8 } ) ;"
        "lir_jmp ( lc , head_bb ) ; lc -> cur_bb = done_bb ; }"
        "static void lir_reset_arena ( ScLirLower * lc , const ScLirArenaRegion * region ) {"
        "lir_free_arena_chain ( lc , region ) ; uint32_t zero = lir_k ( lc , 0 ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = region -> off_slot , . b = zero , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = region -> cap_slot , . b = zero , . size_bytes = 8 } ) ; }");
}

static bool verify_native_commit(const char *unit) {
    const char *start = strstr(unit, "static uint32_t lir_lower_arena_alloc(ScLirLower *lc, const ScExpr *e) {");
    const char *dispatch = strstr(unit, "case SC_EXPR_ARENA_ALLOC:");
    if (start == nullptr || dispatch == nullptr) return false;
    Source s = { .next = start }, adapter = { .next = dispatch };
    if (!need(&adapter, "case SC_EXPR_ARENA_ALLOC : return lir_lower_arena_alloc ( lc , e ) ;")) return false;
    return need(&s,
        "static uint32_t lir_lower_arena_alloc ( ScLirLower * lc , const ScExpr * e ) {"
        "const ScLirArenaRegion * reg = lc -> arena_region ;"
        "while ( reg != nullptr && reg -> stmt != e -> arena_alloc . region ) { reg = reg -> prev ; }"
        "if ( reg == nullptr ) { sc_diag_error ( lc -> diag , \"SC0807\" , e -> span ,"
        "\"native arena allocation has no active region\" ) ; lc -> unsupported = true ; return lir_k ( lc , 0 ) ; }"
        "ScLayout layout = sc_layout_of ( lc -> target , e -> ty -> ptr . inner ) ; ScNativeArenaPlan plan ;"
        "if ( ! sc_native_plan_arena ( layout . size , layout . align , lc -> target -> page_size , & plan ) ) {"
        "sc_diag_error ( lc -> diag , \"SC0807\" , e -> span , \"unsupported native arena size or alignment\" ) ;"
        "lc -> unsupported = true ; return lir_k ( lc , 0 ) ; }"
        "uint32_t off0 = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = off0 , . a = reg -> off_slot , . size_bytes = 8 } ) ;"
        "uint32_t cap0 = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = cap0 , . a = reg -> cap_slot , . size_bytes = 8 } ) ;"
        "uint32_t sz_v = lir_k ( lc , ( int64_t ) plan . object_bytes ) ;"
        "uint32_t past_end = lir_op2 ( lc , LIR_UCMP_GT , off0 , cap0 ) ;"
        "uint32_t remaining = lir_op2 ( lc , LIR_SUB , cap0 , off0 ) ;"
        "uint32_t too_small = lir_op2 ( lc , LIR_UCMP_GT , sz_v , remaining ) ;"
        "uint32_t full = lir_op2 ( lc , LIR_OR , past_end , too_small ) ;"
        "uint32_t grow_bb = lir_add_bb ( lc -> fn ) ; uint32_t ok_bb = lir_add_bb ( lc -> fn ) ;"
        "lir_jnz ( lc , full , grow_bb , ok_bb ) ; lc -> cur_bb = grow_bb ;"
        "uint32_t ncap_v = lir_k ( lc , ( int64_t ) plan . mapping_bytes ) ; uint32_t nbase = lir_arena_map ( lc , ncap_v ) ;"
        "uint32_t old_base = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = old_base , . a = reg -> base_slot , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = nbase , . b = old_base , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = lir_op2 ( lc , LIR_ADD , nbase , lir_k ( lc , 8 ) ) ,"
        ". b = ncap_v , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = reg -> base_slot , . b = nbase , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = reg -> cap_slot , . b = ncap_v , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = reg -> off_slot ,"
        ". b = lir_k ( lc , SC_NATIVE_ARENA_HEADER ) , . size_bytes = 8 } ) ;"
        "lir_jmp ( lc , ok_bb ) ; lc -> cur_bb = ok_bb ; uint32_t cur_off = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = cur_off , . a = reg -> off_slot , . size_bytes = 8 } ) ;"
        "uint32_t base = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_LOAD , . dst = base , . a = reg -> base_slot , . size_bytes = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = reg -> off_slot ,"
        ". b = lir_op2 ( lc , LIR_ADD , cur_off , sz_v ) , . size_bytes = 8 } ) ;"
        "return lir_op2 ( lc , LIR_ADD , base , cur_off ) ; }");
}

static bool verify_native_scope(const char *unit) {
    const char *start = strstr(unit, "static void lir_lower_arena_stmt(ScLirLower *lc, const ScStmt *s) {");
    const char *exit = strstr(unit, "static void lir_lower_arena_exit(ScLirLower *lc, const ScExitAction *a) {");
    const char *dispatch = strstr(unit, "void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s) {");
    const char *cleanup_dispatch = strstr(unit, "case SC_EXIT_ARENA:");
    const char *exit_plan = strstr(unit, "static void lir_lower_exit(ScLirLower *lc, const ScExitPlan *plan) {");
    if (start == nullptr || exit == nullptr || dispatch == nullptr ||
        cleanup_dispatch == nullptr || exit_plan == nullptr) return false;
    dispatch = strstr(dispatch, "case SC_STMT_ARENA:");
    if (dispatch == nullptr) return false;
    Source s = { .next = start }, cleanup = { .next = exit }, adapter = { .next = dispatch };
    Source cleanup_adapter = { .next = cleanup_dispatch }, plan = { .next = exit_plan };
    if (!need(&adapter, "case SC_STMT_ARENA : case SC_STMT_ARENA_RESET : case SC_STMT_ARENA_FREE : lir_lower_arena_stmt ( lc , s ) ; break ;") ||
        !need(&cleanup_adapter, "case SC_EXIT_ARENA : lir_lower_arena_exit ( lc , a ) ; break ; } } lc -> arena_region = saved_region ; }") ||
        !need(&plan, "static void lir_lower_exit ( ScLirLower * lc , const ScExitPlan * plan ) {"
                     "const ScLirArenaRegion * saved_region = lc -> arena_region ;"
                     "for ( uint32_t i = 0 ; i < plan -> count ; ++ i ) {"
                     "const ScExitAction * a = & plan -> actions [ i ] ; switch ( a -> kind ) {")) return false;
    return need(&s,
        "static void lir_lower_arena_stmt ( ScLirLower * lc , const ScStmt * s ) { switch ( s -> kind ) {"
        "case SC_STMT_ARENA : { uint32_t cap_v = lir_k ( lc , SC_NATIVE_ARENA_MIN ) ;"
        "uint32_t base = lir_arena_map ( lc , cap_v ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = lir_op2 ( lc , LIR_ADD , base , lir_k ( lc , 8 ) ) ,"
        ". b = cap_v , . size_bytes = 8 } ) ;"
        "uint32_t base_slot = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_ALLOCA , . dst = base_slot , . imm = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = base_slot , . b = base , . size_bytes = 8 } ) ;"
        "uint32_t off_slot = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_ALLOCA , . dst = off_slot , . imm = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = off_slot ,"
        ". b = lir_k ( lc , SC_NATIVE_ARENA_HEADER ) , . size_bytes = 8 } ) ;"
        "uint32_t cap_slot = lir_new_vreg ( lc -> fn ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_ALLOCA , . dst = cap_slot , . imm = 8 } ) ;"
        "lir_emit ( lc , ( ScLirInst ) { . op = LIR_STORE , . a = cap_slot , . b = cap_v , . size_bytes = 8 } ) ;"
        "ScLirArenaRegion region = { . stmt = s , . prev = lc -> arena_region , . base_slot = base_slot ,"
        ". off_slot = off_slot , . cap_slot = cap_slot , } ; lc -> arena_region = & region ;"
        "lir_lower_stmt ( lc , s -> arena_s . body ) ; lir_free_arena_chain ( lc , & region ) ;"
        "lc -> arena_region = region . prev ; break ; }"
        "case SC_STMT_ARENA_RESET : case SC_STMT_ARENA_FREE : {"
        "const ScLirArenaRegion * region = lc -> arena_region ;"
        "while ( region != nullptr && region -> stmt != s -> arena_op . region ) region = region -> prev ;"
        "if ( region == nullptr ) { sc_diag_error ( lc -> diag , \"SC0807\" , s -> span ,"
        "\"native arena operation has no active region\" ) ; lc -> unsupported = true ; break ; }"
        "if ( s -> kind == SC_STMT_ARENA_RESET ) { lir_reset_arena ( lc , region ) ; }"
        "else { lir_free_arena_chain ( lc , region ) ; } break ; } default : abort ( ) ; } }") &&
        need(&cleanup,
        "static void lir_lower_arena_exit ( ScLirLower * lc , const ScExitAction * a ) {"
        "const ScLirArenaRegion * region = lc -> arena_region ;"
        "while ( region != nullptr && region -> stmt != a -> stmt ) region = region -> prev ;"
        "if ( region == nullptr ) return ; lir_free_arena_chain ( lc , region ) ;"
        "lc -> arena_region = region -> prev ; }");
}

static bool verify_arena_invariants(void) {
    /* constant, old cursor, padding, request, capacity, old object end */
    const Form premise[] = {
        {{ 0, 1, 0, 0, 0,-1 }}, /* every old object ends at or before the cursor */
        {{ 0, 0, 1, 0, 0, 0 }}, /* padding >= 0 */
        {{-1, 0, 0, 1, 0, 0 }}, /* request >= 1 */
        {{ 0,-1,-1,-1, 1, 0 }}, /* successful fit, including padding */
        {{ 0, 1, 0, 0, 0, 0 }}, /* cursor >= 0 */
    };
    const bool arithmetic = consequence((Form){{ 0, 1, 1, 0, 0,-1 }}, premise, (unsigned[]){1,1,0,0,0}, 5) &&
           consequence((Form){{-1, 0, 1, 1, 0, 0 }}, premise, (unsigned[]){0,1,1,0,0}, 5) &&
           consequence((Form){{-1, 0, 0, 0, 1,-1 }}, premise, (unsigned[]){1,1,1,1,0}, 5) &&
           consequence((Form){{ 0, 0, 0,-1, 1, 0 }}, premise, (unsigned[]){0,1,0,1,1}, 5) &&
           check_padding_induction();
    return arithmetic && arena_chain_theorem(arithmetic);
}

/* Linux maps encode -errno as 2^64-e, for 1 <= e <= 4095.
 * The guard's fit predicate implies e >= length+1 on that domain.
 * These three integer inequalities derive the contradiction -61442 >= 0. */
static bool verify_linux_mapping_guard(void) {
    const Form premises[] = {
        {{-65536,1,0,0,0,0}},     /* length >= 65536 */
        {{4095,0,-1,0,0,0}},      /* e <= 4095 */
        {{-1,-1,1,0,0,0}}       /* hypothetical accepted end */
    };
    return consequence((Form){{-61442,0,0,0,0,0}}, premises, (unsigned[]){1,1,1}, 3);
}

static bool verify_native_address_extent(void) {
    /* Coordinates: constant, maximum address, base, map length, cursor,
     * padded allocation size. Combine the mapping guard and successful fit
     * to bound the actual end address, without evaluating a wrapping sum. */
    const Form premises[] = {
        {{0,1,-1,-1,0,0}},
        {{0,0,0,1,-1,-1}}
    };
    return consequence((Form){{0,1,-1,0,-1,-1}}, premises, (unsigned[]){1,1}, 2);
}

#endif
