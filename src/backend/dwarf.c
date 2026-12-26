#include "backend/dwarf.h"
#include "common/bitset.h"
#include "sema/layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The DWARF 5 encodings used by the native linkers. */
enum {
    DW_TAG_array_type = 0x01, DW_TAG_enumeration_type = 0x04, DW_TAG_formal_parameter = 0x05,
    DW_TAG_lexical_block = 0x0b,
    DW_TAG_member = 0x0d, DW_TAG_pointer_type = 0x0f, DW_TAG_compile_unit = 0x11,
    DW_TAG_structure_type = 0x13, DW_TAG_union_type = 0x17, DW_TAG_inlined_subroutine = 0x1d,
    DW_TAG_subrange_type = 0x21, DW_TAG_base_type = 0x24, DW_TAG_subprogram = 0x2e,
    DW_TAG_const_type = 0x26, DW_TAG_enumerator = 0x28, DW_TAG_variable = 0x34,
    DW_TAG_volatile_type = 0x35, DW_TAG_unspecified_type = 0x3b,
    DW_AT_location = 0x02, DW_AT_name = 0x03, DW_AT_byte_size = 0x0b, DW_AT_bit_size = 0x0d,
    DW_AT_stmt_list = 0x10, DW_AT_low_pc = 0x11, DW_AT_high_pc = 0x12, DW_AT_language = 0x13,
    DW_AT_comp_dir = 0x1b, DW_AT_const_value = 0x1c, DW_AT_inline = 0x20,
    DW_AT_producer = 0x25, DW_AT_upper_bound = 0x2f,
    DW_AT_abstract_origin = 0x31, DW_AT_artificial = 0x34, DW_AT_count = 0x37,
    DW_AT_data_member_location = 0x38, DW_AT_decl_column = 0x39, DW_AT_decl_file = 0x3a,
    DW_AT_decl_line = 0x3b, DW_AT_encoding = 0x3e, DW_AT_frame_base = 0x40, DW_AT_type = 0x49,
    DW_AT_ranges = 0x55, DW_AT_call_column = 0x57, DW_AT_call_file = 0x58, DW_AT_call_line = 0x59,
    DW_AT_data_bit_offset = 0x6b,
    DW_FORM_addr = 0x01, DW_FORM_data4 = 0x06, DW_FORM_string = 0x08,
    DW_FORM_sdata = 0x0d, DW_FORM_strp = 0x0e,
    DW_FORM_udata = 0x0f, DW_FORM_ref4 = 0x13, DW_FORM_sec_offset = 0x17, DW_FORM_exprloc = 0x18,
    DW_FORM_flag_present = 0x19,
    DW_ATE_boolean = 0x02, DW_ATE_float = 0x04, DW_ATE_signed = 0x05, DW_ATE_signed_char = 0x06,
    DW_ATE_unsigned = 0x07, DW_ATE_unsigned_char = 0x08,
    DW_OP_addr = 0x03, DW_OP_consts = 0x11, DW_OP_reg0 = 0x50, DW_OP_regx = 0x90,
    DW_OP_fbreg = 0x91, DW_OP_piece = 0x93, DW_OP_call_frame_cfa = 0x9c, DW_OP_stack_value = 0x9f,
    DW_LNS_copy = 1, DW_LNS_advance_pc = 2, DW_LNS_advance_line = 3, DW_LNS_set_file = 4,
    DW_LNS_set_column = 5, DW_LNS_set_prologue_end = 10,
    DW_LNE_end_sequence = 1, DW_LNE_set_address = 2,
    DW_LNCT_path = 1, DW_LNCT_directory_index = 2,
    DW_UT_compile = 1,
    DW_RLE_end_of_list = 0, DW_RLE_offset_pair = 4, DW_RLE_base_address = 5,
    DW_LLE_end_of_list = 0, DW_LLE_offset_pair = 4, DW_LLE_base_address = 6,
    DW_LANG_C11 = 0x1d, DW_INL_inlined = 1,
};

typedef enum ScAbbrev {
    AB_END, AB_CU, AB_EMPTY_CU, AB_BASE, AB_UNSPEC, AB_POINTER, AB_STRUCT, AB_UNION, AB_FIELD,
    AB_BIT_FIELD, AB_ARRAY, AB_SUBRANGE, AB_FUNCTION, AB_ABSTRACT, AB_LOCAL, AB_PARAM,
    AB_LOCAL_NOLOC, AB_PARAM_NOLOC, AB_LEXICAL, AB_INLINE, AB_INLINE_LEAF, AB_FUNCTION_EMPTY,
    AB_CONST, AB_VOLATILE, AB_ENUM, AB_ENUM_SIGNED, AB_ENUM_UNSIGNED, AB_SUBRANGE_EMPTY,
    AB_STRUCT_EMPTY, AB_UNION_EMPTY, AB_ANON_UNION, AB_ANON_FIELD, AB_ENUM_EMPTY,
    AB_ARTIFICIAL_LOCAL, AB_ARTIFICIAL_LOCAL_NOLOC,
} ScAbbrev;

typedef struct ScAbbrevAttribute {
    uint8_t name, form;
} ScAbbrevAttribute;

#define STRING(attr) { DW_AT_##attr, DW_FORM_strp }
#define NUMBER(attr) { DW_AT_##attr, DW_FORM_udata }
#define REFERENCE(attr) { DW_AT_##attr, DW_FORM_ref4 }
#define OFFSET(attr) { DW_AT_##attr, DW_FORM_sec_offset }
#define DECL NUMBER(decl_file), NUMBER(decl_line), NUMBER(decl_column)
#define PC_RANGE { DW_AT_low_pc, DW_FORM_addr }, { DW_AT_high_pc, DW_FORM_data4 }

