#ifndef MSC_OWNERSHIP_RULES_H
#define MSC_OWNERSHIP_RULES_H

#include "ownership_source_rules.h"

/* A queried declaration is either absent, visible or hidden. Appending a
 * binding changes only the last matching suffix. The interner and prefix
 * separation rules make matching a flag equivalent to matching its owner.
 * Pop restores the saved prefix, including any shadowed flag's value. */
static bool binding_induction(void) {
    for (unsigned bits = 0; bits < 64; ++bits) {
        bool outer = bits & 1, same_name = bits & 2, inner = bits & 4;
        bool old = bits & 8, initial = bits & 16, write = bits & 32;
        enum { ABSENT, OUTER, INNER };
        unsigned flags[2] = {outer ? OUTER : ABSENT, inner && same_name ? INNER : ABSENT};
        bool cells[3] = {false, old, initial};
        unsigned selected = ABSENT;
        for (unsigned i = 2; i > 0; --i)
            if (flags[i-1]) { selected = flags[i-1]; break; }
        /* A visible declaration lacking a flag authorizes no flag access.
         * A hidden exit is rejected even when its flag is still visible. */
        if (same_name ? inner : outer) {
            if (selected != (same_name ? INNER : OUTER)) return false;
            cells[selected] = write;
        }
        if (cells[OUTER] != (same_name || !outer ? old : write)) return false;
        if (cells[INNER] != (same_name && inner ? write : initial)) return false;
    }
    return true;
}

/* Relate the two abstract states, the accumulated annotation and the
 * actual cell in a single step. The choice to materialize is existential
 * over all actions, not just the current action. */
static bool binding_selection(void) {
    for (enum CleanupMove m = CM_BOTTOM; m < CM_COUNT; ++m)
    for (enum CleanupMove n = CM_BOTTOM; n < CM_COUNT; ++n)
    for (enum CleanupOwnership prior = CLEAN_UNKNOWN; prior <= CLEAN_MAYBE; ++prior)
    for (enum FlagValueState v = FV_UNINIT; v < FV_RETIRED; ++v) {
        if (!(flag_concrete_set(m,false) & flag_concrete_set(n,true) & (1u << v))) continue;
        enum CleanupOwnership now = m == CM_INIT ? CLEAN_YES : n == CM_INIT ? CLEAN_MAYBE : CLEAN_NO;
        enum CleanupOwnership action = cleanup_record(prior, now);
        for (unsigned bits = 0; bits < 8; ++bits) {
            bool overwrite = bits & 1, other_maybe = bits & 2, returned = bits & 4;
            bool marked = other_maybe || action == CLEAN_MAYBE;
            RuntimeFlag cell = {marked, marked && v == FV_INIT};
            bool saved = cell.live;
            if (overwrite && marked) cell = flag_emission_step(cell,FLAG_ASSIGN);
            enum CleanupGuard g = cleanup_guard(action,returned,overwrite);
            if ((g == CLEAN_SCOPE_FLAG || g == CLEAN_SAVED_FLAG) && !cell.present) return false;
            bool drop = g == CLEAN_ALWAYS || (g == CLEAN_SCOPE_FLAG && cell.live) ||
                        (g == CLEAN_SAVED_FLAG && saved);
            if (drop != (v == FV_INIT && !returned)) return false;
            if (overwrite && marked && !flag_related(FV_INIT,cell)) return false;
        }
    }
    return binding_induction() && flag_projection_induction() && flag_path_induction();
}

/* One arbitrary loan bit and invalidity bit per queried holder. CALL is
 * reduced by existential accumulation over the reserved loans of the
 * current argument. At activation dst denotes the argument itself. */
enum LoanOp { ISSUE, ISSUE_MUT, RESERVE, LOAN_COPY, READ_ACCESS, WRITE_ACCESS, ACTIVATE, EXIT_REGION, LOAN_USE };
enum { MEMBER = 1, INVALID = 2 };
static unsigned loan_transfer(enum LoanOp op, unsigned old, unsigned source, bool dst,
                              bool new_id, bool overlaps, bool exclusive, bool reserved) {
    if (op == LOAN_COPY) return dst ? source : old;
    if ((op == ISSUE || op == ISSUE_MUT || op == RESERVE) && dst) return new_id ? MEMBER : 0;
    if (!(old & MEMBER) || !overlaps) return old;
    switch (op) {
        case ISSUE: case READ_ACCESS: if (!exclusive || reserved) return old; break;
        case ACTIVATE: if (dst || !(source & MEMBER)) return old; break;
        case RESERVE: case LOAN_COPY: case LOAN_USE: return old;
        case ISSUE_MUT: case WRITE_ACCESS: case EXIT_REGION: break;
    }
    return old | INVALID;
}

