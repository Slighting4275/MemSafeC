#include "driver/frontend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "GD14 event obligation at line %d\n", __LINE__); exit(1); } \
} while (0)

/* Compare the complete region projection. The borrow-place prefix has a
 * different purpose and cannot witness equality of these coordinates. */
static bool same_place(ScMirPlace a, ScMirPlace b) {
    if (a.local != b.local || a.has_deref != b.has_deref || a.has_index != b.has_index) return false;
    const ScMirFieldPath *x = a.ref_path, *y = b.ref_path;
    while (x != nullptr && y != nullptr) {
        if (x->field != y->field) return false;
        x = x->parent;
        y = y->parent;
    }
    return x == nullptr && y == nullptr;
}

static bool has_holder(const ScLoanRange *ranges, uint32_t id) {
    for (const ScLoanRange *range = ranges; range != nullptr; range = range->next) {
        if (id >= range->first && id - range->first < range->width) return true;
    }
    return false;
}

/* The holders of the one Cell that the destructor can reach, by its own
 * initialization. */
static const ScLoanRange *reached_cell(const ScInterner *names, const ScMirFunc *fn) {
    const ScLoanRange *cell = nullptr;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            const ScMirStmt *s = &fn->blocks[b].stmts[i];
            if (s->kind != SC_MIR_REF || !s->loan_flow || s->dst.local >= fn->local_count) continue;
            const ScMirLocal *local = &fn->locals[s->dst.local];
            if (local->is_temp || strcmp(sc_intern_str(names, local->name), "cell")) continue;
            const ScLoanRange *out = s->loan_flow->outputs;
            if (cell || !out || out->next || out->width != 2) return nullptr;
            cell = out;
        }
    }
    return cell;
}

/* The destructor reads both leaves of the captured value, and through the
 * second one the two leaves of the cell. It writes only that cell. */
static bool captured_reads(const ScLoanRange *read, const ScLoanRange *value, const ScLoanRange *cell) {
    unsigned seen = 0;
    for (; read != nullptr; read = read->next) {
        unsigned leaf = 0;
        while (leaf < 4 && read->first != (leaf < 2 ? value : cell)->first + leaf % 2) ++leaf;
        if (leaf == 4 || read->width != 1 || seen & (1u << leaf) || read->writes_through != (leaf == 1)) return false;
        seen |= 1u << leaf;
    }
    return seen == 15;
}

/* Capture and use must be adjacent to the replacement's effect sequence.
 * Null checks and the invalidation of variant facts are administrative for
 * reference rows on a successful prefix. A trap ends the prefix there. */
static bool replacement(const ScMirFunc *fn, const ScLoanRange *cell, const ScMirBlock *block, size_t i) {
    const ScMirStmt *check = &block->stmts[i];
    if (i == 0 || check->exit_action == nullptr || !check->exit_action->overwrite) return false;
    const ScMirStmt *capture = check - 1;
    if (capture->kind != SC_MIR_REF || capture->ref_kind != SC_REF_LOAD ||
        !same_place(capture->src, check->src) || capture->dst.local >= fn->local_count ||
        !fn->locals[capture->dst.local].is_temp || check->drop_reads || check->drop_transfers) return false;
    const ScLoanFlow *load = capture->loan_flow;
    if (!load || load->width != 2 || !load->inputs || !load->outputs ||
        load->inputs->next || load->outputs->next || load->inputs->width != 2 ||
        load->outputs->width != 2 || load->outputs->weak) return false;
    for (uint32_t leaf = 0; leaf < load->width; ++leaf) {
        if (has_holder(load->inputs, load->outputs->first + leaf)) return false;
    }
    bool stored = false;
    for (++i; i < block->stmt_count; ++i) {
        const ScMirStmt *event = &block->stmts[i];
        switch (event->kind) {
            case SC_MIR_NULL_CHECK:
            case SC_MIR_RESET_TAG:
            case SC_MIR_DEREF_WRITE:
            case SC_MIR_WRITE_PLACE:
            case SC_MIR_COPY_BORROW:
                if (stored) return false;
                break;
            case SC_MIR_REF:
                if (stored || event->ref_kind != SC_REF_STORE ||
                    !same_place(event->dst, capture->src) || !event->loan_flow ||
                    event->loan_flow->width != load->width || !event->loan_flow->outputs ||
                    event->loan_flow->outputs->next || event->loan_flow->outputs->weak ||
                    event->loan_flow->outputs->width != load->width ||
                    event->loan_flow->outputs->first != load->inputs->first) return false;
                stored = true;
                break;
            case SC_MIR_DROP:
                if (!stored || event->drop_phase != SC_MIR_DROP_CAPTURED ||
                    event->exit_action != check->exit_action ||
                    event->dst.local != SC_LOCAL_NONE || !same_place(event->src, capture->dst)) return false;
                return captured_reads(event->drop_reads, load->outputs, cell);
            default:
                return false;
        }
    }
    return false;
}

int main(int argc, char **argv) {
    ScTargetInfo target;
    REQUIRE(argc == 2 && sc_target_parse(argv[1], &target));
    ScFrontendSource input = {.path = "verification/gd14.sc"};
    ScFrontend frontend;
    sc_frontend_init(&frontend, &(ScFrontendOptions){
        .sources = &input, .source_count = 1, .target = &target, .diagnostics = stderr,
    });
    REQUIRE(sc_frontend_run(&frontend, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    unsigned checks = 0, drops = 0, resets = 0;
    for (size_t f = 0; f < frontend.mir.func_count; ++f) {
        const ScMirFunc *fn = &frontend.mir.funcs[f];
        const ScLoanRange *cell = reached_cell(&frontend.intern, fn);
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScMirBlock *block = &fn->blocks[b];
            for (size_t i = 0; i < block->stmt_count; ++i) {
                const ScMirStmt *event = &block->stmts[i];
                if (event->kind == SC_MIR_ARENA_RESET) ++resets;
                if (event->kind != SC_MIR_DROP) continue;
                switch (event->drop_phase) {
                    case SC_MIR_DROP_COMPLETE:
                        break;
                    case SC_MIR_DROP_CHECK_OLD:
                        REQUIRE(event->src.has_deref && event->src.ref_path != nullptr);
                        REQUIRE(event->exit_action && event->exit_action->owns == SC_OWNS_YES);
                        REQUIRE(cell != nullptr && replacement(fn, cell, block, i));
                        ++checks;
                        break;
                    case SC_MIR_DROP_CAPTURED:
                        ++drops;
                        break;
                }
            }
        }
    }
    REQUIRE(checks == 1 && drops == checks && resets == 1);
    printf("GD14 %s captured drop and projected store in order\n", argv[1]);
    sc_frontend_destroy(&frontend);
}
