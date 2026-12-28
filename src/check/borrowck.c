#include "check/check.h"
#include "check/regionck.h"
#include "common/bitset.h"
#include "sema/ctype.h"

#include <stdlib.h>
#include <string.h>

#ifdef SC_VERIFY_GD9_COST
static uint64_t rounds,scheduled,skipped,queries,folds;
#endif

/*
 * Rule-Based Forward Polonius Borrow Checker (Lazy-Error Kildall Fixed-Point)
 *
 * Each borrow expression creates a Loan { place, is_mut, is_two_phase, origin_span }.
 * Each pointer/slice local tracks:
 *   - loans[local]: ScBitSet of loans it may hold (region loan set)
 *   - invalid[local]: whether any loan in its region has been invalidated by a
 *     conflicting access (mutation, conflicting borrow, move, or drop)
 *   - invalid_span[local] & invalid_reason[local]: exact conflict site
 *
 * Errors are emitted LAZILY only when an invalidated borrow is later dereferenced,
 * passed to a call, reborrowed, or returned. May joins intentionally lose
 * path correlations. Ancestry growth also participates in convergence.
 */

typedef struct ScLoan {
    uint32_t id;
    ScBitSet ancestors;
    ScBitSet parents; /* Direct edges retain the projection coordinate system. */
    ScMirPlace place;
    const ScMirPlace *through; /* The place in the coordinates of its parents, if they differ. */
    const ScType *base; /* What that path starts from, or nullptr if the loan has no path. */
    bool is_mut;
    bool is_two_phase;
    bool may_copy; /* It can be the same reference as a parent, not only one into its object. */
    const ScStmt *arena_region;
    uint32_t object; /* The arena object it was issued for, or 0. */
    ScSpan origin_span;
} ScLoan;

typedef struct ScBorrowState {
    uint8_t *roots; /* Immutable site index on scratch only. Bit 1 marks mutable sites. */
    const ScType **types; /* What each holder refers to, on scratch only. */
    uint32_t *below; /* One more than the loan that stands for what a parameter leads to, for its holder. */
    ScBitSet sources; /* Scratch: the loans that one loan of an access may copy. */
    ScBitSet around;  /* Scratch: the same without the paths through one of them. */
    ScBitSet apart;   /* Scratch: the loans that left one of the sources in another way. */
    bool derived_mutable;
    bool output_changed;
    ScBitSet *loans;          /* [n_locals], each bitset has n_loans bits */
    bool *invalid;            /* [n_locals] */
    bool *invalid_is_arena;   /* [n_locals]: true if invalidated by ArenaExit */
    ScSpan *invalid_span;     /* [n_locals] */
    const char **invalid_msg; /* [n_locals] */
} ScBorrowState;

/* Positive-length may ancestry, indexed by stable MIR issue sites.
 * Only dereferenced and returned issues allocate rows. Grow them in the same finite
 * iteration as the holder sets, including when no block output changes. */
static bool sc_extend_ancestry(ScLoan *loans, uint32_t site, const ScBitSet *parents) {
    ScBitSet *row = &loans[site].ancestors;
    bool changed = sc_bitset_union_with(row, parents);
    if (loans[site].parents.words != nullptr) changed |= sc_bitset_union_with(&loans[site].parents, parents);
    for (uint32_t k = 0; k < parents->num_bits; ++k) {
        if (sc_bitset_test(parents, k) && loans[k].ancestors.words != nullptr) {
            changed |= sc_bitset_union_with(row, &loans[k].ancestors);
        }
    }
    return changed;
}

/* One step from a parent to a loan, against an access through a reference to
 * `type` that shares the parent. Two references to one type refer to the same
 * object or to disjoint ones, so equal types compare their paths. */
static bool sc_step_conflict(const ScLoan *step, const ScType *type, ScMirPlace access) {
    if (step->base != nullptr && type != nullptr && step->base != type) {
        ScRefRelation in = sc_type_ref_relation(type, step->base);
        if (!in.copied) return in.derived || sc_type_ref_relation(step->base, type).derived;
    }
    ScMirPlace path = step->through != nullptr ? *step->through : step->place;
    path.local = access.local;
    return sc_place_conflicts(path, access);
}

/* A copied parent supplies the same coordinate system. Test each
 * possible first step out of that parent. An abstract edge can contribute
 * excess hits, but a disjoint final step cannot hide an earlier hit.
 * Return sites have no projection and cover the whole parent. */
static bool sc_projected_conflict(const ScLoan *loans, const ScLoan *child,
                                  const ScBitSet *parents, const ScType *type, ScMirPlace access) {
    if ((child->parents.words == nullptr || sc_bitset_intersects(&child->parents, parents)) &&
        sc_step_conflict(child, type, access)) return true;
    for (uint32_t w = 0; w < child->ancestors.num_words; ++w) {
        uint64_t pending = child->ancestors.words[w];
        for (uint32_t k = 64 * w; pending != 0; ++k, pending >>= 1) {
            if (!(pending & 1)) continue;
            const ScBitSet *row = &loans[k].parents;
            if (row->words == nullptr || !sc_bitset_intersects(row, parents)) continue;
            if (sc_step_conflict(&loans[k], type, access)) return true;
        }
    }
    return false;
}

/* The ordinary direct place comparison handles the immediate holder.
 * A root access can also conflict with a loan reached through an arbitrary
 * number of derived holders. A copied parent retains the same site. */
static bool sc_ancestor_conflict(const ScLoan *loans, const ScLoan *child,
                                 const ScBorrowState *st, uint32_t count, ScMirPlace access) {
    const ScBitSet *row = &child->ancestors;
    if (row->words == nullptr) return false;
    if (access.has_deref && access.local < count &&
        sc_bitset_intersects(row, &st->loans[access.local])) {
        if (sc_place_conflicts(child->place, access) ||
            sc_projected_conflict(loans, child, &st->loans[access.local], st->types[access.local], access)) return true;
    }
    for (uint32_t w = 0; w < row->num_words; ++w) {
        uint64_t pending = row->words[w];
        for (uint32_t k = 64 * w; pending != 0; ++k, pending >>= 1) {
            if ((pending & 1) && sc_place_conflicts(loans[k].place, access)) return true;
        }
    }
    return false;
}

static bool sc_ancestor_in_region(const ScLoan *loans, const ScLoan *child, const ScStmt *region) {
    const ScBitSet *row = &child->ancestors;
    for (uint32_t k = 0; k < row->num_bits; ++k) {
        if (sc_bitset_test(row, k) && loans[k].arena_region == region) return true;
    }
    return false;
}

