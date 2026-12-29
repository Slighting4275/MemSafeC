#include "check/check.h"
#include "check/regionck.h"
#include "common/bitset.h"
#include "sema/builtins.h"
#include "sema/ctype.h"

#include <stdlib.h>
#include <string.h>

typedef enum ScRegionKind : uint8_t {
    SC_REGION_UNKNOWN,
    SC_REGION_STATIC,
    SC_REGION_NULL,
    SC_REGION_LOCAL,
    SC_REGION_PARAM,
    SC_REGION_ARENA,
    SC_REGION_RESET,
    SC_REGION_FREED,
} ScRegionKind;

/* A layout packs only reference-bearing leaves into the dataflow state. Each
 * tracked subobject also has an address identity so aliases retain projections. */
typedef struct ScRegionLayout ScRegionLayout;
typedef struct ScRegionField {
    const ScRegionLayout *layout;
    uint32_t slot;
    uint32_t origin;
} ScRegionField;

struct ScRegionLayout {
    const ScType *type;
    const ScRegionLayout *next;
    ScRegionField *fields;
    uint32_t field_count;
    uint32_t slots;
    uint32_t origins;
    bool array_view;
    bool coarse;
};

typedef struct ScRegionView {
    const ScRegionLayout *layout;
    uint32_t slot;
    uint32_t origin;
    bool weak;
} ScRegionView;

typedef struct ScRegionArena {
    const ScStmt *stmt;
    const ScMirScope *scope;
    uint32_t reset;
    uint32_t freed;
    struct ScRegionArena *next;
} ScRegionArena;

typedef struct ScRegionParameter {
    uint32_t arg;
    uint32_t leaf;
    const ScType *type;
    ScRegionView pointee;
    uint32_t first_input;
    uint32_t first_effect;
    uint32_t deep_count; /* Slots, inputs and effects after those of the pointee, for what it leads to. */
    uint32_t origin;
} ScRegionParameter;

typedef struct ScRegionOrigin {
    ScRegionKind kind;
    uint32_t local;
    const ScRegionArena *arena;
    ScRegionView view;
    const ScRegionParameter *parameter;
    uint32_t input_member; /* SC_LOCAL_NONE denotes the argument value itself. */
    uint32_t deep_end;     /* Nonzero for what the members up to here lead to, at any depth. */
} ScRegionOrigin;

typedef struct ScRegionLocal {
    ScRegionView view;
    ScRegionParameter *parameters;
} ScRegionLocal;

typedef struct ScRegionAllocation {
    const ScRegionArena *arena;
    ScRegionView recent;
    ScRegionView older;
} ScRegionAllocation;

typedef struct ScRegionEffect {
    ScBitSet writes; /* All stores, including values overwritten before return. */
    ScBitSet exit;   /* Includes the incoming value along paths that keep it. */
} ScRegionEffect;

typedef struct ScRegionInput {
    uint32_t arg;
    uint32_t leaf;
    uint32_t member; /* SC_LOCAL_NONE selects the argument or a projected address. */
    uint32_t end;    /* The members stop here. */
    bool deep;       /* What is in the memory below those members, not the members. */
    uint32_t projection;
    uint32_t address_count;
} ScRegionInput;

typedef struct ScRegionOutput {
    uint32_t arg;
    uint32_t leaf;
    uint32_t first_effect;
    uint32_t effect_count;
    bool weak;
    const ScRegionLayout *layout;
} ScRegionOutput;

/* The stores of a callee below some members of one of its arguments. */
typedef struct ScRegionDeep {
    uint32_t arg, leaf, member, end, effect;
} ScRegionDeep;

/* Call transfer sees formal input projections and effects, without the
 * callee's MIR locals, layouts, or solver state. The summary sets use the
 * solver's bit numbering, with local-only origins mapping to unknown. */
typedef struct ScRegionSummary {
    struct ScDropCopy *copies;
    struct ScDropPath **drop_paths;
    const ScRegionInput *inputs; /* Parameter origins after the three shared origins. */
    uint32_t input_count;
    const ScRegionOutput *outputs;
    uint32_t output_count;
    const ScRegionDeep *deep;
    uint32_t deep_count;
    ScRegionEffect *effects;
    uint32_t effect_count;
    ScBitSet reads;
    ScBitSet mutates; /* Lazy prefix row, indexed by formal origins. */
    uint16_t *written_fields; /* One common first field or zero for the whole object. */
    ScBitSet *returns;
    uint32_t return_count;
    bool may_return;
    ScBitSet names;  /* The fields that it can use, with its callees, by symbol. */
    bool any_name;   /* It can use every field. */
} ScRegionSummary;

typedef struct ScRegionProgram ScRegionProgram;
/* Caller scratch. Only coordinates survive between row evaluations.
 * Self-recursive calls can extend the write rows between substitutions. */
typedef struct ScRegionBinding {
    const ScBitSet *actual;
    ScRegionView single;
    bool present, unknown, multiple;
} ScRegionBinding;

typedef struct ScRegionWriter {
    uint32_t trigger, own, first, count;
} ScRegionWriter;

typedef enum { SC_ROW_ONLY, SC_NEW_CALL, SC_INDEXED } ScRegionBatch;

/* The memory that some references lead to, at any depth. */
typedef struct ScRegionReach {
    ScBitSet origins, writable;
    uint32_t *pending;
    uint32_t count;
} ScRegionReach;

typedef struct ScRegionCheck {
    const ScMirFunc *fn;
    const ScRegionProgram *program;
    ScArena *scratch;
    const ScRegionLayout *layouts;
    ScRegionArena *arenas;
    ScRegionOrigin *origins;
    uint32_t origin_count;
    uint32_t origin_cap;
    uint32_t slot_count;
    ScRegionLocal *locals;
    ScRegionAllocation *allocations; /* Indexed by the allocation result local. */
    ScBitSet unknown;
    ScRegionView unknown_memory; /* Weak summary of observed unresolved stores only. */
    ScBitSet static_value;
    ScBitSet null_value;
    ScBitSet targets;
    ScBitSet combined;
    ScBitSet mapped;
    ScBitSet *call_entry;
    ScBitSet call_inputs, active_inputs;
    ScRegionBinding *bindings;
    ScRegionWriter *writers;
    size_t binding_cap, writer_cap, writer_count;
    ScRegionBatch batch;
    bool *call_written;
    ScRegionReach reach; /* Of a call without a visible body, or for the deep stores of one with a body. */
    ScRegionReach below; /* Of a deep input. */
    const ScRegionSummary *used; /* Of the callee whose deeper memory is looked at, or nullptr. */
    uint32_t *pending;
    ScRegionSummary summary;
    ScBitSet *outputs;
    ScBitSet *state;
    bool *reachable;
    bool infer_outlives;
    bool summarize;
    bool summary_changed;
    ScArena *export_arena;
    ScMirFunc *export_fn;
    uint32_t *holders;
} ScRegionCheck;

struct ScRegionProgram {
    ScRegionCheck *functions;
    size_t count;
    bool is_complete; /* It has a main function, so nothing else calls into it. */
    uint32_t name_count; /* One more than the largest symbol in a summary. */
};

static ScRegionCheck *sc_region_callee(const ScRegionProgram *program, ScSymId name) {
    if (name == SC_SYM_NONE) return nullptr;
    for (size_t i = 0; i < program->count; ++i) {
        if (program->functions[i].fn->name == name) return &program->functions[i];
    }
    return nullptr;
}

static constexpr uint32_t SC_CLOSED_ARENAS_SLOT = 0;

static const ScRegionLayout *sc_region_layout(ScRegionCheck *check, const ScType *type, bool array_view) {
    for (const ScRegionLayout *layout = check->layouts; layout != nullptr; layout = layout->next) {
        if (layout->type == type && layout->array_view == array_view) return layout;
    }
    ScRegionLayout *layout = sc_arena_alloc(check->scratch, ScRegionLayout);
    *layout = (ScRegionLayout){ .type = type, .origins = 1, .array_view = array_view };
    if (sc_type_is_reference(type) || array_view) {
        layout->slots = 1;
    } else if (type->kind == SC_TY_STRUCT || type->kind == SC_TY_ARRAY) {
        bool array = type->kind == SC_TY_ARRAY;
        layout->field_count = array ? 1 : (uint32_t)type->record->field_count;
        layout->fields = sc_arena_alloc_array(check->scratch, ScRegionField, layout->field_count);
        for (uint32_t i = 0; i < layout->field_count; ++i) {
            const ScType *member = array ? type->array.elem : type->record->fields[i].type;
            const ScRegionLayout *child = sc_region_layout(check, member, false);
            layout->fields[i] = (ScRegionField){ .layout = child, .slot = layout->slots };
            if (child->slots == 0) continue;
            layout->fields[i].origin = layout->origins;
            layout->slots += child->slots;
            layout->origins += child->origins;
            /* Bound state even for exponentially large by-value record trees. */
            if (layout->slots > 4096 || layout->origins > 8192) {
                layout->slots = 1;
                layout->origins = 1;
                layout->coarse = true;
                break;
            }
        }
    }
    layout->next = check->layouts;
    check->layouts = layout;
    return layout;
}

static ScRegionView sc_region_child(ScRegionView view, uint32_t field) {
    if (view.layout == nullptr) return view;
    if (view.layout->coarse) {
        view.weak = true;
        return view;
    }
    bool element = field == SC_FIELD_ELEMENT;
    if (element && view.layout->type->kind != SC_TY_ARRAY) {
        /* Indexing a slice can start from the address of its first element. */
        view.weak = true;
        return view;
    }
    if (element) field = 0;
    if (field >= view.layout->field_count) return (ScRegionView){};
    ScRegionField child = view.layout->fields[field];
    return (ScRegionView){
        .layout = child.layout,
        .slot = view.slot + child.slot,
        .origin = view.origin + child.origin,
        .weak = view.weak || element || (view.layout->type->kind == SC_TY_STRUCT && view.layout->type->record->is_union),
    };
}

static ScRegionView sc_region_project(ScRegionView view, const ScMirFieldPath *path) {
    if (path == nullptr) return view;
    return sc_region_child(sc_region_project(view, path->parent), path->field);
}

static uint32_t sc_region_add_origin(ScRegionCheck *check, ScRegionOrigin origin) {
    if (check->origin_count == check->origin_cap) {
        uint32_t capacity = check->origin_cap == 0 ? 32 : check->origin_cap * 2;
        ScRegionOrigin *items = realloc(check->origins, (size_t)capacity * sizeof(*items));
        if (items == nullptr) abort();
        check->origins = items;
        check->origin_cap = capacity;
    }
    uint32_t id = check->origin_count++;
    check->origins[id] = origin;
    return id;
}

static void sc_region_address_object(ScRegionCheck *check, ScRegionView view, ScRegionOrigin backing) {
    backing.view = view;
    (void)sc_region_add_origin(check, backing);
    const ScRegionLayout *layout = view.layout;
    if (layout->coarse) return;
    for (uint32_t i = 0; i < layout->field_count; ++i) {
        if (layout->fields[i].origin == 0) continue;
        uint32_t field = layout->type->kind == SC_TY_ARRAY ? SC_FIELD_ELEMENT : i;
        sc_region_address_object(check, sc_region_child(view, field), backing);
    }
}

static const ScRegionArena *sc_region_arena(const ScRegionCheck *check, const ScStmt *stmt) {
    for (const ScRegionArena *arena = check->arenas; arena != nullptr; arena = arena->next) {
        if (arena->stmt == stmt) return arena;
    }
    return nullptr;
}

static uint32_t sc_region_width(ScRegionView view) {
    return view.layout == nullptr ? 0 : view.layout->slots;
}

static const ScType *sc_region_leaf_type(const ScRegionLayout *layout, uint32_t leaf) {
    if (layout->coarse || layout->field_count == 0) return layout->type;
    for (uint32_t i = 0; i < layout->field_count; ++i) {
        const ScRegionField *field = &layout->fields[i];
        if (leaf >= field->slot && leaf - field->slot < field->layout->slots) {
            return sc_region_leaf_type(field->layout, leaf - field->slot);
        }
    }
    return layout->type;
}

/* The reference type of one leaf, or nullptr if the layout is collapsed. */
static const ScType *sc_region_lane_type(const ScRegionLayout *layout, uint32_t leaf) {
    return layout->coarse ? nullptr : sc_region_leaf_type(layout, leaf);
}

/* Memory whose references are not told apart. */
static const ScRegionLayout sc_region_coarse = { .slots = 1, .origins = 1, .coarse = true };

/* The members of an input that stands for one lane, or for every lane of an
 * object whose layout its function does not know. */
static uint32_t sc_region_member_end(const ScRegionLayout *layout, uint32_t member) {
    return layout->coarse ? UINT32_MAX : member + 1;
}

/* The slots of an object that the members [member, end) stand for. */
typedef struct ScRegionLanes {
    uint32_t first, end;
} ScRegionLanes;

static ScRegionLanes sc_region_lanes(ScRegionView view, uint32_t member, uint32_t end) {
    uint32_t width = sc_region_width(view);
    if (width != 0 && view.layout->coarse) return (ScRegionLanes){ view.slot, view.slot + 1 };
    if (member >= width) return (ScRegionLanes){};
    return (ScRegionLanes){ view.slot + member, view.slot + (end < width ? end : width) };
}

/* A function that only names a record can still pass it to one that knows it. */
static bool sc_region_is_opaque(const ScType *type) {
    while (type != nullptr && type->kind == SC_TY_ARRAY) type = type->array.elem;
    if (type == nullptr || type->kind == SC_TY_PRIM) return type == nullptr || type->prim == SC_PRIM_VOID;
    return type->kind == SC_TY_STRUCT && type->record->field_count == 0 && type->record->completion_order == SIZE_MAX;
}

static bool sc_region_is_static(const ScType *type) {
    return type->kind == SC_TY_PTR && type->ptr.is_static_lt;
}

/* The members of one parameter's memory lead to more memory. What the function
 * loads and stores there, at any depth, goes through one slot for each member.
 * The last slot is shared if there are too many. */
static constexpr uint32_t SC_REGION_DEEP_MAX = 16;

static void sc_region_parameter_members(ScRegionCheck *check, ScRegionParameter *parameter, ScRegionOrigin origin) {
    const ScRegionLayout *memory = parameter->pointee.layout;
    uint32_t firsts[SC_REGION_DEEP_MAX];
    parameter->first_input = check->origin_count;
    for (uint32_t i = 0; i < memory->slots; ++i) {
        const ScType *lane = sc_region_lane_type(memory, i);
        const ScType *held = sc_type_pointee(lane);
        origin.input_member = i;
        origin.view = (ScRegionView){};
        if (lane == nullptr || sc_type_contains_reference(held) || (sc_region_is_opaque(held) && !sc_region_is_static(lane))) {
            if (parameter->deep_count < SC_REGION_DEEP_MAX) firsts[parameter->deep_count++] = i;
            origin.view = (ScRegionView){ .layout = &sc_region_coarse, .slot = check->slot_count + parameter->deep_count - 1,
                                          .origin = check->origin_count, .weak = true };
        }
        (void)sc_region_add_origin(check, origin);
    }
    for (uint32_t k = 0; k < parameter->deep_count; ++k) {
        origin.input_member = firsts[k];
        origin.deep_end = k + 1 < SC_REGION_DEEP_MAX ? sc_region_member_end(memory, firsts[k]) : UINT32_MAX;
        origin.view = (ScRegionView){ .layout = &sc_region_coarse, .slot = check->slot_count + k,
                                      .origin = check->origin_count, .weak = true };
        (void)sc_region_add_origin(check, origin);
    }
    check->slot_count += parameter->deep_count;
    check->summary.effect_count += parameter->deep_count;
    check->summary.deep_count += parameter->deep_count;
}

static void sc_region_parameter(ScRegionCheck *check, uint32_t arg, uint32_t leaf,
                                const ScRegionLayout *layout, ScRegionParameter *parameters) {
    if (layout->slots == 0) return;
    if (layout->field_count != 0 && !layout->coarse) {
        for (uint32_t i = 0; i < layout->field_count; ++i) {
            const ScRegionField *field = &layout->fields[i];
            sc_region_parameter(check, arg, leaf + field->slot, field->layout, parameters);
        }
        return;
    }
    ScRegionParameter *parameter = &parameters[leaf];
    parameter->arg = arg;
    parameter->leaf = leaf;
    ScRegionOrigin origin = {
        .kind = SC_REGION_PARAM, .local = arg, .parameter = parameter, .input_member = SC_LOCAL_NONE,
    };
    const ScType *type = layout->type;
    parameter->type = type;
    const ScType *inner = type->kind == SC_TY_PTR ? type->ptr.inner
                        : type->kind == SC_TY_SLICE ? type->slice.elem : nullptr;
    bool holds = inner != nullptr && sc_type_contains_reference(inner);
    if (holds || (inner != nullptr && sc_region_is_opaque(inner) && !sc_region_is_static(type))) {
        const ScRegionLayout *memory = holds ? sc_region_layout(check, inner, false) : &sc_region_coarse;
        parameter->pointee = (ScRegionView){ .layout = memory, .slot = check->slot_count,
                                           .origin = check->origin_count, .weak = !holds || type->kind == SC_TY_SLICE };
        parameter->origin = parameter->pointee.origin;
        parameter->first_effect = check->summary.effect_count;
        check->summary.effect_count += memory->slots;
        check->summary.output_count += memory->slots != 0;
        check->slot_count += memory->slots;
        sc_region_address_object(check, parameter->pointee, origin);
        sc_region_parameter_members(check, parameter, origin);
    } else if (sc_region_is_static(type)) {
        parameter->origin = SC_REGION_STATIC;
    } else {
        parameter->origin = sc_region_add_origin(check, origin);
    }
}

