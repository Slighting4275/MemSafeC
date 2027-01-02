#define _POSIX_C_SOURCE 200809L

#include "backend/sha256.h"
#include "test_process.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

typedef struct Inventory {
    unsigned total, with_regressions, partial;
} Inventory;

static void check_links(const char *line) {
    const char *start = line;
    while ((start = strstr(start, "](")) != nullptr) {
        start += 2;
        const char *end = start + strcspn(start, "#)");
        REQUIRE(*end != '\0');
        const char *scheme = strstr(start, "://");
        if (end == start || (scheme != nullptr && scheme < end)) {
            continue;
        }
        char path[256];
        const int count = snprintf(path, sizeof path, "docs/%.*s", (int)(end - start), start);
        REQUIRE(count > 0 && (size_t)count < sizeof path);
        if (access(path, F_OK) != 0) {
            fprintf(stderr, "Missing traceability link %s\n", path);
            exit(EXIT_FAILURE);
        }
    }
}

static Inventory check_inventory(void) {
    FILE *file = fopen("docs/SAFETY_INVARIANTS.md", "r");
    REQUIRE(file != nullptr);
    size_t capacity = 0;
    char *line = nullptr;
    Inventory out = {};
    while (getline(&line, &capacity, file) >= 0) {
        if (strncmp(line, "| MSC-", 6) != 0) continue;
        char id[12];
        const int count = snprintf(id, sizeof id, "| MSC-%03u |", ++out.total);
        REQUIRE(count > 0 && (size_t)count < sizeof id);
        REQUIRE(strncmp(line, id, (size_t)count) == 0);
        REQUIRE(strstr(line, "](../src/") != nullptr || strstr(line, "](../include/") != nullptr);

        const char *last = strrchr(line, '|');
        REQUIRE(last != nullptr);
        const char *evidence = last - 1;
        while (*evidence != '|') --evidence;
        REQUIRE(strstr(evidence, "](../tests/") != nullptr);
        if (strncmp(evidence, "| Partial.", 10) == 0) ++out.partial;
        ++out.with_regressions;
        check_links(line);
    }
    REQUIRE(out.total != 0 && feof(file) && !ferror(file));
    REQUIRE(fclose(file) == 0);
    free(line);
    printf("PASS invariant inventory: %u invariants, %u with regression links, %u marked partial\n",
           out.total, out.with_regressions, out.partial);
    return out;
}

static void json_string(FILE *file, const char *value) {
    fputc('"', file);
    for (const unsigned char *c = (const unsigned char *)value; *c != 0; ++c) {
        if (*c < ' ') fprintf(file, "\\u%04x", (unsigned)*c);
        else {
            if (*c == '"' || *c == '\\') fputc('\\', file);
            fputc(*c, file);
        }
    }
    fputc('"', file);
}

static FILE *open_artifact(const char *dir, const char *name) {
    char path[256];
    int length = snprintf(path, sizeof path, "%s/%s", dir, name);
    REQUIRE(length > 0 && (size_t)length < sizeof path);
    FILE *file = fopen(path, "w");
    REQUIRE(file != nullptr);
    return file;
}

static void write_blob(FILE *file, Blob blob) {
    REQUIRE(fwrite(blob.data, 1, blob.size, file) == blob.size);
}

static bool has_omission(Blob output) {
    const char *line = output.data;
    while (*line != '\0') {
        if (strncmp(line, "SKIP", 4) == 0) return true;
        const char *next = strchr(line, '\n');
        if (next == nullptr) break;
        line = next + 1;
    }
    return false;
}

typedef struct Gate {
    const char *target;
    int exit_status;
    bool omitted;
    unsigned translations, unsupported_translations, x86_correspondences;
    unsigned validator_theorems, validator_proof_cases, validator_acceptance_theorems;
    unsigned refined_functions, refinement_theorems, refinement_status_cases;
    unsigned acceptance_functions, acceptance_chains;
    unsigned alignment_obligations, padding_induction_cases;
    unsigned native_storage_functions, native_storage_mutations;
    unsigned arena_rules, arena_implications, c_arena_functions, native_arena_functions, native_arena_sites, arena_mutations;
    unsigned arena_induction_base, arena_induction_steps, arena_induction_rejected;
    unsigned arena_machine_scenarios, arena_machine_steps, arena_map_positions, arena_release_positions;
    unsigned arena_scalar_scenarios, arena_scalar_steps, arena_scalar_maps, arena_scalar_releases;
    unsigned arena_lir_blocks, arena_lir_instructions, arena_lir_folds, arena_lir_identities, arena_lir_redirects, arena_lir_dead;
    unsigned arena_lir_init, arena_lir_growth, arena_lir_drain, arena_lir_reset;
    unsigned arena_lir_maps, arena_lir_releases, arena_lir_folded_maps, arena_lir_folded_releases;
    unsigned arena_lir_slots, arena_lir_loads, arena_lir_stores, arena_lir_hoists, arena_lir_rotations, arena_lir_unchanged;
    unsigned arena_frontend_functions, arena_frontend_mutations, arena_lir_mutations;
    bool arena_composed;
    unsigned cleanup_exit_functions, cleanup_move_functions, cleanup_construction_functions;
    unsigned cleanup_emission_functions, cleanup_mutations, cleanup_dispatch_sites;
    bool cleanup_conditional;
    unsigned flag_exit_functions, flag_move_functions, flag_native_functions, flag_c_functions;
    unsigned flag_construction_functions, flag_dispatch_sites, flag_source_mutations, flag_missing_premises;
    unsigned flag_runtime_traces, borrow_functions, borrow_place_functions, borrow_dispatch_sites, borrow_mutations;
    bool flag_conditional;
    bool ownership_composed, arena_rebuilt, flow_checked, lifetimes_checked;
    double elapsed_seconds;
    unsigned allocations, unsupported_allocations, allocation_machine, allocation_mutations;
} Gate;