static const struct {
    uint8_t tag, children;
    ScAbbrevAttribute attributes[10];
} ABBREVS[] = {
    [AB_CU] = { DW_TAG_compile_unit, 1, { STRING(producer), NUMBER(language), STRING(name),
                                         STRING(comp_dir), OFFSET(stmt_list), PC_RANGE } },
    [AB_EMPTY_CU] = { DW_TAG_compile_unit, 0, { STRING(producer), NUMBER(language), STRING(name),
                                               STRING(comp_dir), OFFSET(stmt_list) } },
    [AB_BASE] = { DW_TAG_base_type, 0, { STRING(name), NUMBER(byte_size), NUMBER(encoding) } },
    [AB_UNSPEC] = { DW_TAG_unspecified_type, 0, { STRING(name) } },
    [AB_POINTER] = { DW_TAG_pointer_type, 0, { REFERENCE(type), NUMBER(byte_size) } },
    [AB_STRUCT] = { DW_TAG_structure_type, 1, { STRING(name), NUMBER(byte_size) } },
    [AB_UNION] = { DW_TAG_union_type, 1, { STRING(name), NUMBER(byte_size) } },
    [AB_FIELD] = { DW_TAG_member, 0, { STRING(name), REFERENCE(type), NUMBER(data_member_location) } },
    [AB_BIT_FIELD] = { DW_TAG_member, 0, { STRING(name), REFERENCE(type), NUMBER(bit_size),
                                          NUMBER(data_bit_offset) } },
    [AB_ARRAY] = { DW_TAG_array_type, 1, { REFERENCE(type) } },
    [AB_SUBRANGE] = { DW_TAG_subrange_type, 0, { REFERENCE(type), NUMBER(upper_bound) } },
    [AB_SUBRANGE_EMPTY] = { DW_TAG_subrange_type, 0, { REFERENCE(type), NUMBER(count) } },
    [AB_CONST] = { DW_TAG_const_type, 0, { REFERENCE(type) } },
    [AB_VOLATILE] = { DW_TAG_volatile_type, 0, { REFERENCE(type) } },
    [AB_ENUM] = { DW_TAG_enumeration_type, 1, { STRING(name), NUMBER(byte_size), REFERENCE(type) } },
    [AB_ENUM_EMPTY] = { DW_TAG_enumeration_type, 0, { STRING(name), NUMBER(byte_size), REFERENCE(type) } },
    [AB_ENUM_SIGNED] = { DW_TAG_enumerator, 0, { STRING(name), { DW_AT_const_value, DW_FORM_sdata } } },
    [AB_ENUM_UNSIGNED] = { DW_TAG_enumerator, 0, { STRING(name), NUMBER(const_value) } },
    [AB_ANON_UNION] = { DW_TAG_union_type, 1, { NUMBER(byte_size) } },
    [AB_ANON_FIELD] = { DW_TAG_member, 0, { REFERENCE(type), NUMBER(data_member_location) } },
    [AB_STRUCT_EMPTY] = { DW_TAG_structure_type, 0, { STRING(name), NUMBER(byte_size) } },
    [AB_UNION_EMPTY] = { DW_TAG_union_type, 0, { STRING(name), NUMBER(byte_size) } },
    [AB_FUNCTION] = { DW_TAG_subprogram, 1, { STRING(name), DECL, REFERENCE(type), PC_RANGE,
                                             { DW_AT_frame_base, DW_FORM_exprloc } } },
    [AB_FUNCTION_EMPTY] = { DW_TAG_subprogram, 0, { STRING(name), DECL, REFERENCE(type), PC_RANGE,
                                                   { DW_AT_frame_base, DW_FORM_exprloc } } },
    [AB_ABSTRACT] = { DW_TAG_subprogram, 0, { STRING(name), DECL, REFERENCE(type), NUMBER(inline) } },
    [AB_LOCAL] = { DW_TAG_variable, 0, { STRING(name), DECL, REFERENCE(type), OFFSET(location) } },
    [AB_PARAM] = { DW_TAG_formal_parameter, 0, { STRING(name), DECL, REFERENCE(type), OFFSET(location) } },
    [AB_LOCAL_NOLOC] = { DW_TAG_variable, 0, { STRING(name), DECL, REFERENCE(type) } },
    [AB_PARAM_NOLOC] = { DW_TAG_formal_parameter, 0, { STRING(name), DECL, REFERENCE(type) } },
    [AB_ARTIFICIAL_LOCAL] = { DW_TAG_variable, 0, { STRING(name), DECL, REFERENCE(type), OFFSET(location),
                                                { DW_AT_artificial, DW_FORM_flag_present } } },
    [AB_ARTIFICIAL_LOCAL_NOLOC] = { DW_TAG_variable, 0, { STRING(name), DECL, REFERENCE(type),
                                                      { DW_AT_artificial, DW_FORM_flag_present } } },
    [AB_LEXICAL] = { DW_TAG_lexical_block, 1, { OFFSET(ranges) } },
    [AB_INLINE] = { DW_TAG_inlined_subroutine, 1, { REFERENCE(abstract_origin), OFFSET(ranges),
                                                  NUMBER(call_file), NUMBER(call_line), NUMBER(call_column) } },
    [AB_INLINE_LEAF] = { DW_TAG_inlined_subroutine, 0, { REFERENCE(abstract_origin), OFFSET(ranges),
                                                       NUMBER(call_file), NUMBER(call_line), NUMBER(call_column) } },
};

#undef STRING
#undef NUMBER
#undef REFERENCE
#undef OFFSET
#undef DECL
#undef PC_RANGE

typedef struct ScDwarfType {
    ScType source;
    uint32_t offset;
    size_t inner;
} ScDwarfType;

typedef struct ScDwarfTypeRef {
    size_t offset, type;
} ScDwarfTypeRef;

typedef struct ScDwarf {
    const ScDwarfInput *input;
    const ScCodeObj *code;
    const ScTargetInfo *target;
    ScLirRegConvention regs; /* DWARF numbers for allocated registers */
    uint64_t text, data;
    ScDwarfBuffer *sections;
    ScArena arena;
    ScInterner strings;
    uint32_t *string_offsets;
    size_t string_cap;
    ScDwarfType *types;
    size_t type_count, type_cap;
    ScDwarfTypeRef *refs;
    size_t ref_count, ref_cap;
    uint32_t *abstracts;
} ScDwarf;

typedef struct ScDwarfFunction {
    const ScLirFunc *lir;
    const ScFuncSpan *code;
    const ScCodeLocation *locations;
    size_t location_count;
} ScDwarfFunction;

static void *dwarf_grow(void *old, size_t *cap, size_t need, size_t width) {
    if (need <= *cap) return old;
    size_t next = *cap == 0 ? 32 : *cap;
    while (next < need) next *= 2;
    void *p = realloc(old, next * width);
    if (p == nullptr) abort();
    *cap = next;
    return p;
}

static void dwarf_append(ScDwarfBuffer *b, const void *src, size_t len) {
    if (len == 0) return;
    b->data = dwarf_grow(b->data, &b->cap, b->size + len, 1);
    memcpy(b->data + b->size, src, len);
    b->size += len;
}

static void dwarf_uint(ScDwarfBuffer *b, uint64_t n, unsigned width) {
    uint8_t bytes[8];
    for (unsigned i = 0; i < width; ++i) bytes[i] = (uint8_t)(n >> (8 * i));
    dwarf_append(b, bytes, width);
}

static void dwarf_byte(ScDwarfBuffer *b, uint8_t n) { dwarf_uint(b, n, 1); }

static void dwarf_patch32(ScDwarfBuffer *b, size_t offset, uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) b->data[offset + i] = (uint8_t)(n >> (8 * i));
}

static void dwarf_uleb(ScDwarfBuffer *b, uint64_t n) {
    while (n >= 128) {
        dwarf_byte(b, (uint8_t)(n | 128));
        n >>= 7;
    }
    dwarf_byte(b, (uint8_t)n);
}

static void dwarf_sleb(ScDwarfBuffer *b, int64_t n) {
    for (;;) {
        uint8_t byte = (uint8_t)n & 127;
        n >>= 7;
        if ((n == 0 && (byte & 64) == 0) || (n == -1 && (byte & 64) != 0)) {
            dwarf_byte(b, byte);
            return;
        }
        dwarf_byte(b, byte | 128);
    }
}

static void dwarf_cstring(ScDwarfBuffer *b, const char *s) {
    dwarf_append(b, s, strlen(s) + 1);
}

static void dwarf_string(ScDwarf *d, const char *s) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    if (*s == '\0') {
        dwarf_uint(info, 0, 4);
        return;
    }
    ScDwarfBuffer *strings = &d->sections[SC_DEBUG_STR];
    uint32_t count = d->strings.count;
    ScSymId id = sc_intern(&d->strings, s);
    if (id > count) {
        d->string_offsets = dwarf_grow(d->string_offsets, &d->string_cap, (size_t)id + 1,
                                       sizeof(*d->string_offsets));
        d->string_offsets[id] = (uint32_t)strings->size;
        dwarf_cstring(strings, s);
    }
    dwarf_uint(info, d->string_offsets[id], 4);
}