static void sc_region_summary_inputs(ScRegionCheck *check) {
    ScRegionSummary *summary = &check->summary;
    summary->input_count = check->origin_count - (SC_REGION_NULL + 1);
    ScRegionInput *inputs = sc_arena_alloc_array(check->scratch, ScRegionInput, summary->input_count);
    for (uint32_t i = 0; i < summary->input_count; ++i) {
        const ScRegionOrigin *origin = &check->origins[i + SC_REGION_NULL + 1];
        const ScRegionParameter *parameter = origin->parameter;
        inputs[i] = (ScRegionInput){ .arg = parameter->arg, .leaf = parameter->leaf, .member = origin->input_member };
        if (origin->input_member != SC_LOCAL_NONE) {
            inputs[i].deep = origin->deep_end != 0;
            inputs[i].end = inputs[i].deep ? origin->deep_end : sc_region_member_end(parameter->pointee.layout, origin->input_member);
        } else if (origin->view.layout != nullptr) {
            inputs[i].projection = origin->view.origin - parameter->pointee.origin;
            inputs[i].address_count = parameter->pointee.layout->origins;
        }
    }
    summary->inputs = inputs;

    ScRegionOutput *outputs = sc_arena_alloc_array(check->scratch, ScRegionOutput, summary->output_count);
    ScRegionDeep *deep = sc_arena_alloc_array(check->scratch, ScRegionDeep, summary->deep_count);
    uint32_t count = 0, deep_count = 0;
    for (uint32_t arg = 0; arg < check->fn->local_count && check->fn->locals[arg].is_param; ++arg) {
        const ScRegionLocal *local = &check->locals[arg];
        for (uint32_t leaf = 0; leaf < sc_region_width(local->view); ++leaf) {
            const ScRegionParameter *parameter = &local->parameters[leaf];
            uint32_t width = sc_region_width(parameter->pointee);
            if (width == 0) continue;
            outputs[count++] = (ScRegionOutput){
                .arg = arg, .leaf = leaf, .first_effect = parameter->first_effect,
                .effect_count = width, .weak = parameter->pointee.weak, .layout = parameter->pointee.layout,
            };
            for (uint32_t k = 0; k < parameter->deep_count; ++k) {
                const ScRegionInput *in = &inputs[parameter->first_input + width + k - (SC_REGION_NULL + 1)];
                deep[deep_count++] = (ScRegionDeep){ .arg = arg, .leaf = leaf, .member = in->member, .end = in->end,
                                                     .effect = parameter->first_effect + width + k };
            }
        }
    }
    summary->outputs = outputs;
    summary->deep = deep;
}


/* Follow a path from an object of this type, and note an owned pointer on it. */
static const ScType *sc_region_walk_path(const ScType *type, const ScMirFieldPath *path, bool *owned) {
    if (path == nullptr) return type;
    type = sc_region_walk_path(type, path->parent, owned);
    if (type != nullptr && (type->kind == SC_TY_PTR || type->kind == SC_TY_SLICE)) {
        *owned = true;
        type = sc_type_pointee(type);
        if (path->field == SC_FIELD_ELEMENT) return type;
    }
    if (type == nullptr) return nullptr;
    if (type->kind == SC_TY_ARRAY) return type->array.elem;
    return type->kind == SC_TY_STRUCT && path->field < type->record->field_count ? type->record->fields[path->field].type : nullptr;
}

static const ScType *sc_region_place_type(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local >= check->fn->local_count) return nullptr;
    const ScType *type = check->fn->locals[place.local].type;
    bool owned = false;
    return sc_region_walk_path(place.has_deref ? sc_type_pointee(type) : type, place.ref_path, &owned);
}


/* A function can only follow or change a reference deep in its caller's
 * memory if it names the field that holds it, moves a whole record around it,
 * or calls or destroys something that does. These names are collected without
 * regard to types or order. The first pass has no rows and only finds their
 * range. */
static void sc_region_use_name(ScRegionCheck *check, ScRegionProgram *program, ScSymId name) {
    if (check->summary.names.words != nullptr) sc_bitset_set(&check->summary.names, name);
    else if (name >= program->name_count) program->name_count = name + 1;
}

static void sc_region_use_record(ScRegionCheck *check, ScRegionProgram *program, const ScType *type) {
    while (type != nullptr && type->kind == SC_TY_ARRAY) type = type->array.elem;
    if (type == nullptr || type->kind != SC_TY_STRUCT) return;
    for (size_t i = 0; i < type->record->field_count; ++i) {
        sc_region_use_name(check, program, type->record->fields[i].name);
        sc_region_use_record(check, program, type->record->fields[i].type);
    }
}

static const ScType *sc_region_use_path(ScRegionCheck *check, ScRegionProgram *program, const ScType *type, const ScMirFieldPath *path) {
    if (path == nullptr) return type;
    type = sc_region_use_path(check, program, type, path->parent);
    bool owned = false;
    const ScMirFieldPath step = { .field = path->field };
    const ScType *record = type != nullptr && (type->kind == SC_TY_PTR || type->kind == SC_TY_SLICE) ? sc_type_pointee(type) : type;
    if (path->field != SC_FIELD_ELEMENT && record != nullptr && record->kind == SC_TY_STRUCT && path->field < record->record->field_count)
        sc_region_use_name(check, program, record->record->fields[path->field].name);
    return sc_region_walk_path(type, &step, &owned);
}

static void sc_region_use_place(ScRegionCheck *check, ScRegionProgram *program, ScMirPlace place, bool moves) {
    if (place.local >= check->fn->local_count) return;
    const ScType *type = check->fn->locals[place.local].type;
    type = sc_region_use_path(check, program, place.has_deref ? sc_type_pointee(type) : type, place.ref_path);
    if (type == nullptr) check->summary.any_name = true;
    if (moves) sc_region_use_record(check, program, type);
}

/* False if a statement only looks at or points to its places. */
static bool sc_region_moves_values(const ScMirStmt *stmt) {
    switch (stmt->kind) {
        case SC_MIR_BORROW:
        case SC_MIR_DEREF_READ:
        case SC_MIR_DEREF_WRITE:
        case SC_MIR_NULL_CHECK:
        case SC_MIR_ASSUME_NONNULL:
        case SC_MIR_ASSUME_NULL:
        case SC_MIR_BOUNDS_CHECK:
            return false;
        case SC_MIR_REF:
            return stmt->ref_kind != SC_REF_ADDRESS;
        default:
            return true;
    }
}

/* Whether what a value of this type leads to can hold references. */
static bool sc_region_leads_on(ScRegionCheck *check, const ScType *type) {
    const ScRegionLayout *layout = sc_region_layout(check, type, false);
    for (uint32_t i = 0; i < layout->slots; ++i) {
        const ScType *lane = sc_region_lane_type(layout, i);
        const ScType *held = sc_type_pointee(lane);
        if (lane == nullptr || held == nullptr || sc_type_contains_reference(held) || sc_region_is_opaque(held)) return true;
    }
    return false;
}

static void sc_region_use_names(ScRegionCheck *check, ScRegionProgram *program) {
    const ScMirFunc *fn = check->fn;
    if (fn->is_unsafe || fn->has_unsafe) check->summary.any_name = true;
    for (uint32_t l = 0; l < fn->local_count; ++l) sc_region_use_record(check, program, fn->locals[l].type);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            const ScMirStmt *stmt = &fn->blocks[b].stmts[i];
            if (stmt->kind == SC_MIR_DROP) {
                const ScType *type = stmt->exit_action ? stmt->exit_action->type : sc_region_place_type(check, stmt->dst);
                if (type == nullptr || sc_type_is_owned(type)) check->summary.any_name = true;
            }
            sc_region_use_place(check, program, stmt->dst, sc_region_moves_values(stmt));
            sc_region_use_place(check, program, stmt->src, sc_region_moves_values(stmt));
            if (stmt->kind != SC_MIR_CALL || sc_region_callee(program, stmt->callee_name) != nullptr) continue;
            for (size_t a = 0; a < stmt->call_arg_count; ++a) {
                uint32_t local = stmt->ref_args[a];
                if (local >= fn->local_count || sc_region_leads_on(check, fn->locals[local].type)) check->summary.any_name = true;
            }
        }
    }
}

/* Add what the callees of each function use. */
static void sc_region_close_names(ScRegionProgram *program) {
    bool changed;
    do {
        changed = false;
        for (size_t f = 0; f < program->count; ++f) {
            ScRegionSummary *summary = &program->functions[f].summary;
            const ScMirFunc *fn = program->functions[f].fn;
            for (uint32_t b = 0; b < fn->block_count && !summary->any_name; ++b) {
                for (size_t i = 0; i < fn->blocks[b].stmt_count && !summary->any_name; ++i) {
                    const ScMirStmt *stmt = &fn->blocks[b].stmts[i];
                    const ScRegionCheck *callee = stmt->kind == SC_MIR_CALL ? sc_region_callee(program, stmt->callee_name) : nullptr;
                    if (callee == nullptr) continue;
                    summary->any_name = callee->summary.any_name;
                    changed |= summary->any_name;
                    changed |= sc_bitset_union_with(&summary->names, &callee->summary.names);
                }
            }
        }
    } while (changed);
}

/* The name of the innermost field that holds a lane. */
static ScSymId sc_region_lane_name(const ScRegionLayout *layout, uint32_t lane) {
    ScSymId name = SC_SYM_NONE;
    for (bool found = true; found && !layout->coarse;) {
        found = false;
        for (uint32_t i = 0; i < layout->field_count && !found; ++i) {
            const ScRegionField *field = &layout->fields[i];
            if (lane < field->slot || lane - field->slot >= field->layout->slots) continue;
            if (layout->type->kind == SC_TY_STRUCT) name = layout->type->record->fields[i].name;
            lane -= field->slot;
            layout = field->layout;
            found = true;
        }
    }
    return name;
}

/* Whether the callee at hand cannot use this lane of deeper memory. */
static bool sc_region_unused(const ScRegionCheck *check, const ScRegionLayout *layout, uint32_t lane) {
    if (check->used == nullptr || check->used->any_name) return false;
    ScSymId name = sc_region_lane_name(layout, lane);
    return name != SC_SYM_NONE && (name >= check->used->names.num_bits || !sc_bitset_test(&check->used->names, name));
}

/* Memory behind an owned pointer has no lanes: its owner can move, and then
 * its references would have to move along. It counts as unknown memory, in
 * which only references to static storage can be stored. */
static bool sc_region_in_owned(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local >= check->fn->local_count) return false;
    const ScType *type = check->fn->locals[place.local].type;
    if (place.has_deref) type = sc_type_pointee(type);
    else if (type->kind != SC_TY_STRUCT && type->kind != SC_TY_ARRAY && sc_type_is_owned(type) && place.ref_path == nullptr) return true;
    bool owned = false;
    (void)sc_region_walk_path(type, place.ref_path, &owned);
    return owned;
}
static void sc_region_collect(ScRegionCheck *check) {
    const ScMirFunc *fn = check->fn;
    check->slot_count = 1; /* The first slot holds closed arena bindings. */
    for (uint32_t id = SC_REGION_UNKNOWN; id <= SC_REGION_NULL; ++id) {
        (void)sc_region_add_origin(check, (ScRegionOrigin){ .kind = (ScRegionKind)id });
    }
    check->locals = sc_arena_alloc_array(check->scratch, ScRegionLocal, fn->local_count);
    check->allocations = sc_arena_alloc_array(check->scratch, ScRegionAllocation, fn->local_count);
    for (uint32_t l = 0; l < fn->local_count; ++l) {
        const ScMirLocal *local = &fn->locals[l];
        bool array_view = local->type->kind == SC_TY_ARRAY && (local->is_param || local->is_array_view);
        const ScRegionLayout *layout = sc_region_layout(check, local->type, array_view);
        ScRegionLocal *entry = &check->locals[l];
        entry->view = (ScRegionView){ .layout = layout, .slot = check->slot_count };
        check->slot_count += layout->slots;
        if (local->is_param && layout->slots != 0) {
            entry->parameters = sc_arena_alloc_array(check->scratch, ScRegionParameter, layout->slots);
            sc_region_parameter(check, l, 0, layout, entry->parameters);
        }
    }
    /* At this point every non-shared origin describes a formal input. */
    sc_region_summary_inputs(check);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->stmt_count; ++i) {
            const ScMirStmt *stmt = &block->stmts[i];
            if (stmt->kind != SC_MIR_ARENA_ENTER || sc_region_arena(check, stmt->arena_region) != nullptr) continue;
            ScRegionArena *arena = sc_arena_alloc(check->scratch, ScRegionArena);
            *arena = (ScRegionArena){ .stmt = stmt->arena_region, .scope = stmt->arena_scope, .next = check->arenas };
            arena->reset = sc_region_add_origin(check, (ScRegionOrigin){ .kind = SC_REGION_RESET, .arena = arena });
            arena->freed = sc_region_add_origin(check, (ScRegionOrigin){ .kind = SC_REGION_FREED, .arena = arena });
            check->arenas = arena;
        }
    }
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->stmt_count; ++i) {
            const ScMirStmt *stmt = &block->stmts[i];
            if (stmt->kind == SC_MIR_BORROW && stmt->arena_region != nullptr) {
                uint32_t local = stmt->dst.local;
                const ScRegionArena *arena = sc_region_arena(check, stmt->arena_region);
                if (arena == nullptr) continue;
                const ScRegionLayout *layout = sc_region_layout(check, fn->locals[local].type->ptr.inner, false);
                ScRegionView recent = { .layout = layout, .slot = check->slot_count, .origin = check->origin_count };
                ScRegionOrigin origin = { .kind = SC_REGION_ARENA, .arena = arena };
                check->slot_count += layout->slots;
                sc_region_address_object(check, recent, origin);
                ScRegionView older = { .layout = layout, .slot = check->slot_count,
                                       .origin = check->origin_count, .weak = true };
                check->slot_count += layout->slots;
                sc_region_address_object(check, older, origin);
                check->allocations[local] = (ScRegionAllocation){ .arena = arena, .recent = recent, .older = older };
            }
            if (!check->unknown_memory.layout &&
                ((stmt->kind == SC_MIR_CALL && stmt->call_arg_count != 0) ||
                 (stmt->kind == SC_MIR_REF && stmt->ref_kind == SC_REF_STORE && stmt->dst.has_deref) ||
                 (stmt->kind == SC_MIR_REF && (sc_region_in_owned(check, stmt->src) || sc_region_in_owned(check, stmt->dst))))) {
                check->unknown_memory = (ScRegionView){ .layout = &sc_region_coarse, .slot = check->slot_count++, .weak = true };
            }
            if (stmt->kind != SC_MIR_REF) continue;
            ScMirPlace place;
            if (stmt->ref_kind == SC_REF_ADDRESS) place = stmt->src;
            else if (stmt->ref_kind == SC_REF_STORE) place = stmt->dst;
            else continue;
            if (place.has_deref || place.local >= fn->local_count) continue;
            ScRegionView *view = &check->locals[place.local].view;
            if (view->origin != SC_REGION_UNKNOWN) continue;
            if (fn->locals[place.local].is_static) {
                view->origin = SC_REGION_STATIC;
            } else {
                view->origin = check->origin_count;
                sc_region_address_object(check, *view, (ScRegionOrigin){ .kind = SC_REGION_LOCAL, .local = place.local });
            }
        }
    }
    check->unknown = sc_bitset_new(check->scratch, check->origin_count);
    check->static_value = sc_bitset_new(check->scratch, check->origin_count);
    check->null_value = sc_bitset_new(check->scratch, check->origin_count);
    check->targets = sc_bitset_new(check->scratch, check->origin_count);
    check->combined = sc_bitset_new(check->scratch, check->origin_count);
    check->mapped = sc_bitset_new(check->scratch, check->origin_count);
    ScRegionSummary *summary = &check->summary;
    summary->reads = sc_bitset_new(check->scratch, check->origin_count);
    summary->return_count = sc_region_layout(check, fn->ret_type, false)->slots;
    summary->returns = sc_arena_alloc_array(check->scratch, ScBitSet, summary->return_count);
    for (uint32_t i = 0; i < summary->return_count; ++i) {
        summary->returns[i] = sc_bitset_new(check->scratch, check->origin_count);
    }
    summary->effects = sc_arena_alloc_array(check->scratch, ScRegionEffect, summary->effect_count);
    for (uint32_t i = 0; i < summary->effect_count; ++i) {
        summary->effects[i].writes = sc_bitset_new(check->scratch, check->origin_count);
        summary->effects[i].exit = sc_bitset_new(check->scratch, check->origin_count);
    }
    sc_bitset_set(&check->unknown, SC_REGION_UNKNOWN);
    sc_bitset_set(&check->static_value, SC_REGION_STATIC);
    sc_bitset_set(&check->null_value, SC_REGION_NULL);
}

static ScRegionView sc_region_local_view(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local >= check->fn->local_count) return (ScRegionView){};
    return sc_region_project(check->locals[place.local].view, place.ref_path);
}

static ScRegionView sc_region_target_view(const ScRegionCheck *check, uint32_t id, ScMirPlace place) {
    if (id == SC_REGION_UNKNOWN) return check->unknown_memory;
    return sc_region_project(check->origins[id].view, place.ref_path);
}

static uint32_t sc_region_storage(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local == SC_LOCAL_NONE) return SC_REGION_STATIC;
    if (place.local >= check->fn->local_count) return SC_REGION_UNKNOWN;
    uint32_t root = check->locals[place.local].view.origin;
    if (root <= SC_REGION_NULL) return root;
    ScRegionView view = sc_region_local_view(check, place);
    return view.layout == nullptr ? root : view.origin;
}

static const ScBitSet *sc_region_untracked(const ScRegionCheck *check, uint32_t local) {
    if (local == SC_LOCAL_NONE) return &check->static_value;
    if (local < check->fn->local_count && check->fn->locals[local].type->kind == SC_TY_NULLPTR) return &check->null_value;
    return &check->unknown;
}

static const ScBitSet *sc_region_pointer(const ScRegionCheck *check, const ScBitSet *state, uint32_t local) {
    if (local < check->fn->local_count) {
        ScRegionView view = check->locals[local].view;
        if (sc_region_width(view) != 0) return &state[view.slot];
    }
    return sc_region_untracked(check, local);
}

static void sc_region_copy(ScBitSet *dst, const ScBitSet *src) {
    if (dst != src) memcpy(dst->words, src->words, dst->num_words * sizeof(*dst->words));
}

static void sc_region_fill(ScBitSet *state, ScRegionView view, uint32_t origin) {
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        ScBitSet *value = &state[view.slot + i];
        sc_bitset_clear_all(value);
        sc_bitset_set(value, origin);
    }
}