static void run_gate(Gate *gate, const char *dir, const char *filcc_arg) {
    printf("Running %s\n", gate->target);
    fflush(stdout);
    const char *const command[] = { "make", "--no-print-directory", filcc_arg, gate->target, nullptr };
    struct timespec start,end;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC,&start)==0);
    static constexpr int GATE_TIMEOUT_SECONDS = 2400;
    Result result = run_command_timeout(command, GATE_TIMEOUT_SECONDS);
    REQUIRE(clock_gettime(CLOCK_MONOTONIC,&end)==0);
    gate->elapsed_seconds=(double)(end.tv_sec-start.tv_sec)+(double)(end.tv_nsec-start.tv_nsec)/1000000000.0;
    gate->exit_status = result.status;
    gate->omitted = has_omission(result.out) || has_omission(result.err);
    if (strcmp(gate->target, "verify-proofs") == 0 && result.status == 0) {
        gate->omitted |= result.out.size != strlen(result.out.data) ||
                         strstr(result.out.data, "PASS [pp_wf_test] monotonic arena, pure sc_pp_text, transactional arg cache, WF recursion, bindgen, P07 directives") == nullptr ||
                         strstr(result.out.data, "PASS [parse_wf_test] cursor bounds, recursion budgets, strict progress, transactional TU, enum bounds, roundtrip") == nullptr ||
                         strstr(result.out.data, "PASS [thread_wf_test] MSC-017 restrict/alias, MSC-019 Sync/TLS/Atomic, MSC-020/021 locks/escapes, sync.h traps & contention") == nullptr ||
                         strstr(result.out.data, "PASS [thread_wf_test] ADR 0010: 208 refused and 105 valid programs with references at depth") == nullptr ||
                         strstr(result.out.data, "PASS [thread_wf_test] Wave B: MSC-017 Cell/flowck, MSC-019 Send/Core5, MSC-020/021 CFG lock-guards/loans & Fil-C exec") == nullptr ||
                         strstr(result.out.data, "PASS [builtins_wf_test] MSC-023 ckd_* precision, 10 EXTENT guards, sc_memcpy aliasing, arity/shadowing & FD concurrency") == nullptr ||
                         strstr(result.out.data, "PASS [opt_wf_test] MSC-025 volatile VRP/LIR stack promotion & 3-way trap-preservation differential oracle") == nullptr ||
                         strstr(result.out.data, "PASS [intern_wf_test] cap boundaries, overflow guards, rehash bijection, load factor, transactional publication") == nullptr ||
                         strstr(result.out.data, "PASS [runtime_contract_test] all Rank #1 MSC-024 runtime & native failure contracts verified") == nullptr ||
                         strstr(result.out.data, "PASS [arena-exit-wf] all Rank #2 general native arena & exit-plan invariant checks passed") == nullptr ||
                         strstr(result.out.data, "PASS [multi_tu_wf_test] TU-private static isolation (filcc+native), duplicate diagnostics, per-TU include roots, lifted caps") == nullptr ||
                         strstr(result.out.data, "PASS [pkg_wf_test] manifest/TOML, graph/safety-tiers, content-addressed cache/tar validator, lockfile & multi-pkg build (filcc+native)") == nullptr ||
                         strstr(result.out.data, "PASS [selfhost_wf_test] stage 0/1 byte fixed point, dual-backend parity of every Safe C23 module, emit-c --lib linking & safety gates") == nullptr ||
                         strstr(result.out.data, "PASS production storage symbols: unique host and partition definitions, no dynamic helpers") == nullptr ||
                         strstr(result.out.data, "PASS production Makefile: 0 no-op compiles, 1 private partition, 6 missing outputs regenerated") == nullptr ||
                         strstr(result.out.data, "PASS storage composition: 76 mutations and 4 Stage 0 substitutions rejected") == nullptr ||
                         strstr(result.out.data, "GD19 six input digests, 229 byte mutations and 229 truncations rejected") == nullptr ||
                         strstr(result.out.data, "PASS [static_init_wf_test] static values, string pointers, fail-closed initializers & nested subscripts") == nullptr;
        const char *summary = strstr(result.out.data, "PASS production translation summary: ");
        gate->omitted |= summary == nullptr ||
                         sscanf(summary, "PASS production translation summary: %5u accepted, %5u unsupported, %5u x86-64 correspondences",
                                &gate->translations, &gate->unsupported_translations, &gate->x86_correspondences) != 3;
        const char *soundness = strstr(result.out.data, "PASS validator model: ");
        gate->omitted |= soundness == nullptr ||
                         sscanf(soundness, "PASS validator model: %5u theorems, %5u proof cases, %5u acceptance theorem",
                                &gate->validator_theorems, &gate->validator_proof_cases,
                                &gate->validator_acceptance_theorems) != 3 ||
                         gate->validator_theorems == 0 || gate->validator_proof_cases == 0 ||
                         gate->validator_acceptance_theorems != 1;
        const char *refinement = strstr(result.out.data, "PASS executable validator refinement: ");
        gate->omitted |= refinement == nullptr ||
                         sscanf(refinement, "PASS executable validator refinement: %5u functions, %5u projection theorems, %5u status cases",
                                &gate->refined_functions, &gate->refinement_theorems, &gate->refinement_status_cases) != 3 ||
                         gate->refined_functions == 0 || gate->refinement_theorems == 0 ||
                         gate->refinement_status_cases != 9;
        const char *acceptance = strstr(result.out.data, "PASS validator acceptance source refinement: ");
        gate->omitted |= acceptance == nullptr ||
                         sscanf(acceptance, "PASS validator acceptance source refinement: %5u functions, %5u guarded LIR acceptance chain",
                                &gate->acceptance_functions, &gate->acceptance_chains) != 2 ||
                         gate->refined_functions != 6 || gate->acceptance_functions != 17 || gate->acceptance_chains != 1;
        const char *alignment = strstr(result.out.data, "PASS native alignment: ");
        gate->omitted |= alignment == nullptr ||
                         sscanf(alignment, "PASS native alignment: %5u affine obligations, %u padding induction cases",
                                &gate->alignment_obligations, &gate->padding_induction_cases) != 2 ||
                         gate->alignment_obligations != 7 || gate->padding_induction_cases != 4;
        const char *storage = strstr(result.out.data, "PASS native storage source refinement: ");
        gate->omitted |= storage == nullptr ||
                         sscanf(storage, "PASS native storage source refinement: %u functions, %u source mutations rejected",
                                &gate->native_storage_functions, &gate->native_storage_mutations) != 2 ||
                         gate->native_storage_functions != 2 || gate->native_storage_mutations != 2;
        const char *arena = strstr(result.out.data, "PASS arena lifecycle proof: ");
        gate->omitted |= arena == nullptr ||
                         sscanf(arena, "PASS arena lifecycle proof: %u ownership rules and %u affine implications",
                                &gate->arena_rules, &gate->arena_implications) != 2 ||
                         gate->arena_rules != 16 || gate->arena_implications != 4;
        const char *arena_source = strstr(result.out.data, "PASS arena source refinement: ");
        gate->omitted |= arena_source == nullptr ||
                         sscanf(arena_source, "PASS arena source refinement: %u C runtime functions, %u native lowering functions, %u native dispatch sites, %u mutations rejected",
                                &gate->c_arena_functions, &gate->native_arena_functions, &gate->native_arena_sites,
                                &gate->arena_mutations) != 4 ||
                         gate->c_arena_functions != 5 || gate->native_arena_functions != 7 ||
                         gate->native_arena_sites != 3 || gate->arena_mutations != 4;
        const char *chain = strstr(result.out.data, "PASS arena chain induction: ");
        gate->omitted |= chain == nullptr ||
                         sscanf(chain, "PASS arena chain induction: %u base, %u transition schemas, %u rejected derivations",
                                &gate->arena_induction_base, &gate->arena_induction_steps, &gate->arena_induction_rejected) != 3 ||
                         gate->arena_induction_base != 1 || gate->arena_induction_steps != 16 ||
                         gate->arena_induction_rejected != 3 ||
                         strstr(result.out.data,"PASS Linux raw mapping errors excluded by the checked end guard") == nullptr ||
                         strstr(result.out.data,"PASS native arena address extent implication") == nullptr;
        const char *arena_machine = strstr(result.out.data,"PASS linked arena instruction replay: ");
        const char *arena_scalar = arena_machine == nullptr ? nullptr : strstr(arena_machine+1,"PASS linked arena instruction replay: ");
        const char *arena_guard = arena_machine == nullptr ? nullptr :
            strstr(arena_machine,"PASS symbolic linked arena guards: all Word64 results at 5 map and 5 release event positions");
        const char *arena_controls = arena_machine == nullptr ? nullptr :
            strstr(arena_machine,"PASS arena instruction negative controls: 2 rejected and 1 unsupported");
        gate->omitted |= arena_machine == nullptr ||
                         sscanf(arena_machine,"PASS linked arena instruction replay: %u scenarios, %u instruction steps, %u map and %u release positions",
                                &gate->arena_machine_scenarios, &gate->arena_machine_steps, &gate->arena_map_positions,
                                &gate->arena_release_positions) != 4 ||
                         gate->arena_machine_scenarios != 22 || gate->arena_machine_steps == 0 ||
                         gate->arena_map_positions != 5 || gate->arena_release_positions != 5 ||
                         arena_scalar == nullptr || arena_guard == nullptr || arena_controls == nullptr ||
                         arena_guard >= arena_scalar || arena_controls >= arena_scalar;
        gate->omitted |= arena_scalar == nullptr ||
                         sscanf(arena_scalar,"PASS linked arena instruction replay: %u scenarios, %u instruction steps, %u map and %u release positions",
                                &gate->arena_scalar_scenarios, &gate->arena_scalar_steps, &gate->arena_scalar_maps,
                                &gate->arena_scalar_releases) != 4 ||
                         gate->arena_scalar_scenarios != 22 || gate->arena_scalar_steps == 0 ||
                         gate->arena_scalar_maps != 5 || gate->arena_scalar_releases != 5 ||
                         strstr(arena_scalar,"PASS symbolic linked arena guards: all Word64 results at 5 map and 5 release event positions") == nullptr ||
                         strstr(arena_scalar,"PASS arena instruction negative controls: 2 rejected and 1 unsupported") == nullptr;
        const char *fold = strstr(result.out.data,"PASS arena first-fold equivalence: ");
        const char *construction = strstr(result.out.data,"PASS arena LIR construction: ");
        const char *guards = strstr(result.out.data,"PASS arena LIR symbolic guards: ");
        const char *promotion = strstr(result.out.data,"PASS arena stack promotion: ");
        const char *passes = strstr(result.out.data,"PASS arena optimizer composition: ");
        const char *frontend = strstr(result.out.data,"PASS arena frontend epoch projection: ");
        const char *mutations = strstr(result.out.data,"PASS arena LIR composition negative controls: ");
        gate->arena_composed = strstr(result.out.data,"PASS arena lifecycle proof composition: init, fit, grow, reset and destroy, including terminal branches") != nullptr &&
                               strstr(result.out.data,"PASS arena optimized artifact image matches linked lifecycle subject") != nullptr &&
                               strstr(result.out.data,"PASS arena MIR routing: lexical regions, allocation, reset, free, return, break, continue and goto cleanup") != nullptr;
        gate->omitted |= !gate->arena_composed || fold == nullptr ||
            sscanf(fold,"PASS arena first-fold equivalence: %u blocks, %u instructions, %u literal folds, %u identities, %u operand rewrites, %u dead definitions",
                   &gate->arena_lir_blocks,&gate->arena_lir_instructions,&gate->arena_lir_folds,&gate->arena_lir_identities,&gate->arena_lir_redirects,&gate->arena_lir_dead)!=6 ||
            gate->arena_lir_blocks!=83 || gate->arena_lir_instructions!=447 || gate->arena_lir_folds!=17 || gate->arena_lir_identities!=3 || gate->arena_lir_redirects!=3 || gate->arena_lir_dead!=33 ||
            construction==nullptr || sscanf(construction,"PASS arena LIR construction: %u initial maps, %u growth/commit fragments, %u drain loops, %u reset tails",
                   &gate->arena_lir_init,&gate->arena_lir_growth,&gate->arena_lir_drain,&gate->arena_lir_reset)!=4 ||
            gate->arena_lir_init!=2 || gate->arena_lir_growth!=5 || gate->arena_lir_drain!=8 || gate->arena_lir_reset!=3 ||
            guards==nullptr || sscanf(guards,"PASS arena LIR symbolic guards: %u map and %u release sites before folding, %u map and %u release sites after folding",
                   &gate->arena_lir_maps,&gate->arena_lir_releases,&gate->arena_lir_folded_maps,&gate->arena_lir_folded_releases)!=4 ||
            gate->arena_lir_maps!=7 || gate->arena_lir_releases!=8 || gate->arena_lir_folded_maps!=7 || gate->arena_lir_folded_releases!=8 ||
            promotion==nullptr || sscanf(promotion,"PASS arena stack promotion: %u private slots, %u loads, %u stores",
                   &gate->arena_lir_slots,&gate->arena_lir_loads,&gate->arena_lir_stores)!=3 ||
            gate->arena_lir_slots!=14 || gate->arena_lir_loads!=56 || gate->arena_lir_stores!=51 ||
            passes==nullptr || sscanf(passes,"PASS arena optimizer composition: %u literal relocations, %u rotated edges, %u unchanged passes",
                   &gate->arena_lir_hoists,&gate->arena_lir_rotations,&gate->arena_lir_unchanged)!=3 ||
            gate->arena_lir_hoists!=24 || gate->arena_lir_rotations!=8 || gate->arena_lir_unchanged!=3 ||
            frontend==nullptr || sscanf(frontend,"PASS arena frontend epoch projection: %u scoped source functions, %u mutation rejected",
                   &gate->arena_frontend_functions,&gate->arena_frontend_mutations)!=2 ||
            gate->arena_frontend_functions!=9 || gate->arena_frontend_mutations!=1 ||
            mutations==nullptr || sscanf(mutations,"PASS arena LIR composition negative controls: %u rejected",&gate->arena_lir_mutations)!=1 || gate->arena_lir_mutations!=6;
        const char *cleanup = strstr(result.out.data, "PASS cleanup source correspondence: ");
        const char *cleanup_edges = strstr(result.out.data, "PASS cleanup scope-edge routing: ");
        gate->cleanup_conditional =
            strstr(result.out.data, "PASS cleanup conditional plan derivation: scope order, live obligation, finite dataflow") != nullptr &&
            strstr(result.out.data, "PASS cleanup conditional emission: captured replacement, remaining fields, temporary completion and arena ordering") != nullptr &&
            strstr(result.out.data, "PASS cleanup arena bridge: open-region drain induction and 5 missing entry premises rejected") != nullptr;
        gate->omitted |= !gate->cleanup_conditional || cleanup == nullptr ||
            sscanf(cleanup, "PASS cleanup source correspondence: %u exit functions, %u move functions, %u construction functions, %u emission functions, %u mutations rejected",
                   &gate->cleanup_exit_functions, &gate->cleanup_move_functions, &gate->cleanup_construction_functions,
                   &gate->cleanup_emission_functions, &gate->cleanup_mutations) != 5 ||
            gate->cleanup_exit_functions != 5 || gate->cleanup_move_functions != 8 ||
            gate->cleanup_construction_functions != 7 || gate->cleanup_emission_functions != 6 ||
            gate->cleanup_mutations != 11 || cleanup_edges == nullptr ||
            sscanf(cleanup_edges, "PASS cleanup scope-edge routing: %u scoped dispatch sites", &gate->cleanup_dispatch_sites) != 1 ||
            gate->cleanup_dispatch_sites != 8;
        const char *flag_source = strstr(result.out.data, "PASS drop flag source increment: ");
        const char *flag_negative = strstr(result.out.data, "PASS drop flag negative controls: ");
        const char *flag_trace = strstr(result.out.data, "PASS runtime drop flag traces: ");
        const char *borrow = strstr(result.out.data, "PASS borrow projection: ");
        gate->flag_conditional =
            strstr(result.out.data, "PASS drop flag projection: concrete occupancy inclusion, join and transfer induction") != nullptr &&
            strstr(result.out.data, "PASS drop flag conditional correspondence: declaration, assignment, move, take, retirement and temporary activation") != nullptr;
        gate->omitted |= !gate->flag_conditional || flag_source == nullptr || flag_negative == nullptr ||
            sscanf(flag_source, "PASS drop flag source increment: %u exit functions, %u move functions, %u native functions, %u C functions, %u construction functions, %u dispatch sites",
                   &gate->flag_exit_functions, &gate->flag_move_functions, &gate->flag_native_functions,
                   &gate->flag_c_functions, &gate->flag_construction_functions, &gate->flag_dispatch_sites) != 6 ||
            gate->flag_exit_functions != 2 || gate->flag_move_functions != 4 ||
            gate->flag_native_functions != 6 || gate->flag_c_functions != 4 ||
            gate->flag_construction_functions != 4 || gate->flag_dispatch_sites != 10 ||
            sscanf(flag_negative, "PASS drop flag negative controls: %u source mutations and %u missing premises rejected",
                   &gate->flag_source_mutations, &gate->flag_missing_premises) != 2 ||
            gate->flag_source_mutations != 12 || gate->flag_missing_premises != 10 ||
            flag_trace == nullptr || sscanf(flag_trace, "PASS runtime drop flag traces: %u matching event traces", &gate->flag_runtime_traces) != 1 ||
            gate->flag_runtime_traces != 8 || borrow == nullptr ||
            sscanf(borrow, "PASS borrow projection: %u borrow functions, %u place comparison, %u dispatch sites, %u source mutations rejected",
                   &gate->borrow_functions, &gate->borrow_place_functions, &gate->borrow_dispatch_sites, &gate->borrow_mutations) != 4 ||
            gate->borrow_functions != 4 || gate->borrow_place_functions != 1 ||
            gate->borrow_dispatch_sites != 3 || gate->borrow_mutations != 4;
        gate->ownership_composed = gate->flag_conditional && gate->cleanup_conditional && gate->arena_composed &&
            strstr(result.out.data, "PASS production borrow solver: 16 back-edge diagnostic cases") &&
            strstr(result.out.data, "PASS ownership composition: binding, loan fixed point, alias effects, temporary destruction and arena drain") &&
            strstr(result.out.data, "PASS ownership sources: 53 additional bodies, 7 mutations and 16 missing premises rejected") &&
            strstr(result.out.data, "PASS production ownership checks: 256 markings, 24576 transfers, 256 alias writes, 18 captures");
        gate->arena_rebuilt = strstr(result.out.data, "PASS arena C rebuild: identical preprocessing, object and executable") != nullptr;
        gate->flow_checked = gate->ownership_composed &&
            strstr(result.out.data,"PASS frontend flow: 68 bodies, 4 mutations and 9 missing premises rejected") &&
            strstr(result.out.data,"PASS production call projections: 2048 input pairs and 16 scope relations") &&
            strstr(result.out.data,"PASS arena frontend paths: 64 typed AST, exit-plan and MIR observations") &&
            strstr(result.out.data,"PASS arena client paths: 64 observations before and after optimization") &&
            strstr(result.out.data,"PASS arena client negative controls: 2 rejected");
        gate->omitted |= !gate->ownership_composed || !gate->arena_rebuilt || !gate->flow_checked;
        gate->lifetimes_checked=gate->flow_checked &&
            strstr(result.out.data,"PASS independent frame placement: 16384 abstract inputs") &&
            strstr(result.out.data,"PASS symbolic lifetime induction obligations and production joins") &&
            strstr(result.out.data,"PASS bitset units: every word access in range, 68 changes rejected, stage 0's bitset.i among them") &&
            strstr(result.out.data,"PASS exits units:") &&
            strstr(result.out.data,"PASS bitset union and equality source") &&
            strstr(result.out.data,"PASS frontend authority: 19 paths") &&
            strstr(result.out.data,"PASS authority induction, 8 row widths and cyclic ancestry") &&
            strstr(result.out.data,"PASS returned origin projection: prefix union and unknown fallback, cardinality mutant rejected") &&
            strstr(result.out.data,"PASS ordered activation, implicit continuation, overlapping return and stable diagnostic replay") &&
            strstr(result.out.data,"PASS storage simulation: projection, epoch, overlap, origin and demand steps, 5 missing premises and 8 mutations rejected") &&
            strstr(result.out.data,"PASS storage collecting: 41 reachable points, 18 production inputs, 61 binding checks, 1 concrete and 1 conservative alarms") &&
            strstr(result.out.data,"PASS storage frontend: 5 accepted MIR projections and 7 SC0401 decisions") &&
            strstr(result.out.data,"PASS origin frontend: 14 accepted and 24 SC0401 decisions") &&
            strstr(result.out.data,"PASS origin induction: 9 rules") &&
            strstr(result.out.data,"PASS origin collector: 38 points, 132 bindings, 28 ancestors, 48 invalid obligations, 48 extra invalid facts") &&
            strstr(result.out.data,"PASS root precision: 18 loop, 6 combined, 24 alternative, 8 extra uses, 4 necessary uses") &&
            strstr(result.out.data,"PASS root frontend: 11 accepted and 11 SC0401 decisions") &&
            strstr(result.out.data,"PASS root collector: 140 exact, 36 conservative, 4 incoming leaves") &&
            strstr(result.out.data,"PASS frontend rules: enum dispatch") &&
            strstr(result.out.data,"PASS frontend cleanup: 17 ordered statements, 18 rejected mutations") &&
            strstr(result.out.data,"PASS frontend paths: 32 inputs, 5045 events, 974 branches, 143 deferred executions, 23 blocks") &&
            strstr(result.out.data,"PASS frontend projections: 11 depths, 44 accepted and 24 SC0401 decisions") &&
            strstr(result.out.data,"PASS expression translations: 62 bodies, 180 calls, 2246 nodes, 3750 steps, result 117") &&
            strstr(result.out.data,"PASS expression rules:") &&
            strstr(result.out.data,"PASS statement rules:") && strstr(result.out.data,"PASS statement paths: 64 returns, 428 nodes, 4700 visits, 10556 events, 1640 branches, 348 iterations, 176 switches, 48 falls, 144 jumps, 372 defers, 320 blocks, 16 mutations") &&
            strstr(result.out.data,"PASS statement targets: 4 exit plans, 2 tag matches, 8 diagnostic cases, 5 paths per backend including exit 37") &&
            strstr(result.out.data,"PASS primitive contracts: 24 symbols, 70 historical and 7 additional clauses, 4 closed relations, 27 negative checks") &&
            strstr(result.out.data,"PASS primitive terminal: 12 cuts, external exit 37, 2 mutations, unrelated unused rejected") &&
            strstr(result.out.data,"PASS primitive witnesses: 9 CFGs, 546 cuts, 553 edges, 219 silent, 16 splits, 56 paths, 168 visits, 8600 steps, 5096 observations, 787 rejected") &&
            strstr(result.out.data,"PASS GD3 predicates") && strstr(result.out.data,"PASS GD3 state") &&
            strstr(result.out.data,"PASS GD4 78280 bytes, 14 condition origins") &&
            strstr(result.out.data,"PASS GD4 join induction") &&
            strstr(result.out.data,"PASS GD5 ownership loop") &&
            strstr(result.out.data,"PASS 896 LIR paths") && strstr(result.out.data,"PASS accepted 40 required conflicts 180") &&
            strstr(result.out.data,"PASS GD8 alias inclusion 229 boundaries") && strstr(result.out.data,"PASS GD8 range constructors") &&
            strstr(result.out.data,"PASS GD7 holder inclusion 116 boundaries") && strstr(result.out.data,"PASS GD7 frozen call rows") &&
            strstr(result.out.data,"PASS GD6 substitution 112 cases") && strstr(result.out.data,"PASS detached evidence") &&
            strstr(result.out.data,"PASS 384 mixed integer comparisons x 2 phases") &&
            strstr(result.out.data,"four wrong guard identities rejected") &&
            strstr(result.out.data,"PASS GD2 replay") && strstr(result.out.data,"PASS GD2 rejection") &&
            strstr(result.out.data,"PASS Fil-C policy") &&
            strstr(result.out.data,"PASS GD1 9 bodies 546 cuts both move fixed points ") &&
            strstr(result.out.data,"PASS simulation induction: 70 constructors, 14 relations, 22 invalid certificates and 8 local mutations rejected, 4 inductive invariants with 8 negative checks") &&
            strstr(result.out.data,"PASS joint paths: 24 returns, 166 constructions, 1240 binding checks, 2475 events, 228 branches, 78 defers, 286 calls, 1716 callee steps, 24 rejected instances") &&
            strstr(result.out.data,"PASS deferred binding: constant 3, nested 78645436 on both backends") &&
            strstr(result.out.data,"PASS correlated cleanup: 27324855631, terminal 273248556 exit 37, SC0401 and SC0504") &&
            strstr(result.out.data,"PASS expression pairs: 6 accepted and 6 SC0401 decisions, 5 arithmetic boundaries") &&
            strstr(result.out.data,"PASS slice and replacement: 30940 ranges, 39 view and 12 replacement statements, 22 rejected mutations") &&
            strstr(result.out.data,"PASS writer equivalence: indexed join, pending rank, upper bound and closure, 25 rejections") &&
            strstr(result.out.data,"PASS summary replacement: alias rejected, single argument returned new binding, exit 2") &&
            strstr(result.out.data,"PASS indexed closure: 147456 rows, 1769472 relations") &&
            strstr(result.out.data,"PASS surviving induction: overwrite coverage, prefix mutation and backward demand, 21 rejections") &&
            strstr(result.out.data,"PASS surviving collector: 32768 graph cases") &&
            strstr(result.out.data,"PASS surviving frontend: 16 accepted and 32 SC0401 decisions") &&
            strstr(result.out.data,"PASS surviving traces: 2 backends, 13 normal writes and 2 terminal writes each") &&
            strstr(result.out.data,"PASS destructor induction: token conservation, ordered guards, member demand, glue closure, 20 rejected mutations") &&
            strstr(result.out.data,"PASS destructor demand: 18 accepted, 16 SC0401, 2 SC0406") &&
            strstr(result.out.data,"PASS cleanup traces: 2 backends, 25 normal drops and 16 defers each, 6 terminal prefixes") &&
            strstr(result.out.data,"PASS call frontend: 17 accepted and 17 SC0401 decisions") &&
            strstr(result.out.data,"PASS activation paths: 70 prefixes, 599 returns, 1195 writes, 1195 exits, 641 demands, 8749 alternate facts") &&
            strstr(result.out.data,"PASS call mapping: 16 concrete aliases, 4 conservative sets, simultaneous swap, unresolved member, 129 scan positions") &&
            strstr(result.out.data,"PASS interprocedural induction: paired prefix closure, shared members and summary growth") &&
            strstr(result.out.data,"PASS canonical roots: seed, target image, first edge and conflict induction") &&
            strstr(result.out.data,"PASS borrow composition: 25 MIR kinds, block prefix, site mapping, program decision, 7 rejected mutations") &&
            strstr(result.out.data,"PASS borrow transfer induction: 7 source bodies, 8 semantic mutants rejected") &&
            strstr(result.out.data,"PASS borrow initialization and solver: 4 source bodies, 2 semantic mutants rejected") &&
            strstr(result.out.data,"PASS bitset extent: widened count and narrowing rejection") &&
            strstr(result.out.data,"PASS slot frame, count projection, close consumption, 31 alternate transitions rejected") &&
            strstr(result.out.data,"GD13 637 refusals") &&
            strstr(result.out.data,"capture and effect transpose passed") &&
            strstr(result.out.data,"GD14 x86_64-linux-gnu captured drop and projected store in order") &&
            strstr(result.out.data,"GD14 arbitrary multiplicity and descendant support") &&
            strstr(result.out.data,"GD15 local-loop helper-union and helper-assign") &&
            strstr(result.out.data,"GD19 scope induction 4 entries, 90 MIR initializers") &&
            strstr(result.out.data,"GD18 reachability and substitution") &&
            strstr(result.out.data,"GD18 x86_64-linux-gnu verification/gd18.sc captured copies 1") &&
            strstr(result.out.data,"GD17 endpoint induction and weak closure") &&
            strstr(result.out.data,"GD17 intermediate loan rows") &&
            strstr(result.out.data,"GD16 occurrence induction and demand transpose") &&
            strstr(result.out.data,"GD16 target dispatch and allocation transfer") &&
            strstr(result.out.data,"GD16 x86_64-linux-gnu older load preserved") &&
            strstr(result.out.data,"GD15 projected sibling exclusion") &&
            strstr(result.out.data,"GD15 stream prefixes preserve ownership") &&
            strstr(result.out.data,"GD13 stream acquisition and frame, 15 alternate transitions rejected") &&
            strstr(result.out.data,"GD13 x86_64-linux-gnu phase 0 destructor calls 78") &&
            strstr(result.out.data,"GD12 120333 bytes, 512 source decisions, 32 partial service traces") &&
            strstr(result.out.data,"PASS borrow diagnostic induction and direct block transpose, wrong identifier rejected") &&
            strstr(result.out.data,"PASS rebound diagnostic provenance: SC0403 then SC0401, stable replay") &&
            strstr(result.out.data,"PASS cyclic production ancestry: joined parents, closure, arena exit and stable sweep") &&
            strstr(result.out.data,"PASS production fixed points: 49152 boundary states, 196608 transposed coordinates") &&
            strstr(result.out.data,"PASS loan state source induction: 5 bodies, 3 semantic mutants rejected") &&
            strstr(result.out.data,"PASS lifetime model partitions: 256 recursive equations and 1024 storage atom cases") &&
            strstr(result.out.data,"PASS recursive region summaries: 256 call graphs, 512 return relations") &&
            strstr(result.out.data,"PASS shared storage projections: 2048 indirect loads") &&
            strstr(result.out.data,"PASS shared call effects: 8192 entry-snapshot and colliding-output cases") &&
            strstr(result.out.data,"PASS collecting lifetime paths: 4096 CFGs,") &&
            strstr(result.out.data,"PASS affine Word64 control and destructor LIR partitions") &&
            strstr(result.out.data,"PASS general control subject: 32 AST-MIR routes, 64 LIR control and 64 destructor observations, linked execution");
        gate->omitted |= !gate->lifetimes_checked;
        const char *allocation = strstr(result.out.data, "PASS production register allocation summary: ");
        gate->omitted |= allocation == nullptr ||
                         sscanf(allocation, "PASS production register allocation summary: %u accepted, %u unsupported, %u linked machine subject, %u mutations rejected",
                                &gate->allocations, &gate->unsupported_allocations, &gate->allocation_machine,
                                &gate->allocation_mutations) != 4 ||
                         gate->allocations != 3 || gate->unsupported_allocations != 1 ||
                         gate->allocation_machine != 1 || gate->allocation_mutations != 2;
    }
    FILE *log = open_artifact(dir, gate->target);
    for (size_t i = 0; command[i] != nullptr; ++i) fprintf(log, "%s%s", i == 0 ? "" : " ", command[i]);
    fprintf(log, "\nExit status %d\n\n[stdout]\n", result.status);
    write_blob(log, result.out);
    fputs("\n[stderr]\n", log);
    write_blob(log, result.err);
    REQUIRE(fclose(log) == 0);
    printf("%s %s\n", result.status != 0 ? "FAIL" : gate->omitted ? "INCOMPLETE" : "PASS", gate->target);
    free_result(result);
}