static void sc_bstate_alloc(ScArena *arena, ScBorrowState *bs,
                            uint32_t n_locals, uint32_t n_loans) {
    bs->roots = nullptr;
    bs->types = nullptr;
    bs->derived_mutable = false;
    bs->sources = sc_bitset_new(arena, n_loans);
    bs->around = sc_bitset_new(arena, n_loans);
    bs->apart = sc_bitset_new(arena, n_loans);
    bs->loans = sc_arena_alloc_array(arena, ScBitSet, n_locals);
    for (uint32_t l = 0; l < n_locals; ++l) {
        bs->loans[l] = sc_bitset_new(arena, n_loans);
    }
    bs->invalid = sc_arena_alloc_array(arena, bool, n_locals);
    bs->invalid_is_arena = sc_arena_alloc_array(arena, bool, n_locals);
    bs->invalid_span = sc_arena_alloc_array(arena, ScSpan, n_locals);
    bs->invalid_msg = sc_arena_alloc_array(arena, const char *, n_locals);
}

static void sc_bstate_copy(ScBorrowState *dst, const ScBorrowState *src, uint32_t n_locals) {
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (dst->loans[l].num_words > 0) {
            memcpy(dst->loans[l].words, src->loans[l].words,
                   dst->loans[l].num_words * sizeof(uint64_t));
        }
        dst->invalid[l] = src->invalid[l];
        dst->invalid_is_arena[l] = src->invalid_is_arena[l];
        dst->invalid_span[l] = src->invalid_span[l];
        dst->invalid_msg[l] = src->invalid_msg[l];
    }
}

static bool sc_bstate_join(ScBorrowState *dst, const ScBorrowState *src, uint32_t n_locals) {
    bool changed = false;
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (sc_bitset_union_with(&dst->loans[l], &src->loans[l])) {
            changed = true;
        }
        if (src->invalid[l] && !dst->invalid[l]) {
            dst->invalid[l] = true;
            dst->invalid_is_arena[l] = src->invalid_is_arena[l];
            dst->invalid_span[l] = src->invalid_span[l];
            dst->invalid_msg[l] = src->invalid_msg[l];
            changed = true;
        }
    }
    return changed;
}

static bool sc_bstate_equals(const ScBorrowState *a, const ScBorrowState *b, uint32_t n_locals) {
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (!sc_bitset_equals(&a->loans[l], &b->loans[l])) return false;
        if (a->invalid[l] != b->invalid[l]) return false;
    }
    return true;
}

/* Collect in `copied` the loans that `from` may be a copy of, along paths that
 * do not go through `avoided`. */
static void sc_copied_loans(ScBitSet *copied, const ScLoan *loans, uint32_t n_loans, uint32_t from, uint32_t avoided) {
    sc_bitset_clear_all(copied);
    (void)sc_bitset_union_with(copied, &loans[from].parents);
    bool changed;
    do {
        changed = false;
        for (uint32_t k = 0; k < n_loans; ++k) {
            if (k == avoided || !loans[k].may_copy || !sc_bitset_test(copied, k)) continue;
            changed |= sc_bitset_union_with(copied, &loans[k].parents);
        }
    } while (changed);
}

/* A reference that a call hands out can be one that it was given, and then its
 * loan says no more than that it comes from that one. Paths say nothing about
 * two references that left a common one in different ways. For each loan that an
 * access may have, collect in st->apart the loans that left one of its sources
 * in another way. A loan is only excused as a source if there is no way around
 * it. Each part of the answer grows with the loans and their parents, so a join
 * never hides a conflict. */
static bool sc_loans_apart(ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans, ScMirPlace access) {
    if (!access.has_deref || access.local >= n_locals) return false;
    const ScBitSet *own = &st->loans[access.local];
    bool found = false;
    for (uint32_t j = 0; j < n_loans; ++j) {
        if (!loans[j].may_copy || !sc_bitset_test(own, j)) continue;
        if (!found) sc_bitset_clear_all(&st->apart);
        found = true;
        sc_copied_loans(&st->sources, loans, n_loans, j, SC_LOCAL_NONE);
        for (uint32_t k = 0; k < n_loans; ++k) {
            if (k == j || loans[k].parents.words == nullptr || sc_bitset_test(&st->apart, k)) continue;
            const ScBitSet *around = &st->sources;
            if (sc_bitset_test(around, k)) {
                sc_copied_loans(&st->around, loans, n_loans, j, k);
                around = &st->around;
            }
            if (sc_bitset_intersects(&loans[k].parents, around)) sc_bitset_set(&st->apart, k);
        }
    }
    return found;
}

static bool sc_apart_conflict(const ScBorrowState *st, const ScLoan *loans, uint32_t site) {
    const ScBitSet *row = &loans[site].ancestors;
    return sc_bitset_test(&st->apart, site) || (row->words != nullptr && sc_bitset_intersects(row, &st->apart));
}

static void sc_invalidate_conflicting(ScBorrowState *st,
                                      uint32_t n_locals,
                                      const ScLoan *loans,
                                      uint32_t n_loans,
                                      ScMirPlace access_place,
                                      bool is_write,
                                      uint32_t skip_local,
                                      ScSpan conflict_span,
                                      const char *reason) {
#ifdef SC_VERIFY_GD9_COST
    ++queries;
#endif
    /* Every direct conflict, including through ancestry, witnesses a
     * site with this root. Dereferences can also match by origin. */
    if (!access_place.has_deref && access_place.local < n_locals &&
        st->roots && !st->roots[access_place.local]) return;
    /* Reads only test mutable loans. Without a mutable ancestry row,
     * even a dereference must match a mutable site directly. */
    if (!is_write && st->roots && !st->derived_mutable && access_place.local < n_locals &&
        !(st->roots[access_place.local] & 2)) return;
#ifdef SC_VERIFY_GD9_COST
    ++folds;
#endif
    bool apart = sc_loans_apart(st, n_locals, loans, n_loans, access_place);
    /* A conflict depends on the site and the access, never on which
     * holder contains the site. Invalidation leaves origin rows unchanged.
     * Compute one word at a time so scratch space is constant. */
    for (uint32_t w = 0; w < (n_loans / 64 + (n_loans % 64 != 0)); ++w) {
        uint64_t present = 0;
        for (uint32_t l = 0; l < n_locals; ++l) {
            if (l == skip_local || st->invalid[l]) continue;
            present |= st->loans[l].words[w];
        }
        uint64_t conflicts = 0;
        for (uint32_t k = w * 64; present != 0 && k < n_loans; ++k, present >>= 1) {
            if (!(present & 1)) continue;
            const ScLoan *ln = &loans[k];
            if (!is_write && ln->is_two_phase) continue;
            if (is_write || ln->is_mut) {
                if (!sc_place_conflicts(ln->place, access_place) &&
                    !sc_ancestor_conflict(loans, ln, st, n_locals, access_place) &&
                    !(apart && sc_apart_conflict(st, loans, k))) continue;
                conflicts |= (uint64_t)1 << (k % 64);
            }
        }
        if (!conflicts) continue;
        for (uint32_t l = 0; l < n_locals; ++l) {
            if (l == skip_local || st->invalid[l]) continue;
            if (!(st->loans[l].words[w] & conflicts)) continue;
            st->invalid[l] = true;
            st->invalid_is_arena[l] = false;
            st->invalid_span[l] = conflict_span;
            st->invalid_msg[l] = reason;
        }
    }
}