static void sc_region_fill_parameter(ScBitSet *state, ScRegionView view, uint32_t origin) {
    if (sc_region_width(view) == 0) return;
    if (view.layout->field_count == 0 || view.layout->coarse) {
        sc_region_fill(state, view, sc_region_is_static(view.layout->type) ? SC_REGION_STATIC : origin);
        return;
    }
    bool array = view.layout->type->kind == SC_TY_ARRAY;
    for (uint32_t i = 0; i < view.layout->field_count; ++i) {
        sc_region_fill_parameter(state, sc_region_child(view, array ? SC_FIELD_ELEMENT : i), origin);
    }
}

static void sc_region_seed_arguments(const ScRegionCheck *check, ScBitSet *state, uint32_t local) {
    const ScRegionLocal *entry = &check->locals[local];
    for (uint32_t i = 0; i < sc_region_width(entry->view); ++i) {
        const ScRegionParameter *parameter = &entry->parameters[i];
        ScBitSet *value = &state[entry->view.slot + i];
        sc_bitset_clear_all(value);
        sc_bitset_set(value, parameter->origin);
        for (uint32_t j = 0; j < sc_region_width(parameter->pointee) + parameter->deep_count; ++j) {
            ScBitSet *member = &state[parameter->pointee.slot + j];
            sc_bitset_clear_all(member);
            sc_bitset_set(member, parameter->first_input + j);
        }
    }
}

static void sc_region_add_summary(ScRegionCheck *check, ScBitSet *dst, const ScBitSet *src) {
    check->summary_changed = sc_bitset_union_with(dst, src) || check->summary_changed;
}

/* Corresponding leaves preserve their separate facts. The rare collapsed or
 * differently shaped subtree uses a union so it cannot hide an escape. */
static void sc_region_write_values(ScRegionCheck *check, ScBitSet *state, const ScBitSet *entry, ScRegionView dst,
                                   ScRegionView src, const ScBitSet *fallback, bool weak) {
    uint32_t width = sc_region_width(dst);
    uint32_t source_width = sc_region_width(src);
    if (width == 0) return;
    if (source_width != 0 && source_width != width) {
        sc_bitset_clear_all(&check->combined);
        for (uint32_t i = 0; i < source_width; ++i) {
            (void)sc_bitset_union_with(&check->combined, &entry[src.slot + i]);
        }
        fallback = &check->combined;
        source_width = 0;
    }
    for (uint32_t i = 0; i < width; ++i) {
        const ScBitSet *value = source_width != 0 ? &entry[src.slot + i] : fallback;
        if (weak || dst.weak) (void)sc_bitset_union_with(&state[dst.slot + i], value);
        else sc_region_copy(&state[dst.slot + i], value);
    }
}

static bool sc_scope_encloses(const ScMirScope *outer, const ScMirScope *inner) {
    while (inner->depth > outer->depth) inner = inner->parent;
    return inner == outer;
}

static bool sc_arena_encloses(const ScStmt *outer, const ScStmt *inner) {
    for (; inner != nullptr; inner = inner->arena_s.parent_arena) {
        if (inner == outer) return true;
    }
    return false;
}

static bool sc_region_is_noescape(const ScRegionOrigin *origin);
static bool sc_region_shared_below(const ScRegionOrigin *src, const ScRegionOrigin *dst) {
    if (src->input_member == SC_LOCAL_NONE || dst->input_member == SC_LOCAL_NONE) return false;
    uint32_t src_end = src->deep_end != 0 ? src->deep_end : src->input_member + 1;
    uint32_t dst_end = dst->deep_end != 0 ? dst->deep_end : dst->input_member + 1;
    return src->input_member < dst_end && dst->input_member < src_end;
}

static bool sc_region_outlives(const ScRegionCheck *check, uint32_t value, uint32_t target) {
    const ScRegionOrigin *src = &check->origins[value];
    const ScRegionOrigin *dst = &check->origins[target];
    if (value == target || src->kind == SC_REGION_STATIC || src->kind == SC_REGION_NULL ||
        src->kind == SC_REGION_UNKNOWN || src->kind == SC_REGION_RESET || src->kind == SC_REGION_FREED ||
        dst->kind == SC_REGION_NULL || dst->kind == SC_REGION_RESET || dst->kind == SC_REGION_FREED) return true;
    if (src->kind == SC_REGION_LOCAL) {
        const ScMirScope *scope = check->fn->locals[src->local].scope;
        if (dst->kind == SC_REGION_ARENA) return sc_scope_encloses(scope, dst->arena->scope);
        if (dst->kind == SC_REGION_LOCAL) {
            return sc_scope_encloses(scope, check->fn->locals[dst->local].scope);
        }
    }
    if (src->kind == SC_REGION_ARENA) {
        if (dst->kind == SC_REGION_ARENA) return sc_arena_encloses(src->arena->stmt, dst->arena->stmt);
        if (dst->kind == SC_REGION_LOCAL) {
            return sc_arena_encloses(src->arena->stmt, check->fn->locals[dst->local].arena_region);
        }
    }
    if (src->kind == SC_REGION_PARAM) {
        if (src->input_member == SC_LOCAL_NONE && sc_region_is_static(src->parameter->type)) return true;
        if (dst->kind == SC_REGION_LOCAL || dst->kind == SC_REGION_ARENA) return true;
        if (dst->kind == SC_REGION_PARAM) {
            if (sc_region_is_noescape(src)) return false;
            /* What a member leads to outlives the member. */
            if (src->parameter == dst->parameter && sc_region_shared_below(src, dst)) return true;
            if (check->infer_outlives && dst->view.layout != nullptr) return true;
            const ScType *in = check->fn->locals[src->local].type;
            const ScType *out = check->fn->locals[dst->local].type;
            return in->kind == SC_TY_PTR && in->ptr.lifetime != SC_SYM_NONE &&
                   out->kind == SC_TY_PTR && out->ptr.inner->kind == SC_TY_PTR &&
                   in->ptr.lifetime == out->ptr.inner->ptr.lifetime;
        }
    }
    return false;
}

static void sc_region_escape(const ScRegionCheck *check, ScDiagEngine *diag, ScSpan span,
                             uint32_t id, bool is_return) {
    const ScRegionOrigin *origin = &check->origins[id];
    ScDiagLabel label;
    if (origin->kind == SC_REGION_ARENA) {
        label = (ScDiagLabel){ .span = origin->arena->stmt->span, .message = "backing arena declared here" };
    } else {
        label = (ScDiagLabel){ .span = check->fn->locals[origin->local].span,
                               .message = origin->kind == SC_REGION_PARAM
                                   ? "reference originates from this parameter"
                                   : "backing local declared here" };
    }
    const char *code = origin->kind == SC_REGION_ARENA ? "SC0403" : is_return ? "SC0402" : "SC0405";
    const char *message = is_return
        ? (origin->kind == SC_REGION_ARENA ? "cannot return a reference to a local arena"
                                          : "cannot return a reference to storage that does not outlive the call")
        : "cannot store a reference in storage that can outlive its backing region";
    sc_diag_emit(diag, SC_DIAG_ERROR, code, span, message, &label, 1, nullptr, nullptr);
}

static bool sc_region_read_value(ScRegionCheck *check, const ScBitSet *value, ScDiagEngine *diag, ScSpan span) {
    if (diag == nullptr && !check->summarize) return false;
    for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
        const ScRegionOrigin *origin = &check->origins[id];
        if (!sc_bitset_test(value, id)) continue;
        if (check->summarize && origin->kind == SC_REGION_PARAM && (origin->input_member != SC_LOCAL_NONE ||
            !sc_type_is_reference(check->fn->locals[origin->local].type)) &&
            !sc_bitset_test(&check->summary.reads, id)) {
            sc_bitset_set(&check->summary.reads, id);
            check->summary_changed = true;
        }
        if (diag != nullptr && (origin->kind == SC_REGION_RESET || origin->kind == SC_REGION_FREED)) {
            ScDiagLabel label = { .span = origin->arena->stmt->span, .message = "backing arena declared here" };
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0406", span,
                         origin->kind == SC_REGION_RESET ? "reference was invalidated by an arena reset"
                                                         : "reference was invalidated by an arena free",
                         &label, 1, nullptr, nullptr);
            return true;
        }
    }
    return false;
}

static void sc_region_read(ScRegionCheck *check, const ScBitSet *state, ScRegionView view,
                           ScDiagEngine *diag, ScSpan span) {
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        if (sc_region_read_value(check, &state[view.slot + i], diag, span)) return;
    }
}

static void sc_region_load(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt) {
    ScMirPlace src = stmt->src;
    ScRegionView dst = sc_region_local_view(check, stmt->dst);
    bool owned = sc_region_in_owned(check, src);
    if (!src.has_deref && !owned) {
        const ScBitSet *fallback = src.local == SC_LOCAL_NONE ? &check->static_value : &check->unknown;
        sc_region_write_values(check, state, state, dst, sc_region_local_view(check, src), fallback, false);
        return;
    }
    for (uint32_t i = 0; i < sc_region_width(dst); ++i) {
        ScBitSet *value = &check->call_entry[dst.slot + i];
        sc_bitset_clear_all(value);
        if (!owned) continue;
        sc_bitset_set(value, SC_REGION_UNKNOWN);
        (void)sc_bitset_union_with(value, &state[check->unknown_memory.slot]);
    }
    const ScBitSet *address = src.has_deref ? sc_region_pointer(check, state, src.local) : &check->unknown;
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (id == SC_REGION_NULL || !sc_bitset_test(address, id)) continue;
        const ScRegionOrigin *origin = &check->origins[id];
        ScRegionView backing = sc_region_target_view(check, id, src);
        if (sc_region_width(backing) != 0) {
            sc_region_write_values(check, check->call_entry, state, dst, backing, &check->unknown, true);
            if (id == SC_REGION_UNKNOWN)
                for (uint32_t i = 0; i < sc_region_width(dst); ++i)
                    sc_bitset_set(&check->call_entry[dst.slot + i], SC_REGION_UNKNOWN);
        } else {
            bool known = origin->kind == SC_REGION_PARAM || origin->kind == SC_REGION_STATIC;
            for (uint32_t i = 0; i < sc_region_width(dst); ++i) {
                sc_bitset_set(&check->call_entry[dst.slot + i], known ? id : SC_REGION_UNKNOWN);
            }
        }
    }
    for (uint32_t i = 0; i < sc_region_width(dst); ++i)
        sc_region_copy(&state[dst.slot + i], &check->call_entry[dst.slot + i]);
}

static void sc_region_address(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt) {
    ScRegionView dst = sc_region_local_view(check, stmt->dst);
    const ScType *held = sc_type_pointee(check->fn->locals[stmt->dst.local].type);
    bool owned = sc_region_in_owned(check, stmt->src) && (sc_type_contains_reference(held) || sc_region_is_opaque(held));
    if (!stmt->src.has_deref) {
        sc_region_fill(state, dst, sc_region_storage(check, stmt->src));
        if (owned) sc_bitset_set(&state[dst.slot], SC_REGION_UNKNOWN);
        return;
    }
    const ScBitSet *address = sc_region_pointer(check, state, stmt->src.local);
    sc_region_copy(&check->targets, address);
    address = &check->targets;
    ScBitSet *value = &state[dst.slot];
    sc_bitset_clear_all(value);
    if (owned) sc_bitset_set(value, SC_REGION_UNKNOWN);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(address, id)) continue;
        ScRegionView projected = sc_region_target_view(check, id, stmt->src);
        sc_bitset_set(value, projected.layout != nullptr ? projected.origin : id);
    }
}

static bool sc_region_check_store(const ScRegionCheck *check, const ScBitSet *value,
                                  const ScBitSet *targets, ScDiagEngine *diag, ScSpan span) {
    if (diag == nullptr) return false;
    for (uint32_t src = SC_REGION_NULL + 1; src < check->origin_count; ++src) {
        if (!sc_bitset_test(value, src)) continue;
        for (uint32_t dst = 0; dst < check->origin_count; ++dst) {
            if (sc_bitset_test(targets, dst) && !sc_region_outlives(check, src, dst)) {
                sc_region_escape(check, diag, span, src, false);
                return true;
            }
        }
    }
    return false;
}

static void sc_region_record_write(ScRegionCheck *check, uint32_t id, uint32_t slot, const ScBitSet *value) {
    if (!check->summarize || check->origins[id].kind != SC_REGION_PARAM) return;
    const ScRegionParameter *parameter = check->origins[id].parameter;
    ScRegionView view = parameter->pointee;
    if (slot < view.slot || slot - view.slot >= sc_region_width(view) + parameter->deep_count) return;
    sc_region_add_summary(check, &check->summary.effects[parameter->first_effect + slot - view.slot].writes, value);
}

static void sc_region_record_store(ScRegionCheck *check, const ScBitSet *state, uint32_t id,
                                   ScRegionView dst, ScRegionView src, const ScBitSet *fallback) {
    if (!check->summarize || check->origins[id].kind != SC_REGION_PARAM) return;
    uint32_t width = sc_region_width(dst);
    uint32_t source_width = sc_region_width(src);
    if (source_width != 0 && source_width != width) {
        sc_bitset_clear_all(&check->combined);
        for (uint32_t i = 0; i < source_width; ++i) {
            (void)sc_bitset_union_with(&check->combined, &state[src.slot + i]);
        }
        source_width = 0;
        fallback = &check->combined;
    }
    for (uint32_t i = 0; i < width; ++i) {
        const ScBitSet *value = source_width != 0 ? &state[src.slot + i] : fallback;
        sc_region_record_write(check, id, dst.slot + i, value);
    }
}

static uint32_t sc_region_not_static(const ScRegionCheck *check, const ScBitSet *value, const ScType *want,
                                     const ScType *got);
static bool sc_region_check_static(const ScRegionCheck *check, const ScBitSet *value, const ScType *want,
                                   const ScType *got, ScDiagEngine *diag, ScSpan span);
static const ScType *sc_region_view_type(ScRegionView view);

static bool sc_region_store(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    ScMirPlace dst = stmt->dst;
    ScRegionView source = sc_region_local_view(check, stmt->src);
    const ScBitSet *fallback = sc_region_untracked(check, stmt->src.local);
    ScBitSet *targets = &check->targets;
    bool owned = sc_region_in_owned(check, dst) && sc_region_width(source) != 0;
    if (dst.has_deref) {
        sc_region_copy(targets, sc_region_pointer(check, state, dst.local));
        sc_bitset_clear(targets, SC_REGION_NULL);
        /* No fact yet at this point in the fixed-point iteration. */
        if (sc_bitset_count(targets) == 0) return false;
    } else {
        sc_bitset_clear_all(targets);
        sc_bitset_set(targets, sc_region_storage(check, dst));
    }
    if (owned) sc_bitset_set(targets, SC_REGION_UNKNOWN);
    for (uint32_t i = 0; i < sc_region_width(source) && diag != nullptr; ++i) {
        if (sc_region_check_store(check, &state[source.slot + i], targets, diag, stmt->span)) break;
    }
    const ScBitSet *stored = sc_region_width(source) == 1 ? &state[source.slot] : fallback;
    (void)sc_region_check_static(check, stored, sc_region_place_type(check, dst), sc_region_view_type(source), diag, stmt->span);
    /* Snapshot only the source leaves. A previous destination can alias
     * a later source, including inside one shifted aggregate. */
    for (uint32_t i = 0; i < sc_region_width(source); ++i)
        sc_region_copy(&check->call_entry[source.slot + i], &state[source.slot + i]);
    if (!dst.has_deref && !owned) {
        sc_region_write_values(check, state, check->call_entry, sc_region_local_view(check, dst), source, fallback, false);
    } else {
        bool weak = sc_bitset_count(targets) != 1;
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (!sc_bitset_test(targets, id)) continue;
            ScRegionView target = dst.has_deref || id == SC_REGION_UNKNOWN ? sc_region_target_view(check, id, dst) : sc_region_local_view(check, dst);
            sc_region_record_store(check, check->call_entry, id, target, source, fallback);
            sc_region_write_values(check, state, check->call_entry, target, source, fallback, weak);
        }
    }
    return true;
}

static void sc_region_check_return(const ScRegionCheck *check, const ScBitSet *state,
                                   const ScMirStmt *stmt, ScDiagEngine *diag) {
    ScRegionView view = sc_region_local_view(check, stmt->src);
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
            ScRegionKind kind = check->origins[id].kind;
            if ((kind == SC_REGION_LOCAL || kind == SC_REGION_ARENA || sc_region_is_noescape(&check->origins[id])) &&
                sc_bitset_test(&state[view.slot + i], id)) {
                sc_region_escape(check, diag, stmt->span, id, true);
                return;
            }
        }
    }
    const ScBitSet *value = sc_region_width(view) == 1 ? &state[view.slot] : sc_region_untracked(check, stmt->src.local);
    if (sc_region_not_static(check, value, check->fn->ret_type, sc_region_view_type(view)) != SC_REGION_NULL) {
        sc_diag_error(diag, "SC0404", stmt->span, "returned pointer does not satisfy required 'static lifetime");
    }
}

static void sc_region_invalidate(ScRegionCheck *check, ScBitSet *state, const ScRegionArena *arena, uint32_t stale) {
    for (uint32_t l = 0; l < check->fn->local_count; ++l) {
        const ScRegionAllocation *allocation = &check->allocations[l];
        if (allocation->arena != arena) continue;
        sc_region_fill(state, allocation->recent, SC_REGION_NULL);
        sc_region_fill(state, allocation->older, SC_REGION_NULL);
    }
    for (uint32_t slot = 1; slot < check->slot_count; ++slot) {
        ScBitSet *value = &state[slot];
        bool replaced = false;
        for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
            if (check->origins[id].kind != SC_REGION_ARENA || check->origins[id].arena != arena ||
                !sc_bitset_test(value, id)) continue;
            sc_bitset_clear(value, id);
            replaced = true;
        }
        if (replaced) sc_bitset_set(value, stale);
    }
}