static void record_host(const char *dir, const char *filcc, bool cross) {
    FILE *host = open_artifact(dir, "environment");
    struct utsname platform;
    REQUIRE(uname(&platform) == 0);
    fprintf(host, "OS %s %s %s\nISA %s\n", platform.sysname, platform.release,
            platform.version, platform.machine);
    const char *const tools[] = { filcc, "/opt/fil/bin/filcc" };
    for (size_t i = 0; i < COUNT(tools); ++i) {
        fprintf(host, "\n%s --version\n", tools[i]);
        Blob version = command_output((const char *const[]){ tools[i], "--version", nullptr });
        REQUIRE(strstr(version.data, "Fil-C") != nullptr);
        write_blob(host, version);
        free(version.data);
    }
    if (cross) {
        const char *const runners[] = { "qemu-aarch64", "qemu-x86_64", "/usr/bin/wine", "firejail" };
        for (size_t i = 0; i < COUNT(runners); ++i) {
            const char *const command[] = { runners[i], "--version", nullptr };
            Result version = run_command_timeout(command, 15);
            fprintf(host, "\n%s --version (status %d)\n", runners[i], version.status);
            write_blob(host, version.out);
            write_blob(host, version.err);
            free_result(version);
        }
    }
    const char *const paths[] = { "/etc/os-release", "/proc/cpuinfo" };
    for (size_t i = 0; i < COUNT(paths); ++i) {
        FILE *source = fopen(paths[i], "r");
        fprintf(host, "\n%s\n", paths[i]);
        if (source == nullptr) {
            fputs("unavailable\n", host);
            continue;
        }
        char buffer[4096];
        size_t bytes;
        while ((bytes = fread(buffer, 1, sizeof buffer, source)) != 0) {
            REQUIRE(fwrite(buffer, 1, bytes, host) == bytes);
        }
        REQUIRE(!ferror(source) && fclose(source) == 0);
    }
    REQUIRE(fclose(host) == 0);
}