static void dwarf_symbol(ScDwarf *d, ScSymId sym) {
    dwarf_string(d, sc_intern_str(d->input->intern, sym));
}

/* Source manager IDs begin at 1, and DWARF 5 file indices begin at 0. The
 * built-in buffer is left out: a debugger could not open it, and no location
 * refers to it because expanded tokens take the span of the macro use. */
static uint32_t dwarf_file_index(const ScSourceManager *sources, ScFileId id) {
    if (id == SC_FILE_NONE) return 0;
    return id - 1 - (sources->builtin_file != SC_FILE_NONE && id > sources->builtin_file);
}

static void dwarf_decl(ScDwarf *d, ScSpan span) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    ScLineCol lc = sc_srcmgr_line_col(d->input->sources, span);
    dwarf_uleb(info, dwarf_file_index(d->input->sources, span.file_id));
    dwarf_uleb(info, lc.line);
    dwarf_uleb(info, lc.col);
}

static void dwarf_abbrevs(ScDwarfBuffer *out) {
    for (size_t i = 1; i < sizeof ABBREVS / sizeof *ABBREVS; ++i) {
        dwarf_uleb(out, i);
        dwarf_uleb(out, ABBREVS[i].tag);
        dwarf_byte(out, ABBREVS[i].children);
        for (const ScAbbrevAttribute *attr = ABBREVS[i].attributes; attr->name != 0; ++attr) {
            dwarf_uleb(out, attr->name);
            dwarf_uleb(out, attr->form);
        }
        dwarf_uint(out, 0, 2);
    }
    dwarf_byte(out, 0);
}

static const ScType VOID_TYPE = { .kind = SC_TY_PRIM, .prim = SC_PRIM_VOID };
static const ScType SIZE_TYPE = { .kind = SC_TY_PRIM, .prim = SC_PRIM_USIZE };

static ScType dwarf_slice_element(const ScType *slice) {
    ScType elem = *slice->slice.elem;
    elem.is_const |= slice->slice.is_const_elem;
    return elem;
}

/* Compare the represented C types. Ownership, lifetime and nullability
 * annotations do not change their DWARF representation. Records and enums
 * have nominal identity, which also terminates cycles through pointers. */
static bool dwarf_same_type(const ScType *a, const ScType *b) {
    if (a == b) return true;
    if (a->kind != b->kind || a->is_const != b->is_const || a->is_volatile != b->is_volatile) return false;
    switch (a->kind) {
        case SC_TY_PRIM: return a->prim == b->prim;
        case SC_TY_STRUCT: return a->record == b->record;
        case SC_TY_ENUM: return a->enum_info == b->enum_info;
        case SC_TY_PTR: return dwarf_same_type(a->ptr.inner, b->ptr.inner);
        case SC_TY_ARRAY: return a->array.len == b->array.len && dwarf_same_type(a->array.elem, b->array.elem);
        case SC_TY_SLICE: {
            ScType left = dwarf_slice_element(a), right = dwarf_slice_element(b);
            return dwarf_same_type(&left, &right);
        }
        case SC_TY_BITINT: return a->bitint.bits == b->bitint.bits && a->bitint.is_unsigned == b->bitint.is_unsigned;
        default: return true;
    }
}

static size_t dwarf_type(ScDwarf *d, const ScType *type) {
    if (type == nullptr) type = &VOID_TYPE;
    for (size_t i = 0; i < d->type_count; ++i) {
        if (dwarf_same_type(&d->types[i].source, type)) return i;
    }
    size_t id = d->type_count++;
    d->types = dwarf_grow(d->types, &d->type_cap, d->type_count, sizeof(*d->types));
    d->types[id] = (ScDwarfType){ .source = *type };
    size_t inner = 0;
    if (type->is_const || type->is_volatile) {
        ScType unqualified = *type;
        if (type->is_const) unqualified.is_const = false;
        else unqualified.is_volatile = false;
        inner = dwarf_type(d, &unqualified);
    } else {
        switch (type->kind) {
            case SC_TY_SLICE: {
                ScType *elem = sc_arena_alloc(&d->arena, ScType);
                *elem = dwarf_slice_element(type);
                ScType pointer = { .kind = SC_TY_PTR, .ptr.inner = elem };
                inner = dwarf_type(d, &pointer);
                (void)dwarf_type(d, &SIZE_TYPE);
                break;
            }
            case SC_TY_PTR: inner = dwarf_type(d, type->ptr.inner); break;
            case SC_TY_NULLPTR: inner = dwarf_type(d, &VOID_TYPE); break;
            case SC_TY_ARRAY:
                inner = dwarf_type(d, type->array.elem);
                (void)dwarf_type(d, &SIZE_TYPE);
                break;
            case SC_TY_STRUCT:
                for (size_t i = 0; i < type->record->field_count; ++i)
                    (void)dwarf_type(d, type->record->fields[i].type);
                break;
            case SC_TY_ENUM: {
                ScType base = { .kind = SC_TY_PRIM, .prim = type->enum_info->underlying };
                inner = dwarf_type(d, &base);
                break;
            }
            default: break;
        }
    }
    d->types[id].inner = inner;
    return id;
}

static void dwarf_type_ref(ScDwarf *d, size_t id) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    d->refs = dwarf_grow(d->refs, &d->ref_cap, d->ref_count + 1, sizeof(*d->refs));
    d->refs[d->ref_count++] = (ScDwarfTypeRef){ .offset = info->size, .type = id };
    dwarf_uint(info, 0, 4);
}

static const char *const PRIMITIVES[] = {
    [SC_PRIM_VOID] = "void", [SC_PRIM_BOOL] = "bool", [SC_PRIM_CHAR] = "char",
    [SC_PRIM_I8] = "int8_t", [SC_PRIM_U8] = "uint8_t",
    [SC_PRIM_I16] = "int16_t", [SC_PRIM_U16] = "uint16_t",
    [SC_PRIM_I32] = "int32_t", [SC_PRIM_U32] = "uint32_t",
    [SC_PRIM_LONG] = "long", [SC_PRIM_ULONG] = "unsigned long",
    [SC_PRIM_LLONG] = "long long", [SC_PRIM_ULLONG] = "unsigned long long",
    [SC_PRIM_I64] = "int64_t", [SC_PRIM_U64] = "uint64_t",
    [SC_PRIM_ISIZE] = "ptrdiff_t", [SC_PRIM_USIZE] = "size_t",
    [SC_PRIM_F32] = "float", [SC_PRIM_F64] = "double",
};

static uint8_t dwarf_primitive_encoding(ScPrimKind prim, const ScTargetInfo *target) {
    if (prim == SC_PRIM_BOOL) return DW_ATE_boolean;
    if (prim == SC_PRIM_CHAR) return target->char_is_signed ? DW_ATE_signed_char : DW_ATE_unsigned_char;
    if (prim == SC_PRIM_F32 || prim == SC_PRIM_F64) return DW_ATE_float;
    ScType type = { .kind = SC_TY_PRIM, .prim = prim };
    return sc_type_is_unsigned_int(&type) ? DW_ATE_unsigned : DW_ATE_signed;
}

