/* Differential checks against the actual private transfer and construction
 * functions. The independent mathematical checker does not link these. */
#include "check/moveck.c"
#include "check/borrowck.c"
#include "check/regionck.c"
#include "sema/typeck_host.c"

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"ownership test line %d: %s\n",__LINE__,#expr); exit(1); } } while (0)

static void markings(void) {
    for (unsigned bits = 0; bits < 256; ++bits) {
        bool param = bits & 1, conditional = bits & 2, overwrite = bits & 4;
        bool field = bits & 8, indirect = bits & 16, indexed = bits & 32;
        bool origin = bits & 64, different = bits & 128;
        ScStmt decl = {}, frame = {};
        ScParam parameter = {};
        ScMirLocal locals[] = {{.is_param=param, .decl=param ? (void *)&parameter : (void *)&decl},
                               {.decl=&frame}};
        ScExpr store = {}, move = {};
        ScExitAction drop = {.overwrite=overwrite, .overwrite_store=&store};
        sc_record_owns(&drop,SC_MV_INIT,SC_MV_INIT);
        if (conditional) sc_record_owns(&drop,SC_MV_MOVED,SC_MV_MOVED);
        ScExpr assign = {.kind=SC_EXPR_BINARY, .binary.overwrite=overwrite ? &drop : nullptr};
        ScMirPlace place = {.local=different, .field_depth=field, .has_deref=indirect, .has_index=indexed};
        ScMirStmt stmts[] = {
            {.kind=SC_MIR_MOVE, .src=place, .origin=origin ? &move : nullptr},
            {.kind=SC_MIR_DROP, .dst={.local=0,.field_depth=field}, .exit_action=&drop},
            {.kind=SC_MIR_WRITE_PLACE, .dst=place, .origin=origin ? &assign : nullptr}
        };
        ScMirBlock block = {.stmts=stmts,.stmt_count=3};
        ScMirFunc fn = {.blocks=&block,.block_count=1,.locals=locals,.local_count=2};
        sc_mark_drop_flags(&fn);
        bool marked = conditional && !(field && overwrite);
        bool update = marked && origin && !different && !field && !indirect && !indexed;
        CHECK(decl.var.drop_flag == (!param && marked) && parameter.drop_flag == (param && marked));
        CHECK(!frame.var.drop_flag && move.clears_drop_flag == update &&
              assign.sets_drop_flag == update && store.sets_drop_flag == (update && overwrite));
    }
}

/* One arbitrary prior loan, one fresh/reserved loan, two holders. Vary
 * every input membership and invalidity, both field relations and kinds. */
static void transfers(ScArena *arena) {
    const ScMirStmtKind ops[] = {SC_MIR_BORROW,SC_MIR_COPY_BORROW,SC_MIR_READ_PLACE,
        SC_MIR_WRITE_PLACE,SC_MIR_TAKE,SC_MIR_MOVE,SC_MIR_DROP,SC_MIR_ARENA_EXIT,
        SC_MIR_CALL,SC_MIR_DEREF_READ,SC_MIR_DEREF_WRITE,SC_MIR_RETURN_VAL};
    ScBorrowState state = {};
    sc_bstate_alloc(arena,&state,2,2);
    state.types=sc_arena_alloc_array(arena,const ScType *,2);
    ScMirFunc fn = {.local_count=2};
    ScStmt region = {};
    for (size_t op = 0; op < sizeof ops / sizeof ops[0]; ++op)
    for (unsigned bits = 0; bits < 2048; ++bits) {
        bool overlap = bits & 1, mut = bits & 2, phase = bits & 4, exclusive = bits & 8;
        unsigned before[] = {(bits >> 4) & 7, (bits >> 7) & 7};
        ScMirPlace p = {.local=0,.field_depth=1};
        ScMirPlace q = {.local=0,.field_depth=1,.fields={!overlap}};
        ScLoan loans[] = {{.place=p,.is_mut=mut,.is_two_phase=phase,.arena_region=&region},
                          {.place=q,.is_mut=exclusive,.is_two_phase=true}};
        for (unsigned l = 0; l < 2; ++l) {
            state.loans[l].words[0] = before[l] & 3;
            state.invalid[l] = before[l] & 4;
        }
        uint32_t arg = 1, id = 1;
        ScMirStmt s = {.kind=ops[op],.src=q,.dst=q,.arena_region=&region,.call_args=&arg,.call_arg_count=1};
        if (s.kind == SC_MIR_BORROW || s.kind == SC_MIR_COPY_BORROW) s.dst.local = 1;
        if (s.kind == SC_MIR_BORROW) loans[1].is_two_phase = bits & 1024;
        ScMirBlock block = {.stmts=&s,.stmt_count=1};
        sc_transfer_borrow_block(&fn,&block,loans,2,&id,&state,nullptr);
        for (unsigned l = 0; l < 2; ++l) {
            unsigned want = before[l];
            bool aliases = ((want & 1) && overlap) || (want & 2);
            bool read_conflict = (want & 1) && overlap && mut && !phase;
            switch (s.kind) {
                case SC_MIR_BORROW:
                    if (l == 1) want = 2;
                    else if (!loans[1].is_two_phase && (exclusive ? aliases : read_conflict)) want |= 4;
                    break;
                case SC_MIR_COPY_BORROW: want = before[0]; break;
                case SC_MIR_READ_PLACE: if (read_conflict) want |= 4; break;
                case SC_MIR_WRITE_PLACE: case SC_MIR_TAKE: case SC_MIR_MOVE: case SC_MIR_DROP:
                    if (aliases) want |= 4;
                    break;
                case SC_MIR_ARENA_EXIT: if (want & 1) want |= 4; break;
                case SC_MIR_CALL:
                    if (l == 0 && (((before[1] & 2) && aliases) ||
                        ((before[1] & 1) && phase && ((want & 1) || ((want & 2) && overlap))))) want |= 4;
                    break;
                default: break;
            }
            CHECK(state.loans[l].words[0] == (want & 3) && state.invalid[l] == !!(want & 4));
        }
    }
}