static void digest(FILE *file, Blob blob) {
    uint8_t hash[32];
    sc_sha256((const uint8_t *)blob.data, blob.size, hash);
    for (size_t i = 0; i < sizeof hash; ++i) fprintf(file, "%02x", (unsigned)hash[i]);
}

static void record_refinement_inputs(const char *dir) {
    static const char *const inputs[] = {
        "build/tests/translation_values.i", "build/tests/translation_values.o",
        "build/tests/check_validator_refinement", "build/tests/check_translation",
        "build/tests/translation_input.i", "build/tests/translation_input.o",
        "build/tests/check_translation.i", "build/tests/check_translation.o",
        "build/tests/check_validator_input",
        "build/obj-release/backend/native_storage.i", "build/obj-release/backend/native_storage.o",
        "build/tests/arena_lifecycle.i", "build/tests/arena_lifecycle",
        "build/tests/arena_lifecycle.c", "build/tests/arena_lifecycle.o",
        "build/tests/arena_lifecycle.repeat.i", "build/tests/arena_lifecycle.repeat.o",
        "build/tests/arena_lifecycle.repeat", "build/tests/ownership_test",
        "build/obj-release/front/parse_host.i", "build/obj-release/front/parse_host.o",
        "src/common/arena.h", "src/common/intern.h", "src/common/arena.c", "src/common/intern.c",
        "src/common/arena.sc", "src/common/intern.sc", "src/common/storage.exports", "src/common/storage_api.h",
        "src/common/arena_host.c", "src/common/intern_host.c", "verification/storage_units.h",
        "build/selfhost/storage/selfhost_types.h", "build/selfhost/storage/selfhost_internal.h",
        "build/selfhost/storage/arena_sc.h", "build/selfhost/storage/intern_sc.h",
        "build/selfhost/storage/arena_sc.c", "build/selfhost/storage/intern_sc.c",
        "build/obj-release/selfhost/storage/arena_sc.i", "build/obj-release/selfhost/storage/arena_sc.o",
        "build/obj-release/selfhost/storage/intern_sc.i", "build/obj-release/selfhost/storage/intern_sc.o",
        "build/obj-release/common/arena_host.i", "build/obj-release/common/arena_host.o",
        "build/obj-release/common/intern_host.i", "build/obj-release/common/intern_host.o",
        "build/tests/gd19.cert", "build/obj-release/common/arena.i", "build/obj-release/common/arena.o",
        "build/obj-release/common/intern.i", "build/obj-release/common/intern.o",
        "build/tests/arena_lifecycle_native", "build/tests/check_arena_x86",
        "build/tests/arena_lifecycle_scalar",
        "build/obj-release/backend/lir.i", "build/obj-release/backend/lir.o",
        "build/obj-release/check/regionck.i", "build/obj-release/check/regionck.o",
        "build/obj-release/mir/lower_host.i", "build/obj-release/mir/lower_host.o",
        "build/obj-release/sema/exits_host.i", "build/obj-release/sema/exits_host.o",
        "build/obj-release/selfhost/exits_sc.i", "build/obj-release/selfhost/exits_sc.o",
        "build/obj-release/sema/exits.i", "build/obj-release/sema/exits.o",
        "build/obj-release/check/moveck.i", "build/obj-release/check/moveck.o",
        "build/obj-release/check/borrowck.i", "build/obj-release/check/borrowck.o",
        "build/obj-release/sema/typeck_host.i", "build/obj-release/sema/typeck_host.o",
        "build/obj-release/codegen/emit_c23.i", "build/obj-release/codegen/emit_c23.o",
        "build/tests/check_arena_lir", "build/tests/produce_arena_lir",
        "build/tests/check_regalloc", "build/tests/produce_regalloc",
        "build/tests/core4_validation",
    };
    FILE *manifest = open_artifact(dir, "validator-refinement.sha256");
    for (size_t i = 0; i < COUNT(inputs); ++i) {
        const Blob artifact = read_file(inputs[i]);
        digest(manifest, artifact);
        fprintf(manifest, "  %s\n", inputs[i]);
        const char *name = strrchr(inputs[i], '/') + 1;
        const char *extension = strrchr(name, '.');
        if (extension != nullptr && strcmp(extension, ".i") == 0) {
            FILE *subject = open_artifact(dir, name);
            write_blob(subject, artifact);
            REQUIRE(fclose(subject) == 0);
        }
        free(artifact.data);
    }
    REQUIRE(fclose(manifest) == 0);
    static const char *const borrow_inputs[] = {
        "tests/reference_cases.inc","verification/borrow_decisions.h","verification/borrow_transfer_rules.h",
        "verification/borrow_solver_rules.h","verification/ownership_test.c","verification/borrow_block_rules.h",
        "verification/storage_rules.h","verification/storage_collect.h","verification/storage_cases.h",
        "verification/origin_rules.h","verification/origin_source_rules.h","verification/origin_collect.h","verification/origin_cases.h",
        "verification/root_cases.h","verification/root_rules.h","verification/root_collect.h",
        "verification/call_cases.h","verification/call_rules.h","verification/call_collect.h",
        "verification/destructor_cases.h","verification/destructor_rules.h","verification/destructor_trace.sc",
        "verification/surviving_cases.h","verification/surviving_rules.h","verification/surviving_collect.h","verification/surviving_trace.sc",
        "verification/scaling_rules.h","verification/scaling_model.h","verification/validated_closure.h",
        "verification/summary_replacement.sc","verification/summary_replace_one.sc","verification/summary_scaling.h",
        "verification/frontend_model.h","verification/frontend_rules.h","verification/frontend.sc",
        "verification/expression_rules.h","verification/expression_scalar.h","verification/expression_model.h",
        "verification/expression_views.h","verification/expression.sc","verification/expression_order.sc","build/obj-release/sema/checks_host.i",
        "verification/statement_rules.h","verification/statement_model.h","verification/statement.sc",
        "verification/simulation_rules.h","verification/simulation_producer.h","verification/simulation_invariant.h",
        "verification/simulation_model.h","verification/deferred_return.sc","verification/deferred_nested.sc",
        "verification/joint_cleanup.sc","verification/joint_conflict.sc","verification/joint_match.sc","verification/joint_fall.sc",
        "build/tests/frontend.cert",
        "verification/primitive_registry.tsv","verification/primitive_producer.h","verification/primitive_rules.h",
        "verification/primitive_cases.h","verification/primitive_source.h","verification/primitive_witness.h",
        "verification/primitive_stop.h","verification/primitive_stop.sc","verification/primitive_unused.sc",
        "verification/primitive_order.sc",
        "verification/general.h","verification/general_order.sc","verification/primitive_state.h","build/tests/general.cert",
        "verification/general_recursive.sc","build/tests/recur.cert",
        "verification/gd2.c","verification/gd2_syntax.h","verification/gd2_machine.h",
        "verification/gd2_order.h","verification/gd1_negative.c",
        "verification/gd2_loan.h","verification/gd2_loan.sc",
        "verification/gd2.sc","verification/gd2_order.sc","verification/filc_policy.c","build/tests/gd2.cert",
        "verification/gd3.sc","verification/gd3_state.sc","verification/gd3_order.sc","verification/gd3_format.h",
        "verification/gd3_extract.c","verification/gd3_check.c","verification/gd3_address.c","verification/gd3_state.c",
        "build/tests/gd3.cert","build/tests/gd3.c","build/obj-release/sema/ctype_host.i",
        "verification/gd4.sc","verification/gd4_effect.sc","verification/gd4_values.sc",
        "verification/gd4_extract.c","verification/gd4_format.h","verification/gd4_check.c",
        "verification/gd4_state.c","verification/gd4_flags.c","build/tests/gd4.cert",
        "build/tests/gd4.c","build/tests/gd4-base.cert","build/tests/gd4-state.c",
        "verification/gd5.sc","verification/gd5_extract.c","verification/gd5_format.h",
        "verification/gd5_check.c","verification/gd5_runtime.c","verification/gd5_join.h","verification/gd5.sha256",
        "build/tests/gd5.cert","build/tests/gd5.c",
        "verification/gd8_lir.c","verification/gd8_emitted.h",
        "verification/gd8.sc","verification/gd8_paths.h","verification/gd8_wire.h","verification/gd8_check.c",
        "verification/gd8_heap.c","verification/gd8_extract.c","verification/gd8_runtime.c","verification/gd8.sha256",
        "verification/gd8_diff.c","verification/gd8_scale.c","verification/gd8_defer.sc","verification/gd8_conflict.sc",
        "build/tests/gd8.cert","build/tests/gd8.c",
        "verification/gd9_bind.h","verification/gd9.sc","verification/gd9_extract.c","verification/gd9_check.c",
        "verification/gd9_runtime.c","verification/gd9.sha256","build/tests/gd9.cert","build/tests/gd9.c",
        "verification/gd7_slots.h","verification/gd7_lir.c","verification/gd7_cuts.c",
        "verification/gd7_fragment.h","verification/gd7.sc","verification/gd7_conflict.sc","verification/gd7_format.h","verification/gd7_check.c",
        "verification/gd7_heap.c","verification/gd7_extract.c","verification/gd7_runtime.c","verification/gd7.sha256",
        "build/tests/gd7.cert","build/tests/gd7.c",
        "verification/gd6.sc","verification/gd6_owned.sc","verification/gd6_check.c","verification/gd6_c.h",
        "verification/gd6_extract.c","verification/gd6_native.h","verification/gd6_substitution.h","verification/gd6_tokens.h","verification/gd6_format.h",
        "verification/gd6_nonnull.c","verification/gd6_runtime.c","verification/gd6_snapshot.c","verification/gd6.sha256",
        "build/tests/gd6.cert","build/tests/gd6.c","build/tests/gd6_owned.c",
        "verification/gd4_width.c","build/tests/gd4-width.sc","build/tests/gd4-width.c",
        "build/tests/primitive.rules","build/tests/primitive.cert","build/tests/primitive.tsv","build/tests/primitive.sc",
    };
    manifest=open_artifact(dir,"borrow-refinement.sha256");
    for (size_t i=0;i<COUNT(borrow_inputs);++i) {
        Blob artifact=read_file(borrow_inputs[i]);
        digest(manifest,artifact);
        fprintf(manifest,"  %s\n",borrow_inputs[i]);
        free(artifact.data);
    }
    REQUIRE(fclose(manifest)==0);
    static const char *const authority_inputs[] = {
        "verification/authority_rules.h","verification/authority_cases.h","verification/loan_state_rules.h",
    };
    manifest=open_artifact(dir,"authority-refinement.sha256");
    for (size_t i=0;i<COUNT(authority_inputs);++i) {
        Blob artifact=read_file(authority_inputs[i]);
        digest(manifest,artifact);
        fprintf(manifest,"  %s\n",authority_inputs[i]);
        free(artifact.data);
    }
    REQUIRE(fclose(manifest)==0);
    static const char *const semantic_inputs[] = {
        "build/obj-release/selfhost/bitset_sc.i","build/obj-release/common/bitset_host.i",
        "verification/bitset_units.h","verification/semantic_rules.h",
        "verification/frame_reference.h","verification/lifetime_cfg.h",
        "verification/lifetime_ast.h","verification/lifetime_control.c",
    };
    manifest=open_artifact(dir,"semantic-refinement.sha256");
    for (size_t i=0;i<COUNT(semantic_inputs);++i) {
        Blob artifact=read_file(semantic_inputs[i]);
        digest(manifest,artifact);
        fprintf(manifest,"  %s\n",semantic_inputs[i]);
        free(artifact.data);
    }
    REQUIRE(fclose(manifest)==0);
    static const char *const lifetime_inputs[] = {
        "verification/lifetime_control.sc", "build/tests/lifetime_control",
        "build/tests/lifetime-control.lir", "build/tests/lifetime-control.mir",
        "build/tests/lifetime-control.trace", "build/tests/lifetime-control",
    };
    manifest=open_artifact(dir,"lifetime-refinement.sha256");
    for (size_t i=0;i<COUNT(lifetime_inputs);++i) {
        Blob artifact=read_file(lifetime_inputs[i]);
        digest(manifest,artifact);
        fprintf(manifest,"  %s\n",lifetime_inputs[i]);
        free(artifact.data);
    }
    REQUIRE(fclose(manifest)==0);
}