static bool loan_induction(void) {
    for (enum LoanOp op = ISSUE; op <= LOAN_USE; ++op)
    for (unsigned bits = 0; bits < 32; ++bits)
    for (unsigned a = 0; a < 4; ++a)
    for (unsigned b = 0; b < 4; ++b) {
        bool dst = bits & 1, id = bits & 2, same = bits & 4;
        bool mut = bits & 8, phase = bits & 16;
        unsigned post = loan_transfer(op,a,b,dst,id,same,mut,phase);
        /* Independently specify the surviving membership and the conflict
         * witness on a path. A mutable issue uses WRITE_ACCESS for other
         * holders and the singleton rule for its destination. */
        bool bind = dst && (op == ISSUE || op == ISSUE_MUT || op == RESERVE);
        bool copy = dst && op == LOAN_COPY;
        bool access = op == WRITE_ACCESS || op == ISSUE_MUT || op == EXIT_REGION ||
                      ((op == ISSUE || op == READ_ACCESS) && mut && !phase) ||
                      (op == ACTIVATE && !dst && (b & MEMBER));
        unsigned want = bind ? (id ? MEMBER : 0) : copy ? b :
                        a | ((a & MEMBER) && same && access ? INVALID : 0);
        if (post != want) return false;
        for (unsigned more = 0; more < 16; ++more) {
            unsigned larger = loan_transfer(op,a | (more & 3),b | (more >> 2),dst,id,same,mut,phase);
            if (post & ~larger) return false;
        }
    }
    return borrow_projection_induction() && borrow_conflict_induction();
}

/* Abstract may-target update. Quantify over one concrete target, one
 * observed backing leaf and one arbitrary origin. Other targets force a
 * weak update, as do summary storage and overlapping call outputs. */
static bool alias_induction(void) {
    for (unsigned bits = 0; bits < 1024; ++bits) {
        bool selected = bits & 1, possible = bits & 2, other = bits & 4;
        bool weak = bits & 8, written = bits & 16, old = bits & 32, value = bits & 64;
        bool old_may = bits & 128, value_may = bits & 256, sibling = bits & 512;
        if ((selected && !possible) || (!selected && !other && !weak && !written) ||
            (old && !old_may) || (value && !value_may)) continue;
        bool output = old_may;
        if (possible) {
            if (!other && !weak && !written) output = false;
            output |= value_may;
        }
        if ((selected ? value : old) && !output) return false;
        /* Address/load and substitution accumulate mapped origins by
         * union, including contributions from other input leaves. */
        bool read = sibling;
        if (possible) read |= old_may;
        if ((selected && old && !read) || (sibling && !read)) return false;
    }
    return verify_epoch_projection();
}

/* The parent is suspended for the lifetime of a reborrow. A reservation
 * instead allows reads before activation. Expiring a child removes its
 * contribution only, never an invalidation of the parent. */
static bool authority_induction(void) {
    enum { READ_RIGHT=1, WRITE_RIGHT=2 };
    for (unsigned bits = 0; bits < 128; ++bits) {
        bool parent_mut = bits & 1, child_mut = bits & 2, same = bits & 4;
        bool invalid = bits & 8, stale = bits & 16;
        unsigned other_blocks = bits >> 5;
        if (child_mut && !parent_mut) continue;
        unsigned rights = READ_RIGHT | (parent_mut ? WRITE_RIGHT : 0);
        unsigned available = rights & ~other_blocks;
        unsigned requested = READ_RIGHT | (child_mut ? WRITE_RIGHT : 0);
        if ((available & requested) != requested) continue;
        unsigned reserved = same ? available & ~WRITE_RIGHT : available;
        unsigned suspended = same ? 0 : reserved;
        unsigned child = requested;
        if ((child & ~rights) || (same && (suspended || (reserved & WRITE_RIGHT))) ||
            !(reserved & READ_RIGHT)) return false;
        if (invalid || stale) child = 0;
        if ((invalid || stale) && child) return false;
        unsigned restored = (invalid || stale ? 0 : rights) & ~other_blocks;
        if (restored != (invalid || stale ? 0 : available)) return false;
    }
    return true;
}