/* Force a second sweep. The only conflicting access (block 2) is
 * downstream of the use (block 1) on the first visit. A new binding at
 * the head must kill the invalidity, a copy must carry it to the use. */
static void loop_joins(ScArena *arena) {
    for (unsigned bits = 0; bits < 16; ++bits) {
        bool refresh = bits & 1, overlap = bits & 2, copy = bits & 4, dead = bits & 8;
        uint32_t incoming[] = {0,2}, back = 1;
        ScMirStmt issue = {.kind=SC_MIR_BORROW,.src={.local=0,.field_depth=1},.dst.local=1};
        ScMirStmt use[] = {
            issue,
            {.kind=SC_MIR_COPY_BORROW,.src.local=1,.dst.local=2},
            {.kind=SC_MIR_DEREF_READ,.src.local=copy ? 2 : 1}
        };
        ScMirStmt write = {.kind=SC_MIR_WRITE_PLACE,.dst={.local=0,.fields={!overlap},.field_depth=1}};
        ScMirBlock blocks[] = {
            {.stmts=&issue,.stmt_count=1},
            {.id=1,.preds=incoming,.pred_count=2,.stmts=use+!refresh,.stmt_count=2+refresh-dead},
            {.id=2,.preds=&back,.pred_count=1,.stmts=&write,.stmt_count=1}
        };
        ScType plain = {};
        ScMirLocal locals[] = {{.type=&plain},{.type=&plain},{.type=&plain}};
        ScMirFunc fn = {.locals=locals,.local_count=3,.blocks=blocks,.block_count=3};
        ScDiagEngine diag = {};
        sc_check_borrows_func(arena,&diag,&fn);
        CHECK(diag.error_count == (unsigned)(!refresh && overlap && !dead));
    }
}

/* Pass a projected pointer through a call. Both possible referents carry
 * two independent leaves. Check entry-state substitution, including the
 * case in which two paths converge on one backing origin. */