static void sc_report_if_invalid(ScDiagEngine *diag,
                                 const ScBorrowState *st,
                                 const ScLoan *loans,
                                 uint32_t n_loans,
                                 uint32_t ptr_local,
                                 uint32_t n_locals,
                                 ScSpan use_span) {
    if (diag == nullptr || ptr_local >= n_locals || !st->invalid[ptr_local]) {
        return;
    }
    ScDiagLabel labels[2] = {};
    size_t lcount = 0;

    for (uint32_t k = 0; k < n_loans; ++k) {
        if (sc_bitset_test(&st->loans[ptr_local], k)) {
            labels[lcount++] = (ScDiagLabel){
                .span = loans[k].origin_span,
                .message = loans[k].is_mut ? "mutable borrow created here" : "shared borrow created here",
                .is_primary = false,
            };
            break;
        }
    }
    if (st->invalid_span[ptr_local].file_id != SC_FILE_NONE) {
        labels[lcount++] = (ScDiagLabel){
            .span = st->invalid_span[ptr_local],
            .message = st->invalid_msg[ptr_local] != nullptr
                           ? st->invalid_msg[ptr_local]
                           : "conflicting access occurs here",
            .is_primary = false,
        };
    }

    if (st->invalid_is_arena[ptr_local]) {
        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0403", use_span,
                     "arena pointer cannot escape its lexical arena scope",
                     labels, lcount,
                     "arena memory is freed when leaving the arena block",
                     "keep arena-allocated pointers strictly within their arena block");
    } else {
        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0401", use_span,
                     "cannot use borrow because it was invalidated by a conflicting access",
                     labels, lcount,
                     "Safe C23 enforces Aliasing XOR Mutability (Polonius NLL)",
                     "finish using the borrow before mutating or re-borrowing the underlying value");
    }
}

static void sc_inherit_invalid(ScBorrowState *st, uint32_t dst, uint32_t src) {
    if (!st->invalid[src] || st->invalid[dst]) return;
    st->invalid[dst] = true;
    st->invalid_is_arena[dst] = st->invalid_is_arena[src];
    st->invalid_span[dst] = st->invalid_span[src];
    st->invalid_msg[dst] = st->invalid_msg[src];
}

/* A strong copy clears the old binding. A weak copy keeps an earlier
 * failure witness, independent of how many additional sites arrive. */
static void sc_loan_assign(ScBorrowState *st, uint32_t dst, uint32_t src, bool weak) {
    if (dst == src) return;
    if (!weak) {
        sc_bitset_clear_all(&st->loans[dst]);
        st->invalid[dst] = false;
    }
    (void)sc_bitset_union_with(&st->loans[dst], &st->loans[src]);
    sc_inherit_invalid(st, dst, src);
}

/* The final temporary is the union used by a collapsed layout.
 * Scratch is outside the persistent block state. */
static void sc_apply_loan_flow(ScBorrowState *st, uint32_t base, const ScLoanFlow *flow) {
    uint32_t combined = base + flow->width;
    for (uint32_t i = base; i <= combined; ++i) {
        sc_bitset_clear_all(&st->loans[i]);
        st->invalid[i] = false;
    }
    for (const ScLoanRange *r = flow->inputs; r != nullptr; r = r->next) {
        for (uint32_t i = 0; i < r->width; ++i) {
            uint32_t dst = r->width == flow->width ? base + i : combined;
            sc_loan_assign(st, dst, r->first + i, true);
        }
    }
    for (uint32_t i = base; i < combined; ++i) sc_loan_assign(st, i, combined, true);
    for (uint32_t i = base; i < combined; ++i) sc_loan_assign(st, combined, i, true);
    for (const ScLoanRange *r = flow->outputs; r != nullptr; r = r->next) {
        for (uint32_t i = 0; i < r->width; ++i) {
            uint32_t src = r->width == flow->width ? base + i : combined;
            sc_loan_assign(st, r->first + i, src, r->weak);
        }
    }
    if (flow->age_allocation) {
        /* The disjoint recent range now represents fresh zeroed storage. */
        for (uint32_t i = 0; i < flow->width; ++i) {
            uint32_t slot = flow->inputs->first + i;
            sc_bitset_clear_all(&st->loans[slot]);
            st->invalid[slot] = false;
        }
    }
}

/* A call issues a loan for a reference result, and for the mutable references
 * that a spawned thread takes over. */
static bool sc_call_issues_loan(const ScMirStmt *s) {
    return s->return_sources != nullptr ||
           (s->kind == SC_MIR_CALL && s->loan_call != nullptr && s->loan_call->issues_loan);
}

/* The loans of one statement: the borrow or the call result first, then one
 * for each call row that derives a reference. In a function with a loop, an
 * arena allocation or call has a second loan after each of these for the
 * objects of its earlier runs, so that a new object is not mistaken for them. */
static uint32_t sc_loan_stride(const ScMirFunc *fn, const ScMirStmt *s) {
    return fn->has_loop && (s->kind == SC_MIR_CALL || s->arena_region != nullptr) ? 2 : 1;
}

static uint32_t sc_issued_loans(const ScMirFunc *fn, const ScMirStmt *s) {
    uint32_t count = s->kind == SC_MIR_BORROW || sc_call_issues_loan(s);
    if (s->kind == SC_MIR_CALL && s->loan_call != nullptr) {
        if (s->loan_call->issued > UINT32_MAX / 2 - 1) abort();
        count += s->loan_call->issued;
    }
    return count * sc_loan_stride(fn, s);
}