static void sc_region_check_open(const ScBitSet *state, const ScRegionArena *arena, ScDiagEngine *diag, ScSpan span) {
    if (diag != nullptr && sc_bitset_test(&state[SC_CLOSED_ARENAS_SLOT], arena->freed)) {
        sc_diag_error(diag, "SC0407", span, "arena operation can reach an already freed arena");
    }
}

static void sc_region_lifetime(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    const ScRegionArena *arena = sc_region_arena(check, stmt->arena_region);
    if (arena == nullptr) return;
    if (stmt->kind == SC_MIR_ARENA_ENTER) {
        sc_bitset_clear(&state[SC_CLOSED_ARENAS_SLOT], arena->freed);
        return;
    }
    if (stmt->kind != SC_MIR_ARENA_EXIT) sc_region_check_open(state, arena, diag, stmt->span);
    bool reset = stmt->kind == SC_MIR_ARENA_RESET;
    sc_region_invalidate(check, state, arena, reset ? arena->reset : arena->freed);
    if (!reset) sc_bitset_set(&state[SC_CLOSED_ARENAS_SLOT], arena->freed);
}

static void sc_region_allocate(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    const ScRegionAllocation *allocation = &check->allocations[stmt->dst.local];
    if (allocation->arena == nullptr) return;
    sc_region_check_open(state, allocation->arena, diag, stmt->span);
    ScRegionView recent = allocation->recent;
    ScRegionView older = allocation->older;
    /* At a repeated allocation site, old aliases move to a summary object.
     * Fields of the fresh object can then be replaced without erasing aliases. */
    for (uint32_t slot = 1; slot < check->slot_count; ++slot) {
        for (uint32_t i = 0; i < recent.layout->origins; ++i) {
            if (!sc_bitset_test(&state[slot], recent.origin + i)) continue;
            sc_bitset_clear(&state[slot], recent.origin + i);
            sc_bitset_set(&state[slot], older.origin + i);
        }
    }
    sc_region_write_values(check, state, state, older, recent, &check->unknown, true);
    sc_region_fill(state, recent, SC_REGION_NULL);
    sc_region_fill(state, check->locals[stmt->dst.local].view, recent.origin);
}

static const ScBitSet *sc_region_argument_leaf(const ScRegionCheck *check, const ScBitSet *state,
                                              const ScMirStmt *call, uint32_t arg, uint32_t leaf) {
    if (arg >= call->call_arg_count) return &check->unknown;
    uint32_t local = call->ref_args[arg];
    ScRegionView view = sc_region_local_view(check, sc_place_local(local));
    if (leaf < sc_region_width(view)) return &state[view.slot + leaf];
    return sc_region_untracked(check, local);
}

/* Replace a formal input with the corresponding leaf of the evaluated actual.
 * A dereferenced input additionally reads the caller's addressed object. */
static ScRegionView sc_region_memory(const ScRegionCheck *check, uint32_t id) {
    return id == SC_REGION_UNKNOWN ? check->unknown_memory : check->origins[id].view;
}

static void sc_region_reach_start(ScRegionCheck *check, ScRegionReach *reach) {
    if (reach->origins.words == nullptr) {
        reach->origins = sc_bitset_new(check->scratch, check->origin_count);
        reach->writable = sc_bitset_new(check->scratch, check->origin_count);
        reach->pending = sc_arena_alloc_array(check->scratch, uint32_t, 2 * (size_t)check->origin_count);
    }
    sc_bitset_clear_all(&reach->origins);
    sc_bitset_clear_all(&reach->writable);
    reach->count = 0;
}

static void sc_region_reach_value(const ScRegionCheck *check, ScRegionReach *reach, const ScBitSet *value, const ScType *leaf) {
    const ScType *memory = sc_type_pointee(leaf);
    if (memory != nullptr && memory->kind == SC_TY_FUNC) return; /* Code holds no references. */
    bool writes = leaf == nullptr || sc_type_is_mut_borrow(leaf);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (id == SC_REGION_NULL || !sc_bitset_test(value, id)) continue;
        if (sc_bitset_test(&reach->origins, id) && (!writes || sc_bitset_test(&reach->writable, id))) continue;
        sc_bitset_set(&reach->origins, id);
        if (writes) sc_bitset_set(&reach->writable, id);
        reach->pending[reach->count++] = id;
    }
}

/* Add the memory that the references in the memory so far lead to. */
static void sc_region_reach_all(const ScRegionCheck *check, ScRegionReach *reach, const ScBitSet *state) {
    while (reach->count > 0) {
        ScRegionView memory = sc_region_memory(check, reach->pending[--reach->count]);
        for (uint32_t i = 0; i < sc_region_width(memory); ++i)
            if (!sc_region_unused(check, memory.layout, i)) sc_region_reach_value(check, reach, &state[memory.slot + i], sc_region_lane_type(memory.layout, i));
    }
}

/* The memory that the members [member, end) of an addressed object lead to. */
static const ScBitSet *sc_region_reach_below(ScRegionCheck *check, ScRegionReach *reach, const ScBitSet *state,
                                             const ScBitSet *address, uint32_t member, uint32_t end) {
    sc_region_reach_start(check, reach);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (id == SC_REGION_NULL || !sc_bitset_test(address, id)) continue;
        if (id <= SC_REGION_STATIC) sc_bitset_set(&reach->origins, id); /* It can lead to more of the same. */
        ScRegionView memory = sc_region_memory(check, id);
        ScRegionLanes lanes = sc_region_lanes(memory, member, end);
        for (uint32_t slot = lanes.first; slot < lanes.end; ++slot)
            if (!sc_region_unused(check, memory.layout, slot - memory.slot))
                sc_region_reach_value(check, reach, &state[slot], sc_region_lane_type(memory.layout, slot - memory.slot));
    }
    if (sc_bitset_test(&reach->origins, SC_REGION_UNKNOWN)) sc_bitset_set(&reach->writable, SC_REGION_UNKNOWN);
    sc_region_reach_all(check, reach, state);
    return &reach->origins;
}

/* Where the references of a call end up, to leave out those that cannot get there. */
typedef struct ScRegionWant {
    const ScType *leaf; /* nullptr takes any reference. */
    bool is_mut;        /* Only those that can be written through. */
} ScRegionWant;

static bool sc_region_can_hold(const ScType *to, const ScType *from) {
    ScRefRelation how = sc_type_ref_relation(sc_type_pointee(from), sc_type_pointee(to));
    return how.copied || how.derived;
}

static bool sc_region_wants(ScRegionWant want, const ScType *lane) {
    return (!want.is_mut || lane == nullptr || sc_type_is_mut_borrow(lane)) &&
           (want.leaf == nullptr || sc_region_can_hold(want.leaf, lane));
}

static void sc_region_substitute_input(ScRegionCheck *check, const ScBitSet *entry,
                                       const ScMirStmt *call, const ScRegionInput *input,
                                       ScRegionWant want, ScBitSet *value) {
    const ScBitSet *actual = sc_region_argument_leaf(check, entry, call, input->arg, input->leaf);
    if (input->member == SC_LOCAL_NONE) {
        if (input->projection == 0) {
            (void)sc_bitset_union_with(value, actual);
            return;
        }
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (!sc_bitset_test(actual, id)) continue;
            ScRegionView view = check->origins[id].view;
            bool matches = view.layout != nullptr && view.layout->origins == input->address_count;
            sc_bitset_set(value, matches ? id + input->projection : id);
        }
        return;
    }
    if (input->deep) {
        const ScBitSet *below = sc_region_reach_below(check, &check->below, entry, actual, input->member, input->end);
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (!sc_bitset_test(below, id)) continue;
            ScRegionView memory = sc_region_memory(check, id);
            if (id <= SC_REGION_STATIC) sc_bitset_set(value, id);
            for (uint32_t i = 0; i < sc_region_width(memory); ++i)
                if (!sc_region_unused(check, memory.layout, i) && sc_region_wants(want, sc_region_lane_type(memory.layout, i))) (void)sc_bitset_union_with(value, &entry[memory.slot + i]);
        }
        return;
    }
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (id == SC_REGION_NULL || !sc_bitset_test(actual, id)) continue;
        if (id == SC_REGION_UNKNOWN && check->unknown_memory.layout != nullptr) {
            (void)sc_bitset_union_with(value, &entry[check->unknown_memory.slot]);
        }
        const ScRegionOrigin *backing = &check->origins[id];
        ScRegionLanes lanes = sc_region_lanes(backing->view, input->member, input->end);
        for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) (void)sc_bitset_union_with(value, &entry[slot]);
        if (lanes.first == lanes.end) {
            bool unknown = backing->kind == SC_REGION_LOCAL || backing->kind == SC_REGION_ARENA;
            sc_bitset_set(value, unknown ? SC_REGION_UNKNOWN : id);
        }
    }
}

/* A read of an imported member may see a write through a different
 * formal. Compare physical region lanes in the frozen caller state.
 * This is a may relation. An unresolved non-null target cannot separate. */
static bool sc_region_shared_member(const ScRegionCheck *check, const ScBitSet *left, uint32_t i,
                                    const ScBitSet *right, uint32_t j) {
    for (uint32_t a = 0; a < check->origin_count; ++a) {
        if (a == SC_REGION_NULL || !sc_bitset_test(left, a)) continue;
        ScRegionLanes x = sc_region_lanes(check->origins[a].view, i, i + 1);
        for (uint32_t b = 0; b < check->origin_count; ++b) {
            if (b == SC_REGION_NULL || !sc_bitset_test(right, b)) continue;
            ScRegionLanes y = sc_region_lanes(check->origins[b].view, j, j + 1);
            if (a == SC_REGION_UNKNOWN || b == SC_REGION_UNKNOWN) return true;
            if (x.first != x.end && y.first != y.end && x.first == y.first) return true;
        }
    }
    return false;
}
static bool sc_region_nonempty(const ScBitSet *row) {
    for (uint32_t w = 0; w < row->num_words; ++w)
        if (row->words[w]) return true;
    return false;
}

static ScRegionBinding sc_region_binding(const ScRegionCheck *check, const ScBitSet *actual) {
    ScRegionBinding binding = { .actual = actual };
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (id == SC_REGION_NULL || !sc_bitset_test(actual, id)) continue;
        if (binding.present) binding.multiple = true;
        binding.present = true;
        ScRegionView view = check->origins[id].view;
        if (id == SC_REGION_UNKNOWN || (view.layout != nullptr && view.layout->coarse)) {
            binding.unknown = true;
            break;
        }
        binding.single = view;
    }
    return binding;
}

static void sc_region_add_writer(ScRegionCheck *check, ScRegionWriter writer) {
    if (check->writer_count == check->writer_cap) {
        if (check->writer_cap > SIZE_MAX / 2 / sizeof(ScRegionWriter)) abort();
        size_t cap = check->writer_cap ? 2 * check->writer_cap : 8;
        ScRegionWriter *rows = sc_arena_alloc_array(check->scratch, ScRegionWriter, cap);
        if (check->writer_count) memcpy(rows, check->writers, check->writer_count * sizeof(*rows));
        check->writers = rows;
        check->writer_cap = cap;
    }
    check->writers[check->writer_count++] = writer;
}

/* Prepare once per frozen entry. Outputs are unique by (arg, leaf).
 * No test of a mutable effect bit belongs in this index. */
static void sc_region_index_writers(ScRegionCheck *check, const ScBitSet *entry,
                                    const ScMirStmt *call, const ScRegionSummary *summary) {
    check->writer_count = 0;
    if (summary->output_count > check->binding_cap) {
        size_t cap = summary->output_count;
        if (cap > SIZE_MAX / 2 / sizeof(ScRegionBinding)) abort();
        check->binding_cap = 2 * cap;
        check->bindings = sc_arena_alloc_array(check->scratch, ScRegionBinding, check->binding_cap);
    }
    for (uint32_t p = 0; p < summary->output_count; ++p) {
        const ScRegionOutput *out = &summary->outputs[p];
        const ScBitSet *actual = sc_region_argument_leaf(check, entry, call, out->arg, out->leaf);
        check->bindings[p] = sc_region_binding(check, actual);
    }
    ScRegionBinding left = {};
    for (uint32_t k = 0; k < summary->input_count; ++k) {
        const ScRegionInput *in = &summary->inputs[k];
        if (in->member == SC_LOCAL_NONE || in->deep) continue;
        const ScBitSet *actual = sc_region_argument_leaf(check, entry, call, in->arg, in->leaf);
        if (actual != left.actual) left = sc_region_binding(check, actual);
        if (!left.present) continue;
        uint32_t own = UINT32_MAX;
        for (uint32_t p = 0; p < summary->output_count; ++p) {
            const ScRegionOutput *out = &summary->outputs[p];
            if (out->arg == in->arg && out->leaf == in->leaf && in->member < out->effect_count)
                own = out->first_effect + in->member;
        }
        for (uint32_t p = 0; p < summary->output_count; ++p) {
            const ScRegionOutput *out = &summary->outputs[p];
            if (out->arg == in->arg && out->leaf == in->leaf) continue;
            ScRegionBinding right = check->bindings[p];
            if (!right.present || !out->effect_count) continue;
            ScRegionWriter edge = {SC_REGION_NULL + 1 + k, own, out->first_effect, 1};
            if (left.unknown || right.unknown || in->end - in->member != 1 || out->layout->coarse) {
                edge.count = out->effect_count;
                sc_region_add_writer(check, edge);
            } else if (!left.multiple && !right.multiple) {
                if (in->member >= sc_region_width(left.single)) continue;
                uint32_t slot = left.single.slot + in->member;
                if (slot < right.single.slot) continue;
                uint32_t j = slot - right.single.slot;
                if (j >= sc_region_width(right.single) || j >= out->effect_count) continue;
                edge.first += j;
                sc_region_add_writer(check, edge);
            } else {
                for (uint32_t j = 0; j < out->effect_count; ++j) {
                    if (!sc_region_shared_member(check, actual, in->member, right.actual, j)) continue;
                    edge.first = out->first_effect + j;
                    sc_region_add_writer(check, edge);
                }
            }
        }
    }
}


/* Close a callee row under actual aliases before either region or
 * loan substitution. Scratch is caller-owned, consumed before reuse,
 * and never changes the callee summary (including on a recursive call). */
static bool sc_region_add_deep_writes(const ScRegionSummary *summary, ScBitSet *row);
static const ScBitSet *sc_region_call_inputs(ScRegionCheck *check, const ScBitSet *entry,
                                             const ScMirStmt *call, const ScRegionSummary *summary,
                                             const ScBitSet *origins) {
    if ((summary->output_count < 2 && summary->deep_count == 0) || !sc_region_nonempty(origins)) return origins;
    if (check->batch != SC_INDEXED) {
        sc_region_index_writers(check, entry, call, summary);
        if (check->batch == SC_NEW_CALL) check->batch = SC_INDEXED;
    }
    if (!check->writer_count && summary->deep_count == 0) return origins;
    ScBitSet *row = &check->call_inputs;
    if (row->num_words < origins->num_words) *row = sc_bitset_new(check->scratch, origins->num_bits);
    ScBitSet active = *row;
    active.num_bits = origins->num_bits;
    active.num_words = origins->num_words;
    check->active_inputs = active;
    sc_region_copy(&check->active_inputs, origins);
    /* Compact untriggered ranges in place. A fired range stays satisfied
     * for this row. Restore the full permutation on the next evaluation. */
    size_t pending = check->writer_count;
    bool changed;
    do {
        changed = false;
        size_t i = 0;
        while (i < pending) {
            ScRegionWriter edge = check->writers[i];
            if (!sc_bitset_test(&active, edge.trigger) &&
                (edge.own == UINT32_MAX || !sc_bitset_intersects(&active, &summary->effects[edge.own].writes))) {
                ++i;
                continue;
            }
            check->writers[i] = check->writers[--pending];
            check->writers[pending] = edge;
            for (uint32_t j = 0; j < edge.count; ++j) {
                const ScBitSet *writes = &summary->effects[edge.first + j].writes;
                changed |= sc_bitset_union_with(&active, writes);
            }
        }
        changed |= sc_region_add_deep_writes(summary, &active);
    } while (changed);
    return &check->active_inputs;
}

/* Deeper memory can be the same as any memory that the callee reads, so what
 * it stores there can come out of any member, and a deep read can see any store. */
static bool sc_region_add_deep_writes(const ScRegionSummary *summary, ScBitSet *row) {
    if (summary->deep_count == 0) return false;
    bool loads = false, deep = false;
    for (uint32_t j = 0; j < summary->input_count && !deep; ++j) {
        if (summary->inputs[j].member == SC_LOCAL_NONE || !sc_bitset_test(row, SC_REGION_NULL + 1 + j)) continue;
        loads = true;
        deep = summary->inputs[j].deep;
    }
    for (uint32_t e = 0; e < summary->effect_count && !loads; ++e) loads = sc_bitset_intersects(row, &summary->effects[e].writes);
    if (!loads) return false;
    bool changed = false;
    for (uint32_t e = 0; deep && e < summary->effect_count; ++e) changed |= sc_bitset_union_with(row, &summary->effects[e].writes);
    for (uint32_t d = 0; d < summary->deep_count; ++d) changed |= sc_bitset_union_with(row, &summary->effects[summary->deep[d].effect].writes);
    return changed;
}

static void sc_region_substitute(ScRegionCheck *check, const ScBitSet *entry, const ScMirStmt *call,
                                 const ScRegionSummary *summary, const ScBitSet *origins, ScRegionWant want, ScBitSet *value) {
    origins = sc_region_call_inputs(check, entry, call, summary, origins);
    sc_bitset_clear_all(value);
    for (uint32_t id = 0; id < origins->num_bits; ++id) {
        if (!sc_bitset_test(origins, id)) continue;
        if (id <= SC_REGION_NULL) {
            sc_bitset_set(value, id);
        } else if (id - (SC_REGION_NULL + 1) < summary->input_count) {
            sc_region_substitute_input(check, entry, call, &summary->inputs[id - (SC_REGION_NULL + 1)], want, value);
        } else {
            /* Escapes from the callee's stack or arenas are diagnosed there. */
            sc_bitset_set(value, SC_REGION_UNKNOWN);
        }
    }
}