static void indirect_calls(ScArena *arena) {
    ScRegionLayout pair={.slots=2,.origins=3}, pointer={.slots=1,.origins=1};
    ScRegionOrigin origins[10]={};
    ScRegionLocal locals[]={{.view={.layout=&pointer}}};
    ScMirFunc fn={.local_count=1};
    ScRegionCheck check={.fn=&fn,.locals=locals,.origin_count=10,.origins=origins};
    origins[3].view=(ScRegionView){.slot=1,.origin=3,.layout=&pair};
    origins[6].view=(ScRegionView){.slot=3,.origin=6,.layout=&pair};
    ScBitSet entry[5],out=sc_bitset_new(arena,10);
    for (unsigned i=0;i<5;i++) entry[i]=sc_bitset_new(arena,10);
    uint32_t arg=0;
    ScMirStmt call={.kind=SC_MIR_CALL,.ref_args=&arg,.call_arg_count=1};
    for (unsigned bits=0;bits<2048;bits++) {
        unsigned member=bits&1, roots=(bits>>1)&3;
        entry[0].words[0]=((roots&1)?8:0)|((roots&2)?64:0);
        for (unsigned i=0;i<4;i++) entry[1+i].words[0]=((bits>>(3+2*i))&3)<<3;
        ScRegionInput in={.member=member,.end=member+1};
        sc_bitset_clear_all(&out);
        sc_region_substitute_input(&check,entry,&call,&in,(ScRegionWant){},&out);
        uint64_t want=0;
        if (roots&1) want|=entry[1+member].words[0];
        if (roots&2) want|=entry[3+member].words[0];
        CHECK(out.words[0]==want);
        in=(ScRegionInput){.member=SC_LOCAL_NONE,.projection=member+1,.address_count=3};
        sc_bitset_clear_all(&out);
        sc_region_substitute_input(&check,entry,&call,&in,(ScRegionWant){},&out);
        CHECK(out.words[0]==(entry[0].words[0]<<(member+1)));
    }
    ScMirScope root={},left={&root,1},right={&root,1},deep={&left,2};
    const ScMirScope *scope[]={&root,&left,&right,&deep};
    for (unsigned i=0;i<4;i++) for (unsigned j=0;j<4;j++)
        CHECK(sc_scope_encloses(scope[i],scope[j])==(i==0 || i==j || (i==1 && j==3)));
    puts("PASS production call projections: 2048 input pairs and 16 scope relations");
}

static void alias_writes(ScArena *arena) {
    ScRegionLayout layout = {.slots=1,.origins=1};
    ScRegionOrigin origins[2] = {};
    bool written[1];
    ScRegionCheck check = {.origins=origins,.origin_count=2,.call_written=written};
    ScBitSet state = sc_bitset_new(arena,2), targets = sc_bitset_new(arena,2);
    ScBitSet value = sc_bitset_new(arena,2);
    for (unsigned bits = 0; bits < 256; ++bits) {
        unsigned old = bits & 3, incoming = (bits >> 2) & 3, possible = (bits >> 4) & 3;
        origins[0].view = (ScRegionView){.layout=&layout,.weak=bits & 64};
        written[0] = bits & 128;
        bool preserve = possible != 1 || origins[0].view.weak || written[0];
        state.words[0] = old;
        targets.words[0] = possible;
        value.words[0] = incoming;
        sc_region_apply_effect(&check,&state,&targets,0,1,&value,possible != 1);
        CHECK(state.words[0] == ((preserve ? old : 0) | ((possible & 1) ? incoming : 0)));
    }
}

/* Construct both arms of a full expression and inspect the generated
 * residual AST. No emitter or constructor supplies the expected order. */
