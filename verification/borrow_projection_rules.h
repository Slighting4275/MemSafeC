#ifndef MSC_VERIFICATION_BORROW_PROJECTION_RULES_H
#define MSC_VERIFICATION_BORROW_PROJECTION_RULES_H

/* Pointwise projection of a may-loan bitset and invalidity marker.
 * The witness metadata explains a rejection; it does not affect the
 * fixed-point equality relation. */
static bool borrow_projection_induction(void) {
    for (unsigned member = 0; member < 2; ++member) {
        for (unsigned incoming = 0; incoming < 2; ++incoming) {
            for (unsigned invalid = 0; invalid < 2; ++invalid) {
                for (unsigned incoming_invalid = 0; incoming_invalid < 2; ++incoming_invalid) {
                    bool joined_member = member || incoming;
                    bool joined_invalid = invalid || incoming_invalid;
                    bool changed = (!member && incoming) || (!invalid && incoming_invalid);
                    if (joined_member < member || joined_member < incoming ||
                        joined_invalid < invalid || joined_invalid < incoming_invalid ||
                        changed != (joined_member != member || joined_invalid != invalid)) return false;
                }
            }
        }
    }
    return true;
}

/* For an arbitrary loan identity, check the complete conflict predicate
 * partition and the existential-prefix accumulator. The source only
 * compares MIR base identities and common field prefixes; semantic alias
 * equivalence for indirect places remains a premise. */
static bool borrow_conflict_induction(void) {
    for (unsigned member = 0; member < 2; ++member) {
        for (unsigned overlaps = 0; overlaps < 2; ++overlaps) {
            for (unsigned write = 0; write < 2; ++write) {
                for (unsigned exclusive = 0; exclusive < 2; ++exclusive) {
                    for (unsigned two_phase = 0; two_phase < 2; ++two_phase) {
                        bool conflict = member && overlaps &&
                            (write || (exclusive && !two_phase));
                        bool selected = false;
                        if (member && overlaps && (write || !two_phase))
                            selected = write || exclusive;
                        if (selected != conflict) return false;
                        for (unsigned already = 0; already < 2; ++already) {
                            for (unsigned skip = 0; skip < 2; ++skip) {
                                bool after = already;
                                if (!skip && !already && selected) after = true;
                                if (after != (already || (!skip && conflict))) return false;
                            }
                        }
                    }
                }
            }
        }
    }
    /* Common-prefix induction: equality of each additional field preserves
     * the relation. A differing field makes the paths incomparable. */
    for (unsigned prefix = 0; prefix < 2; ++prefix) {
        for (unsigned equal_field = 0; equal_field < 2; ++equal_field) {
            bool related = prefix;
            if (!equal_field) related = false;
            if (related != (prefix && equal_field)) return false;
        }
    }
    /* Arena completion invalidates each holding of a loan with that
     * arena identity. Reset/free epoch projection is the existing region
     * proof; no actual alias or dynamic allocation classification is
     * assumed to have been derived by this bit-level rule. */
    for (unsigned member = 0; member < 2; ++member) {
        for (unsigned same_arena = 0; same_arena < 2; ++same_arena) {
            for (unsigned invalid = 0; invalid < 2; ++invalid) {
                bool after = invalid;
                if (!after && member && same_arena) after = true;
                if (after != (invalid || (member && same_arena))) return false;
            }
        }
    }
    return verify_epoch_projection();
}