static void dwarf_field(ScDwarf *d, const char *name, size_t type, uint64_t off) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    dwarf_uleb(info, AB_FIELD);
    dwarf_string(d, name);
    dwarf_type_ref(d, type);
    dwarf_uleb(info, off);
}

/* Render the element spelling for the debugger's synthetic slice record name. */
static void dwarf_type_name(ScDwarf *d, ScDwarfBuffer *name, const ScType *type) {
    if (type->is_const) dwarf_append(name, "const ", 6);
    if (type->is_volatile) dwarf_append(name, "volatile ", 9);
    const char *base = nullptr;
    char suffix[32];
    switch (type->kind) {
        case SC_TY_PRIM: base = PRIMITIVES[type->prim]; break;
        case SC_TY_STRUCT: base = sc_intern_str(d->input->intern, type->record->name); break;
        case SC_TY_ENUM: base = sc_intern_str(d->input->intern, type->enum_info->name); break;
        case SC_TY_PTR:
            dwarf_type_name(d, name, type->ptr.inner);
            base = "*";
            break;
        case SC_TY_ARRAY:
            dwarf_type_name(d, name, type->array.elem);
            snprintf(suffix, sizeof suffix, "[%llu]", (unsigned long long)type->array.len);
            base = suffix;
            break;
        case SC_TY_SLICE: {
            ScType elem = dwarf_slice_element(type);
            dwarf_type_name(d, name, &elem);
            base = "[]";
            break;
        }
        case SC_TY_BITINT:
            snprintf(suffix, sizeof suffix, "%s_BitInt(%u)", type->bitint.is_unsigned ? "unsigned " : "",
                     type->bitint.bits);
            base = suffix;
            break;
        default: base = "unspecified"; break;
    }
    dwarf_append(name, base, strlen(base));
}

static uint64_t dwarf_byte_size(const ScTargetInfo *target, ScType type) {
    if (type.kind == SC_TY_STRUCT) return type.record->byte_size;
    if (type.kind == SC_TY_ARRAY) return type.array.len * dwarf_byte_size(target, *type.array.elem);
    return sc_layout_of(target, &type).size;
}

static void dwarf_variant_union(ScDwarf *d, const ScStructInfo *record, uint64_t offset) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    uint64_t size = 0;
    for (size_t i = 0; i < record->field_count; ++i) {
        const ScStructField *field = &record->fields[i];
        if (!field->is_union_variant) continue;
        uint64_t width = dwarf_byte_size(d->target, *field->type);
        if (width > size) size = width;
    }

    uint32_t type_offset = (uint32_t)info->size;
    dwarf_uleb(info, AB_ANON_UNION);
    dwarf_uleb(info, size);
    for (size_t i = 0; i < record->field_count; ++i) {
        const ScStructField *field = &record->fields[i];
        if (field->is_union_variant)
            dwarf_field(d, sc_intern_str(d->input->intern, field->name), dwarf_type(d, field->type), 0);
    }
    dwarf_uleb(info, AB_END);
    dwarf_uleb(info, AB_ANON_FIELD);
    dwarf_uint(info, type_offset, 4);
    dwarf_uleb(info, offset);
}

static void dwarf_emit_type(ScDwarf *d, size_t id) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    const ScDwarfType entry = d->types[id];
    const ScType *type = &entry.source;
    d->types[id].offset = (uint32_t)info->size;
    if (type->is_const || type->is_volatile) {
        dwarf_uleb(info, type->is_const ? AB_CONST : AB_VOLATILE);
        dwarf_type_ref(d, entry.inner);
        return;
    }
    switch (type->kind) {
        case SC_TY_PTR: case SC_TY_NULLPTR:
            dwarf_uleb(info, AB_POINTER);
            dwarf_type_ref(d, entry.inner);
            dwarf_uleb(info, d->target->ptr_size);
            return;
        case SC_TY_SLICE: {
            ScDwarfBuffer name = {};
            ScType elem = dwarf_slice_element(type);
            dwarf_append(&name, "slice<", 6);
            dwarf_type_name(d, &name, &elem);
            dwarf_append(&name, ">", 2);
            dwarf_uleb(info, AB_STRUCT);
            dwarf_string(d, (const char *)name.data);
            free(name.data);
            dwarf_uleb(info, dwarf_byte_size(d->target, *type));
            dwarf_field(d, "ptr", entry.inner, 0);
            dwarf_field(d, "len", dwarf_type(d, &SIZE_TYPE), d->target->ptr_size);
            dwarf_uleb(info, AB_END);
            return;
        }
        case SC_TY_ARRAY:
            dwarf_uleb(info, AB_ARRAY);
            dwarf_type_ref(d, entry.inner);
            dwarf_uleb(info, type->array.len != 0 ? AB_SUBRANGE : AB_SUBRANGE_EMPTY);
            dwarf_type_ref(d, dwarf_type(d, &SIZE_TYPE));
            dwarf_uleb(info, type->array.len != 0 ? type->array.len - 1 : 0);
            dwarf_uleb(info, AB_END);
            return;
        case SC_TY_STRUCT: {
            size_t record = info->size;
            dwarf_uleb(info, type->record->is_union ? AB_UNION : AB_STRUCT);
            dwarf_symbol(d, type->record->name);
            dwarf_uleb(info, dwarf_byte_size(d->target, *type));
            size_t children = info->size;
            bool emitted_union = false;
            for (size_t i = 0; i < type->record->field_count; ++i) {
                const ScStructField *field = &type->record->fields[i];
                if (type->record->is_tagged_union && field->is_union_variant) {
                    if (!emitted_union) dwarf_variant_union(d, type->record, field->byte_offset);
                    emitted_union = true;
                    continue;
                }
                const char *name = sc_intern_str(d->input->intern, field->name);
                size_t field_type = dwarf_type(d, field->type);
                if (field->is_bitfield) {
                    if (field->bit_width == 0) continue;
                    dwarf_uleb(info, AB_BIT_FIELD);
                    dwarf_string(d, name);
                    dwarf_type_ref(d, field_type);
                    dwarf_uleb(info, field->bit_width);
                    dwarf_uleb(info, field->bit_offset);
                } else {
                    dwarf_field(d, name, field_type, field->byte_offset);
                }
            }
            if (children == info->size) info->data[record] = type->record->is_union ? AB_UNION_EMPTY : AB_STRUCT_EMPTY;
            else dwarf_uleb(info, AB_END);
            return;
        }
        case SC_TY_PRIM:
            if (type->prim == SC_PRIM_VOID) break;
            dwarf_uleb(info, AB_BASE);
            dwarf_string(d, PRIMITIVES[type->prim]);
            dwarf_uleb(info, dwarf_byte_size(d->target, *type));
            dwarf_uleb(info, dwarf_primitive_encoding(type->prim, d->target));
            return;
        case SC_TY_ENUM: {
            const ScEnumInfo *enumeration = type->enum_info;
            uint8_t encoding = dwarf_primitive_encoding(enumeration->underlying, d->target);
            bool is_unsigned = encoding == DW_ATE_unsigned || encoding == DW_ATE_unsigned_char;
            dwarf_uleb(info, enumeration->variant_count != 0 ? AB_ENUM : AB_ENUM_EMPTY);
            dwarf_symbol(d, enumeration->name);
            dwarf_uleb(info, dwarf_byte_size(d->target, *type));
            dwarf_type_ref(d, entry.inner);
            for (size_t i = 0; i < enumeration->variant_count; ++i) {
                const ScEnumVariant *variant = &enumeration->variants[i];
                dwarf_uleb(info, is_unsigned ? AB_ENUM_UNSIGNED : AB_ENUM_SIGNED);
                dwarf_symbol(d, variant->name);
                if (is_unsigned) dwarf_uleb(info, (uint64_t)variant->value);
                else dwarf_sleb(info, variant->value);
            }
            if (enumeration->variant_count != 0) dwarf_uleb(info, AB_END);
            return;
        }
        case SC_TY_BITINT:
            dwarf_uleb(info, AB_BASE);
            dwarf_string(d, type->bitint.is_unsigned ? "unsigned _BitInt" : "_BitInt");
            dwarf_uleb(info, dwarf_byte_size(d->target, *type));
            dwarf_uleb(info, type->bitint.is_unsigned ? DW_ATE_unsigned : DW_ATE_signed);
            return;
        default:
            break;
    }
    dwarf_uleb(info, AB_UNSPEC);
    dwarf_string(d, type->kind == SC_TY_PRIM ? "void" : "unspecified");
}