/* For a chosen leaf compare its linear obligation with the trace produced
 * by capture, active-tag guard, destructor and optional release. A handle
 * consumes its storage in the call. An ordinary native destructor leaves
 * storage to the enclosing allocator. A trap ends the trace at the call. */
enum EffectKind { PLAIN, VALUE_DTOR, HANDLE_DTOR };
static bool effect_induction(void) {
    for (enum EffectKind kind = PLAIN; kind <= HANDLE_DTOR; ++kind)
    for (unsigned bits = 0; bits < 128; ++bits) {
        bool selected = bits & 1, moved = bits & 2, active = bits & 4;
        bool nonnull = bits & 8, frees = bits & 16, trap = bits & 32, heap = bits & 64;
        if (kind == HANDLE_DTOR && !heap) continue;
        bool obligation = active && (!heap || nonnull);
        bool call = false, release = false, terminal = false;
        if (selected && !moved && obligation) {
            if (kind != PLAIN) { call = true; terminal = trap; }
            if (!terminal && heap && frees && kind != HANDLE_DTOR) release = true;
        }
        unsigned transfers = selected && obligation && moved;
        unsigned drops = selected && obligation && !moved;
        if (transfers + drops != (unsigned)(selected && obligation) ||
            call != (drops && kind != PLAIN) || terminal != (call && trap)) return false;
        if (terminal) { if (release) return false; continue; }
        unsigned consumed = release + (call && kind == HANDLE_DTOR);
        unsigned retained = drops && heap && !frees && kind != HANDLE_DTOR;
        if (consumed + retained != (unsigned)(heap && drops)) return false;
    }
    /* For counter c > 0, the next index c-1 is in [0,n) and strictly
     * below every index j of the visited suffix [c,n). Variables c,n,j,i.
     * Last two rows express the decrement i=c-1 in both directions. */
    const Form p[] = {{{-1,1,0,0,0}}, {{0,-1,1,0,0}}, {{0,-1,0,1,0}},
                      {{1,-1,0,0,1}}, {{-1,1,0,0,-1}}};
    return consequence((Form){{0,0,0,0,1}},p,(unsigned[]){1,0,0,1,0},5) &&
           consequence((Form){{-1,0,1,0,-1}},p,(unsigned[]){0,1,0,0,1},5) &&
           consequence((Form){{-1,0,0,1,-1}},p,(unsigned[]){0,0,1,0,1},5) &&
           flag_temporary_induction() && cleanup_replacement_induction();
}

/* Product step at the boundary of a client and the region it uses. A
 * member denotes the loan of that client storage. A stale use would
 * invalidate the derivation before any destructor could run. */
static bool client_completion(void) {
    for (enum CleanupOwnership owns = CLEAN_YES; owns <= CLEAN_MAYBE; ++owns)
    for (unsigned bits = 0; bits < 64; ++bits) {
        bool live = bits & 1, returned = bits & 2, alias = bits & 4;
        bool member = bits & 8, invalid = bits & 16, trap = bits & 32;
        if (!(cleanup_ownership_set(owns) & (live ? CLEAN_LIVE : CLEAN_DEAD))) continue;
        if (returned && (!live || alias)) continue; /* no escape to a surviving owner */
        enum CleanupGuard guard = cleanup_guard(owns,returned,false);
        bool selected = guard == CLEAN_ALWAYS || (guard == CLEAN_SCOPE_FLAG && live);
        if (selected && alias && invalid) continue; /* requires a valid client */
        unsigned obligation = live;
        if (returned) --obligation;
        if (selected) {
            if (!obligation) return false;
            if (trap) continue; /* terminal prefix */
            --obligation;
        }
        if (obligation) return false;
        unsigned loan = (member ? MEMBER : 0) | (invalid ? INVALID : 0);
        unsigned retired = loan_transfer(EXIT_REGION,loan,0,false,false,alias,false,false);
        if ((retired & MEMBER) != (loan & MEMBER) ||
            !!(retired & INVALID) != (invalid || (alias && member))) return false;
    }
    return true;
}

/* Carry the dependent obligation through the actual OPEN -> drain
 * transition. A terminal client yields no arena step. The empty case
 * closes or reopens, the cons case uses the old tail induction. */