/* `site` is about to be issued again. Whatever still has the loan has an
 * object from an earlier run, and so does every loan derived from it. */
static bool sc_age_loan(ScBorrowState *st, uint32_t n_locals, ScLoan *loans, uint32_t n_loans, uint32_t site) {
    uint32_t earlier = site + 1;
    bool growth = false;
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (!sc_bitset_test(&st->loans[l], site)) continue;
        sc_bitset_clear(&st->loans[l], site);
        sc_bitset_set(&st->loans[l], earlier);
    }
    if (loans[site].ancestors.words != nullptr) {
        growth |= sc_bitset_union_with(&loans[earlier].ancestors, &loans[site].ancestors);
        growth |= sc_bitset_union_with(&loans[earlier].parents, &loans[site].parents);
    }
    for (uint32_t k = 0; k < n_loans; ++k) {
        ScBitSet *rows[] = { &loans[k].ancestors, &loans[k].parents };
        for (size_t i = 0; i < 2; ++i) {
            if (rows[i]->words == nullptr || !sc_bitset_test(rows[i], site) || sc_bitset_test(rows[i], earlier)) continue;
            sc_bitset_set(rows[i], earlier);
            growth = true;
        }
    }
    return growth;
}

static bool sc_apply_loan_call(ScBorrowState *st, uint32_t base, const ScLoanCall *call,
                               ScLoan *loans, uint32_t site, uint32_t issued, uint32_t stride) {
    bool growth = false;
    uint32_t tmp = base;
    for (const ScLoanEffect *row = call->effects; row != nullptr; row = row->next) {
        sc_bitset_clear_all(&st->loans[tmp]);
        st->invalid[tmp] = false;
        bool own = row->issues || row->returned_parent || row->taken;
        uint32_t loan = row->issues ? issued : site;
        if (row->issues) issued += stride;
        for (const ScLoanRange *r = row->sources; r != nullptr; r = r->next) {
            if (own && (r->derived || row->taken)) growth |= sc_extend_ancestry(loans, loan, &st->loans[r->first]);
            if (r->copied && !row->taken) sc_loan_assign(st, tmp, r->first, true);
            sc_inherit_invalid(st, tmp, r->first);
        }
        if (own) sc_bitset_set(&st->loans[tmp], loan);
        ++tmp;
    }
    tmp = base;
    for (const ScLoanEffect *row = call->effects; row != nullptr; row = row->next) {
        for (const ScLoanRange *r = row->destinations; r != nullptr; r = r->next)
            sc_loan_assign(st, r->first, tmp, r->weak);
        ++tmp;
    }
    return growth;
}

/* Conditional writes retain the old destination. Iterate to closure
 * because a later write may read a previously replaced sibling. */
static void sc_apply_drop_transfers(ScBorrowState *st, const ScDropTransfer *rows) {
    bool changed;
    do {
        changed = false;
        for (const ScDropTransfer *row = rows; row; row = row->next) {
            uint32_t dst = row->to, src = row->from;
            changed |= sc_bitset_union_with(&st->loans[dst], &st->loans[src]);
            if (st->invalid[src] && !st->invalid[dst]) {
                sc_loan_assign(st, dst, src, true);
                changed = true;
            }
        }
    } while (changed);
}

static bool sc_bitset_any(const ScBitSet *bs) {
    if (bs == nullptr || bs->words == nullptr) return false;
    for (uint32_t w = 0; w < bs->num_words; ++w) {
        if (bs->words[w] != 0) return true;
    }
    return false;
}

/* Whether two loans may cover one object. A loan covers whatever is derived
 * from it. Loans derived from a common parent are compared where they part. */
static bool sc_loans_overlap(const ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t ka, uint32_t kb) {
    const ScLoan *a = &loans[ka], *b = &loans[kb];
    if (ka == kb || sc_place_conflicts(a->place, b->place) ||
        sc_ancestor_conflict(loans, b, st, n_locals, a->place) || sc_ancestor_conflict(loans, a, st, n_locals, b->place)) return true;
    bool from_a = a->ancestors.words != nullptr, from_b = b->ancestors.words != nullptr;
    if ((from_b && sc_bitset_test(&b->ancestors, ka)) || (from_a && sc_bitset_test(&a->ancestors, kb))) return true;
    if (!from_a || !from_b || !sc_bitset_intersects(&a->ancestors, &b->ancestors)) return false;
    for (uint32_t i = 0; i < a->ancestors.num_bits; ++i) {
        const ScLoan *x = &loans[i];
        if ((i != ka && !sc_bitset_test(&a->ancestors, i)) || x->parents.words == nullptr) continue;
        for (uint32_t j = 0; j < b->ancestors.num_bits; ++j) {
            const ScLoan *y = &loans[j];
            if (i == j || (j != kb && !sc_bitset_test(&b->ancestors, j)) || y->parents.words == nullptr ||
                !sc_bitset_intersects(&x->parents, &y->parents)) continue;
            ScMirPlace path = y->through != nullptr ? *y->through : y->place;
            if (path.local == SC_LOCAL_NONE) path.local = 0;
            if (sc_step_conflict(x, y->base, path)) return true;
        }
    }
    return false;
}

/* Two references that a call uses. `below` says that it gets to b through a.
 * A parameter leads to memory that has one holder at every depth: what is
 * further down it is something else, as each caller has to make sure. */
typedef struct ScUsePair {
    uint32_t a, b;
    uint32_t object; /* a is only of interest as a pointer to this arena object, unless 0. */
    bool below;
} ScUsePair;

static bool sc_is_further_down(const ScBorrowState *st, const ScLoan *loans, ScUsePair use, uint32_t ka, uint32_t kb) {
    return use.below && st->below[use.b] == kb + 1 &&
           (ka == kb || (loans[ka].ancestors.words != nullptr && sc_bitset_test(&loans[ka].ancestors, kb)));
}

