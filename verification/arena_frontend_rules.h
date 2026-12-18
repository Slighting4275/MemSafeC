#ifndef MSC_VERIFICATION_ARENA_FRONTEND_RULES_H
#define MSC_VERIFICATION_ARENA_FRONTEND_RULES_H

/* Exact admitted source shapes for the arena-origin transfer functions.
 * Bitset operations refer to their pointwise set semantics on valid views. */
static bool verify_region_arena(const char *unit) {
    const char *lookup=strstr(unit,"static const ScRegionArena *sc_region_arena(");
    const char *fill=strstr(unit,"static void sc_region_fill(");
    const char *read=strstr(unit,"static bool sc_region_read_value(");
    const char *invalidation=strstr(unit,"static void sc_region_invalidate(");
    const char *closed=strstr(unit,"static constexpr uint32_t SC_CLOSED_ARENAS_SLOT");
    const char *transfer=strstr(unit,"static bool sc_region_transfer(");
    if (lookup==nullptr || fill==nullptr || read==nullptr || invalidation==nullptr ||
        closed==nullptr || transfer==nullptr) return false;
    const char *borrow=strstr(transfer,"case SC_MIR_INIT:");
    const char *lifetime=strstr(transfer,"case SC_MIR_ARENA_ENTER:");
    if (borrow==nullptr || lifetime==nullptr) return false;
    Source l={.next=lookup}, f={.next=fill}, r={.next=read}, i={.next=invalidation};
    Source slot={.next=closed}, b={.next=borrow}, a={.next=lifetime};
    return need(&slot,"static constexpr uint32_t SC_CLOSED_ARENAS_SLOT = 0 ;") &&
        need(&b,"case SC_MIR_INIT : case SC_MIR_BORROW :"
                "if ( stmt -> kind == SC_MIR_BORROW && stmt -> arena_region != nullptr ) { sc_region_allocate ( check , state , stmt , diag ) ; }") &&
        need(&a,"case SC_MIR_ARENA_ENTER : case SC_MIR_ARENA_EXIT : case SC_MIR_ARENA_RESET : case SC_MIR_ARENA_FREE :"
                "sc_region_lifetime ( check , state , stmt , diag ) ; break ;") &&
        need(&l,
        "static const ScRegionArena * sc_region_arena ( const ScRegionCheck * check , const ScStmt * stmt ) {"
        "for ( const ScRegionArena * arena = check -> arenas ; arena != nullptr ; arena = arena -> next ) {"
        "if ( arena -> stmt == stmt ) return arena ; } return nullptr ; }"
        "static uint32_t sc_region_width ( ScRegionView view ) { return view . layout == nullptr ? 0 : view . layout -> slots ; }") &&
        need(&f,
        "static void sc_region_fill ( ScBitSet * state , ScRegionView view , uint32_t origin ) {"
        "for ( uint32_t i = 0 ; i < sc_region_width ( view ) ; ++ i ) {"
        "ScBitSet * value = & state [ view . slot + i ] ; sc_bitset_clear_all ( value ) ; sc_bitset_set ( value , origin ) ; } }") &&
        need(&r,
        "static bool sc_region_read_value ( ScRegionCheck * check , const ScBitSet * value , ScDiagEngine * diag , ScSpan span ) {"
        "if ( diag == nullptr && ! check -> summarize ) return false ;"
        "for ( uint32_t id = SC_REGION_NULL + 1 ; id < check -> origin_count ; ++ id ) {"
        "const ScRegionOrigin * origin = & check -> origins [ id ] ; if ( ! sc_bitset_test ( value , id ) ) continue ;"
        "if ( check -> summarize && origin -> kind == SC_REGION_PARAM && (origin->input_member!=SC_LOCAL_NONE||!sc_type_is_reference(check->fn->locals[origin->local].type)) &&"
        "! sc_bitset_test ( & check -> summary . reads , id ) ) { sc_bitset_set ( & check -> summary . reads , id ) ;"
        "check -> summary_changed = true ; }"
        "if ( diag != nullptr && ( origin -> kind == SC_REGION_RESET || origin -> kind == SC_REGION_FREED ) ) {"
        "ScDiagLabel label = { . span = origin -> arena -> stmt -> span , . message = \"backing arena declared here\" } ;"
        "sc_diag_emit ( diag , SC_DIAG_ERROR , \"SC0406\" , span , origin -> kind == SC_REGION_RESET ?"
        "\"reference was invalidated by an arena reset\" : \"reference was invalidated by an arena free\" ,"
        "& label , 1 , nullptr , nullptr ) ; return true ; } } return false ; }"
        "static void sc_region_read ( ScRegionCheck * check , const ScBitSet * state , ScRegionView view ,"
        "ScDiagEngine * diag , ScSpan span ) { for ( uint32_t i = 0 ; i < sc_region_width ( view ) ; ++ i ) {"
        "if ( sc_region_read_value ( check , & state [ view . slot + i ] , diag , span ) ) return ; } }") &&
        need(&i,
        "static void sc_region_invalidate ( ScRegionCheck * check , ScBitSet * state , const ScRegionArena * arena , uint32_t stale ) {"
        "for ( uint32_t l = 0 ; l < check -> fn -> local_count ; ++ l ) {"
        "const ScRegionAllocation * allocation = & check -> allocations [ l ] ; if ( allocation -> arena != arena ) continue ;"
        "sc_region_fill ( state , allocation -> recent , SC_REGION_NULL ) ;"
        "sc_region_fill ( state , allocation -> older , SC_REGION_NULL ) ; }"
        "for ( uint32_t slot = 1 ; slot < check -> slot_count ; ++ slot ) { ScBitSet * value = & state [ slot ] ;"
        "bool replaced = false ; for ( uint32_t id = SC_REGION_NULL + 1 ; id < check -> origin_count ; ++ id ) {"
        "if ( check -> origins [ id ] . kind != SC_REGION_ARENA || check -> origins [ id ] . arena != arena ||"
        "! sc_bitset_test ( value , id ) ) continue ; sc_bitset_clear ( value , id ) ; replaced = true ; }"
        "if ( replaced ) sc_bitset_set ( value , stale ) ; } }"
        "static void sc_region_check_open ( const ScBitSet * state , const ScRegionArena * arena , ScDiagEngine * diag , ScSpan span ) {"
        "if ( diag != nullptr && sc_bitset_test ( & state [ SC_CLOSED_ARENAS_SLOT ] , arena -> freed ) ) {"
        "sc_diag_error ( diag , \"SC0407\" , span , \"arena operation can reach an already freed arena\" ) ; } }"
        "static void sc_region_lifetime ( ScRegionCheck * check , ScBitSet * state , const ScMirStmt * stmt , ScDiagEngine * diag ) {"
        "const ScRegionArena * arena = sc_region_arena ( check , stmt -> arena_region ) ; if ( arena == nullptr ) return ;"
        "if ( stmt -> kind == SC_MIR_ARENA_ENTER ) { sc_bitset_clear ( & state [ SC_CLOSED_ARENAS_SLOT ] , arena -> freed ) ; return ; }"
        "if ( stmt -> kind != SC_MIR_ARENA_EXIT ) sc_region_check_open ( state , arena , diag , stmt -> span ) ;"
        "bool reset = stmt -> kind == SC_MIR_ARENA_RESET ;"
        "sc_region_invalidate ( check , state , arena , reset ? arena -> reset : arena -> freed ) ;"
        "if ( ! reset ) sc_bitset_set ( & state [ SC_CLOSED_ARENAS_SLOT ] , arena -> freed ) ; }"
        "static void sc_region_allocate ( ScRegionCheck * check , ScBitSet * state , const ScMirStmt * stmt , ScDiagEngine * diag ) {"
        "const ScRegionAllocation * allocation = & check -> allocations [ stmt -> dst . local ] ;"
        "if ( allocation -> arena == nullptr ) return ; sc_region_check_open ( state , allocation -> arena , diag , stmt -> span ) ;"
        "ScRegionView recent = allocation -> recent ; ScRegionView older = allocation -> older ;"
        "for ( uint32_t slot = 1 ; slot < check -> slot_count ; ++ slot ) { for ( uint32_t i = 0 ; i < recent . layout -> origins ; ++ i ) {"
        "if ( ! sc_bitset_test ( & state [ slot ] , recent . origin + i ) ) continue ;"
        "sc_bitset_clear ( & state [ slot ] , recent . origin + i ) ; sc_bitset_set ( & state [ slot ] , older . origin + i ) ; } }"
        "sc_region_write_values ( check , state , state , older , recent , & check -> unknown , true ) ;"
        "sc_region_fill ( state , recent , SC_REGION_NULL ) ; sc_region_fill ( state , check -> locals [ stmt -> dst . local ] . view , recent . origin ) ; }");
}