static bool ownership_drain(void) {
    const ArenaFacts entry = CL(CHAIN)|CL(LEDGER)|CL(EPOCH)|CL(ACTIVE_EPOCH)|CL(NONE_STAGED);
    for (unsigned reset = 0; reset < 2; ++reset) {
        ArenaPhase draining = reset ? RESETTING : CLOSING;
        ArenaPhase done = reset ? OPEN : CLOSED;
        ArenaEvent event = reset ? RESET : DESTROY;
        ArenaComposition post = {OPEN,entry};
        if (!composition_move(&post,event,draining) || !compose_drain(draining,event,done)) return false;
        ArenaComposition failed = post;
        if (!composition_branch(&failed,true) || !composition_move(&failed,STOP,ARENA_TERMINAL) ||
            composition_move(&failed,FINISH,done)) return false;
        if (!composition_branch(&post,false) || !composition_move(&post,FINISH,done) ||
            !(post.facts & CL(EMPTY)) || !(post.facts & CL(reset ? ACTIVE_EPOCH : RETIRED_EPOCH))) return false;
    }
    return client_completion() && cleanup_region_order() && cleanup_arena_bridge() && compose_arena_translation();
}

enum OwnershipPremise {
    SYMBOLS, NAMESPACE, PLACES, SLOTS, EFFECTS, SOLVER, ALIASES,
    BINDING, LOANS, TARGETS, AUTHORITY, DESTRUCTION, PLAN, FLAGS, REGION, DRAIN,
    BOUND, VALID_ACCESS, QUIESCENT, RETIRED
};
static bool ownership_derive(ArenaFacts facts) {
    const ArenaInference rules[] = {
        {CL(SYMBOLS)|CL(NAMESPACE)|CL(PLACES)|CL(SLOTS)|CL(BINDING)|CL(FLAGS),CL(BOUND)},
        {CL(PLACES)|CL(SOLVER)|CL(ALIASES)|CL(LOANS)|CL(TARGETS)|CL(AUTHORITY)|CL(REGION),CL(VALID_ACCESS)},
        {CL(BOUND)|CL(VALID_ACCESS)|CL(EFFECTS)|CL(DESTRUCTION)|CL(PLAN),CL(QUIESCENT)},
        {CL(QUIESCENT)|CL(DRAIN),CL(RETIRED)}
    };
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i)
        if (!arena_infer(&facts,rules[i])) return false;
    return (facts & CL(RETIRED)) != 0;
}

static bool ownership_routing(const char *mir) {
    return cleanup_body(mir,"case SC_STMT_VAR: {",
        "ScType *ty = s->var.resolved_type != nullptr ? s->var.resolved_type : lc->sema->ty_i32;"
        "uint32_t id = sc_mir_add_local(lc, s->var.name, ty, s->span, false, false);"
        "lc->fn->locals[id].is_static = s->var.is_static;"
        "if (s->var.init != nullptr) { uint32_t rhs = sc_lower_expr(lc, s->var.init, ty, true);"
        "sc_mir_store(lc, rhs, ty, s->var.init->span);"
        "if (rhs != SC_LOCAL_NONE && sc_type_is_owned(ty)) {"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_MOVE,.span=s->span,.dst=sc_place_local(id),.src=sc_place_local(rhs),});"
        "} else { sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_INIT,.span=s->span,.dst=sc_place_local(id),.src=sc_place_local(rhs),});"
        "if (rhs != SC_LOCAL_NONE && (sc_type_is_mut_borrow(ty) || sc_type_is_shared_borrow(ty))) {"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_COPY_BORROW,.span=s->span,.dst=sc_place_local(id),.src=sc_place_local(rhs),}); } }"
        "if (sc_type_contains_reference(ty)) { sc_mir_ref(lc,SC_REF_STORE,s->span,sc_place_local(id),sc_place_local(rhs)); } }"
        "sc_push_var(lc,s->var.name,id,s); break; }") &&
        cleanup_body(mir,"uint32_t pid = sc_mir_add_local(&lc, d->func.params[p].name,",
        "d->func.params[p].resolved_type,d->func.params[p].span,true,false);"
        "sc_mir_emit(&lc,(ScMirStmt){.kind=SC_MIR_INIT,.span=d->func.params[p].span,"
        ".dst=sc_place_local(pid),.src=sc_place_local(SC_LOCAL_NONE),});"
        "if(d->func.params[p].name!=SC_SYM_NONE){sc_push_var(&lc,d->func.params[p].name,pid,&d->func.params[p]);}") &&
        cleanup_body(mir,"if (i == 0 && e->call.arg_count > 1 &&",
        "e->call.args[i]->kind==SC_EXPR_UNARY && e->call.args[i]->unary.op==SC_TOK_AMP &&"
        "param_ty!=nullptr && sc_type_is_mut_borrow(param_ty)) { ScMirPlace pl={};"
        "uint32_t tmp=sc_mir_add_local(lc,SC_SYM_NONE,param_ty,e->call.args[i]->span,false,true);"
        "if(sc_extract_place(lc,e->call.args[i]->unary.operand,&pl)){"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_BORROW,.span=e->call.args[i]->span,"
        ".dst=sc_place_local(tmp),.src=pl,.is_mut=true,.is_two_phase=true,});"
        "sc_mir_ref(lc,SC_REF_ADDRESS,e->call.args[i]->span,sc_place_local(tmp),"
        "sc_ref_place(lc,e->call.args[i]->unary.operand));"
        "sc_lock_lend(lc,e->call.args[i]->unary.operand,tmp,e->call.args[i]->span); }"
        "else { tmp=sc_lower_expr(lc,e->call.args[i],param_ty,false); } arg_locs[i]=tmp; ref_args[i]=tmp; }");
}