static void sc_region_apply_effect(ScRegionCheck *check, ScBitSet *state, const ScBitSet *targets,
                                    uint32_t member, uint32_t end, const ScBitSet *value, bool weak) {
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(targets, id)) continue;
        if (id == SC_REGION_UNKNOWN && check->unknown_memory.layout != nullptr) {
            (void)sc_bitset_union_with(&state[check->unknown_memory.slot], value);
            continue;
        }
        ScRegionView dst = check->origins[id].view;
        ScRegionLanes lanes = sc_region_lanes(dst, member, end);
        for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) {
            if (weak || dst.weak || check->call_written[slot]) (void)sc_bitset_union_with(&state[slot], value);
            else sc_region_copy(&state[slot], value);
            check->call_written[slot] = true;
        }
    }
}

/* The different reference types of the memory that such a call can write, so
 * that a reference is only assumed in a place that can hold it. */
typedef struct ScRegionStored {
    const ScType *types[32]; /* nullptr for a collapsed layout */
    uint32_t count;
    bool any; /* More types than that: one group for all of them. */
} ScRegionStored;

static bool sc_region_in_group(const ScRegionStored *stored, uint32_t group, const ScType *lane) {
    const ScType *type = stored->types[group];
    return stored->any || type == lane || (type != nullptr && lane != nullptr && sc_types_equal(type, lane));
}

static ScRegionStored sc_region_stored_types(const ScRegionCheck *check) {
    ScRegionStored stored = {};
    for (uint32_t id = 0; id < check->origin_count && !stored.any; ++id) {
        if (!sc_bitset_test(&check->reach.writable, id)) continue;
        ScRegionView memory = sc_region_memory(check, id);
        for (uint32_t i = 0; i < sc_region_width(memory) && !stored.any; ++i) {
            if (sc_region_unused(check, memory.layout, i)) continue;
            const ScType *lane = sc_region_lane_type(memory.layout, i);
            uint32_t k = 0;
            while (k < stored.count && !sc_region_in_group(&stored, k, lane)) ++k;
            if (k < stored.count) continue;
            if (k == sizeof stored.types / sizeof *stored.types) stored = (ScRegionStored){ .count = 1, .any = true };
            else stored.types[stored.count++] = lane;
        }
    }
    return stored;
}

/* Add check->mapped to the lanes of one object that belong to the group. */
static bool sc_region_opaque_store(ScRegionCheck *check, ScBitSet *state, uint32_t id,
                                   const ScRegionStored *stored, uint32_t group) {
    ScRegionView memory = sc_region_memory(check, id);
    bool found = false;
    for (uint32_t i = 0; i < sc_region_width(memory); ++i) {
        if (sc_region_unused(check, memory.layout, i)) continue;
        if (stored != nullptr && !sc_region_in_group(stored, group, sc_region_lane_type(memory.layout, i))) continue;
        found = true;
        sc_region_record_write(check, id, memory.slot + i, &check->mapped);
        (void)sc_bitset_union_with(&state[memory.slot + i], &check->mapped);
    }
    return found;
}

static const ScBitSet *sc_region_deep_targets(ScRegionCheck *check, const ScBitSet *entry, const ScMirStmt *call, const ScRegionDeep *deep) {
    const ScBitSet *address = sc_region_argument_leaf(check, entry, call, deep->arg, deep->leaf);
    (void)sc_region_reach_below(check, &check->reach, entry, address, deep->member, deep->end);
    return &check->reach.writable;
}

/* What the callee stores below the members of its arguments can be in any
 * memory they lead to that holds such references. */
static void sc_region_call_deep_writes(ScRegionCheck *check, const ScBitSet *entry, ScBitSet *state,
                                       const ScMirStmt *call, const ScRegionSummary *summary, ScDiagEngine *diag) {
    for (uint32_t d = 0; d < summary->deep_count; ++d) {
        const ScBitSet *writes = &summary->effects[summary->deep[d].effect].writes;
        if (sc_bitset_count(writes) == 0) continue;
        const ScBitSet *targets = sc_region_deep_targets(check, entry, call, &summary->deep[d]);
        ScRegionStored stored = sc_region_stored_types(check);
        for (uint32_t g = 0; g < stored.count; ++g) {
            ScRegionWant want = { .leaf = stored.any ? nullptr : stored.types[g] };
            sc_region_substitute(check, entry, call, summary, writes, want, &check->mapped);
            for (uint32_t id = 0; id < check->origin_count; ++id) {
                if (!sc_bitset_test(targets, id) || !sc_region_opaque_store(check, state, id, &stored, g)) continue;
                sc_bitset_clear_all(&check->targets);
                sc_bitset_set(&check->targets, id);
                if (sc_region_check_store(check, &check->mapped, &check->targets, diag, call->span)) diag = nullptr;
            }
        }
    }
}

static void sc_region_call_writes(ScRegionCheck *check, const ScBitSet *entry, ScBitSet *state,
                                  const ScMirStmt *call, const ScRegionSummary *summary, ScDiagEngine *diag) {
    for (uint32_t o = 0; o < summary->output_count; ++o) {
        const ScRegionOutput *output = &summary->outputs[o];
        const ScBitSet *targets = sc_region_argument_leaf(check, entry, call, output->arg, output->leaf);
        bool weak = output->weak || sc_bitset_count(targets) != 1;
        for (uint32_t i = 0; i < output->effect_count; ++i) {
            const ScRegionEffect *effect = &summary->effects[output->first_effect + i];
            uint32_t end = sc_region_member_end(output->layout, i);
            ScRegionWant want = { .leaf = sc_region_lane_type(output->layout, i) };
            if (sc_bitset_count(&effect->writes) == 0) continue;
            sc_region_substitute(check, entry, call, summary, &effect->writes, want, &check->mapped);
            if (sc_region_check_store(check, &check->mapped, targets, diag, call->span)) diag = nullptr;
            if (check->summarize) {
                for (uint32_t id = 0; id < check->origin_count; ++id) {
                    if (!sc_bitset_test(targets, id)) continue;
                    ScRegionLanes lanes = sc_region_lanes(check->origins[id].view, i, end);
                    for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) sc_region_record_write(check, id, slot, &check->mapped);
                }
            }
            if (!summary->may_return) continue;
            sc_region_substitute(check, entry, call, summary, &effect->exit, want, &check->mapped);
            sc_region_apply_effect(check, state, targets, i, end, &check->mapped, weak);
        }
    }
    sc_region_call_deep_writes(check, entry, state, call, summary, diag);
}

static const ScType *sc_region_formal(const ScMirStmt *call, size_t arg) {
    const ScType *sig = call->callee_type;
    return sig != nullptr && sig->kind == SC_TY_FUNC && arg < sig->func.param_count ? sig->func.params[arg] : nullptr;
}

/* What a call without a visible body can do, from every function that it can
 * reach. Safe code cannot take the address of a foreign function, so a pointer
 * holds a function of the program, unless the program is not complete. */
typedef struct ScRegionTargets {
    bool stores;  /* It can store references in the memory it can write. */
    bool mutates; /* It can write through references that it loads. */
} ScRegionTargets;

static bool sc_region_is_spawn(const ScMirStmt *call) {
    const ScType *sig = call->callee_type;
    return sig != nullptr && sig->kind == SC_TY_FUNC && sig->func.builtin != nullptr &&
           sig->func.builtin->id == SC_BI_THREAD_SCOPE_SPAWN && call->call_arg_count == 3;
}

static ScRegionTargets sc_region_targets(const ScRegionCheck *check, const ScMirStmt *call) {
    const ScType *sig = call->callee_type;
    bool spawn = sc_region_is_spawn(call);
    if (sig != nullptr && sig->kind == SC_TY_FUNC && sig->func.builtin != nullptr && !spawn)
        return (ScRegionTargets){ .stores = true };
    if (sig == nullptr || sig->kind != SC_TY_FUNC || !check->program->is_complete ||
        (call->callee_name != SC_SYM_NONE && !spawn)) return (ScRegionTargets){ .stores = true, .mutates = true };
    size_t given = spawn ? 1 : sig->func.param_count; /* A thread body takes the payload. */
    ScRegionTargets targets = {};
    for (size_t i = 0; i < check->program->count; ++i) {
        const ScMirFunc *fn = check->program->functions[i].fn;
        const ScRegionSummary *summary = &check->program->functions[i].summary;
        size_t params = 0;
        while (params < fn->local_count && fn->locals[params].is_param) ++params;
        if (!fn->address_taken || params != given) continue;
        targets.mutates |= summary->mutates.words != nullptr;
        for (uint32_t e = 0; e < summary->effect_count; ++e) targets.stores |= sc_bitset_count(&summary->effects[e].writes) != 0;
    }
    return targets;
}

static const ScType *sc_region_passed_type(const ScRegionCheck *check, const ScMirStmt *call, uint32_t a, uint32_t leaf) {
    const ScType *formal = sc_region_formal(call, a);
    if (sc_type_is_reference(formal)) return formal;
    return sc_region_lane_type(sc_region_local_view(check, sc_place_local(call->ref_args[a])).layout, leaf);
}

/* The memory that a call without a visible body can reach: the origins of its
 * arguments, and of every reference in that memory, at any depth. */
static void sc_region_reach(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call, uint32_t first, uint32_t end) {
    check->used = nullptr;
    sc_region_reach_start(check, &check->reach);
    for (uint32_t a = first; a < end; ++a) {
        ScRegionView actual = sc_region_local_view(check, sc_place_local(call->ref_args[a]));
        for (uint32_t l = 0; l < sc_region_width(actual); ++l)
            sc_region_reach_value(check, &check->reach, &state[actual.slot + l], sc_region_passed_type(check, call, a, l));
    }
    sc_region_reach_all(check, &check->reach, state);
}

/* Every reference that such a call could put where a `leaf` is held. */
static void sc_region_opaque_value(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call,
                                   const ScType *leaf, ScBitSet *value) {
    sc_bitset_clear_all(value);
    sc_bitset_set(value, SC_REGION_UNKNOWN);
    for (uint32_t a = sc_region_is_spawn(call); a < call->call_arg_count; ++a) {
        ScRegionView actual = sc_region_local_view(check, sc_place_local(call->ref_args[a]));
        for (uint32_t l = 0; l < sc_region_width(actual); ++l) {
            /* _Noescape covers the reference itself, not references read through it. */
            const ScType *from = sc_region_passed_type(check, call, a, l);
            if (from != nullptr && from->kind == SC_TY_PTR && from->ptr.is_noescape) continue;
            if (sc_region_can_hold(leaf, from)) (void)sc_bitset_union_with(value, &state[actual.slot + l]);
        }
    }
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(&check->reach.origins, id)) continue;
        ScRegionView memory = sc_region_memory(check, id);
        for (uint32_t i = 0; i < sc_region_width(memory); ++i) {
            if (sc_region_can_hold(leaf, sc_region_lane_type(memory.layout, i)))
                (void)sc_bitset_union_with(value, &state[memory.slot + i]);
        }
    }
}

static void sc_region_mutations(ScRegionCheck *check, const ScBitSet *targets, uint16_t field);
static void sc_region_opaque_call(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *call,
                                   ScRegionView dst, ScDiagEngine *diag) {
    ScRegionTargets targets = sc_region_targets(check, call);
    bool spawn = sc_region_is_spawn(call);
    sc_region_reach(check, state, call, spawn, (uint32_t)call->call_arg_count); /* A thread cannot reach its scope. */
    /* The call may use whatever it can reach. */
    bool reads = false;
    for (uint32_t id = 0; id < check->origin_count && !reads; ++id)
        reads = sc_bitset_test(&check->reach.origins, id) && sc_region_width(sc_region_memory(check, id)) != 0;
    if (reads || sc_region_width(dst) != 0) {
        sc_region_opaque_value(check, state, call, nullptr, &check->mapped);
        if (sc_region_read_value(check, &check->mapped, diag, call->span)) diag = nullptr;
    }
    if (targets.mutates) sc_region_mutations(check, &check->reach.writable, 0);
    for (uint32_t i = 0; i < sc_region_width(dst); ++i) {
        const ScType *type = sc_region_leaf_type(dst.layout, i);
        if (!sc_region_is_static(type)) sc_region_opaque_value(check, state, call, sc_region_lane_type(dst.layout, i), &check->mapped);
        sc_region_copy(&check->call_entry[dst.slot + i], sc_region_is_static(type) ? &check->static_value : &check->mapped);
    }
    if (spawn) {
        /* The scope keeps every reference that its thread was given. */
        sc_region_opaque_value(check, state, call, nullptr, &check->mapped);
        sc_region_copy(&check->targets, sc_region_argument_leaf(check, state, call, 0, 0));
        if (sc_region_check_store(check, &check->mapped, &check->targets, diag, call->span)) diag = nullptr;
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (sc_bitset_test(&check->targets, id)) sc_region_opaque_store(check, state, id, nullptr, 0);
        }
    }
    if (targets.stores && reads) {
        ScRegionStored stored = sc_region_stored_types(check);
        for (uint32_t g = 0; g < stored.count; ++g) {
            sc_region_opaque_value(check, state, call, stored.any ? nullptr : stored.types[g], &check->mapped);
            for (uint32_t id = 0; id < check->origin_count; ++id) {
                if (!sc_bitset_test(&check->reach.writable, id) || !sc_region_opaque_store(check, state, id, &stored, g)) continue;
                sc_bitset_clear_all(&check->targets);
                sc_bitset_set(&check->targets, id);
                if (sc_region_check_store(check, &check->mapped, &check->targets, diag, call->span)) diag = nullptr;
            }
        }
    }
    for (uint32_t i = 0; i < sc_region_width(dst); ++i) sc_region_copy(&state[dst.slot + i], &check->call_entry[dst.slot + i]);
}

/* A mutation records access through an input, including an input loaded
 * from self. This is independent of the value left in the target. */
static void sc_region_mutations(ScRegionCheck *check, const ScBitSet *targets, uint16_t field) {
    if (!check->summarize) return;
    ScBitSet *row = &check->summary.mutates;
    for (uint32_t i = 0; i < check->summary.input_count; ++i) {
        uint32_t id = SC_REGION_NULL + 1 + i;
        if (!sc_bitset_test(targets, id)) continue;
        if (!row->words) {
            *row = sc_bitset_new(check->scratch, check->origin_count);
            check->summary.written_fields = sc_arena_alloc_array(check->scratch, uint16_t, check->summary.input_count);
        }
        uint16_t *selection = &check->summary.written_fields[i];
        if (sc_bitset_test(row, id)) {
            if (!*selection || *selection == field) continue;
            *selection = 0;
        } else {
            *selection = field;
        }
        sc_bitset_set(row, id);
        check->summary_changed = true;
    }
}

/* Function bodies and opaque calls trust a _Static reference, so every value
 * that acquires the qualifier has to refer to static storage. */
static uint32_t sc_region_not_static(const ScRegionCheck *check, const ScBitSet *value, const ScType *want,
                                     const ScType *got) {
    if (want == nullptr || !sc_region_is_static(want) || (got != nullptr && sc_region_is_static(got))) return SC_REGION_NULL;
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        const ScRegionOrigin *origin = &check->origins[id];
        if (origin->kind == SC_REGION_STATIC || origin->kind == SC_REGION_NULL || !sc_bitset_test(value, id)) continue;
        if (origin->kind == SC_REGION_PARAM && origin->input_member == SC_LOCAL_NONE &&
            sc_region_is_static(origin->parameter->type)) continue;
        return id;
    }
    return SC_REGION_NULL;
}

static bool sc_region_check_static(const ScRegionCheck *check, const ScBitSet *value, const ScType *want,
                                   const ScType *got, ScDiagEngine *diag, ScSpan span) {
    uint32_t id = diag == nullptr ? SC_REGION_NULL : sc_region_not_static(check, value, want, got);
    if (id == SC_REGION_NULL) return false;
    ScRegionKind kind = check->origins[id].kind;
    if (kind == SC_REGION_LOCAL || kind == SC_REGION_PARAM || kind == SC_REGION_ARENA) {
        sc_region_escape(check, diag, span, id, false);
    } else {
        sc_diag_error(diag, "SC0405", span, "cannot prove that a _Static reference refers to static storage");
    }
    return true;
}

static const ScType *sc_region_view_type(ScRegionView view) {
    return view.layout == nullptr ? nullptr : view.layout->type;
}

static bool sc_region_is_noescape(const ScRegionOrigin *origin) {
    return origin->kind == SC_REGION_PARAM && origin->input_member == SC_LOCAL_NONE &&
           origin->parameter->type->kind == SC_TY_PTR && origin->parameter->type->ptr.is_noescape;
}

static void sc_region_check_copy(const ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *stmt,
                                 ScDiagEngine *diag) {
    ScRegionView src = sc_region_local_view(check, stmt->src);
    const ScBitSet *value = sc_region_width(src) == 1 ? &state[src.slot] : sc_region_untracked(check, stmt->src.local);
    (void)sc_region_check_static(check, value, sc_region_view_type(sc_region_local_view(check, stmt->dst)),
                                 sc_region_view_type(src), diag, stmt->span);
}

static void sc_region_check_arguments(const ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call,
                                      ScDiagEngine *diag) {
    for (uint32_t a = 0; a < call->call_arg_count; ++a) {
        const ScType *formal = sc_region_formal(call, a);
        if (formal == nullptr || formal->kind != SC_TY_PTR) continue;
        uint32_t local = call->ref_args[a];
        (void)sc_region_check_static(check, sc_region_argument_leaf(check, state, call, a, 0), formal,
                                     local < check->fn->local_count ? check->fn->locals[local].type : nullptr, diag, call->span);
    }
}

/* A call uses the references it is given, also one that came out of a record. */
static void sc_region_use_arguments(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call) {
    if (!check->summarize) return;
    for (uint32_t a = 0; a < call->call_arg_count; ++a) {
        uint32_t local = call->ref_args[a];
        if (local < check->fn->local_count && sc_type_is_reference(check->fn->locals[local].type))
            (void)sc_region_read_value(check, sc_region_pointer(check, state, local), nullptr, call->span);
    }
}