static bool verify_borrow_projection_source(const char *unit) {
    if (!cleanup_body(unit, "static bool sc_extend_ancestry(ScLoan *loans, uint32_t site, const ScBitSet *parents) {",
        "ScBitSet *row=&loans[site].ancestors; bool changed=sc_bitset_union_with(row,parents);"
        "if(loans[site].parents.words!=nullptr)changed|=sc_bitset_union_with(&loans[site].parents,parents);"
        "for(uint32_t k=0;k<parents->num_bits;++k){"
        "if(sc_bitset_test(parents,k) && loans[k].ancestors.words!=nullptr){"
        "changed |= sc_bitset_union_with(row,&loans[k].ancestors);}}return changed;}")) return false;
    if (!cleanup_body(unit, "static bool sc_ancestor_in_region(const ScLoan *loans, const ScLoan *child, const ScStmt *region) {",
        "const ScBitSet *row=&child->ancestors; for(uint32_t k=0;k<row->num_bits;++k){"
        "if(sc_bitset_test(row,k) && loans[k].arena_region==region)return true;}return false;}")) return false;
    if (!cleanup_body(unit, "static bool sc_ancestor_conflict(const ScLoan *loans, const ScLoan *child,",
        "const ScBorrowState *st, uint32_t count, ScMirPlace access) { "
        "const ScBitSet *row = &child->ancestors; if (row->words == nullptr) return false; "
        "if (access.has_deref && access.local < count && "
        "sc_bitset_intersects(row, &st->loans[access.local])) { "
        "if (sc_place_conflicts(child->place, access) || "
        "sc_projected_conflict(loans, child, &st->loans[access.local], st->types[access.local], access)) return true; "
        "} for (uint32_t w = 0; w < row->num_words; ++w) { uint64_t pending = row->words[w]; "
        "for (uint32_t k = 64 * w; pending != 0; ++k, pending >>= 1) { "
        "if ((pending & 1) && sc_place_conflicts(loans[k].place, access)) return true; } } return false; }")) return false;
    return cleanup_body(unit, "static inline bool sc_place_conflicts(ScMirPlace a, ScMirPlace b) {",
        "if (a.local == SC_LOCAL_NONE || b.local == SC_LOCAL_NONE) { return false; }"
        "if (a.local != b.local) { return false; }"
        "uint8_t min_d = a.field_depth < b.field_depth ? a.field_depth : b.field_depth;"
        "for (uint8_t i = 0; i < min_d; ++i) { if(a.overlap_at==i+1||b.overlap_at==i+1)return true; if (a.fields[i] != b.fields[i]) { return false; } } return true; }") &&
        cleanup_body(unit, "static void sc_bstate_copy(ScBorrowState *dst, const ScBorrowState *src, uint32_t n_locals) {",
        "for (uint32_t l = 0; l < n_locals; ++l) { if (dst->loans[l].num_words > 0) {"
        "memcpy(dst->loans[l].words, src->loans[l].words, dst->loans[l].num_words * sizeof(uint64_t)); }"
        "dst->invalid[l] = src->invalid[l]; dst->invalid_is_arena[l] = src->invalid_is_arena[l];"
        "dst->invalid_span[l] = src->invalid_span[l]; dst->invalid_msg[l] = src->invalid_msg[l]; } }") &&
        cleanup_body(unit, "static bool sc_bstate_join(ScBorrowState *dst, const ScBorrowState *src, uint32_t n_locals) {",
        "bool changed = false; for (uint32_t l = 0; l < n_locals; ++l) {"
        "if (sc_bitset_union_with(&dst->loans[l], &src->loans[l])) { changed = true; }"
        "if (src->invalid[l] && !dst->invalid[l]) { dst->invalid[l] = true;"
        "dst->invalid_is_arena[l] = src->invalid_is_arena[l]; dst->invalid_span[l] = src->invalid_span[l];"
        "dst->invalid_msg[l] = src->invalid_msg[l]; changed = true; } } return changed; }") &&
        cleanup_body(unit, "static bool sc_bstate_equals(const ScBorrowState *a, const ScBorrowState *b, uint32_t n_locals) {",
        "for (uint32_t l = 0; l < n_locals; ++l) { if (!sc_bitset_equals(&a->loans[l], &b->loans[l])) return false;"
        "if (a->invalid[l] != b->invalid[l]) return false; } return true; }") &&
        cleanup_body(unit, "static void sc_invalidate_conflicting(ScBorrowState *st,",
        "uint32_t n_locals, const ScLoan *loans, uint32_t n_loans, ScMirPlace access_place, bool is_write, "
        "uint32_t skip_local, ScSpan conflict_span, const char *reason) { "
        "if (!access_place.has_deref && access_place.local < n_locals && "
        "st->roots && !st->roots[access_place.local]) return; "
        "if (!is_write && st->roots && !st->derived_mutable && access_place.local < n_locals && "
        "!(st->roots[access_place.local] & 2)) return; "
        "bool apart = sc_loans_apart(st, n_locals, loans, n_loans, access_place); "
        "for (uint32_t w = 0; w < (n_loans / 64 + (n_loans % 64 != 0)); ++w) { uint64_t present = 0; "
        "for (uint32_t l = 0; l < n_locals; ++l) { if (l == skip_local || st->invalid[l]) continue; "
        "present |= st->loans[l].words[w]; } uint64_t conflicts = 0; "
        "for (uint32_t k = w * 64; present != 0 && k < n_loans; ++k, present >>= 1) { "
        "if (!(present & 1)) continue; const ScLoan *ln = &loans[k]; "
        "if (!is_write && ln->is_two_phase) continue; if (is_write || ln->is_mut) { "
        "if (!sc_place_conflicts(ln->place, access_place) && "
        "!sc_ancestor_conflict(loans, ln, st, n_locals, access_place) && "
        "!(apart && sc_apart_conflict(st, loans, k))) continue; conflicts |= (uint64_t)1 << (k % 64); } } "
        "if (!conflicts) continue; for (uint32_t l = 0; l < n_locals; ++l) { "
        "if (l == skip_local || st->invalid[l]) continue; if (!(st->loans[l].words[w] & conflicts)) continue; "
        "st->invalid[l] = true; st->invalid_is_arena[l] = false; st->invalid_span[l] = conflict_span; "
        "st->invalid_msg[l] = reason; } } }");
}