static const char *dwarf_source_path(const ScDwarf *d, const char *path) {
    if (d->target->obj_fmt != SC_OBJ_MACHO64) return path;
    const char *root = d->input->source_root;
    if (*path == '/' && root != nullptr) {
        size_t len = strlen(root);
        if (len > 0 && root[len - 1] == '/') --len;
        if (strncmp(path, root, len) == 0 && path[len] == '/')
            path += len + 1;
    }
    /* External sources can be found by name without embedding their host root. */
    if (*path == '/') path = strrchr(path, '/') + 1;
    while (path[0] == '.' && path[1] == '/') path += 2;
    return path;
}

static const char *dwarf_comp_dir(const ScDwarf *d) {
    /* Mach-O source paths are already relative to the build tree. */
    if (d->target->obj_fmt == SC_OBJ_MACHO64 || d->input->source_root == nullptr) return ".";
    return d->input->source_root;
}

static void dwarf_line_header(ScDwarf *d) {
    ScDwarfBuffer *line = &d->sections[SC_DEBUG_LINE];
    dwarf_uint(line, 0, 4); /* Unit length. */
    dwarf_uint(line, 5, 2);
    dwarf_byte(line, 8); /* Address size. */
    dwarf_byte(line, 0); /* Segment selector size. */
    size_t length_offset = line->size;
    dwarf_uint(line, 0, 4); /* Prologue length. */
    size_t prologue_start = line->size;
    static const uint8_t prologue[] = {
        1, 1, 1, (uint8_t)-5, 14, 13, /* Min instruction, max ops, default stmt, line base/range, opcode base. */
        0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1, /* Standard opcode operand counts. */
    };
    dwarf_append(line, prologue, sizeof prologue);
    static const uint8_t formats[] = {
        1, DW_LNCT_path, DW_FORM_string, 1, /* One directory: the compilation directory. */
    };
    dwarf_append(line, formats, sizeof formats);
    dwarf_cstring(line, dwarf_comp_dir(d));
    static const uint8_t file_formats[] = {
        2, DW_LNCT_path, DW_FORM_string, DW_LNCT_directory_index, DW_FORM_udata,
    };
    dwarf_append(line, file_formats, sizeof file_formats);
    const ScSourceManager *sources = d->input->sources;
    dwarf_uleb(line, sources->count - (sources->builtin_file != SC_FILE_NONE));
    for (ScFileId id = 1; id <= sources->count; ++id) {
        if (id == sources->builtin_file) continue;
        dwarf_cstring(line, dwarf_source_path(d, sc_srcmgr_get(sources, id)->path));
        dwarf_uleb(line, 0); /* Directory index. */
    }
    dwarf_patch32(line, length_offset, (uint32_t)(line->size - prologue_start));
}

static void dwarf_line_operand(ScDwarfBuffer *line, uint8_t op, uint32_t operand) {
    dwarf_byte(line, op);
    dwarf_uleb(line, operand);
}

static void dwarf_line_function(ScDwarf *d, const ScDwarfFunction *fn) {
    if (fn->location_count == 0) return;
    ScDwarfBuffer *line = &d->sections[SC_DEBUG_LINE];
    uint32_t pc = fn->code->start_off;
    dwarf_byte(line, 0);
    dwarf_uleb(line, 9);
    dwarf_byte(line, DW_LNE_set_address);
    dwarf_uint(line, d->text + pc, 8);

    const ScSourceManager *sources = d->input->sources;
    /* Set the first file explicitly: the line machine still starts at 1. */
    ScFileId file = SC_FILE_NONE;
    uint32_t row = 1, col = 0;
    bool prologue = true;
    for (size_t i = 0; i < fn->location_count; ++i) {
        const ScCodeLocation *loc = &fn->locations[i];
        ScSpan span = loc->source.span;
        ScLineCol lc = sc_srcmgr_line_col(sources, span);
        if (lc.line == 0) continue;
        if (pc != loc->start_off) {
            dwarf_line_operand(line, DW_LNS_advance_pc, loc->start_off - pc);
            pc = loc->start_off;
        }
        if (file != span.file_id) {
            file = span.file_id;
            dwarf_line_operand(line, DW_LNS_set_file, dwarf_file_index(sources, file));
        }
        if (row != lc.line) {
            dwarf_byte(line, DW_LNS_advance_line);
            dwarf_sleb(line, (int64_t)lc.line - row);
            row = lc.line;
        }
        if (col != lc.col) {
            col = lc.col;
            dwarf_line_operand(line, DW_LNS_set_column, col);
        }
        if (prologue && (file != fn->lir->span.file_id || span.offset != fn->lir->span.offset)) {
            dwarf_byte(line, DW_LNS_set_prologue_end);
            prologue = false;
        }
        dwarf_byte(line, DW_LNS_copy);
    }
    if (pc != fn->code->end_off) dwarf_line_operand(line, DW_LNS_advance_pc, fn->code->end_off - pc);
    dwarf_byte(line, 0);
    dwarf_uleb(line, 1);
    dwarf_byte(line, DW_LNE_end_sequence);
}

static bool dwarf_span_contains(ScSpan scope, ScSpan pos) {
    return scope.file_id != SC_FILE_NONE && scope.file_id == pos.file_id &&
           pos.offset >= scope.offset && pos.offset - scope.offset < scope.len;
}

static ScSpan dwarf_physical_span(ScLirLocation loc) {
    ScSpan span = loc.span;
    for (const ScInlineSite *site = loc.inline_site; site != nullptr; site = site->parent) span = site->call_site;
    return span;
}

static void dwarf_list_header(ScDwarfBuffer *out) {
    dwarf_uint(out, 0, 4); /* Unit length, patched once all lists are written. */
    dwarf_uint(out, 5, 2);
    dwarf_byte(out, 8); /* Address size. */
    dwarf_byte(out, 0); /* Segment selector size. */
    dwarf_uint(out, 0, 4); /* No indexed offsets: DIEs use DW_FORM_sec_offset. */
}