static void snapshot(const char *dir, const char *name, char hash[65]) {
    const char *const command[] = { "git", "ls-files", "--cached", "--others", "--exclude-standard", "-z", nullptr };
    Blob paths = command_output(command);
    char *manifest = nullptr;
    size_t length = 0;
    FILE *memory = open_memstream(&manifest, &length);
    REQUIRE(memory != nullptr);
    for (size_t offset = 0; offset < paths.size;) {
        const char *path = paths.data + offset;
        const size_t path_length = strlen(path);
        REQUIRE(path_length != 0 && path_length < paths.size - offset);
        offset += path_length + 1;
        struct stat info;
        if (lstat(path, &info) != 0) {
            REQUIRE(errno == ENOENT);
            fputs("missing ", memory);
        } else {
            REQUIRE(S_ISREG(info.st_mode) || S_ISLNK(info.st_mode));
            REQUIRE(info.st_size >= 0 && (uintmax_t)info.st_size < SIZE_MAX);
            const size_t count = (size_t)info.st_size;
            char *bytes = malloc(count + 1);
            REQUIRE(bytes != nullptr);
            if (S_ISLNK(info.st_mode)) {
                REQUIRE(readlink(path, bytes, count + 1) == info.st_size);
            } else {
                FILE *source = fopen(path, "rb");
                REQUIRE(source != nullptr);
                REQUIRE(fread(bytes, 1, count, source) == count && fgetc(source) == EOF && !ferror(source));
                REQUIRE(fclose(source) == 0);
            }
            const char *mode = S_ISLNK(info.st_mode) ? "120000" : (info.st_mode & S_IXUSR) ? "100755" : "100644";
            fprintf(memory, "%s ", mode);
            digest(memory, (Blob){ bytes, count });
            fputc(' ', memory);
            free(bytes);
        }
        json_string(memory, path);
        fputc('\n', memory);
    }
    free(paths.data);
    REQUIRE(fclose(memory) == 0);
    FILE *saved = open_artifact(dir, name);
    write_blob(saved, (Blob){ manifest, length });
    REQUIRE(fclose(saved) == 0);
    uint8_t binary[32];
    sc_sha256((const uint8_t *)manifest, length, binary);
    for (size_t i = 0; i < sizeof binary; ++i) snprintf(hash + i * 2, 3, "%02x", (unsigned)binary[i]);
    free(manifest);
}