static bool sc_uses_overlap(const ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans, ScUsePair use) {
    if (use.a >= n_locals || use.b >= n_locals || st->invalid[use.a] || st->invalid[use.b]) return false;
    const ScType *a = st->types[use.a], *b = st->types[use.b];
    if (a != nullptr && b != nullptr) {
        ScRefRelation how = sc_type_ref_relation(a, b);
        if (!how.copied && !how.derived && !sc_type_ref_relation(b, a).derived) return false;
    }
    if (!sc_bitset_any(&st->loans[use.a]) || !sc_bitset_any(&st->loans[use.b])) return false;
    for (uint32_t ka = 0; ka < n_loans; ++ka) {
        if (!sc_bitset_test(&st->loans[use.a], ka)) continue;
        if (use.object != 0 && loans[ka].object != 0 && loans[ka].object != use.object) continue;
        for (uint32_t kb = 0; kb < n_loans; ++kb) {
            if (sc_bitset_test(&st->loans[use.b], kb) && !sc_is_further_down(st, loans, use, ka, kb) &&
                sc_loans_overlap(st, n_locals, loans, ka, kb)) return true;
        }
    }
    return false;
}

/* Two references that a call loads or finds in a record. What the callee sees
 * as one it has to keep apart itself, except for deeper memory. */
static bool sc_reads_overlap(const ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans,
                             const ScLoanRange *a, const ScLoanRange *b) {
    if (a->input != 0 && a->input == b->input && (a->input != a->below || a->first == b->first)) return false;
    if (a->input == 0 && a->first == b->first && a->root == b->root) return false;
    ScUsePair use = { .a = a->first, .b = b->first,
                      .below = a->first == b->first || (a->root == b->root && a->below != 0 &&
                                                          (a->below == SC_BELOW_ANY || a->below == b->below)) };
    return sc_uses_overlap(st, n_locals, loans, n_loans, use);
}

/* Whether a call receives argument i through a mutable reference. */
static bool sc_call_writes_arg(const ScMirStmt *s, size_t i) {
    const ScType *sig = s->callee_type;
    return sig != nullptr && sig->kind == SC_TY_FUNC && i < sig->func.param_count && sc_type_is_mut_borrow(sig->func.params[i]);
}

static bool sc_call_aliases(const ScBorrowState *st, const ScLoan *loans, uint32_t n_loans,
                            uint32_t n_locals, const ScMirStmt *s) {
    const ScLoanCall *call = s->loan_call;
    for (size_t a = 0; a < s->call_arg_count; ++a) {
        bool writes = sc_call_writes_arg(s, a);
        for (size_t b = a + 1; b < s->call_arg_count; ++b) {
            ScUsePair use = { .a = s->call_args[a], .b = s->call_args[b] };
            if ((writes || sc_call_writes_arg(s, b)) && sc_uses_overlap(st, n_locals, loans, n_loans, use)) return true;
        }
        if (call == nullptr) continue;
        if (call->arg_writes != nullptr) writes = call->arg_writes[a];
        for (size_t b = 0; b < s->call_arg_count; ++b) {
            for (const ScLoanRange *r = call->reads[b]; r != nullptr; r = r->next) {
                ScUsePair use = { .a = s->call_args[a], .b = r->first, .object = a == b ? r->object : 0, .below = a == b };
                if ((writes || r->writes_through) && sc_uses_overlap(st, n_locals, loans, n_loans, use)) return true;
                if (a != 0 || !r->writes_through) continue;
                for (size_t c = 0; c < s->call_arg_count; ++c)
                    for (const ScLoanRange *q = call->reads[c]; q != nullptr; q = q->next)
                        if (q != r && (sc_reads_overlap(st, n_locals, loans, n_loans, r, q) ||
                                       sc_reads_overlap(st, n_locals, loans, n_loans, q, r))) return true;
            }
        }
    }
    return false;
}

/* A call or a destructor writes through references that it was not given
 * directly: every other borrow of what they refer to ends. */
static void sc_write_through_holders(ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans,
                                     const ScLoanRange *ranges, ScSpan span, const char *reason) {
    for (const ScLoanRange *r = ranges; r != nullptr; r = r->next) {
        if (!r->writes_through) continue;
        ScMirPlace through = sc_place_local(r->first);
        if (r->written_field) through.fields[through.field_depth++] = r->written_field - 1;
        through.has_deref = true;
        sc_invalidate_conflicting(st, n_locals, loans, n_loans, through, true, r->first, span, reason);
    }
}

static void sc_check_call_mut_aliasing(ScDiagEngine *diag, const ScBorrowState *st,
                                       const ScLoan *loans, uint32_t n_loans,
                                       uint32_t n_locals, const ScMirStmt *s) {
    if (diag == nullptr || !sc_call_aliases(st, loans, n_loans, n_locals, s)) return;
    ScDiagLabel labels[1] = {
        { .span = s->span, .message = "aliasing arguments passed to mutable borrow parameter", .is_primary = true },
    };
    sc_diag_emit(diag, SC_DIAG_ERROR, "SC0401", s->span,
                 "cannot pass aliasing borrows when a parameter is mutable",
                 labels, 1,
                 "Safe C23 enforces Aliasing XOR Mutability (Polonius NLL)",
                 "pass non-overlapping arguments or avoid aliasing a mutable borrow in the same call");
}

/* An access through a reference does not end that reference. */
static uint32_t sc_access_through(ScMirPlace access) {
    return access.has_deref ? access.local : SC_LOCAL_NONE;
}