#include "flow_rules.h"

static int ownership_refinement(char **paths) {
    static char units[7][1024 * 1024];
    static const struct {
        bool (*check)(const char *);
        const char *mutation;
    } cases[] = {
        [NAMESPACE] =
        {admit_namespace, "strncmp(name, \"_sc_\", 4)"},
        {admit_places, "base.fields[base.field_depth++]"},
        {admit_slots, ".slot_vreg = slot,"},
        {admit_effects, "if (frees && !handle)"},
        {admit_solver, "stmt_maps[b][i] = issued != 0"},
        {admit_aliases, "check->call_written[slot] = true;"}
    };
    if (!read_preprocessed(paths[SYMBOLS],units[SYMBOLS],BU_RAW) ||
        !admit_symbols(units[SYMBOLS],paths+10)) {
        fputs("REJECT ownership storage composition or controls\n",stderr);
        return 1;
    }
    ArenaFacts facts = CL(SYMBOLS);
    for (unsigned i = NAMESPACE; i < sizeof cases / sizeof cases[0]; ++i) {
        if (!read_preprocessed(paths[i],units[i],sizeof units[i])) return 2;
        if (!cases[i].check(units[i]) ||
            !reject_cleanup_mutation(units[i],cases[i].mutation,0,'X',cases[i].check)) {
            fprintf(stderr,"REJECT ownership source or mutation %s\n",paths[i]);
            return 1;
        }
        facts |= CL(i);
    }
    if (!cleanup_body(units[NAMESPACE],"sc_check_source_tokens(intern, diag, tokens);",
                      "if (sc_diag_has_errors(diag)) return false;") ||
        !ownership_routing(units[PLACES])) return 1;
    if (binding_selection()) facts |= CL(BINDING);
    if (loan_induction() && verify_borrow_projection_source(units[SOLVER]) &&
        verify_borrow_projection_sites(units[SOLVER])) facts |= CL(LOANS);
    if (alias_induction()) facts |= CL(TARGETS);
    if (authority_induction()) facts |= CL(AUTHORITY);
    if (effect_induction() && verify_cleanup_fields(units[EFFECTS]) &&
        verify_flag_temporary_construction(units[EFFECTS])) facts |= CL(DESTRUCTION);
    if (cleanup_refinement(paths[15],paths[7],paths[16],paths[8],paths[EFFECTS],paths[SLOTS],paths[9]) == 0) facts |= CL(PLAN);
    if (drop_flag_refinement(paths[15],paths[7],paths[16],paths[8],paths[EFFECTS],paths[SLOTS],paths[9],paths[PLACES]) == 0)
        facts |= CL(FLAGS);
    if (verify_region_arena(units[ALIASES]) && verify_mir_arena(units[PLACES])) facts |= CL(REGION);
    if (ownership_drain()) facts |= CL(DRAIN);
    if (!ownership_derive(facts)) {
        fprintf(stderr,"REJECT ownership composition, premise mask %llx\n",(unsigned long long)facts);
        return 1;
    }
    for (unsigned i = 0; i < BOUND; ++i)
        if (ownership_derive(facts & ~CL(i))) return 1;
    if (!verify_flow(units,facts)) return 1;
    puts("PASS ownership composition: binding, loan fixed point, alias effects, temporary destruction and arena drain");
    puts("PASS ownership sources: 53 additional bodies, 7 mutations and 16 missing premises rejected");
    return 0;
}
#endif