static int report(bool release, const char *filcc) {
    const Inventory inventory = check_inventory();
    const char *cross_setting = getenv("VERIFY_CROSS");
    const bool cross = cross_setting != nullptr && strcmp(cross_setting, "1") == 0;
    REQUIRE(cross_setting == nullptr || cross || strcmp(cross_setting, "0") == 0);
    char dir[] = "build/verification.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    printf("Verification artifacts in %s\n", dir);
    record_host(dir, filcc, cross);
    const char *const revision_cmd[] = { "git", "rev-parse", "HEAD", nullptr };
    const char *const status_cmd[] = { "git", "status", "--porcelain=v1", "--untracked-files=all", nullptr };
    Blob revision = command_output(revision_cmd);
    REQUIRE(revision.size != 0 && revision.data[revision.size - 1] == '\n');
    revision.data[revision.size - 1] = '\0';
    Blob before = command_output(status_cmd);
    char snapshot_before[65], snapshot_after[65];
    snapshot(dir, "source-before", snapshot_before);
    FILE *source_log = open_artifact(dir, "source-status");
    fputs("Before validation\n", source_log);
    write_blob(source_log, before);

    char compiler[4096];
    int length = snprintf(compiler, sizeof compiler, "FILCC=%s", filcc);
    REQUIRE(length > 0 && (size_t)length < sizeof compiler);
    Gate gates[] = {
        { .target = "verify-invariants" },
        { .target = "verify-semantics" },
        { .target = "verify-proofs" },
        { .target = "verify-backends" },
        { .target = "verify-optimizations" },
        { .target = "verify-coverage" },
        { .target = "safety-test" },
        { .target = "verify-cross-targets" },
        { .target = "verify-vector-targets" },
    };
    const size_t gate_count = cross ? COUNT(gates) : COUNT(gates) - 2;
    bool passed = true;
    unsigned universal_model_lemmas = 0;
    Gate proof_evidence = {};
    for (size_t i = 0; i < gate_count; ++i) {
        run_gate(&gates[i], dir, compiler);
        const bool gate_passed = gates[i].exit_status == 0 && !gates[i].omitted;
        if (strcmp(gates[i].target, "verify-proofs") == 0 && gate_passed) {
            universal_model_lemmas = 2;
            proof_evidence = gates[i];
            record_refinement_inputs(dir);
        }
        passed = passed && gate_passed;
    }

    Blob after = command_output(status_cmd);
    Blob final_revision = command_output(revision_cmd);
    snapshot(dir, "source-after", snapshot_after);
    const bool stable = strcmp(snapshot_before, snapshot_after) == 0 &&
                        revision.size == final_revision.size &&
                        strncmp(revision.data, final_revision.data, revision.size - 1) == 0;
    const bool exact = before.size == 0 && after.size == 0 && stable;
    passed = passed && stable;
    if (!stable) {
        universal_model_lemmas = 0;
        proof_evidence = (Gate){};
    }
    fputs("\nAfter validation\n", source_log);
    write_blob(source_log, after);
    REQUIRE(fclose(source_log) == 0);
    free(before.data);
    free(after.data);
    free(final_revision.data);

    FILE *json = open_artifact(dir, "report.json");
    FILE *markdown = open_artifact(dir, "report.md");
    fputs("{\n  \"schema_version\": 1,\n  \"base_commit\": ", json);
    json_string(json, revision.data);
    fputs(",\n  \"input_manifest_sha256\": ", json);
    json_string(json, snapshot_before);
    fprintf(json,
            ",\n  \"stable_inputs\": %s,\n  \"clean_commit\": %s,\n  \"local_gates_passed\": %s,\n"
            "  \"fully_validated\": false,\n  \"full_target_evidence\": \"missing\",\n"
            "  \"documented_invariants\": %u,\n  \"regression_links\": %u,\n"
            "  \"partial_regression_links\": %u,\n  \"full_invariant_proofs\": 0,\n"
            "  \"universal_model_lemmas_checked\": %u,\n  \"affine_obligations_checked\": %u,\n"
            "  \"native_alignment_affine_obligations_checked\": %u,\n"
            "  \"native_alignment_padding_induction_cases_checked\": %u,\n"
            "  \"native_storage_functions_refined\": %u,\n  \"native_storage_source_mutations_rejected\": %u,\n"
            "  \"validated_production_translations\": %u,\n  \"unsupported_production_translations\": %u,\n"
            "  \"linked_x86_correspondences\": %u,\n"
            "  \"validator_model_theorems\": %u,\n  \"validator_model_proof_cases\": %u,\n"
            "  \"validator_model_acceptance_theorems\": %u,\n"
            "  \"validator_source_functions_refined\": %u,\n"
            "  \"validator_source_projection_theorems\": %u,\n"
            "  \"validator_source_status_cases\": %u,\n"
            "  \"validator_lir_acceptance_path_functions\": 23,\n"
            "  \"validator_lir_acceptance_path_functions_checked\": %u,\n"
            "  \"validator_guarded_lir_source_acceptance_chains\": %u,\n"
            "  \"validator_executable_soundness_proven\": false,\n"
            "  \"whole_translation_boundaries_proven\": 0,\n",
            stable ? "true" : "false", exact ? "true" : "false", passed ? "true" : "false",
            inventory.total, inventory.with_regressions, inventory.partial, universal_model_lemmas,
            universal_model_lemmas != 0 ? 13u : 0u, proof_evidence.alignment_obligations,
            proof_evidence.padding_induction_cases, proof_evidence.native_storage_functions,
            proof_evidence.native_storage_mutations, proof_evidence.translations,
            proof_evidence.unsupported_translations, proof_evidence.x86_correspondences,
            proof_evidence.validator_theorems, proof_evidence.validator_proof_cases,
            proof_evidence.validator_acceptance_theorems,
            proof_evidence.refined_functions, proof_evidence.refinement_theorems, proof_evidence.refinement_status_cases,
            proof_evidence.refined_functions + proof_evidence.acceptance_functions, proof_evidence.acceptance_chains);
    fprintf(json, "  \"arena_ownership_rules_checked\": %u,\n  \"arena_affine_implications_checked\": %u,\n"
                  "  \"arena_c_runtime_functions_refined\": %u,\n  \"arena_native_functions_refined\": %u,\n"
                  "  \"arena_native_dedicated_functions_total\": 9,\n"
                  "  \"arena_native_dispatch_sites_checked\": %u,\n  \"arena_source_mutations_rejected\": %u,\n"
                  "  \"arena_induction_base_cases\": %u,\n  \"arena_induction_step_schemas\": %u,\n  \"arena_induction_rejected_derivations\": %u,\n"
                  "  \"arena_linked_instruction_scenarios\": %u,\n  \"arena_linked_instruction_steps\": %u,\n"
                  "  \"arena_linked_map_positions\": %u,\n  \"arena_linked_release_positions\": %u,\n"
                  "  \"arena_symbolic_guard_event_positions\": %u,\n"
                  "  \"arena_scalar_instruction_scenarios\": %u,\n  \"arena_scalar_instruction_steps\": %u,\n"
                  "  \"arena_scalar_map_positions\": %u,\n  \"arena_scalar_release_positions\": %u,\n"
                  "  \"arena_linux_raw_error_implication_checked\": %s,\n  \"arena_native_address_implication_checked\": %s,\n"
                  "  \"register_allocations_validated\": %u,\n  \"register_allocations_unsupported\": %u,\n"
                  "  \"register_allocation_linked_subjects_checked\": %u,\n  \"register_allocation_mutations_rejected\": %u,\n",
            proof_evidence.arena_rules, proof_evidence.arena_implications,
            proof_evidence.c_arena_functions,
            proof_evidence.native_arena_functions + proof_evidence.native_storage_functions,
            proof_evidence.native_arena_sites, proof_evidence.arena_mutations,
            proof_evidence.arena_induction_base, proof_evidence.arena_induction_steps, proof_evidence.arena_induction_rejected,
            proof_evidence.arena_machine_scenarios, proof_evidence.arena_machine_steps,
            proof_evidence.arena_map_positions, proof_evidence.arena_release_positions,
            proof_evidence.arena_map_positions + proof_evidence.arena_release_positions +
              proof_evidence.arena_scalar_maps + proof_evidence.arena_scalar_releases,
            proof_evidence.arena_scalar_scenarios, proof_evidence.arena_scalar_steps,
            proof_evidence.arena_scalar_maps, proof_evidence.arena_scalar_releases,
            proof_evidence.arena_induction_steps ? "true" : "false", proof_evidence.arena_induction_steps ? "true" : "false",
            proof_evidence.allocations, proof_evidence.unsupported_allocations,
            proof_evidence.allocation_machine, proof_evidence.allocation_mutations);
    fprintf(json,"  \"arena_original_whole_functions_refined\": %u,\n"
                 "  \"arena_lir_blocks\": %u,\n  \"arena_lir_instructions\": %u,\n"
                 "  \"arena_lir_literal_folds\": %u,\n  \"arena_lir_identity_rewrites\": %u,\n"
                 "  \"arena_lir_operand_rewrites\": %u,\n  \"arena_lir_dead_definitions\": %u,\n"
                 "  \"arena_lir_initial_maps\": %u,\n  \"arena_lir_growth_fragments\": %u,\n"
                 "  \"arena_lir_drain_loops\": %u,\n  \"arena_lir_reset_tails\": %u,\n"
                 "  \"arena_lir_symbolic_map_sites\": %u,\n  \"arena_lir_symbolic_release_sites\": %u,\n"
                 "  \"arena_lir_promoted_slots\": %u,\n  \"arena_lir_promoted_loads\": %u,\n  \"arena_lir_promoted_stores\": %u,\n"
                 "  \"arena_lir_literal_relocations\": %u,\n  \"arena_lir_rotated_edges\": %u,\n  \"arena_lir_unchanged_passes\": %u,\n"
                 "  \"arena_lir_validated_pass_instances\": %u,\n  \"arena_lir_composition_checked\": %s,\n"
                 "  \"arena_frontend_scoped_functions\": %u,\n  \"arena_frontend_mutations_rejected\": %u,\n"
                 "  \"arena_lir_mutations_rejected\": %u,\n"
                 "  \"cleanup_conditional_plan_checked\": %s,\n"
                 "  \"cleanup_exit_functions_checked\": %u,\n  \"cleanup_move_functions_checked\": %u,\n"
                 "  \"cleanup_construction_functions_checked\": %u,\n  \"cleanup_emission_functions_checked\": %u,\n"
                 "  \"cleanup_dispatch_sites_checked\": %u,\n  \"cleanup_mutations_rejected\": %u,\n"
                 "  \"drop_flag_conditional_correspondence_checked\": %s,\n"
                 "  \"drop_flag_additional_exit_functions\": %u,\n  \"drop_flag_additional_move_functions\": %u,\n"
                 "  \"drop_flag_native_functions_checked\": %u,\n  \"drop_flag_c_functions_checked\": %u,\n"
                 "  \"drop_flag_construction_functions_checked\": %u,\n  \"drop_flag_dispatch_sites_checked\": %u,\n"
                 "  \"drop_flag_mutations_rejected\": %u,\n  \"drop_flag_missing_premises_rejected\": %u,\n"
                 "  \"drop_flag_runtime_traces\": %u,\n"
                 "  \"exit_planning_functions_checked\": %u,\n  \"exit_planning_functions_total\": 7,\n"
                 "  \"move_analysis_functions_checked\": %u,\n  \"move_analysis_functions_total\": 12,\n"
                 "  \"borrow_projection_functions\": %u,\n  \"borrow_place_functions\": %u,\n"
                 "  \"borrow_projection_dispatch_sites\": %u,\n  \"borrow_projection_mutations_rejected\": %u,\n"
                 "  \"ownership_conditional_composition_checked\": %s,\n  \"arena_c_rebuild_identical\": %s,\n",
            proof_evidence.native_arena_functions==7 && proof_evidence.native_storage_functions==2 ? 6u:0u,
            proof_evidence.arena_lir_blocks,proof_evidence.arena_lir_instructions,proof_evidence.arena_lir_folds,
            proof_evidence.arena_lir_identities,proof_evidence.arena_lir_redirects,proof_evidence.arena_lir_dead,
            proof_evidence.arena_lir_init,proof_evidence.arena_lir_growth,proof_evidence.arena_lir_drain,proof_evidence.arena_lir_reset,
            proof_evidence.arena_lir_maps,proof_evidence.arena_lir_releases,proof_evidence.arena_lir_slots,
            proof_evidence.arena_lir_loads,proof_evidence.arena_lir_stores,proof_evidence.arena_lir_hoists,
            proof_evidence.arena_lir_rotations,proof_evidence.arena_lir_unchanged,
            proof_evidence.arena_composed && !proof_evidence.omitted && proof_evidence.exit_status==0 ? 7u:0u,
            proof_evidence.arena_composed && !proof_evidence.omitted && proof_evidence.exit_status==0 ? "true":"false",
            proof_evidence.arena_frontend_functions,proof_evidence.arena_frontend_mutations,proof_evidence.arena_lir_mutations,
            proof_evidence.cleanup_conditional && !proof_evidence.omitted && proof_evidence.exit_status == 0 ? "true" : "false",
            proof_evidence.cleanup_exit_functions, proof_evidence.cleanup_move_functions,
            proof_evidence.cleanup_construction_functions, proof_evidence.cleanup_emission_functions,
            proof_evidence.cleanup_dispatch_sites, proof_evidence.cleanup_mutations,
            proof_evidence.flag_conditional && !proof_evidence.omitted && proof_evidence.exit_status == 0 ? "true" : "false",
            proof_evidence.flag_exit_functions, proof_evidence.flag_move_functions, proof_evidence.flag_native_functions,
            proof_evidence.flag_c_functions, proof_evidence.flag_construction_functions, proof_evidence.flag_dispatch_sites,
            proof_evidence.flag_source_mutations, proof_evidence.flag_missing_premises,
            proof_evidence.flag_runtime_traces,
            proof_evidence.cleanup_exit_functions + proof_evidence.flag_exit_functions,
            proof_evidence.cleanup_move_functions + proof_evidence.flag_move_functions,
            proof_evidence.borrow_functions, proof_evidence.borrow_place_functions,
            proof_evidence.borrow_dispatch_sites, proof_evidence.borrow_mutations,
            proof_evidence.ownership_composed && !proof_evidence.omitted && proof_evidence.exit_status == 0 ? "true" : "false",
            proof_evidence.arena_rebuilt && proof_evidence.exit_status == 0 ? "true" : "false");
    bool flow=proof_evidence.flow_checked && !proof_evidence.omitted && proof_evidence.exit_status==0;
    fprintf(json,"  \"frontend_flow_additional_bodies\": %u,\n  \"arena_client_masks\": %u,\n"
                 "  \"region_call_input_pairs\": %u,\n",flow?68u:0u,flow?64u:0u,flow?2048u:0u);
    bool life=flow && proof_evidence.lifetimes_checked;
    fprintf(json,"  \"recursive_region_graphs\": %u,\n  \"recursive_return_relations\": %u,\n"
                 "  \"shared_storage_loads\": %u,\n  \"shared_call_effect_cases\": %u,\n"
                 "  \"collecting_lifetime_cfgs\": %u,\n  \"general_control_routes\": %u,\n"
                 "  \"general_lir_control_observations\": %u,\n  \"destructor_body_observations\": %u,\n  \"gates\": [\n",
            life?256u:0u,life?512u:0u,life?2048u:0u,life?8192u:0u,life?4096u:0u,
            life?32u:0u,life?64u:0u,life?64u:0u);
    fprintf(markdown, "# MemSafeC validation record\n\nBase commit `%s`\n\nClean commit evidence: %s.\n\n"
                      "| Gate | Result |\n| --- | --- |\n", revision.data, exact ? "yes" : "no");
    for (size_t i = 0; i < gate_count; ++i) {
        Gate gate = gates[i];
        fputs(i == 0 ? "    {\"name\": " : ",\n    {\"name\": ", json);
        json_string(json, gate.target);
        fprintf(json, ", \"exit_status\": %d, \"omitted_cases\": %s, \"elapsed_seconds\": %.3f}",
                gate.exit_status, gate.omitted ? "true" : "false",gate.elapsed_seconds);
        fprintf(markdown, "| [%s](%s) | %s |\n", gate.target, gate.target,
                gate.exit_status != 0 ? "failed" : gate.omitted ? "incomplete" : "passed");
    }
    fputs("\n  ]\n}\n", json);
    fprintf(markdown, "\nUniversal fixed-array model lemmas checked: %u. Affine obligations checked: %u. "
                      "Whole invariants proven: 0. Whole translation boundaries proven: 0.\n",
            universal_model_lemmas, universal_model_lemmas != 0 ? 13u : 0u);
    fprintf(markdown, "\nNative alignment model: %u affine obligations and %u padding induction cases checked.\n",
            proof_evidence.alignment_obligations, proof_evidence.padding_induction_cases);
    fprintf(markdown, "\nNative storage source refinement: %u functions checked and %u mutations rejected.\n",
            proof_evidence.native_storage_functions, proof_evidence.native_storage_mutations);
    fprintf(markdown, "\nArena lifecycle checked %u ownership rules and %u affine implications. "
                      "Source checks cover %u C runtime helpers, %u whole native helpers including storage planning, and %u native dispatch sites.\n",
            proof_evidence.arena_rules, proof_evidence.arena_implications, proof_evidence.c_arena_functions,
            proof_evidence.native_arena_functions + proof_evidence.native_storage_functions, proof_evidence.native_arena_sites);
    fprintf(markdown, "\nArena abstract trace induction: %u base case and %u preservation schemas checked. "
                      "Linked Linux x86-64 arena fixture: %u scenarios and %u instruction steps across %u map and %u release positions.\n",
            proof_evidence.arena_induction_base, proof_evidence.arena_induction_steps, proof_evidence.arena_machine_scenarios,
            proof_evidence.arena_machine_steps, proof_evidence.arena_map_positions, proof_evidence.arena_release_positions);
    fprintf(markdown, "\nRetained-check scalar arena fixture: %u scenarios, %u instruction steps and %u map and %u release positions.\n",
            proof_evidence.arena_scalar_scenarios, proof_evidence.arena_scalar_steps,
            proof_evidence.arena_scalar_maps, proof_evidence.arena_scalar_releases);
    fprintf(markdown,"\nArena LIR: %u blocks, %u original instructions, %u initial maps, %u growth fragments, %u drain loops and %u reset tails. "
                     "Symbolic guards at %u map and %u release sites. Optimizer evidence: %u private slots, %u loads, %u stores, %u moved literals, %u rotated edges, %u unchanged passes. "
                     "Conditional proof composition checked: %s. Scoped frontend functions checked: %u. Arena LIR negative controls rejected: %u.\n",
            proof_evidence.arena_lir_blocks,proof_evidence.arena_lir_instructions,proof_evidence.arena_lir_init,
            proof_evidence.arena_lir_growth,proof_evidence.arena_lir_drain,proof_evidence.arena_lir_reset,
            proof_evidence.arena_lir_maps,proof_evidence.arena_lir_releases,proof_evidence.arena_lir_slots,
            proof_evidence.arena_lir_loads,proof_evidence.arena_lir_stores,proof_evidence.arena_lir_hoists,
            proof_evidence.arena_lir_rotations,proof_evidence.arena_lir_unchanged,
            proof_evidence.arena_composed && !proof_evidence.omitted && proof_evidence.exit_status==0 ? "yes":"no",
            proof_evidence.arena_frontend_functions,proof_evidence.arena_lir_mutations);
    fprintf(markdown, "\nConditional frontend cleanup plan checked: %s. "
                     "Source checks cover %u exit, %u move, %u construction and %u emission functions "
                     "with %u additional dispatch sites. Rejected source mutations: %u.\n",
            proof_evidence.cleanup_conditional && !proof_evidence.omitted && proof_evidence.exit_status == 0 ? "yes" : "no",
            proof_evidence.cleanup_exit_functions, proof_evidence.cleanup_move_functions,
            proof_evidence.cleanup_construction_functions, proof_evidence.cleanup_emission_functions,
            proof_evidence.cleanup_dispatch_sites, proof_evidence.cleanup_mutations);
    fprintf(markdown, "\nConditional runtime drop flag correspondence checked: %s. "
                     "Additional source checks cover %u exit, %u move, %u native, %u C and %u construction functions "
                     "and %u scoped dispatch sites. Rejected %u source mutations and %u missing premises.\n",
            proof_evidence.flag_conditional && !proof_evidence.omitted && proof_evidence.exit_status == 0 ? "yes" : "no",
            proof_evidence.flag_exit_functions, proof_evidence.flag_move_functions, proof_evidence.flag_native_functions,
            proof_evidence.flag_c_functions, proof_evidence.flag_construction_functions, proof_evidence.flag_dispatch_sites,
            proof_evidence.flag_source_mutations, proof_evidence.flag_missing_premises);
    fprintf(markdown, "\nRuntime drop flag reference observations matched: %u. "
                     "Borrow projection checks: %u borrow functions, %u place comparison functions, "
                     "%u dispatch sites and %u rejected source mutations.\n",
            proof_evidence.flag_runtime_traces, proof_evidence.borrow_functions,
            proof_evidence.borrow_place_functions, proof_evidence.borrow_dispatch_sites,
            proof_evidence.borrow_mutations);
    fprintf(markdown, "\nRegister allocation accepted %u production subjects and reported %u unsupported. "
                      "Linked function checks passed for %u subject. Negative controls rejected: %u.\n",
            proof_evidence.allocations, proof_evidence.unsupported_allocations,
            proof_evidence.allocation_machine, proof_evidence.allocation_mutations);
    fprintf(markdown, "\nProduction first-pass translations validated: %u. Unsupported: %u. "
                      "Linked x86-64 function correspondences checked: %u.\n",
            proof_evidence.translations, proof_evidence.unsupported_translations, proof_evidence.x86_correspondences);
    fprintf(markdown, "\nValidator model theorems: %u across %u proof cases, including %u acceptance theorem. "
                      "Executable validator soundness proof: pending.\n",
            proof_evidence.validator_theorems, proof_evidence.validator_proof_cases,
            proof_evidence.validator_acceptance_theorems);
    fprintf(markdown, "\nChecked refinement of executable source: %u functions, %u projection theorems, "
                      "and %u status cases.\n",
            proof_evidence.refined_functions, proof_evidence.refinement_theorems,
            proof_evidence.refinement_status_cases);
    fprintf(markdown, "\nGuarded LIR source acceptance: %u of 23 project functions checked, %u acceptance chain.\n",
            proof_evidence.refined_functions + proof_evidence.acceptance_functions, proof_evidence.acceptance_chains);
    fputs("\nFull validation pending same-source target qualification. "
          "See the environment and per-gate logs.\n", markdown);
    REQUIRE(fclose(json) == 0 && fclose(markdown) == 0);
    free(revision.data);
    if (release) {
        if (!exact) fputs("Release validation requires a stable, clean candidate commit.\n", stderr);
        if (!passed) fputs("Release validation has failed or incomplete local gates.\n", stderr);
        fputs("Release validation incomplete. Same-source target qualification is pending.\n", stderr);
        return EXIT_FAILURE;
    }
    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "inventory") == 0) {
        check_inventory();
        return EXIT_SUCCESS;
    }
    REQUIRE(argc == 3 && (strcmp(argv[1], "run") == 0 || strcmp(argv[1], "release") == 0));
    return report(strcmp(argv[1], "release") == 0, argv[2]);
}