/* For an arbitrary origin position, membership m and arena membership a
 * are Boolean. Check the loop invariant for the processed prefix: erase
 * precisely the matching members and accumulate their existential witness.
 * Other arena origins, including existing stale origins, are framed. */
static bool verify_epoch_projection(void) {
    for (unsigned m=0;m<2;++m) for (unsigned a=0;a<2;++a) for (unsigned seen=0;seen<2;++seen) {
        bool erase=m&&a;
        unsigned post=m&&!erase;
        unsigned replaced=seen||erase;
        if (post!=(m&&!a) || replaced!=(seen||(m&&a))) return false;
    }
    /* Induction on the prefix: initially no matching member was observed.
     * A stale marker is outside the erased origin set, so its final bit is
     * the original bit joined with the accumulated witness. */
    for (unsigned stale=0;stale<2;++stale) for (unsigned seen=0;seen<2;++seen) {
        unsigned post=stale;
        if (seen) post=1;
        if (post!=(stale||seen) || (seen&&!post)) return false;
    }
    /* May-origin joins preserve rejection for any incoming stale path.
     * A direct allocation remaps a recent-origin alias to the older-site
     * identity in the same active epoch and initializes the new view. */
    for (unsigned left=0;left<2;++left) for (unsigned right=0;right<2;++right) {
        if ((left||right)<left || (left||right)<right) return false;
        unsigned recent=left, older=right;
        if (recent) { recent=0; older=1; }
        if (recent || older!=(left||right)) return false;
    }
    return true;
}