static bool sc_transfer_borrow_block(const ScMirFunc *fn,
                                     const ScMirBlock *bb,
                                     ScLoan *loans,
                                     uint32_t n_loans,
                                     const uint32_t *stmt_loan_map,
                                     ScBorrowState *st,
                                     ScDiagEngine *diag) {
    uint32_t n_locals = fn->local_count + fn->loan_slots;
    bool growth = false;
    for (size_t i = 0; i < bb->stmt_count; ++i) {
        const ScMirStmt *s = &bb->stmts[i];
        if (s->loan_flow != nullptr) sc_apply_loan_flow(st, n_locals, s->loan_flow);
        switch (s->kind) {
            case SC_MIR_BORROW: {
                uint32_t lid = stmt_loan_map[i];
                if (lid >= n_loans) break;
                const ScLoan *ln = &loans[lid];
                uint32_t parent = ln->through != nullptr ? ln->through->local : ln->place.local;
                bool derived = ln->ancestors.words != nullptr && parent < n_locals;
                if (derived) {
                    growth |= sc_extend_ancestry(loans, lid, &st->loans[parent]);
                    sc_report_if_invalid(diag, st, loans, n_loans, parent, n_locals, s->span);
                }
                if (!ln->is_two_phase) {
                    sc_invalidate_conflicting(
                        st, n_locals, loans, n_loans, ln->place, ln->is_mut,
                        s->dst.local, s->span,
                        ln->is_mut ? "conflicting mutable borrow occurs here"
                                   : "conflicting shared borrow occurs here");
                }
                if (sc_loan_stride(fn, s) == 2) growth |= sc_age_loan(st, n_locals, loans, n_loans, lid);
                if (s->dst.local < n_locals) {
                    sc_bitset_clear_all(&st->loans[s->dst.local]);
                    sc_bitset_set(&st->loans[s->dst.local], lid);
                    st->invalid[s->dst.local] = false;
                }
                break;
            }
            case SC_MIR_REF:
                if (s->ref_kind != SC_REF_COPY) break;
                [[fallthrough]];
            case SC_MIR_COPY_BORROW: {
                if (s->dst.local < n_locals && s->src.local < n_locals && s->dst.local != s->src.local) {
                    sc_bitset_clear_all(&st->loans[s->dst.local]);
                    (void)sc_bitset_union_with(&st->loans[s->dst.local], &st->loans[s->src.local]);
                    st->invalid[s->dst.local] = st->invalid[s->src.local];
                    st->invalid_is_arena[s->dst.local] = st->invalid_is_arena[s->src.local];
                    st->invalid_span[s->dst.local] = st->invalid_span[s->src.local];
                    st->invalid_msg[s->dst.local] = st->invalid_msg[s->src.local];
                }
                break;
            }
            case SC_MIR_ARENA_EXIT: {
                for (uint32_t l = 0; l < n_locals; ++l) {
                    if (st->invalid[l]) continue;
                    for (uint32_t k = 0; k < n_loans; ++k) {
                        if (sc_bitset_test(&st->loans[l], k) && (loans[k].arena_region == s->arena_region || sc_ancestor_in_region(loans, &loans[k], s->arena_region))) {
                            st->invalid[l] = true;
                            st->invalid_is_arena[l] = true;
                            st->invalid_span[l] = s->span;
                            st->invalid_msg[l] = "arena region exited here";
                            break;
                        }
                    }
                }
                break;
            }
            case SC_MIR_READ_PLACE:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->src, false,
                    sc_access_through(s->src), s->span,
                    "value read here while mutably borrowed");
                break;
            case SC_MIR_WRITE_PLACE:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->dst, true,
                    sc_access_through(s->dst), s->span,
                    "value mutated here while borrowed");
                break;
            case SC_MIR_MOVE:
            case SC_MIR_TAKE:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->src, true,
                    sc_access_through(s->src), s->span,
                    "value moved here while borrowed");
                break;
            case SC_MIR_DROP:
                sc_apply_drop_transfers(st, s->drop_transfers);
                for (const ScLoanRange *r = s->drop_reads; r != nullptr; r = r->next)
                    sc_report_if_invalid(diag, st, loans, n_loans, r->first, n_locals, s->span);
                sc_write_through_holders(st, n_locals, loans, n_loans, s->drop_reads, s->span,
                                         "parent borrow mutated during destruction");
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->dst, true,
                    sc_access_through(s->dst), s->span,
                    "value dropped here while borrowed");
                break;
            case SC_MIR_DEREF_READ:
                if (s->src.has_deref) {
                    sc_invalidate_conflicting(st, n_locals, loans, n_loans, s->src, false,
                        s->src.local, s->span, "parent borrow read here");
                }
                sc_report_if_invalid(diag, st, loans, n_loans, s->src.local, n_locals, s->span);
                break;
            case SC_MIR_DEREF_WRITE:
                if (s->dst.has_deref) {
                    sc_invalidate_conflicting(st, n_locals, loans, n_loans, s->dst, true,
                        s->dst.local, s->span, "parent borrow written here");
                }
                sc_report_if_invalid(diag, st, loans, n_loans, s->dst.local, n_locals, s->span);
                break;
            case SC_MIR_CALL:
                for (size_t a = 0; a < s->call_arg_count; ++a) {
                    uint32_t arg = s->call_args[a];
                    sc_report_if_invalid(diag, st, loans, n_loans, arg, n_locals, s->span);
                    if (s->loan_call != nullptr) {
                        for (const ScLoanRange *r = s->loan_call->reads[a]; r != nullptr; r = r->next)
                            sc_report_if_invalid(diag, st, loans, n_loans, r->first, n_locals, s->span);
                    }
                    /* Activate any two-phase borrow on call */
                    if (arg < n_locals) {
                        for (uint32_t k = 0; k < n_loans; ++k) {
                            if (sc_bitset_test(&st->loans[arg], k) && loans[k].is_two_phase) {
                                sc_invalidate_conflicting(
                                    st, n_locals, loans, n_loans, loans[k].place, true,
                                    arg, s->span,
                                    "two-phase mutable borrow activated at call");
                            }
                        }
                    }
                }
                sc_check_call_mut_aliasing(diag, st, loans, n_loans, n_locals, s);
                /* Implicit reborrow effects apply to continuation demand.
                 * All argument uses precede the call body. Explicit two-phase
                 * reservations above still activate in argument order. */
                for (size_t a = 0; a < s->call_arg_count; ++a) {
                    uint32_t arg = s->call_args[a];
                    if (arg < n_locals && s->callee_type != nullptr && s->callee_type->kind == SC_TY_FUNC &&
                        a < s->callee_type->func.param_count && sc_type_is_mut_borrow(s->callee_type->func.params[a])) {
                        ScMirPlace through = sc_place_local(arg);
                        through.has_deref = true;
                        sc_invalidate_conflicting(st, n_locals, loans, n_loans, through, true, arg,
                            s->span, "parent borrow passed for mutation here");
                    }
                }
                for (size_t a = 0; s->loan_call != nullptr && a < s->call_arg_count; ++a)
                    sc_write_through_holders(st, n_locals, loans, n_loans, s->loan_call->reads[a], s->span,
                                             "parent borrow passed for mutation here");
                uint32_t site = stmt_loan_map[i];
                uint32_t stride = sc_loan_stride(fn, s);
                if (stride == 2) {
                    for (uint32_t n = sc_issued_loans(fn, s); n > 0; n -= 2)
                        growth |= sc_age_loan(st, n_locals, loans, n_loans, site + n - 2);
                }
                if (s->loan_call != nullptr)
                    growth |= sc_apply_loan_call(st, n_locals, s->loan_call, loans, site,
                                                 site + (sc_call_issues_loan(s) ? stride : 0), stride);
                if (s->return_sources != nullptr) {
                    uint32_t dst = s->dst.local;
                    for (size_t a = 0; a < s->call_arg_count; ++a) {
                        uint32_t src = s->ref_args[a];
                        if (!s->return_sources[a] || src >= n_locals) continue;
                        growth |= sc_extend_ancestry(loans, site, &st->loans[src]);
                    }
                    sc_bitset_clear_all(&st->loans[dst]);
                    sc_bitset_set(&st->loans[dst], site);
                    st->invalid[dst] = false;
                    uint32_t row_tmp = n_locals;
                    for (const ScLoanEffect *row = s->loan_call != nullptr ? s->loan_call->effects : nullptr; row != nullptr; row = row->next) {
                        if (row->returned_parent) sc_loan_assign(st, dst, row_tmp, true);
                        ++row_tmp;
                    }
                }
                break;
            case SC_MIR_RETURN_VAL: {
                uint32_t ret = s->src.local;
                sc_report_if_invalid(diag, st, loans, n_loans, ret, n_locals, s->span);
                break;
            }
            /* Identity in the holder projection. Other checks own these effects. */
            case SC_MIR_INIT:
            case SC_MIR_NULL_CHECK:
            case SC_MIR_ASSUME_NONNULL:
            case SC_MIR_ASSUME_NULL:
            case SC_MIR_TAG_CHECK:
            case SC_MIR_ASSUME_TAG:
            case SC_MIR_RESET_TAG:
            case SC_MIR_ARENA_ENTER:
            case SC_MIR_ARENA_RESET:
            case SC_MIR_ARENA_FREE:
            case SC_MIR_BOUNDS_CHECK:
            case SC_MIR_NONNULL_STORE:
                break;
        }
    }
    return growth;
}