static void dwarf_offset_pair(ScDwarfBuffer *out, uint8_t opcode, uint32_t start, uint32_t end) {
    dwarf_byte(out, opcode);
    dwarf_uleb(out, start);
    dwarf_uleb(out, end);
}

static bool dwarf_range_match(const ScCodeLocation *loc, const ScLirDebugScope *scope,
                               const ScInlineSite *wanted) {
    if (scope != nullptr) return dwarf_span_contains(scope->span, dwarf_physical_span(loc->source));
    for (const ScInlineSite *site = loc->source.inline_site; site != nullptr; site = site->parent) {
        if (site == wanted) return true;
    }
    return false;
}

static uint32_t dwarf_ranges(ScDwarf *d, const ScDwarfFunction *fn, const ScLirDebugScope *scope,
                             const ScInlineSite *site) {
    ScDwarfBuffer *out = &d->sections[SC_DEBUG_RNGLISTS];
    uint32_t offset = (uint32_t)out->size;
    uint32_t start = 0, end = 0;
    for (size_t i = 0; i < fn->location_count; ++i) {
        const ScCodeLocation *loc = &fn->locations[i];
        if (!dwarf_range_match(loc, scope, site)) continue;
        if (end == 0) {
            dwarf_byte(out, DW_RLE_base_address);
            dwarf_uint(out, d->text, 8);
            start = loc->start_off;
        } else if (end != loc->start_off) {
            dwarf_offset_pair(out, DW_RLE_offset_pair, start, end);
            start = loc->start_off;
        }
        end = loc->end_off;
    }
    if (end == 0) return UINT32_MAX;
    dwarf_offset_pair(out, DW_RLE_offset_pair, start, end);
    dwarf_byte(out, DW_RLE_end_of_list);
    return offset;
}

static void dwarf_fbreg(ScDwarfBuffer *expr, int32_t offset) {
    dwarf_byte(expr, DW_OP_fbreg);
    dwarf_sleb(expr, (int64_t)offset - 16); /* CFA = FP + 16 in the function body. */
}

static void dwarf_loc_entry(ScDwarfBuffer *out, uint32_t start, uint32_t end, const ScDwarfBuffer *expr) {
    dwarf_offset_pair(out, DW_LLE_offset_pair, start, end);
    dwarf_uleb(out, expr->size);
    dwarf_append(out, expr->data, expr->size);
}

static bool dwarf_var_visible(const ScLirDebugVar *var, const ScCodeLocation *loc) {
    ScSpan span = dwarf_physical_span(loc->source);
    if (!dwarf_span_contains(var->scope->span, span)) return false;
    return var->parameter || span.file_id != var->decl.file_id ||
           (uint64_t)span.offset >= (uint64_t)var->decl.offset + var->decl.len;
}

typedef enum ScDwarfPlaceKind : uint8_t {
    DWARF_UNAVAILABLE, DWARF_ADDRESS, DWARF_STACK, DWARF_REGISTER, DWARF_CONSTANT,
} ScDwarfPlaceKind;

typedef struct ScDwarfPlace {
    ScDwarfPlaceKind kind;
    int64_t value;
} ScDwarfPlace;

typedef struct ScDwarfLocList {
    ScDwarfBuffer *out;
    uint32_t offset, start, end;
    ScDwarfPlace places[2];
    uint8_t count;
} ScDwarfLocList;

static void dwarf_reg(ScDwarfBuffer *expr, unsigned reg) {
    if (reg < 32) {
        dwarf_byte(expr, (uint8_t)(DW_OP_reg0 + reg));
    } else {
        dwarf_byte(expr, DW_OP_regx);
        dwarf_uleb(expr, reg);
    }
}

static void dwarf_flush_location(ScDwarfLocList *list) {
    ScDwarfBuffer expr = {};
    for (uint8_t i = 0; i < list->count; ++i) {
        ScDwarfPlace place = list->places[i];
        switch (place.kind) {
            case DWARF_UNAVAILABLE: break;
            case DWARF_ADDRESS:
                dwarf_byte(&expr, DW_OP_addr);
                dwarf_uint(&expr, (uint64_t)place.value, 8);
                break;
            case DWARF_STACK: dwarf_fbreg(&expr, (int32_t)place.value); break;
            case DWARF_REGISTER: dwarf_reg(&expr, (unsigned)place.value); break;
            case DWARF_CONSTANT:
                dwarf_byte(&expr, DW_OP_consts);
                dwarf_sleb(&expr, place.value);
                dwarf_byte(&expr, DW_OP_stack_value);
                break;
        }
        if (list->count == 2) {
            /* A bare piece marks an unavailable half of the ABI descriptor. */
            dwarf_byte(&expr, DW_OP_piece);
            dwarf_uleb(&expr, 8);
        }
    }
    dwarf_loc_entry(list->out, list->start, list->end, &expr);
    free(expr.data);
}

static void dwarf_loc_range(ScDwarfLocList *list, uint64_t text, uint32_t start, uint32_t end,
                            const ScDwarfPlace places[2]) {
    if (places[0].kind == DWARF_UNAVAILABLE && places[1].kind == DWARF_UNAVAILABLE) return;
    if (list->end == start && list->end != 0 &&
        list->places[0].kind == places[0].kind && list->places[0].value == places[0].value &&
        list->places[1].kind == places[1].kind && list->places[1].value == places[1].value) {
        list->end = end;
        return;
    }
    if (list->end == 0) {
        dwarf_byte(list->out, DW_LLE_base_address);
        dwarf_uint(list->out, text, 8);
    } else dwarf_flush_location(list);
    list->places[0] = places[0];
    list->places[1] = places[1];
    list->start = start;
    list->end = end;
}

static ScDwarfPlace dwarf_value_home(const ScDwarf *d, const ScDwarfFunction *fn, ScLirDebugValue value) {
    if (value.is_constant) return (ScDwarfPlace){ DWARF_CONSTANT, value.constant };
    if (value.vreg == SC_VREG_NONE) return (ScDwarfPlace){};
    if (fn->code->debug_unmaterialized != nullptr && sc_bitset_test(fn->code->debug_unmaterialized, value.vreg))
        return (ScDwarfPlace){};
    const ScRegAllocResult *ra = &fn->lir->ra;
    if (ra->remat[value.vreg].active) return (ScDwarfPlace){ DWARF_CONSTANT, ra->remat[value.vreg].value };
    int reg = ra->vreg_to_reg[value.vreg];
    if (reg >= 0) return (ScDwarfPlace){ DWARF_REGISTER, d->regs.dwarf_gpr(reg) };
    if (ra->vreg_to_simd != nullptr && ra->vreg_to_simd[value.vreg] >= 0 && ra->simd_width[value.vreg] == 1)
        return (ScDwarfPlace){ DWARF_REGISTER, d->regs.dwarf_simd_base + ra->vreg_to_simd[value.vreg] };
    if (ra->vreg_to_slot[value.vreg] != 0) return (ScDwarfPlace){ DWARF_STACK, ra->vreg_to_slot[value.vreg] };
    return (ScDwarfPlace){};
}

static bool dwarf_live(const ScBitSet *set, uint32_t index) {
    return set != nullptr && sc_bitset_test(set, index);
}