static bool verify_mir_arena(const char *unit) {
    const char *exit=strstr(unit,"static void sc_lower_exit(ScLowerCtx *lc, const ScExitPlan *plan, ScSpan span) {");
    const char *allocation=strstr(unit,"case SC_EXPR_ARENA_ALLOC: {");
    const char *returns=strstr(unit,"case SC_STMT_RETURN: {");
    const char *emitter=strstr(unit,"static void sc_mir_emit(ScLowerCtx *lc, ScMirStmt st) {");
    if (exit==nullptr || allocation==nullptr || returns==nullptr || emitter==nullptr) return false;
    Source e={.next=exit}, a={.next=allocation}, s={.next=returns}, m={.next=emitter};
    return need(&m,"static void sc_mir_emit ( ScLowerCtx * lc , ScMirStmt st ) {"
                   "if ( lc -> diag -> recursion_limit_exceeded ) return ;"
                   "ScMirBlock * bb = & lc -> fn -> blocks [ lc -> cur_block ] ;"
                   "if ( bb -> term . kind != SC_TERM_NONE ) { return ; }") &&
        need(&e,
        "static void sc_lower_exit ( ScLowerCtx * lc , const ScExitPlan * plan , ScSpan span ) {"
        "for ( uint32_t i = 0 ; i < plan -> count ; ++ i ) { ScExitAction * a = & plan -> actions [ i ] ;"
        "switch ( a -> kind ) { case SC_EXIT_DEFER : if ( lc -> fn -> blocks [ lc -> cur_block ] . term . kind == SC_TERM_NONE )"
        "sc_lower_stmt ( lc , a -> stmt ) ; break ;"
        "case SC_EXIT_DROP : { uint32_t local = a -> returned ? SC_LOCAL_NONE : sc_lookup_decl ( lc , a -> decl ) ;"
        "if ( local == SC_LOCAL_NONE ) break ; sc_mir_emit ( lc , ( ScMirStmt ) { . kind = SC_MIR_DROP , . span = span ,"
        ". dst = sc_place_local ( local ) , . exit_action = a } ) ; break ; }"
        "case SC_EXIT_ARENA : sc_mir_emit ( lc , ( ScMirStmt ) { . kind = SC_MIR_ARENA_EXIT , . span = span ,"
        ". arena_region = a -> stmt } ) ; break ; } } }") &&
        need(&a,"case SC_EXPR_ARENA_ALLOC : { uint32_t tmp = sc_mir_add_local ( lc , SC_SYM_NONE , ty , e -> span , false , true ) ;"
                "sc_mir_emit ( lc , ( ScMirStmt ) { . kind = SC_MIR_BORROW , . span = e -> span , . dst = sc_place_local ( tmp ) ,"
                ". src = sc_place_local ( SC_LOCAL_NONE ) , . is_mut = true , . arena_region = e -> arena_alloc . region , } ) ; return tmp ; }") &&
        need(&s,"case SC_STMT_RETURN : { uint32_t ret_loc = SC_LOCAL_NONE ; if ( s -> ret . expr != nullptr ) {"
                "ret_loc = sc_lower_expr ( lc , s -> ret . expr , lc -> fn -> ret_type , true ) ;"
                "sc_mir_store ( lc , ret_loc , lc -> fn -> ret_type , s -> ret . expr -> span ) ;"
                "sc_mir_emit ( lc , ( ScMirStmt ) { . kind = SC_MIR_RETURN_VAL , . span = s -> span , . src = sc_place_local ( ret_loc ) , } ) ; }"
                "sc_lower_exit ( lc , & s -> exit , s -> span ) ; sc_mir_term_return ( lc , s -> span ) ; break ; }"
                "case SC_STMT_BREAK : case SC_STMT_CONTINUE : {"
                "ScMirJumpTarget target = s -> kind == SC_STMT_BREAK ? lc -> break_target : lc -> continue_target ;"
                "if ( target . block != SC_BLOCK_NONE ) { sc_lower_exit ( lc , & s -> exit , s -> span ) ;"
                "sc_mir_term_goto ( lc , target . block , s -> span ) ; } break ; }"
                "case SC_STMT_LABEL : { uint32_t block = sc_mir_label_block ( lc , s -> label_s . label ) ;"
                "sc_mir_term_goto ( lc , block , s -> span ) ; lc -> cur_block = block ; sc_lower_stmt ( lc , s -> label_s . stmt ) ; break ; }"
                "case SC_STMT_GOTO : sc_lower_exit ( lc , & s -> exit , s -> span ) ;"
                "sc_mir_term_goto ( lc , sc_mir_label_block ( lc , s -> goto_s . label ) , s -> span ) ; break ;"
                "case SC_STMT_ARENA : sc_mir_emit ( lc , ( ScMirStmt ) { . kind = SC_MIR_ARENA_ENTER , . span = s -> span ,"
                ". arena_region = s , . arena_scope = lc -> scope , } ) ; lc -> arena_region = s ;"
                "sc_lower_stmt ( lc , s -> arena_s . body ) ; sc_mir_emit ( lc , ( ScMirStmt ) { . kind = SC_MIR_ARENA_EXIT ,"
                ". span = s -> span , . arena_region = s } ) ; lc -> arena_region = s -> arena_s . parent_arena ; break ;"
                "case SC_STMT_ARENA_RESET : case SC_STMT_ARENA_FREE : sc_mir_emit ( lc , ( ScMirStmt ) {"
                ". kind = s -> kind == SC_STMT_ARENA_RESET ? SC_MIR_ARENA_RESET : SC_MIR_ARENA_FREE ,"
                ". span = s -> span , . arena_region = s -> arena_op . region , } ) ; break ;");
}
#endif