static void temporaries(ScArena *arena, ScInterner *intern) {
    ScType unit = {.kind=SC_TY_PRIM,.prim=SC_PRIM_VOID}, boolean = {.kind=SC_TY_PRIM,.prim=SC_PRIM_BOOL};
    ScSemaContext ctx = {.arena=arena,.intern=intern,.ty_void=&unit,.ty_bool=&boolean};
    ScDecl function = {};
    ScType dtor = {.kind=SC_TY_FUNC,.func={.ret=&unit,.has_body=true}};
    ScSymEntry symbol = {.name=sc_intern(intern,"destroy"),.type=&dtor};
    ScTypeChecker tc = {.ctx=&ctx,.function=&function,.syms=&symbol,.global_sym_count=1,.sym_count=1};
    for (unsigned mode = 0; mode < 3; ++mode)
    for (unsigned moved = 0; moved < 3; ++moved) {
        ScStructInfo leaf = {.drop_fn=mode == 1 ? symbol.name : 0,.drop_ptr_fn=mode == 2 ? symbol.name : 0};
        ScType record = {.kind=SC_TY_STRUCT,.record=&leaf};
        ScType *owned = sc_make_ptr(arena,&record,true,true);
        ScStructField fields[] = {{.name=sc_intern(intern,"a"),.type=owned},
                                  {.name=sc_intern(intern,"b"),.type=owned},
                                  {.name=sc_intern(intern,"c"),.type=owned}};
        ScStructInfo outer = {.fields=fields,.field_count=3,.has_owned_fields=true};
        ScType aggregate = {.kind=SC_TY_STRUCT,.record=&outer};
        ScExpr bases[2] = {}, arms[2] = {};
        for (unsigned i = 0; i < 2; ++i) {
            bases[i] = (ScExpr){.kind=SC_EXPR_CALL,.ty=&aggregate};
            arms[i] = (ScExpr){.kind=SC_EXPR_MEMBER,.ty=owned,.member={.base=&bases[i],.field=fields[moved].name}};
        }
        ScExpr full = {.kind=SC_EXPR_TERNARY,.ty=owned,.ternary={.then_expr=arms,.else_expr=arms+1}};
        sc_plan_temporary_move(&tc,&full);
        const ScTemporaryDrop *plan = full.temporary_drops;
        const ScTemporaryGlue *glue = tc.temporary_glue;
        for (unsigned arm = 2; arm-- > 0; plan=plan->next,glue=glue->next) {
            CHECK(plan && glue && plan == bases[arm].capture_temporary && plan->drop->kind == SC_STMT_IF);
            CHECK(plan->live == sc_drop_flag_name(intern,plan->storage) && plan->drop->if_s.cond->ident == plan->live);
            CHECK(plan->drop->if_s.then_br->expr.expr->call.callee->ident == glue->glue.with_frees->name);
            CHECK((glue->glue.destructors_only != nullptr) == (mode != 0));
            for (unsigned native = 0; native <= (mode != 0); ++native) {
                ScStmt *block = (native ? glue->glue.destructors_only : glue->glue.with_frees)->func.body;
                CHECK(block->kind == SC_STMT_BLOCK && block->block.count == 2);
                unsigned index = 0;
                for (unsigned i = 3; i-- > 0;) {
                    if (i == moved) continue;
                    ScStmt *guard = block->block.stmts[index++];
                    CHECK(guard->kind == SC_STMT_IF && guard->if_s.cond->binary.op == SC_TOK_BANG_EQ &&
                          guard->if_s.cond->binary.lhs->member.field == fields[i].name);
                    ScStmt *body = guard->if_s.then_br;
                    bool release = !native && mode != 2;
                    CHECK(body->block.count == (size_t)(mode != 0) + release);
                    if (mode) {
                        ScExpr *call = body->block.stmts[0]->expr.expr;
                        CHECK(call->kind == SC_EXPR_CALL && call->call.callee->ident == symbol.name &&
                              !call->call.args[0]->ty->ptr.is_owned && call->call.args[0]->member.field == fields[i].name);
                    }
                    if (release) {
                        ScExpr *end = body->block.stmts[body->block.count-1]->expr.expr;
                        CHECK(end->kind == SC_EXPR_DROP_FREE && end->drop_free.place->member.field == fields[i].name);
                    }
                }
            }
        }
        CHECK(!plan && bases[0].capture_temporary->storage != bases[1].capture_temporary->storage);
    }
}

#include "lifetime_production.h"
#include "lifetime_cfg.h"

#include "frame_reference.h"
#include "semantic_rules.h"
#include "authority_rules.h"
#include "borrow_decisions.h"
#include "storage_collect.h"
#include "origin_collect.h"
#include "root_collect.h"
#include "call_collect.h"
#include "surviving_collect.h"
#include "scaling_model.h"

#include "summary_scaling.h"
int main(int argc,char **argv) {
    if(argc==2&&!strcmp(argv[1],"--benchmark"))return scaling_benchmark();
    CHECK(argc==1);
    ScArena arena;
    ScInterner intern;
    sc_arena_init(&arena,4096);
    sc_intern_init(&intern,&arena,16);
    frame_reference();
    semantic_rules(&arena);
    authority_induction();
    authority_rows(&arena);
    borrow_decisions(&arena);
    borrow_call_order(&arena);
    compare_storage_paths(&arena);
    collect_origins(&arena);
    collect_roots(&arena);
    call_collect(&arena);
    surviving_collect(&arena);
    scaling_model(&arena);
    borrow_cycle(&arena);
    markings();
    transfers(&arena);
    loop_joins(&arena);
    alias_writes(&arena);
    indirect_calls(&arena);
    temporaries(&arena,&intern);
    recursive_lifetimes();
    shared_storage_loads();
    shared_call_effects();
    production_lifetime_cfg();
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    puts("PASS production ownership checks: 256 markings, 24576 transfers, 256 alias writes, 18 captures");
    puts("PASS production borrow solver: 16 back-edge diagnostic cases");
}