static bool verify_borrow_projection_sites(const char *unit) {
    const char *transfer = strstr(unit, "static bool sc_transfer_borrow_block(const ScMirFunc *fn,");
    if (transfer == nullptr) return false;
    return cleanup_body(transfer, "case SC_MIR_BORROW: {",
        "uint32_t lid = stmt_loan_map[i]; if (lid >= n_loans) break; const ScLoan *ln = &loans[lid]; "
        "uint32_t parent = ln->through != nullptr ? ln->through->local : ln->place.local; "
        "bool derived = ln->ancestors.words != nullptr && parent < n_locals; if (derived) { "
        "growth |= sc_extend_ancestry(loans, lid, &st->loans[parent]); "
        "sc_report_if_invalid(diag, st, loans, n_loans, parent, n_locals, s->span); } if (!ln->is_two_phase) { "
        "sc_invalidate_conflicting( st, n_locals, loans, n_loans, ln->place, ln->is_mut, "
        "s->dst.local, s->span, ln->is_mut ? \"conflicting mutable borrow occurs here\" "
        ": \"conflicting shared borrow occurs here\"); } "
        "if (sc_loan_stride(fn, s) == 2) growth |= sc_age_loan(st, n_locals, loans, n_loans, lid); "
        "if (s->dst.local < n_locals) { sc_bitset_clear_all(&st->loans[s->dst.local]); "
        "sc_bitset_set(&st->loans[s->dst.local], lid); st->invalid[s->dst.local] = false; } break; } "
        "case SC_MIR_REF: if (s->ref_kind != SC_REF_COPY) break; [[fallthrough]];"
        "case SC_MIR_COPY_BORROW: {"
        "if (s->dst.local < n_locals && s->src.local < n_locals && s->dst.local != s->src.local) {"
        "sc_bitset_clear_all(&st->loans[s->dst.local]);"
        "(void)sc_bitset_union_with(&st->loans[s->dst.local], &st->loans[s->src.local]);"
        "st->invalid[s->dst.local] = st->invalid[s->src.local];"
        "st->invalid_is_arena[s->dst.local] = st->invalid_is_arena[s->src.local];"
        "st->invalid_span[s->dst.local] = st->invalid_span[s->src.local];"
        "st->invalid_msg[s->dst.local] = st->invalid_msg[s->src.local]; } break; }"
        "case SC_MIR_ARENA_EXIT: { for (uint32_t l = 0; l < n_locals; ++l) { if (st->invalid[l]) continue;"
        "for (uint32_t k = 0; k < n_loans; ++k) { if (sc_bitset_test(&st->loans[l], k) && (loans[k].arena_region == s->arena_region || sc_ancestor_in_region(loans, &loans[k], s->arena_region))) {"
        "st->invalid[l] = true; st->invalid_is_arena[l] = true; st->invalid_span[l] = s->span;"
        "st->invalid_msg[l] = \"arena region exited here\"; break; } } } break; }");
}

#endif