static bool sc_region_call(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    const ScRegionCheck *callee = sc_region_callee(check->program, stmt->callee_name);
    check->used = callee ? &callee->summary : nullptr;
    ScRegionView dst = sc_region_local_view(check, stmt->dst);
    sc_region_check_arguments(check, state, stmt, diag);
    sc_region_use_arguments(check, state, stmt);
    if (callee == nullptr) {
        sc_region_opaque_call(check, state, stmt, dst, diag);
        return true;
    }
    const ScRegionSummary *summary = &callee->summary;
    const ScBitSet *entry = state;
    check->batch = SC_NEW_CALL;
    if (summary->output_count != 0) {
        /* All substitutions observe the state at call entry, even if two out
         * arguments can address the same caller storage. */
        for (uint32_t i = 0; i < check->slot_count; ++i) sc_region_copy(&check->call_entry[i], &state[i]);
        memset(check->call_written, 0, check->slot_count * sizeof(*check->call_written));
        entry = check->call_entry;
    }
    if (diag != nullptr || check->summarize) {
        sc_region_substitute(check, entry, stmt, summary, &summary->reads, (ScRegionWant){}, &check->mapped);
        if (sc_region_read_value(check, &check->mapped, diag, stmt->span)) diag = nullptr;
    }
    if (check->summarize && summary->mutates.words) {
        sc_region_substitute(check, entry, stmt, summary, &summary->mutates, (ScRegionWant){ .is_mut = true }, &check->mapped);
        /* Preserve a field only for one unprojected source. Multiple
         * input paths (including alias feeds) require the whole root. */
        uint16_t field = 0;
        if (sc_bitset_count(&summary->mutates) == 1 && summary->output_count < 2) {
            for (uint32_t j = 0; j < summary->input_count; ++j) {
                if (summary->inputs[j].projection == 0 && !summary->inputs[j].deep &&
                    sc_bitset_test(&summary->mutates, SC_REGION_NULL + 1 + j))
                    field = summary->written_fields[j];
            }
        }
        sc_region_mutations(check, &check->mapped, field);
    }
    if (summary->output_count != 0) sc_region_call_writes(check, entry, state, stmt, summary, diag);
    if (!summary->may_return) { check->batch = SC_ROW_ONLY; return false; }
    /* Calls without output effects still need simultaneous replacement.
     * Gather only the result lanes when entry aliases state. */
    ScBitSet *result = entry == state ? check->call_entry : state;
    for (uint32_t i = 0; i < sc_region_width(dst); ++i) {
        ScBitSet *value = &result[dst.slot + i];
        if (i < summary->return_count) {
            ScRegionWant want = { .leaf = sc_region_lane_type(dst.layout, i) };
            sc_region_substitute(check, entry, stmt, summary, &summary->returns[i], want, value);
        } else {
            sc_region_copy(value, &check->unknown);
        }
    }
    check->batch = SC_ROW_ONLY;
    if (result != state) {
        for (uint32_t i = 0; i < sc_region_width(dst); ++i)
            sc_region_copy(&state[dst.slot + i], &result[dst.slot + i]);
    }
    return true;
}

static void sc_region_exit_summary(ScRegionCheck *check, const ScBitSet *state) {
    if (!check->summary.may_return) {
        check->summary.may_return = true;
        check->summary_changed = true;
    }
    for (uint32_t arg = 0; arg < check->fn->local_count && check->fn->locals[arg].is_param; ++arg) {
        const ScRegionLocal *local = &check->locals[arg];
        for (uint32_t leaf = 0; leaf < sc_region_width(local->view); ++leaf) {
            const ScRegionParameter *parameter = &local->parameters[leaf];
            for (uint32_t i = 0; i < sc_region_width(parameter->pointee); ++i) {
                sc_region_add_summary(check, &check->summary.effects[parameter->first_effect + i].exit,
                                      &state[parameter->pointee.slot + i]);
            }
        }
    }
}

/* Allocate a contiguous range once per layout. A scalar local retains
 * its original holder, and a projected leaf reuses its root's range. */
static void sc_region_range(ScRegionCheck *check, ScLoanRange **list, ScRegionView view, bool weak) {
    uint32_t width = sc_region_width(view);
    if (!width) return;
    ScLoanRange *range = sc_arena_alloc(check->export_arena, ScLoanRange);
    *range = (ScLoanRange){ .first = check->holders[view.slot], .width = width,
                            .weak = weak || view.weak, .next = *list };
    *list = range;
}

static void sc_region_leaf_holder(ScRegionCheck *check, ScLoanRange **list, uint32_t slot, bool weak) {
    ScLoanRange *r = sc_arena_alloc(check->export_arena, ScLoanRange);
    *r = (ScLoanRange){ .first = check->holders[slot], .width = 1, .weak = weak, .next = *list };
    *list = r;
}

/* The reference a holder can have, or nullptr if it stands for several. */
static const ScType *sc_region_holder_type(const ScRegionCheck *check, uint32_t holder) {
    const ScMirFunc *fn = check->export_fn;
    return holder < fn->local_count ? fn->locals[holder].type : fn->loan_types[holder - fn->local_count];
}

/* Say for each source of a call row how its references reach a leaf of the
 * given type. A call reborrows an argument that is itself a reference. */
static void sc_region_relate(const ScRegionCheck *check, ScLoanCall *call, ScLoanEffect *row, const ScType *leaf) {
    const ScType *to = sc_type_pointee(leaf);
    row->is_mut = leaf == nullptr || sc_type_is_mut_borrow(leaf);
    for (ScLoanRange *r = row->sources; r != nullptr; r = r->next) {
        ScRefRelation how = sc_type_ref_relation(sc_type_pointee(sc_region_holder_type(check, r->first)), to);
        if (row->returned_parent && r->direct) how = (ScRefRelation){ .derived = true };
        /* If it can be either, count it as derived: a loan of its own also covers the same reference. */
        row->may_copy |= how.copied && (how.derived || row->returned_parent);
        if (how.derived || !how.copied) how = (ScRefRelation){ .derived = true };
        r->copied = how.copied;
        r->derived = how.derived;
        row->issues |= how.derived && !row->returned_parent;
    }
    call->issued += row->issues;
}

/* The arena object that an address refers to, as loans name it, or 0. */
static uint32_t sc_region_loan_object(const ScRegionCheck *check, uint32_t id) {
    if (check->origins[id].kind != SC_REGION_ARENA) return 0;
    for (uint32_t l = 0; l < check->fn->local_count; ++l) {
        const ScRegionAllocation *site = &check->allocations[l];
        if (site->arena == nullptr) continue;
        if (id >= site->recent.origin && id - site->recent.origin < site->recent.layout->origins) return sc_loan_object(l, false);
        if (id >= site->older.origin && id - site->older.origin < site->older.layout->origins) return sc_loan_object(l, true);
    }
    return 0;
}

/* The holder of an argument that is itself a reference. The call writes through
 * the variable it came from, so that one tells whether the value is still valid. */
static void sc_region_direct_holder(ScRegionCheck *check, const ScMirStmt *s, uint32_t arg, uint32_t slot, ScLoanRange **list) {
    sc_region_leaf_holder(check, list, slot, false);
    uint32_t local = s->ref_args[arg], named = s->call_args[arg];
    (*list)->direct = local < check->fn->local_count && sc_type_is_reference(check->fn->locals[local].type);
    if ((*list)->direct && named < check->fn->local_count && sc_type_is_reference(check->fn->locals[named].type)) (*list)->first = named;
}

/* Substitute caller holder IDs, never callee region bit numbers. */
static void sc_region_input_holders(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s,
                                    const ScRegionInput *input, ScRegionWant want, ScLoanRange **list) {
    uint32_t local = s->ref_args[input->arg];
    ScRegionView value = sc_region_local_view(check, sc_place_local(local));
    if (input->leaf >= sc_region_width(value)) return;
    uint32_t slot = value.slot + input->leaf;
    if (input->member == SC_LOCAL_NONE) {
        sc_region_direct_holder(check, s, input->arg, slot, list);
        return;
    }
    if (input->deep) {
        const ScBitSet *below = sc_region_reach_below(check, &check->below, state, &state[slot], input->member, input->end);
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (!sc_bitset_test(below, id)) continue;
            ScRegionView memory = sc_region_memory(check, id);
            for (uint32_t i = 0; i < sc_region_width(memory); ++i)
                if (!sc_region_unused(check, memory.layout, i) && sc_region_wants(want, sc_region_lane_type(memory.layout, i))) sc_region_leaf_holder(check, list, memory.slot + i, false);
        }
        return;
    }
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(&state[slot], id)) continue;
        if (id == SC_REGION_UNKNOWN && check->unknown_memory.layout != nullptr)
            sc_region_leaf_holder(check, list, check->unknown_memory.slot, false);
        ScRegionLanes lanes = sc_region_lanes(check->origins[id].view, input->member, input->end);
        for (uint32_t lane = lanes.first; lane < lanes.end; ++lane) {
            sc_region_leaf_holder(check, list, lane, false);
            (*list)->object = sc_region_loan_object(check, id);
        }
    }
}

/* Resolve the address temporary used by a member load/store to an
 * unmodified formal. Only a whole scalar member of a unique local
 * record is eligible. The caller target is frozen at diagnostic replay. */
static bool sc_region_same_leaf(const ScRegionCheck *check, const ScBitSet *state,
                                const ScMirStmt *call, const ScMirFunc *fn, const ScMirBlock *block,
                                size_t index, ScMirPlace place, uint32_t root, uint32_t member) {
    if (!place.has_deref || !place.ref_path || place.has_index || place.overlap_at) return false;
    uint32_t p = place.local;
    if (p >= fn->local_count) return false;
    if (!fn->locals[p].is_param) {
        if (!fn->locals[p].is_temp) return false;
        while (index) {
            const ScMirStmt *copy = &block->stmts[--index];
            if (copy->kind != SC_MIR_REF || copy->dst.local != p) continue;
            if (copy->ref_kind != SC_REF_COPY || copy->src.has_deref || copy->src.ref_path) return false;
            p = copy->src.local;
            break;
        }
    }
    if (p >= fn->local_count || !fn->locals[p].is_param || p >= call->call_arg_count) return false;
    const ScType *type = fn->locals[p].type;
    ScRegionView base = check->origins[root].view;
    if (type->kind != SC_TY_PTR || type->ptr.inner->kind != SC_TY_STRUCT ||
        type->ptr.inner->record != base.layout->type->record) return false;
    const ScBitSet *actual = sc_region_argument_leaf(check, state, call, p, 0);
    if (sc_bitset_count(actual) != 1 || !sc_bitset_test(actual, root)) return false;
    ScRegionView leaf = sc_region_project(base, place.ref_path);
    return !leaf.weak && sc_region_width(leaf) == 1 && leaf.slot == base.slot + member &&
           !leaf.layout->coarse && sc_type_is_reference(leaf.layout->type);
}

/* Compute reachability WITHOUT a complete store. Each block emits
 * either its incoming bit or false. A read before the first store
 * witnesses a surviving entry alternative. */
static bool sc_region_covered(const ScMirFunc *fn, const bool *kills, const bool *early) {
    bool *open = calloc(fn->block_count, sizeof(bool));
    if (!open) abort();
    bool changed, covered = true;
    do {
        changed = false;
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScMirBlock *block = &fn->blocks[b];
            bool path = b == 0;
            for (size_t i = 0; i < block->pred_count; ++i) path |= open[block->preds[i]];
            if (!path) continue;
            if (early[b] || (!kills[b] && block->term.kind == SC_TERM_RETURN)) covered = false;
            if (!kills[b] && !open[b]) open[b] = changed = true;
        }
    } while (changed);
    free(open);
    return covered;
}

/* A normal-return certificate for the returned loan row only. Preserve
 * all store sources (even if superseded). No may row is used as a kill. */
static bool sc_region_replaced(const ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call,
                               const ScRegionCheck *callee, const ScRegionInput *in, const ScBitSet *returned) {
    const ScMirFunc *fn = callee->fn;
    if (!fn || !fn->block_count || !callee->summary.may_return || in->member == SC_LOCAL_NONE || in->deep ||
        in->arg >= call->call_arg_count || in->leaf || callee->summary.output_count < 2) return false;
    const ScBitSet *actual = sc_region_argument_leaf(check, state, call, in->arg, 0);
    if (sc_bitset_count(actual) != 1) return false;
    uint32_t root = 0;
    while (root < check->origin_count && !sc_bitset_test(actual, root)) ++root;
    if (root == check->origin_count || check->origins[root].kind != SC_REGION_LOCAL) return false;
    ScRegionView view = check->origins[root].view;
    if (view.weak || in->member >= sc_region_width(view) || view.layout->coarse ||
        view.layout->type->kind != SC_TY_STRUCT || view.origin != check->locals[check->origins[root].local].view.origin)
        return false;
    bool *kills = calloc(fn->block_count, sizeof(bool));
    bool *early = calloc(fn->block_count, sizeof(bool));
    if (!kills || !early) abort();
    bool valid = true, loaded = false;
    for (uint32_t b = 0; valid && b < fn->block_count; ++b) {
        const ScMirBlock *block = &fn->blocks[b];
        for (size_t i = 0; valid && i < block->stmt_count; ++i) {
            const ScMirStmt *s = &block->stmts[i];
            switch (s->kind) {
                case SC_MIR_REF:
                    if (s->ref_kind == SC_REF_USE) break;
                    if (s->ref_kind == SC_REF_COPY) {
                        valid = s->dst.local < fn->local_count && fn->locals[s->dst.local].is_temp &&
                                !s->src.has_deref && !s->src.ref_path;
                        break;
                    }
                    if (s->ref_kind == SC_REF_LOAD) {
                        loaded = true;
                        early[b] |= !kills[b];
                        valid = s->dst.local < fn->local_count && fn->locals[s->dst.local].is_temp &&
                                sc_region_same_leaf(check, state, call, fn, block, i, s->src, root, in->member);
                        break;
                    }
                    uint32_t src = s->src.local;
                    valid = s->ref_kind == SC_REF_STORE && src < fn->local_count && src < call->call_arg_count &&
                            fn->locals[src].is_param && sc_type_is_reference(fn->locals[src].type) &&
                            !s->src.has_deref && !s->src.ref_path &&
                            sc_region_same_leaf(check, state, call, fn, block, i, s->dst, root, in->member) &&
                            sc_bitset_test(returned, callee->locals[src].parameters[0].origin);
                    kills[b] |= valid;
                    break;
                case SC_MIR_INIT: case SC_MIR_READ_PLACE: case SC_MIR_NULL_CHECK:
                case SC_MIR_DEREF_READ: case SC_MIR_DEREF_WRITE: case SC_MIR_NONNULL_STORE:
                case SC_MIR_RETURN_VAL: case SC_MIR_BOUNDS_CHECK: break;
                default: valid = false; break;
            }
        }
    }
    bool result = valid && loaded && sc_region_covered(fn, kills, early);
    free(early);
    free(kills);
    return result;
}

/* What sc_region_opaque_call says about regions, for loans: a call without a
 * body may use every reference it can reach, and keep any of them in its
 * result and in the reference memory it can write. */
static void sc_region_opaque_sources(ScRegionCheck *check, const ScMirStmt *s, const ScType *leaf, ScLoanEffect *row) {
    for (uint32_t a = sc_region_is_spawn(s); a < s->call_arg_count; ++a) {
        uint32_t local = s->ref_args[a];
        ScRegionView actual = sc_region_local_view(check, sc_place_local(local));
        for (uint32_t l = 0; l < sc_region_width(actual); ++l) {
            const ScType *from = sc_region_passed_type(check, s, a, l);
            if (from != nullptr && from->kind == SC_TY_PTR && from->ptr.is_noescape) continue;
            if (!sc_region_can_hold(leaf, from)) continue;
            sc_region_direct_holder(check, s, a, actual.slot + l, &row->sources);
            row->sources->writes_through = from == nullptr || sc_type_is_mut_borrow(from);
        }
    }
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(&check->reach.origins, id)) continue;
        ScRegionView memory = sc_region_memory(check, id);
        for (uint32_t i = 0; i < sc_region_width(memory); ++i) {
            const ScType *from = sc_region_lane_type(memory.layout, i);
            if (!sc_region_can_hold(leaf, from)) continue;
            sc_region_leaf_holder(check, &row->sources, memory.slot + i, false);
            row->sources->writes_through = from == nullptr || sc_type_is_mut_borrow(from);
        }
    }
}

static ScLoanEffect *sc_region_add_row(ScRegionCheck *check, ScLoanCall *call, uint32_t *count) {
    ScLoanEffect *row = sc_arena_alloc(check->export_arena, ScLoanEffect);
    ScLoanEffect **tail = &call->effects;
    while (*tail != nullptr) tail = &(*tail)->next;
    *tail = row;
    ++*count;
    return row;
}

/* Until its scope ends, a thread uses the references that it was given, and
 * has those that it can write through to itself. */
static void sc_region_export_scope(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s, ScLoanCall *call, uint32_t *count) {
    ScLoanEffect *held = sc_region_add_row(check, call, count);
    ScLoanEffect *taken = sc_region_add_row(check, call, count);
    taken->taken = true;
    call->issues_loan = true;
    sc_region_opaque_sources(check, s, nullptr, held);
    for (ScLoanRange *r = held->sources; r != nullptr; r = r->next) {
        r->copied = true;
        if (!r->writes_through) continue;
        ScLoanRange *own = sc_arena_alloc(check->export_arena, ScLoanRange);
        *own = *r;
        own->next = taken->sources;
        taken->sources = own;
    }
    const ScBitSet *scope = sc_region_argument_leaf(check, state, s, 0, 0);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(scope, id)) continue;
        ScRegionView memory = sc_region_memory(check, id);
        for (uint32_t i = 0; i < sc_region_width(memory); ++i) {
            sc_region_leaf_holder(check, &held->destinations, memory.slot + i, true);
            sc_region_leaf_holder(check, &taken->destinations, memory.slot + i, true);
        }
    }
}