static void dwarf_promoted_ranges(ScDwarf *d, ScDwarfLocList *list, const ScLirDebugVar *var,
                                  const ScCodeLocation *loc, const ScDwarfPlace homes[2]) {
    uint32_t first_end = loc->start_off + 1;
    for (uint32_t pc = loc->start_off; pc < loc->end_off;) {
        bool entry = pc == loc->start_off;
        uint32_t end = entry ? first_end : loc->end_off;
        ScDwarfPlace places[2] = {};
        for (uint8_t i = 0; i < list->count; ++i) {
            uint32_t index = var->live_index + i;
            if (var->values[i].is_constant ||
                dwarf_live(entry ? loc->debug_live.entry : loc->debug_live.through, index))
                places[i] = homes[i];

            if (homes[i].kind != DWARF_STACK && homes[i].kind != DWARF_REGISTER) continue;
            for (size_t j = 0; j < loc->debug_move_count; ++j) {
                const ScDebugMove *move = &d->code->debug_moves[loc->first_debug_move + j];
                if (move->vreg != var->values[i].vreg ||
                    !dwarf_live(move->defines ? loc->debug_live.exit : loc->debug_live.entry, index))
                    continue;
                if (move->start > pc) {
                    if (move->start < end) end = move->start;
                } else if (move->end > pc) {
                    places[i] = (ScDwarfPlace){ DWARF_REGISTER, move->reg };
                    if (move->end < end) end = move->end;
                }
            }
        }
        dwarf_loc_range(list, d->text, pc, end, places);
        pc = end;
    }
}

static uint32_t dwarf_var_location(ScDwarf *d, const ScDwarfFunction *fn, const ScLirDebugVar *var) {
    ScDwarfBuffer *out = &d->sections[SC_DEBUG_LOCLISTS];
    ScDwarfLocList list = { .out = out, .offset = (uint32_t)out->size, .count = 1 };
    ScDwarfPlace homes[2] = {};
    bool promoted = false;
    if (var->in_data) {
        homes[0] = (ScDwarfPlace){ DWARF_ADDRESS, (int64_t)(d->data + var->data_offset) };
    } else if (fn->lir->ra.alloca_slot[var->slot] != 0) {
        homes[0] = (ScDwarfPlace){ DWARF_STACK, fn->lir->ra.alloca_slot[var->slot] };
    } else {
        if (var->type->kind == SC_TY_STRUCT || var->type->kind == SC_TY_ARRAY) return UINT32_MAX;
        list.count = var->type->kind == SC_TY_SLICE ? 2 : 1;
        if (list.count == 1 && dwarf_byte_size(d->target, *var->type) > 8) return UINT32_MAX;
        for (uint8_t i = 0; i < list.count; ++i) homes[i] = dwarf_value_home(d, fn, var->values[i]);
        if (homes[0].kind == DWARF_UNAVAILABLE && homes[1].kind == DWARF_UNAVAILABLE) return UINT32_MAX;
        promoted = true;
    }
    for (size_t i = 0; i < fn->location_count; ++i) {
        const ScCodeLocation *loc = &fn->locations[i];
        bool visible = dwarf_var_visible(var, loc);
        if (promoted && (visible || var->parameter)) {
            dwarf_promoted_ranges(d, &list, var, loc, homes);
        } else if (visible && (var->parameter || var->in_data ||
                               dwarf_live(loc->debug_live.stack_scope, var->live_index))) {
            dwarf_loc_range(&list, d->text, loc->start_off, loc->end_off, homes);
        }
    }
    if (list.end == 0) return UINT32_MAX;
    dwarf_flush_location(&list);
    dwarf_byte(out, DW_LLE_end_of_list);
    return list.offset;
}

static void dwarf_emit_variable(ScDwarf *d, const ScDwarfFunction *fn, const ScLirDebugVar *var) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    uint32_t offset = dwarf_var_location(d, fn, var);
    bool located = offset != UINT32_MAX;
    const char *name = sc_intern_str(d->input->intern, var->name);
    ScAbbrev abbrev;
    if (var->parameter) abbrev = located ? AB_PARAM : AB_PARAM_NOLOC;
    /* SC0240 reserves this prefix for compiler-generated identifiers. */
    else if (strncmp(name, "_sc_", 4) == 0) abbrev = located ? AB_ARTIFICIAL_LOCAL : AB_ARTIFICIAL_LOCAL_NOLOC;
    else abbrev = located ? AB_LOCAL : AB_LOCAL_NOLOC;
    dwarf_uleb(info, abbrev);
    dwarf_string(d, name);
    dwarf_decl(d, var->decl);
    dwarf_type_ref(d, dwarf_type(d, var->type));
    if (located) dwarf_uint(info, offset, 4);
}

static size_t dwarf_find_function(const ScDwarf *d, ScSymId name) {
    const ScLirProgram *prog = d->input->program;
    for (size_t i = 0; i < prog->func_count; ++i) {
        if (prog->funcs[i].name == name) return i;
    }
    return prog->func_count;
}

static const ScLirDebugScope *dwarf_call_scope(const ScLirDebugScope *scope, ScSpan call) {
    for (const ScLirDebugScope *child = scope->children; child != nullptr; child = child->next) {
        if (dwarf_span_contains(child->span, call)) return dwarf_call_scope(child, call);
    }
    return scope;
}

typedef struct ScDwarfSites {
    const ScInlineSite **items;
    size_t count, cap;
} ScDwarfSites;

static void dwarf_emit_inline(ScDwarf *d, const ScDwarfFunction *fn, const ScDwarfSites *sites,
                              const ScInlineSite *site) {
    uint32_t ranges = dwarf_ranges(d, fn, nullptr, site);
    size_t callee = dwarf_find_function(d, site->callee);
    if (ranges == UINT32_MAX || callee >= d->input->program->func_count) return;

    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    size_t entry = info->size;
    dwarf_uleb(info, AB_INLINE);
    dwarf_uint(info, d->abstracts[callee], 4);
    dwarf_uint(info, ranges, 4);
    dwarf_decl(d, site->call_site);
    size_t children = info->size;
    for (size_t i = 0; i < sites->count; ++i) {
        if (sites->items[i]->parent == site) dwarf_emit_inline(d, fn, sites, sites->items[i]);
    }
    if (children == info->size) info->data[entry] = AB_INLINE_LEAF;
    else dwarf_uleb(info, AB_END);
}

static void dwarf_emit_scope(ScDwarf *d, const ScDwarfFunction *fn, const ScDwarfSites *sites,
                             const ScLirDebugScope *scope) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    size_t entry = info->size;
    size_t first_range = d->sections[SC_DEBUG_RNGLISTS].size;
    bool root = scope == fn->lir->debug_scope;
    if (!root) {
        uint32_t ranges = dwarf_ranges(d, fn, scope, nullptr);
        if (ranges == UINT32_MAX) return;
        dwarf_uleb(info, AB_LEXICAL);
        dwarf_uint(info, ranges, 4);
    }
    size_t children = info->size;
    for (const ScLirDebugVar *var = fn->lir->debug_vars; var != nullptr; var = var->next) {
        if (var->scope == scope) dwarf_emit_variable(d, fn, var);
    }
    for (const ScLirDebugScope *child = scope->children; child != nullptr; child = child->next) {
        dwarf_emit_scope(d, fn, sites, child);
    }
    for (size_t i = 0; i < sites->count; ++i) {
        const ScInlineSite *site = sites->items[i];
        if (site->parent == nullptr && dwarf_call_scope(fn->lir->debug_scope, site->call_site) == scope) {
            dwarf_emit_inline(d, fn, sites, site);
        }
    }
    if (root) return;
    if (children == info->size) {
        info->size = entry;
        d->sections[SC_DEBUG_RNGLISTS].size = first_range;
    } else {
        dwarf_uleb(info, AB_END);
    }
}