/* IN starts with parameter seeds and OUT at bottom. A sweep must repeat
 * for ancestry growth even when the responsible holder dies in the block.
 * The caller owns all rows, including the disjoint scratch state. */
static void sc_solve_borrow_states(const ScMirFunc *fn, ScLoan *loans, uint32_t n_loans,
                                   uint32_t **stmt_maps, ScBorrowState *in_st,
                                   ScBorrowState *out_st, ScBorrowState *tmp) {
    uint32_t n_blocks = fn->block_count;
    uint32_t n_locals = fn->local_count + fn->loan_slots;
    bool changed = true;
    bool refresh = true;
    while (changed) {
#ifdef SC_VERIFY_GD9_COST
        ++rounds;
#endif
        changed = false;
        bool growth = false;
        for (uint32_t b = 0; b < n_blocks; ++b) {
            const ScMirBlock *bb = &fn->blocks[b];
            bool dirty = refresh || growth;
            for (size_t p = 0; p < bb->pred_count; ++p) {
                if (!refresh && !out_st[bb->preds[p]].output_changed) continue;
                dirty |= sc_bstate_join(&in_st[b], &out_st[bb->preds[p]], n_locals);
            }
#ifdef SC_VERIFY_GD9_COST
            if (dirty) ++scheduled;
            else ++skipped;
#endif
            out_st[b].output_changed = false;
            if (!dirty) continue;
            sc_bstate_copy(tmp, &in_st[b], n_locals);
            growth |= sc_transfer_borrow_block(fn, bb, loans, n_loans, stmt_maps[b], tmp, nullptr);
            if (!sc_bstate_equals(&out_st[b], tmp, n_locals)) {
                /* Exchange only logical loan rows. Scratch has additional rows
                 * for frozen call inputs and must retain its own arrays. */
                ScBorrowState *dst = &out_st[b];
                for (uint32_t l = 0; l < n_locals; ++l) {
                    uint64_t *old = dst->loans[l].words;
                    dst->loans[l].words = tmp->loans[l].words;
                    tmp->loans[l].words = old;
                    dst->invalid[l] = tmp->invalid[l];
                    dst->invalid_is_arena[l] = tmp->invalid_is_arena[l];
                    dst->invalid_span[l] = tmp->invalid_span[l];
                    dst->invalid_msg[l] = tmp->invalid_msg[l];
                }
                out_st[b].output_changed = true;
                changed = true;
            }
        }
        /* Refresh earlier blocks too, including the producer itself. */
        refresh = growth;
        changed |= growth;
    }
}

/* The loans of one statement, in the order that sc_issued_loans counts them. */
static void sc_create_loans(ScArena *arena, const ScMirFunc *fn, const ScMirStmt *s, ScLoan *loans,
                            uint32_t n_loans, uint32_t first) {
    uint32_t stride = sc_loan_stride(fn, s);
    uint32_t count = sc_issued_loans(fn, s) / stride;
    const ScLoanEffect *row = s->kind == SC_MIR_CALL && s->loan_call != nullptr ? s->loan_call->effects : nullptr;
    for (uint32_t n = 0; n < count; ++n) {
        ScLoan loan = { .place = sc_place_local(SC_LOCAL_NONE), .arena_region = s->arena_region, .origin_span = s->span };
        bool derived = true;
        if (s->kind == SC_MIR_BORROW) {
            ScMirPlace path = s->through != nullptr ? *s->through : s->src;
            derived = s->src.has_deref || s->through != nullptr;
            loan.place = s->src;
            loan.through = s->through;
            if (path.local < fn->local_count) loan.base = sc_type_pointee(fn->locals[path.local].type);
            loan.is_mut = s->is_mut;
            loan.is_two_phase = s->is_two_phase;
        } else if (n == 0 && sc_call_issues_loan(s)) {
            loan.is_mut = s->return_sources == nullptr || sc_type_is_mut_borrow(fn->locals[s->dst.local].type);
            for (const ScLoanEffect *r = row; r != nullptr; r = r->next) loan.may_copy |= r->returned_parent && r->may_copy;
        } else {
            while (!row->issues) row = row->next;
            loan.is_mut = row->is_mut;
            loan.may_copy = row->may_copy;
            row = row->next;
        }
        for (uint32_t k = 0; k < stride; ++k) {
            loan.id = first + n * stride + k;
            if (s->kind == SC_MIR_BORROW && s->arena_region != nullptr) loan.object = sc_loan_object(s->dst.local, k != 0);
            loan.ancestors = derived ? sc_bitset_new(arena, n_loans) : (ScBitSet){};
            loan.parents = derived ? sc_bitset_new(arena, n_loans) : (ScBitSet){};
            loans[loan.id] = loan;
        }
    }
}