static void sc_region_export_opaque(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s) {
    if (!s->call_arg_count) return;
    ScRegionTargets targets = sc_region_targets(check, s);
    bool spawn = sc_region_is_spawn(s);
    ScRegionView dst = sc_region_local_view(check, s->dst);
    ScLoanCall *call = sc_arena_alloc(check->export_arena, ScLoanCall);
    call->reads = sc_arena_alloc_array(check->export_arena, ScLoanRange *, s->call_arg_count);
    s->loan_call = call;
    for (uint32_t a = spawn; a < s->call_arg_count; ++a) {
        uint32_t local = s->ref_args[a];
        ScRegionView actual = sc_region_local_view(check, sc_place_local(local));
        /* The call itself uses an argument that is a reference. */
        if (sc_region_width(actual) == 0 || sc_type_is_reference(check->fn->locals[local].type)) continue;
        for (uint32_t l = 0; l < sc_region_width(actual); ++l) {
            const ScType *lane = sc_region_lane_type(actual.layout, l);
            sc_region_leaf_holder(check, &call->reads[a], actual.slot + l, false);
            call->reads[a]->writes_through = targets.mutates && (lane == nullptr || sc_type_is_mut_borrow(lane));
            call->reads[a]->root = a << 16;
        }
    }
    for (uint32_t a = spawn; a < s->call_arg_count; ++a) {
        sc_region_reach(check, state, s, a, a + 1);
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (!sc_bitset_test(&check->reach.origins, id)) continue;
            ScRegionView memory = sc_region_memory(check, id);
            for (uint32_t i = 0; i < sc_region_width(memory); ++i) {
                const ScType *lane = sc_region_lane_type(memory.layout, i);
                sc_region_leaf_holder(check, &call->reads[a], memory.slot + i, false);
                call->reads[a]->writes_through = targets.mutates && (lane == nullptr || sc_type_is_mut_borrow(lane));
                call->reads[a]->root = a << 16;
            }
        }
    }
    sc_region_reach(check, state, s, spawn, (uint32_t)s->call_arg_count);
    uint32_t count = 0;
    if (sc_type_is_reference(check->fn->locals[s->dst.local].type)) {
        const ScType *result = check->fn->locals[s->dst.local].type;
        if (!sc_region_is_static(result)) {
            ScLoanEffect *row = sc_region_add_row(check, call, &count);
            row->returned_parent = true;
            sc_region_opaque_sources(check, s, result, row);
            sc_region_relate(check, call, row, result);
        }
    } else {
        for (uint32_t i = 0; i < sc_region_width(dst); ++i) {
            const ScType *lane = sc_region_lane_type(dst.layout, i);
            ScLoanEffect *row = sc_region_add_row(check, call, &count);
            sc_region_opaque_sources(check, s, lane, row);
            sc_region_leaf_holder(check, &row->destinations, dst.slot + i, false);
            sc_region_relate(check, call, row, lane);
        }
    }
    if (spawn) sc_region_export_scope(check, state, s, call, &count);
    if (targets.stores) {
        ScRegionStored stored = sc_region_stored_types(check);
        for (uint32_t g = 0; g < stored.count; ++g) {
            const ScType *lane = stored.any ? nullptr : stored.types[g];
            ScLoanEffect *row = sc_region_add_row(check, call, &count);
            sc_region_opaque_sources(check, s, lane, row);
            sc_region_relate(check, call, row, lane);
            for (uint32_t id = 0; id < check->origin_count; ++id) {
                if (!sc_bitset_test(&check->reach.writable, id)) continue;
                ScRegionView memory = sc_region_memory(check, id);
                for (uint32_t i = 0; i < sc_region_width(memory); ++i)
                    if (sc_region_in_group(&stored, g, sc_region_lane_type(memory.layout, i)))
                        sc_region_leaf_holder(check, &row->destinations, memory.slot + i, true);
            }
        }
    }
    if (count > check->export_fn->loan_scratch) check->export_fn->loan_scratch = count;
}

/* The references that a call uses beyond its reference arguments, which it
 * always uses: those inside a record argument and those it loads. */
/* The input for what the memory of input j leads to. */
static uint32_t sc_region_input_below(const ScRegionSummary *summary, uint32_t j) {
    const ScRegionInput *in = &summary->inputs[j];
    if (in->member == SC_LOCAL_NONE) return SC_BELOW_ANY;
    for (uint32_t k = j; k < summary->input_count; ++k) {
        const ScRegionInput *deep = &summary->inputs[k];
        if (deep->arg != in->arg || deep->leaf != in->leaf) break;
        if (deep->deep && in->member >= deep->member && in->member < deep->end) return SC_REGION_NULL + 1 + k;
    }
    return 0;
}

static void sc_region_export_uses(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s, const ScRegionSummary *summary,
                                  ScLoanCall *call, bool *arg_writes, const ScBitSet *facts, bool writes) {
    const ScBitSet *row = sc_region_call_inputs(check, state, s, summary, facts);
    for (uint32_t j = 0; j < summary->input_count; ++j) {
        const ScRegionInput *in = &summary->inputs[j];
        uint32_t id = SC_REGION_NULL + 1 + j;
        if (in->arg >= s->call_arg_count || !sc_bitset_test(row, id)) continue;
        uint32_t local = s->ref_args[in->arg];
        if (in->member == SC_LOCAL_NONE && local < check->fn->local_count &&
            sc_type_is_reference(check->fn->locals[local].type)) {
            arg_writes[in->arg] |= writes;
            continue;
        }
        ScLoanRange *before = call->reads[in->arg];
        sc_region_input_holders(check, state, s, in, (ScRegionWant){ .is_mut = writes }, &call->reads[in->arg]);
        for (ScLoanRange *r = call->reads[in->arg]; r != before; r = r->next) {
            r->root = in->arg << 16 | in->leaf;
            r->input = id;
            r->below = sc_region_input_below(summary, j);
            r->writes_through = writes;
            r->written_field = writes && !in->deep && sc_bitset_test(facts, id) ? summary->written_fields[j] : 0;
        }
    }
}

/* The holders that the inputs of a closed callee row stand for. */
static void sc_region_row_sources(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s, const ScRegionCheck *callee,
                                  const ScBitSet *inputs, const ScType *leaf, ScLoanEffect *row) {
    const ScRegionSummary *summary = &callee->summary;
    for (uint32_t j = 0; j < summary->input_count; ++j) {
        const ScRegionInput *in = &summary->inputs[j];
        if (in->arg >= s->call_arg_count || !sc_bitset_test(inputs, SC_REGION_NULL + 1 + j) ||
            (row->returned_parent && sc_region_replaced(check, state, s, callee, in, inputs))) continue;
        sc_region_input_holders(check, state, s, in, (ScRegionWant){ .leaf = leaf }, &row->sources);
    }
}

static void sc_region_export_deep(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s,
                                  const ScRegionCheck *callee, ScLoanCall *call, uint32_t *count) {
    const ScRegionSummary *summary = &callee->summary;
    for (uint32_t d = 0; d < summary->deep_count; ++d) {
        const ScBitSet *writes = &summary->effects[summary->deep[d].effect].writes;
        if (sc_bitset_count(writes) == 0) continue;
        const ScBitSet *targets = sc_region_deep_targets(check, state, s, &summary->deep[d]);
        ScRegionStored stored = sc_region_stored_types(check);
        for (uint32_t g = 0; g < stored.count; ++g) {
            const ScType *lane = stored.any ? nullptr : stored.types[g];
            ScLoanEffect *row = sc_region_add_row(check, call, count);
            sc_region_row_sources(check, state, s, callee, sc_region_call_inputs(check, state, s, summary, writes), lane, row);
            sc_region_relate(check, call, row, lane);
            for (uint32_t id = 0; id < check->origin_count; ++id) {
                if (!sc_bitset_test(targets, id)) continue;
                ScRegionView memory = sc_region_memory(check, id);
                for (uint32_t i = 0; i < sc_region_width(memory); ++i)
                    if (!sc_region_unused(check, memory.layout, i) && sc_region_in_group(&stored, g, sc_region_lane_type(memory.layout, i)))
                        sc_region_leaf_holder(check, &row->destinations, memory.slot + i, true);
            }
        }
    }
}

static void sc_region_export_call(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s) {
    const ScRegionCheck *callee = sc_region_callee(check->program, s->callee_name);
    check->used = callee ? &callee->summary : nullptr;
    if (!callee) { sc_region_export_opaque(check, state, s); return; }
    if (!s->call_arg_count) return;
    const ScRegionSummary *summary = &callee->summary;
    if (!summary->input_count) return;
    ScLoanCall *call = sc_arena_alloc(check->export_arena, ScLoanCall);
    call->reads = sc_arena_alloc_array(check->export_arena, ScLoanRange *, s->call_arg_count);
    s->loan_call = call;
    check->batch = SC_NEW_CALL;
    /* The rows share one buffer, so the reads are finished before the writes. */
    bool *arg_writes = sc_arena_alloc_array(check->export_arena, bool, s->call_arg_count);
    call->arg_writes = arg_writes;
    sc_region_export_uses(check, state, s, summary, call, arg_writes, &summary->reads, false);
    if (summary->mutates.words != nullptr) sc_region_export_uses(check, state, s, summary, call, arg_writes, &summary->mutates, true);
    if (!summary->may_return) { check->batch = SC_ROW_ONLY; return; }
    uint32_t count = 0;
    ScRegionView dst = sc_region_local_view(check, s->dst);
    memset(check->call_written, 0, check->slot_count * sizeof(bool));
    for (uint32_t o = 0; o < summary->output_count; ++o) {
        const ScRegionOutput *out = &summary->outputs[o];
        const ScBitSet *targets = sc_region_argument_leaf(check, state, s, out->arg, out->leaf);
        bool weak = out->weak || sc_bitset_count(targets) != 1;
        for (uint32_t i = 0; i < out->effect_count; ++i) {
            const ScRegionEffect *effect = &summary->effects[out->first_effect + i];
            if (!sc_bitset_count(&effect->writes)) continue;
            const ScType *lane = sc_region_lane_type(out->layout, i);
            const ScBitSet *exit_row = sc_region_call_inputs(check, state, s, summary, &effect->exit);
            ScLoanEffect *row = sc_region_add_row(check, call, &count);
            sc_region_row_sources(check, state, s, callee, exit_row, lane, row);
            for (uint32_t id = 0; id < check->origin_count; ++id) {
                if (!sc_bitset_test(targets, id)) continue;
                if (id == SC_REGION_UNKNOWN && check->unknown_memory.layout != nullptr)
                    sc_region_leaf_holder(check, &row->destinations, check->unknown_memory.slot, true);
                ScRegionView v = check->origins[id].view;
                ScRegionLanes lanes = sc_region_lanes(v, i, sc_region_member_end(out->layout, i));
                for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) {
                    sc_region_leaf_holder(check, &row->destinations, slot,
                        weak || v.weak || check->call_written[slot] || sc_bitset_test(exit_row, SC_REGION_UNKNOWN));
                    check->call_written[slot] = true;
                }
            }
            sc_region_relate(check, call, row, lane);
        }
    }
    sc_region_export_deep(check, state, s, callee, call, &count);
    for (uint32_t i = 0; i < sc_region_width(dst) && i < summary->return_count; ++i) {
        const ScType *lane = sc_region_lane_type(dst.layout, i);
        ScLoanEffect *row = sc_region_add_row(check, call, &count);
        row->returned_parent = sc_type_is_reference(check->fn->locals[s->dst.local].type);
        sc_region_row_sources(check, state, s, callee, sc_region_call_inputs(check, state, s, summary, &summary->returns[i]), lane, row);
        if (!row->returned_parent) sc_region_leaf_holder(check, &row->destinations, dst.slot + i, false);
        sc_region_relate(check, call, row, lane);
    }
    check->batch = SC_ROW_ONLY;
    if (count > check->export_fn->loan_scratch) check->export_fn->loan_scratch = count;
}

static void sc_region_export_flow(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s) {
    ScMirFunc *fn = check->export_fn;
    if (s->kind == SC_MIR_BORROW && s->arena_region != nullptr) {
        /* Mirror sc_region_allocate. Every prior generation remains reachable
         * through older aliases, including aliases carried around a loop. */
        const ScRegionAllocation *a = &check->allocations[s->dst.local];
        uint32_t width = sc_region_width(a->recent);
        if (!a->arena || !width) return;
        ScLoanFlow *flow = sc_arena_alloc(check->export_arena, ScLoanFlow);
        flow->width = width;
        flow->age_allocation = true;
        sc_region_range(check, &flow->inputs, a->recent, false);
        sc_region_range(check, &flow->outputs, a->older, true);
        if (width > fn->loan_scratch) fn->loan_scratch = width;
        s->loan_flow = flow;
        return;
    }
    if (s->kind == SC_MIR_CALL) { sc_region_export_call(check, state, s); return; }
    bool load = s->kind == SC_MIR_REF && s->ref_kind == SC_REF_LOAD;
    bool store = s->kind == SC_MIR_REF && s->ref_kind == SC_REF_STORE;
    bool zero = s->kind == SC_MIR_REF && s->ref_kind == SC_REF_ZERO;
    if (!load && !store && !zero && s->kind != SC_MIR_MOVE &&
        !(s->kind == SC_MIR_REF && s->ref_kind == SC_REF_COPY)) return;
    ScRegionView dst = sc_region_local_view(check, s->dst);
    ScRegionView src = sc_region_local_view(check, s->src);
    bool indirect = (store && s->dst.has_deref) || (load && s->src.has_deref);
    bool owned = sc_region_width(store ? src : dst) != 0 && (store || load) && sc_region_in_owned(check, store ? s->dst : s->src);
    uint32_t width = sc_region_width(store ? src : dst);
    if (!width) return;
    /* Ordinary scalar copies already have a COPY_BORROW or REF_COPY. */
    if (!indirect && !load && !zero && width == 1 && sc_region_width(dst) == 1 &&
        sc_region_width(src) == 1 && check->holders[dst.slot] == s->dst.local &&
        check->holders[src.slot] == s->src.local) return;
    ScLoanFlow *flow = sc_arena_alloc(check->export_arena, ScLoanFlow);
    flow->width = width;
    if (!zero && !(indirect && load)) sc_region_range(check, &flow->inputs, src, false);
    if (!(indirect && store)) sc_region_range(check, &flow->outputs, dst, false);
    if (indirect) {
        ScMirPlace place = store ? s->dst : s->src;
        const ScBitSet *address = sc_region_pointer(check, state, place.local);
        size_t targets = sc_bitset_count(address) - sc_bitset_test(address, SC_REGION_NULL);
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (id == SC_REGION_NULL || !sc_bitset_test(address, id)) continue;
            ScRegionView view = sc_region_target_view(check, id, place);
            sc_region_range(check, store ? &flow->outputs : &flow->inputs, view, targets != 1);
        }
    }
    if (owned) sc_region_range(check, store ? &flow->outputs : &flow->inputs, check->unknown_memory, true);
    if (!flow->outputs || (!zero && !flow->inputs)) return;
    if (width > fn->loan_scratch) fn->loan_scratch = width;
    s->loan_flow = flow;
}

static void sc_region_incoming(ScRegionCheck *check, const ScRegionParameter *parameter) {
    ScLoanRange **list = &check->export_fn->incoming;
    sc_region_range(check, list, parameter->pointee, false);
    for (uint32_t k = 0; k < parameter->deep_count; ++k) {
        sc_region_leaf_holder(check, list, parameter->pointee.slot + sc_region_width(parameter->pointee) + k, false);
        (*list)->below = SC_BELOW_ANY;
    }
}

static void sc_region_name_holders(const ScRegionCheck *check, ScRegionView view) {
    ScMirFunc *fn = check->export_fn;
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        uint32_t holder = check->holders[view.slot + i];
        if (holder >= fn->local_count) fn->loan_types[holder - fn->local_count] = sc_region_lane_type(view.layout, i);
    }
}

/* Assign IDs in region slot order. Only ordinary scalar holders alias
 * local IDs. All other slots, including pointee views, have fresh IDs. */
#ifdef SC_VERIFY_GD7
#include "gd7_slots.h"
#endif
static void sc_region_bind_holders(ScRegionCheck *check, ScArena *arena, ScMirFunc *fn) {
    if (fn->local_count > SC_STORAGE_UNKNOWN) abort();
    check->export_arena = arena;
    check->export_fn = fn;
    check->holders = sc_arena_alloc_array(check->scratch, uint32_t, check->slot_count);
    fn->loan_slots = fn->loan_scratch = 0;
    for (uint32_t i = 0; i < check->slot_count; ++i) check->holders[i] = SC_LOCAL_NONE;
    for (uint32_t i = 0; i < fn->local_count; ++i) {
        ScRegionView v = check->locals[i].view;
        if (sc_region_width(v) == 1 && sc_type_is_reference(fn->locals[i].type)) {
            if (!v.slot || v.slot >= check->slot_count) abort();
            check->holders[v.slot] = i;
        }
    }
    for (uint32_t i = 0; i < check->slot_count; ++i) {
        if (i == 0) continue;
        if (check->holders[i] != SC_LOCAL_NONE) continue;
        if (fn->loan_slots >= SC_STORAGE_UNKNOWN - fn->local_count) abort();
        check->holders[i] = fn->local_count + fn->loan_slots++;
    }
    fn->loan_types = sc_arena_alloc_array(arena, const ScType *, fn->loan_slots);
    fn->has_loop = false;
    for (uint32_t b = 0; b < fn->block_count; ++b)
        for (size_t p = 0; p < fn->blocks[b].pred_count; ++p) fn->has_loop |= fn->blocks[b].preds[p] >= b;
    for (uint32_t l = 0; l < fn->local_count; ++l) {
        const ScRegionLocal *local = &check->locals[l];
        sc_region_name_holders(check, local->view);
        for (uint32_t i = 0; local->parameters != nullptr && i < sc_region_width(local->view); ++i)
            sc_region_name_holders(check, local->parameters[i].pointee);
        sc_region_name_holders(check, check->allocations[l].recent);
        sc_region_name_holders(check, check->allocations[l].older);
    }
    fn->incoming = nullptr;
    for (uint32_t l = 0; l < fn->local_count; ++l) {
        const ScRegionLocal *local = &check->locals[l];
        if (local->parameters == nullptr) continue;
        if (!sc_type_is_reference(fn->locals[l].type))
            sc_region_range(check, &fn->incoming, local->view, false);
        for (uint32_t i = 0; i < sc_region_width(local->view); ++i)
            sc_region_incoming(check, &local->parameters[i]);
    }
    for (uint32_t b = 0; b < fn->block_count; ++b)
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            fn->blocks[b].stmts[i].loan_flow = nullptr;
            if (fn->blocks[b].stmts[i].kind == SC_MIR_DROP) fn->blocks[b].stmts[i].drop_reads = nullptr;
            else fn->blocks[b].stmts[i].loan_call = nullptr;
        }
}