static void dwarf_note_site(ScDwarfSites *sites, const ScInlineSite *site) {
    for (size_t i = 0; i < sites->count; ++i) {
        if (sites->items[i] == site) return;
    }
    sites->items = dwarf_grow(sites->items, &sites->cap, sites->count + 1, sizeof(*sites->items));
    sites->items[sites->count++] = site;
}

static void dwarf_emit_function(ScDwarf *d, const ScDwarfFunction *fn) {
    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    size_t entry = info->size;
    dwarf_uleb(info, AB_FUNCTION);
    dwarf_symbol(d, fn->lir->debug_name);
    dwarf_decl(d, fn->lir->span);
    dwarf_type_ref(d, dwarf_type(d, fn->lir->debug_return_type));
    dwarf_uint(info, d->text + fn->code->start_off, 8);
    dwarf_uint(info, fn->code->end_off - fn->code->start_off, 4);
    dwarf_uleb(info, 1);
    dwarf_byte(info, DW_OP_call_frame_cfa);
    size_t children = info->size;
    ScDwarfSites sites = {};
    for (size_t i = 0; i < fn->location_count; ++i) {
        for (const ScInlineSite *site = fn->locations[i].source.inline_site; site != nullptr; site = site->parent) {
            dwarf_note_site(&sites, site);
        }
    }
    dwarf_emit_scope(d, fn, &sites, fn->lir->debug_scope);
    if (children == info->size) info->data[entry] = AB_FUNCTION_EMPTY;
    else dwarf_uleb(info, AB_END);
    free(sites.items);
    dwarf_line_function(d, fn);
}

static void dwarf_emit_abstracts(ScDwarf *d) {
    const ScLirProgram *prog = d->input->program;
    for (size_t i = 0; i < d->code->location_count; ++i) {
        for (const ScInlineSite *site = d->code->locations[i].source.inline_site; site != nullptr; site = site->parent) {
            size_t callee = dwarf_find_function(d, site->callee);
            if (callee < prog->func_count) d->abstracts[callee] = 1;
        }
    }

    ScDwarfBuffer *info = &d->sections[SC_DEBUG_INFO];
    for (size_t i = 0; i < prog->func_count; ++i) {
        if (d->abstracts[i] == 0) continue;
        const ScLirFunc *fn = &prog->funcs[i];
        d->abstracts[i] = (uint32_t)info->size;
        dwarf_uleb(info, AB_ABSTRACT);
        dwarf_symbol(d, fn->debug_name);
        dwarf_decl(d, fn->span);
        dwarf_type_ref(d, dwarf_type(d, fn->debug_return_type));
        dwarf_uleb(info, DW_INL_inlined);
    }
}

void sc_dwarf_build(const ScDwarfInput *input, const ScCodeObj *code, const ScTargetInfo *target,
                    uint64_t text, uint64_t data, ScDwarfBuffer sections[SC_DEBUG_COUNT]) {
    ScDwarf d = { .input = input, .code = code, .target = target, .text = text, .data = data,
                  .sections = sections };
    const ScLirProgram *prog = input->program;
    sc_arena_init(&d.arena, 0);
    sc_intern_init(&d.strings, &d.arena, 64);
    (void)sc_lir_reg_convention(target, &d.regs);
    d.abstracts = sc_arena_alloc_array(&d.arena, uint32_t, prog->func_count + 1);
    dwarf_abbrevs(&sections[SC_DEBUG_ABBREV]);
    dwarf_line_header(&d);
    dwarf_list_header(&sections[SC_DEBUG_RNGLISTS]);
    dwarf_list_header(&sections[SC_DEBUG_LOCLISTS]);
    dwarf_byte(&sections[SC_DEBUG_STR], 0);

    ScDwarfBuffer *info = &sections[SC_DEBUG_INFO];
    dwarf_uint(info, 0, 4);
    dwarf_uint(info, 5, 2);
    dwarf_byte(info, DW_UT_compile);
    dwarf_byte(info, 8);    /* Address size. */
    dwarf_uint(info, 0, 4); /* Abbreviation section offset. */
    dwarf_uleb(info, prog->func_count != 0 ? AB_CU : AB_EMPTY_CU);
    dwarf_string(&d, "MemSafeC");
    dwarf_uleb(info, DW_LANG_C11);
    const ScSourceFile *primary = sc_srcmgr_get(input->sources, 1);
    dwarf_string(&d, primary != nullptr ? dwarf_source_path(&d, primary->path) : "<native>");
    dwarf_string(&d, dwarf_comp_dir(&d));
    dwarf_uint(info, 0, 4); /* DW_AT_stmt_list. */
    if (prog->func_count != 0) {
        uint32_t start = code->funcs[0].start_off;
        dwarf_uint(info, text + start, 8);
        dwarf_uint(info, code->funcs[prog->func_count - 1].end_off - start, 4);
    }

    for (size_t i = 0; i < prog->func_count; ++i) {
        const ScLirFunc *fn = &prog->funcs[i];
        (void)dwarf_type(&d, fn->debug_return_type);
        for (const ScLirDebugVar *v = fn->debug_vars; v != nullptr; v = v->next) (void)dwarf_type(&d, v->type);
    }
    for (size_t i = 0; i < d.type_count; ++i) dwarf_emit_type(&d, i);
    dwarf_emit_abstracts(&d);
    size_t next = 0;
    for (size_t i = 0; i < prog->func_count; ++i) {
        const ScFuncSpan *machine = &code->funcs[i];
        size_t first = next;
        while (next < code->location_count && code->locations[next].start_off < machine->end_off) ++next;
        ScDwarfFunction fn = { .lir = &prog->funcs[i], .code = machine, .locations = code->locations + first,
                               .location_count = next - first };
        dwarf_emit_function(&d, &fn);
    }
    if (prog->func_count != 0) dwarf_uleb(info, AB_END);
    for (size_t i = 0; i < d.ref_count; ++i) {
        ScDwarfTypeRef ref = d.refs[i];
        dwarf_patch32(info, ref.offset, d.types[ref.type].offset);
    }
    dwarf_patch32(info, 0, (uint32_t)info->size - 4);
    dwarf_patch32(&sections[SC_DEBUG_LINE], 0, (uint32_t)sections[SC_DEBUG_LINE].size - 4);
    dwarf_patch32(&sections[SC_DEBUG_RNGLISTS], 0, (uint32_t)sections[SC_DEBUG_RNGLISTS].size - 4);
    dwarf_patch32(&sections[SC_DEBUG_LOCLISTS], 0, (uint32_t)sections[SC_DEBUG_LOCLISTS].size - 4);
    free(d.string_offsets);
    sc_intern_destroy(&d.strings);
    free(d.refs);
    free(d.types);
    sc_arena_destroy(&d.arena);
}