#ifdef SC_VERIFY_DYNAMIC
static void sc_verify_dynamic(const ScMirFunc *, ScLoan *, uint32_t, uint32_t **, ScBorrowState *, ScBorrowState *, ScBorrowState *);
#endif
static void sc_check_borrows_func(ScArena *arena, ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0 || fn->local_count == 0) {
        return;
    }

    /* Collect all loans in this function and map (block, stmt) -> loan_id */
    if (fn->loan_slots > UINT32_MAX - fn->local_count) abort();
    uint32_t holders = fn->local_count + fn->loan_slots;
    uint32_t n_loans = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            const ScMirStmt *stmt = &fn->blocks[b].stmts[i];
            if (stmt->kind == SC_MIR_DROP) {
                /* Check persistent holders before any solver pass. Scratch
                 * rows must never become endpoints of a cleanup edge. */
                for (const ScDropTransfer *r = stmt->drop_transfers; r; r = r->next)
                    if (r->from >= holders || r->to >= holders) abort();
            }
            uint32_t issued = sc_issued_loans(fn, stmt);
            if (issued > UINT32_MAX - n_loans) abort();
            n_loans += issued;
        }
    }

    /* A parameter has authority without a local issue statement. Its
     * placeholder identifies an incoming reference, never a storage root. */
    for (uint32_t l = 0; fn->locals != nullptr && l < fn->local_count; ++l) {
        if (fn->locals[l].is_param && sc_type_is_reference(fn->locals[l].type)) {
            if (n_loans == UINT32_MAX) abort();
            ++n_loans;
        }
    }
    for (const ScLoanRange *r = fn->incoming; r != nullptr; r = r->next) {
        if (r->width > UINT32_MAX - n_loans) abort();
        n_loans += r->width;
    }
    if (!n_loans) return;
    ScLoan *loans = sc_arena_alloc_array(arena, ScLoan, n_loans);
    uint32_t **stmt_maps = sc_arena_alloc_array(arena, uint32_t *, fn->block_count);
    uint32_t lid = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        stmt_maps[b] = bb->stmt_count > 0
                           ? sc_arena_alloc_array(arena, uint32_t, bb->stmt_count)
                           : nullptr;
        for (size_t i = 0; i < bb->stmt_count; ++i) {
            uint32_t issued = sc_issued_loans(fn, &bb->stmts[i]);
            stmt_maps[b][i] = issued != 0 ? lid : UINT32_MAX;
            sc_create_loans(arena, fn, &bb->stmts[i], loans, n_loans, lid);
            lid += issued;
        }
    }

    uint32_t n_blocks = fn->block_count;
    uint32_t n_locals = fn->local_count + fn->loan_slots;
    ScBorrowState *in_st = sc_arena_alloc_array(arena, ScBorrowState, n_blocks);
    ScBorrowState *out_st = sc_arena_alloc_array(arena, ScBorrowState, n_blocks);
    ScBorrowState tmp = {};
    if (fn->loan_scratch >= UINT32_MAX - n_locals) abort();
    sc_bstate_alloc(arena, &tmp, n_locals + fn->loan_scratch + 1, n_loans);
    for (uint32_t b = 0; b < n_blocks; ++b) {
        sc_bstate_alloc(arena, &in_st[b], n_locals, n_loans);
        sc_bstate_alloc(arena, &out_st[b], n_locals, n_loans);
    }

    for (uint32_t l = 0; fn->locals != nullptr && l < fn->local_count; ++l) {
        const ScMirLocal *local = &fn->locals[l];
        if (!local->is_param || !sc_type_is_reference(local->type)) continue;
        loans[lid] = (ScLoan){ .id = lid, .place = sc_place_local(SC_LOCAL_NONE),
            .is_mut = sc_type_is_mut_borrow(local->type), .origin_span = local->span };
        sc_bitset_set(&in_st[0].loans[l], lid++);
    }

    /* A symbolic input identifies an incoming value, not a proof of
     * disjointness. Mutable is an upper bound for conflict checks only. */
    for (const ScLoanRange *r = fn->incoming; r != nullptr; r = r->next) {
        for (uint32_t i = 0; i < r->width; ++i) {
            loans[lid] = (ScLoan){ .id = lid, .place = sc_place_local(SC_LOCAL_NONE), .is_mut = true };
            sc_bitset_set(&in_st[0].loans[r->first + i], lid++);
        }
    }
    tmp.below = sc_arena_alloc_array(arena, uint32_t, n_locals);
    for (const ScLoanRange *r = fn->incoming; r != nullptr; r = r->next) {
        for (uint32_t k = 0; r->below != 0 && k < n_loans; ++k) {
            if (sc_bitset_test(&in_st[0].loans[r->first], k)) tmp.below[r->first] = k + 1;
        }
    }
    tmp.types = sc_arena_alloc_array(arena, const ScType *, n_locals);
    for (uint32_t l = 0; l < n_locals; ++l)
        tmp.types[l] = sc_type_pointee(l < fn->local_count ? fn->locals[l].type : fn->loan_types[l - fn->local_count]);
    tmp.roots = sc_arena_alloc_array(arena, uint8_t, n_locals);
    for (uint32_t k = 0; k < n_loans; ++k) {
        if (loans[k].is_mut && loans[k].ancestors.words) tmp.derived_mutable = true;
        if (loans[k].place.local < n_locals)
            tmp.roots[loans[k].place.local] |= loans[k].is_mut ? 3 : 1;
    }
    sc_solve_borrow_states(fn, loans, n_loans, stmt_maps, in_st, out_st, &tmp);
#ifdef SC_VERIFY_DYNAMIC
    sc_verify_dynamic(fn, loans, n_loans, stmt_maps, in_st, out_st, &tmp);
#endif

    /* Final diagnostic pass */
    for (uint32_t b = 0; b < n_blocks; ++b) {
        sc_bstate_copy(&tmp, &in_st[b], n_locals);
        sc_transfer_borrow_block(fn, &fn->blocks[b], loans, n_loans, stmt_maps[b], &tmp, diag);
    }
}

bool sc_check_borrows(ScArena *arena, ScDiagEngine *diag, const ScMirProgram *prog) {
    bool regions_ok = sc_check_regions(arena, diag, prog);
    for (size_t i = 0; i < prog->func_count; ++i) {
        sc_check_borrows_func(arena, diag, &prog->funcs[i]);
    }
    return regions_ok && !sc_diag_has_errors(diag);
}
