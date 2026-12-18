static bool validated_shared_member(const ScRegionCheck *check, const ScBitSet *left, uint32_t i,
                                    const ScBitSet *right, uint32_t j) {
    for (uint32_t a = 0; a < check->origin_count; ++a) {
        if (a == SC_REGION_NULL || !sc_bitset_test(left, a)) continue;
        ScRegionView x = check->origins[a].view;
        for (uint32_t b = 0; b < check->origin_count; ++b) {
            if (b == SC_REGION_NULL || !sc_bitset_test(right, b)) continue;
            ScRegionView y = check->origins[b].view;
            if (a == SC_REGION_UNKNOWN || b == SC_REGION_UNKNOWN) return true;
            if (i < sc_region_width(x) && j < sc_region_width(y) && x.slot + i == y.slot + j) return true;
        }
    }
    return false;
}
static const ScBitSet *validated_call_inputs(ScRegionCheck *check, const ScBitSet *entry,
                                             const ScMirStmt *call, const ScRegionSummary *summary,
                                             const ScBitSet *origins) {
    if (summary->output_count < 2 || !sc_bitset_count(origins)) return origins;
    ScBitSet *row = &check->call_inputs;
    if (row->num_words < origins->num_words) *row = sc_bitset_new(check->scratch, origins->num_bits);
    ScBitSet active = *row;
    active.num_bits = origins->num_bits;
    active.num_words = origins->num_words;
    check->active_inputs = active;
    sc_region_copy(&check->active_inputs, origins);
    bool changed;
    do {
        changed = false;
        for (uint32_t k = 0; k < summary->input_count; ++k) {
            const ScRegionInput *in = &summary->inputs[k];
            if (in->member == SC_LOCAL_NONE) continue;
            bool feeds = sc_bitset_test(&active, SC_REGION_NULL + 1 + k);
            /* A strong local store can remove the formal member bit
             * before a load. Its replacement can still be superseded
             * through a different, aliased output on the same path. */
            for (uint32_t p = 0; !feeds && p < summary->output_count; ++p) {
                const ScRegionOutput *own = &summary->outputs[p];
                if (own->arg == in->arg && own->leaf == in->leaf && in->member < own->effect_count)
                    feeds = sc_bitset_intersects(&active, &summary->effects[own->first_effect + in->member].writes);
            }
            if (!feeds) continue;
            const ScBitSet *left = sc_region_argument_leaf(check, entry, call, in->arg, in->leaf);
            for (uint32_t o = 0; o < summary->output_count; ++o) {
                const ScRegionOutput *out = &summary->outputs[o];
                if (in->arg == out->arg && in->leaf == out->leaf) continue;
                const ScBitSet *right = sc_region_argument_leaf(check, entry, call, out->arg, out->leaf);
                for (uint32_t j = 0; j < out->effect_count; ++j) {
                    const ScBitSet *writes = &summary->effects[out->first_effect + j].writes;
                    if (sc_bitset_count(writes) && validated_shared_member(check, left, in->member, right, j))
                        changed |= sc_bitset_union_with(&active, writes);
                }
            }
        }
    } while (changed);
    return &check->active_inputs;
}