#include "check/drop_substitution.h"
#include "check/drop_walk.h"

/* What a destructor does with the references in the memory that some lanes of
 * the dying value lead to. It keeps no more than the walk below stores. */
static void sc_region_drop_below(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt, ScRegionView view,
                                 uint32_t member, uint32_t end, bool writes, ScDiagEngine *diag) {
    sc_region_reach_start(check, &check->below);
    ScRegionLanes lanes = sc_region_lanes(view, member, end);
    for (uint32_t slot = lanes.first; slot < lanes.end; ++slot)
        sc_region_reach_value(check, &check->below, &state[slot], sc_region_lane_type(view.layout, slot - view.slot));
    sc_region_reach_all(check, &check->below, state);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(&check->below.origins, id)) continue;
        ScRegionView memory = sc_region_memory(check, id);
        for (uint32_t i = 0; i < sc_region_width(memory); ++i) {
            if (sc_region_unused(check, memory.layout, i)) continue;
            const ScType *lane = sc_region_lane_type(memory.layout, i);
            bool written = writes && (lane == nullptr || sc_type_is_mut_borrow(lane));
            if (written) sc_region_mutations(check, &state[memory.slot + i], 0);
            if (diag && check->export_fn) {
                sc_region_leaf_holder(check, &stmt->drop_reads, memory.slot + i, false);
                stmt->drop_reads->writes_through = written;
            }
            (void)sc_region_read_value(check, &state[memory.slot + i], diag, stmt->span);
        }
    }
}

/* Interpret the self parameter against the dying value, before its lanes
 * are replaced. Generated glue descends by value only. Array elements
 * share a region layout. Never recurse through an owning pointer graph. */
static void sc_region_drop_reads(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt,
                                 ScRegionView view, ScDiagEngine *diag) {
    uint32_t width = sc_region_width(view);
    if (!width) return;
    if (!view.slot || view.slot >= check->slot_count || width > check->slot_count - view.slot) abort();
    const ScType *type = view.layout->type;
    bool coarse = view.layout->coarse;
    if (!coarse && type->kind == SC_TY_ARRAY) {
        sc_region_drop_reads(check, state, stmt, sc_region_child(view, SC_FIELD_ELEMENT), diag);
        return;
    }
    if (!coarse && type->kind != SC_TY_STRUCT) return;
    if (!coarse && type->record->drop_fn == SC_SYM_NONE) {
        if (!sc_struct_has_glue(type->record)) return;
        for (uint32_t i = view.layout->field_count; i-- > 0;) {
            if (sc_type_is_owned(type->record->fields[i].type))
                sc_region_drop_reads(check, state, stmt, sc_region_child(view, i), diag);
        }
        return;
    }
    ScRegionCheck *body = coarse ? nullptr : sc_region_callee(check->program, type->record->drop_fn);
    /* A missing body or incompatible self layout cannot prove any lane unused. */
    const ScRegionSummary *summary = body ? &body->summary : nullptr;
    bool precise = summary && summary->output_count == 1 && summary->outputs[0].arg == 0 &&
                   summary->outputs[0].effect_count == width && body->fn->locals[0].type->kind == SC_TY_PTR &&
                   body->fn->locals[0].type->ptr.inner->kind == SC_TY_STRUCT &&
                   body->fn->locals[0].type->ptr.inner->record == type->record;
    check->used = precise ? summary : nullptr;
    if (precise) sc_drop_walk(check, state, stmt, view, body, diag);
    uint32_t first = precise ? body->locals[0].parameters[0].first_input : 0;
    if (precise && (first < SC_REGION_NULL + 1 || first > summary->reads.num_bits ||
                    width > summary->reads.num_bits - first)) abort();
    /* Before the lanes are used up: what the value leads to. */
    if (!precise) sc_region_drop_below(check, state, stmt, view, 0, UINT32_MAX, true, diag);
    for (uint32_t j = 0; precise && j < summary->input_count; ++j) {
        const ScRegionInput *in = &summary->inputs[j];
        bool writes = summary->mutates.words != nullptr && sc_bitset_test(&summary->mutates, SC_REGION_NULL + 1 + j);
        if (in->deep && (writes || sc_bitset_test(&summary->reads, SC_REGION_NULL + 1 + j)))
            sc_region_drop_below(check, state, stmt, view, in->member, in->end, writes, diag);
    }
    for (uint32_t i = 0; i < width; ++i) {
        bool writes = !precise || (summary->mutates.words && sc_bitset_test(&summary->mutates, first + i));
        uint16_t field = precise && writes ? summary->written_fields[first + i - (SC_REGION_NULL + 1)] : 0;
        if (writes) sc_region_mutations(check, &state[view.slot + i], field);
        if (precise && !sc_bitset_test(&summary->reads, first + i) && !writes) continue;
        if (diag && check->export_fn) {
            sc_region_leaf_holder(check, &stmt->drop_reads, view.slot + i, false);
            stmt->drop_reads->writes_through = writes;
            stmt->drop_reads->written_field = field;
        }
        (void)sc_region_read_value(check, &state[view.slot + i], diag, stmt->span);
    }
}

static bool sc_region_transfer(ScRegionCheck *check, const ScMirBlock *block,
                               ScBitSet *state, ScDiagEngine *diag) {
    for (size_t i = 0; i < block->stmt_count; ++i) {
        const ScMirStmt *stmt = &block->stmts[i];
        if (diag != nullptr && check->export_fn != nullptr) sc_region_export_flow(check, state, &block->stmts[i]);
        ScRegionView dst = sc_region_local_view(check, stmt->dst);
        switch (stmt->kind) {
            case SC_MIR_DEREF_WRITE: {
                if (!check->summarize) break;
                ScMirPlace access = stmt->src.has_deref ? stmt->src : stmt->dst;
                const ScMirFieldPath *path = access.ref_path;
                while (path && path->parent) path = path->parent;
                uint16_t field = path && !stmt->dst.overlap_at && !access.has_index && path->field < UINT16_MAX
                    ? (uint16_t)(path->field + 1) : 0;
                sc_region_mutations(check, sc_region_pointer(check, state, access.local), field);
                break;
            }
            case SC_MIR_DROP: {
                if (stmt->drop_phase == SC_MIR_DROP_CHECK_OLD) break;
                const ScExitAction *action = stmt->exit_action;
                if (!action || action->returned ||
                    action->owns == SC_OWNS_NO || !sc_type_contains_reference(action->type)) break;
                ScMirStmt *event = &block->stmts[i];
                if (diag && check->export_fn) { event->drop_reads = nullptr; event->drop_transfers = nullptr; }
                ScMirPlace place = action->overwrite ? stmt->src : stmt->dst;
                if (!place.has_deref) {
                    sc_region_drop_reads(check, state, event, sc_region_local_view(check, place), diag);
                } else {
                    const ScBitSet *targets = sc_region_pointer(check, state, place.local);
                    for (uint32_t id = 0; id < check->origin_count; ++id)
                        if (sc_bitset_test(targets, id))
                            sc_region_drop_reads(check, state, event, sc_region_target_view(check, id, place), diag);
                }
                break;
            }
            case SC_MIR_CALL:
                if (!sc_region_call(check, state, stmt, diag)) return false;
                break;
            case SC_MIR_INIT:
            case SC_MIR_BORROW:
                if (stmt->kind == SC_MIR_BORROW && stmt->arena_region != nullptr) {
                    sc_region_allocate(check, state, stmt, diag);
                } else if (sc_region_width(dst) != 0) {
                    if (stmt->kind == SC_MIR_INIT && check->fn->locals[stmt->dst.local].is_param) {
                        sc_region_seed_arguments(check, state, stmt->dst.local);
                    } else {
                        sc_region_fill_parameter(state, dst, SC_REGION_UNKNOWN);
                    }
                }
                break;
            case SC_MIR_MOVE:
                sc_region_write_values(check, state, state, dst, sc_region_local_view(check, stmt->src), &check->unknown, false);
                break;
            case SC_MIR_ASSUME_NONNULL:
            case SC_MIR_ASSUME_NULL: {
                ScRegionView pointer = sc_region_local_view(check, stmt->src);
                if (sc_region_width(pointer) == 0) break;
                if (stmt->kind == SC_MIR_ASSUME_NULL) sc_region_fill(state, pointer, SC_REGION_NULL);
                else sc_bitset_clear(&state[pointer.slot], SC_REGION_NULL);
                break;
            }
            case SC_MIR_ARENA_ENTER:
            case SC_MIR_ARENA_EXIT:
            case SC_MIR_ARENA_RESET:
            case SC_MIR_ARENA_FREE:
                sc_region_lifetime(check, state, stmt, diag);
                break;
            case SC_MIR_REF:
                switch (stmt->ref_kind) {
                    case SC_REF_COPY:
                        sc_region_check_copy(check, state, stmt, diag);
                        sc_region_write_values(check, state, state, dst, sc_region_local_view(check, stmt->src),
                                               sc_region_untracked(check, stmt->src.local), false);
                        break;
                    case SC_REF_ADDRESS:
                        sc_region_address(check, state, stmt);
                        break;
                    case SC_REF_LOAD:
                        sc_region_load(check, state, stmt);
                        break;
                    case SC_REF_STORE:
                        if (!sc_region_store(check, state, stmt, diag)) return false;
                        break;
                    case SC_REF_USE:
                        sc_region_read(check, state, sc_region_local_view(check, stmt->src), diag, stmt->span);
                        break;
                    case SC_REF_ZERO:
                        sc_region_fill(state, dst, SC_REGION_NULL);
                        break;
                }
                break;
            case SC_MIR_RETURN_VAL:
                if (check->summarize) {
                    ScRegionView result = sc_region_local_view(check, stmt->src);
                    for (uint32_t i = 0; i < check->summary.return_count; ++i) {
                        const ScBitSet *value = i < sc_region_width(result) ? &state[result.slot + i]
                            : sc_region_untracked(check, stmt->src.local);
                        sc_region_add_summary(check, &check->summary.returns[i], value);
                    }
                }
                if (diag != nullptr && sc_type_contains_reference(check->fn->ret_type)) {
                    sc_region_check_return(check, state, stmt, diag);
                }
                break;
            default:
                break;
        }
    }
    if (check->summarize && block->term.kind == SC_TERM_RETURN) sc_region_exit_summary(check, state);
    return true;
}

static bool sc_region_join_preds(const ScRegionCheck *check, const ScMirBlock *block,
                                 ScBitSet *state, const ScBitSet *outputs, const bool *reachable) {
    uint32_t width = check->slot_count;
    for (uint32_t l = 0; l < width; ++l) sc_bitset_clear_all(&state[l]);
    bool has_path = block->id == 0;
    for (size_t p = 0; p < block->pred_count; ++p) {
        uint32_t pred = block->preds[p];
        if (!reachable[pred]) continue;
        has_path = true;
        const ScBitSet *from = &outputs[(size_t)pred * width];
        for (uint32_t l = 0; l < width; ++l) (void)sc_bitset_union_with(&state[l], &from[l]);
    }
    return has_path;
}

static void sc_region_allocate_solver(ScRegionCheck *check) {
    uint32_t width = check->slot_count;
    uint32_t blocks = check->fn->block_count;
    ScArena *arena = check->scratch;
    check->outputs = sc_arena_alloc_array(arena, ScBitSet, (size_t)blocks * width);
    check->state = sc_arena_alloc_array(arena, ScBitSet, width);
    check->reachable = sc_arena_alloc_array(arena, bool, blocks);
    check->call_entry = sc_arena_alloc_array(arena, ScBitSet, width);
    check->call_written = sc_arena_alloc_array(arena, bool, width);
    for (uint32_t l = 0; l < width; ++l) {
        check->state[l] = sc_bitset_new(arena, check->origin_count);
        check->call_entry[l] = sc_bitset_new(arena, check->origin_count);
        for (uint32_t b = 0; b < blocks; ++b) {
            check->outputs[(size_t)b * width + l] = sc_bitset_new(arena, check->origin_count);
        }
    }
}

static bool sc_region_solve(ScRegionCheck *check, ScDiagEngine *diag) {
    const ScMirFunc *fn = check->fn;
    uint32_t width = check->slot_count;
    ScBitSet *outputs = check->outputs;
    ScBitSet *state = check->state;
    bool *reachable = check->reachable;
    memset(reachable, 0, fn->block_count * sizeof(*reachable));
    for (size_t i = 0; i < (size_t)fn->block_count * width; ++i) sc_bitset_clear_all(&outputs[i]);

    check->summarize = false;
    check->summary_changed = false;
    bool changed;
    do {
        changed = false;
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            if (!sc_region_join_preds(check, &fn->blocks[b], state, outputs, reachable) ||
                !sc_region_transfer(check, &fn->blocks[b], state, nullptr)) continue;
            if (!reachable[b]) {
                reachable[b] = true;
                changed = true;
            }
            ScBitSet *out = &outputs[(size_t)b * width];
            for (uint32_t l = 0; l < width; ++l) {
                changed = sc_bitset_union_with(&out[l], &state[l]) || changed;
            }
        }
    } while (changed);

    check->summarize = diag == nullptr;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        if (sc_region_join_preds(check, &fn->blocks[b], state, outputs, reachable)) {
            (void)sc_region_transfer(check, &fn->blocks[b], state, diag);
        }
    }
    return check->summary_changed;
}

/* Export only the formal argument indices. Region bitsets themselves
 * belong to the scratch arena and must never escape it. */
static void sc_region_return_sources(ScArena *storage, ScRegionProgram *program, const ScMirFunc *fn) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScMirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->stmt_count; ++i) {
            ScMirStmt *s = &block->stmts[i];
            if (s->kind != SC_MIR_CALL || !s->call_arg_count || s->dst.local >= fn->local_count ||
                !sc_type_is_reference(fn->locals[s->dst.local].type)) continue;
            s->return_sources = sc_arena_alloc_array(storage, bool, s->call_arg_count);
            const ScRegionCheck *callee = sc_region_callee(program, s->callee_name);
            const ScRegionSummary *summary = callee ? &callee->summary : nullptr;
            bool unknown = !summary || summary->return_count != 1;
            if (!unknown) {
                const ScBitSet *result = &summary->returns[0];
                unknown = sc_bitset_test(result, SC_REGION_UNKNOWN);
                for (uint32_t j = 0; j < summary->input_count; ++j) {
                    uint32_t arg = summary->inputs[j].arg;
                    /* A reference loaded from an input has its own row source. */
                    if (arg < s->call_arg_count && summary->inputs[j].member == SC_LOCAL_NONE &&
                        sc_bitset_test(result, SC_REGION_NULL + 1 + j))
                        s->return_sources[arg] = true;
                }
            }
            if (unknown) {
                for (size_t a = 0; a < s->call_arg_count; ++a) s->return_sources[a] = true;
            }
        }
    }
}

bool sc_check_regions(ScArena *storage, ScDiagEngine *diag, const ScMirProgram *prog) {
    ScArena arena;
    sc_arena_init(&arena, 4096);
    ScRegionProgram program = {
        .functions = sc_arena_alloc_array(&arena, ScRegionCheck, prog->func_count),
        .count = prog->func_count,
        .is_complete = prog->is_complete,
    };
    for (size_t i = 0; i < program.count; ++i) {
        const ScMirFunc *fn = &prog->funcs[i];
        ScRegionCheck *check = &program.functions[i];
        *check = (ScRegionCheck){ .fn = fn, .program = &program, .scratch = &arena,
                                  .infer_outlives = fn->is_static && !fn->address_taken };
        sc_region_collect(check);
        sc_region_allocate_solver(check);
    }
    for (size_t i = 0; i < program.count; ++i) sc_region_use_names(&program.functions[i], &program);
    for (size_t i = 0; i < program.count; ++i) {
        program.functions[i].summary.names = sc_bitset_new(&arena, program.name_count);
        sc_region_use_names(&program.functions[i], &program);
    }
    sc_region_close_names(&program);
    /* A library must justify every export without caller inference. Its
     * private, non-address-taken helpers already infer above. A check-only
     * fragment can also lack main without exporting anything to C. */
    for (size_t i = 0; !prog->is_library && i < program.count; ++i) {
        const ScMirFunc *fn = program.functions[i].fn;
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScMirBlock *block = &fn->blocks[b];
            for (size_t s = 0; s < block->stmt_count; ++s) {
                const ScMirStmt *stmt = &block->stmts[s];
                if (stmt->kind != SC_MIR_CALL) continue;
                ScRegionCheck *callee = sc_region_callee(&program, stmt->callee_name);
                if (callee != nullptr && callee->fn != fn && !callee->fn->address_taken) {
                    callee->infer_outlives = true;
                }
            }
        }
    }
    /* Summaries start at bottom. Calls with no known normal exit cannot seed
     * a continuation. Recursion grows from reachable base cases. */
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < program.count; ++i) {
            changed = sc_region_solve(&program.functions[i], nullptr) || changed;
        }
    } while (changed);

    for (size_t i = 0; i < program.count; ++i) sc_region_bind_holders(&program.functions[i], storage, &prog->funcs[i]);
    for (size_t i = 0; i < program.count; ++i) (void)sc_region_solve(&program.functions[i], diag);
#ifdef SC_VERIFY_GD7
    for (size_t i = 0; i < program.count; ++i) mapping(program.functions + i);
#endif
#ifdef SC_VERIFY_GD9
    extern void gd9_regions(const ScRegionCheck *);
    for (size_t i = 0; i < program.count; ++i) gd9_regions(program.functions + i);
#endif
    for (size_t i = 0; i < program.count; ++i) sc_region_return_sources(storage, &program, program.functions[i].fn);
    for (size_t i = 0; i < program.count; ++i) free(program.functions[i].origins);
    sc_arena_destroy(&arena);
    return !sc_diag_has_errors(diag);
}
