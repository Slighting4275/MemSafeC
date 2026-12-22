/* Single-device Linux Btrfs accounting. statvfs remains a separate floor. */
#include <stdckdint.h>
typedef struct {
    uint64_t capacity, data, used, committed, meta, charged, occupied, system, unallocated;
    uint64_t pool, held, errors, groups, group_used, io, full, uptime;
    double recent;
    bool tree, measured, feature, grouped, psi;
} Pressure;

static bool account_pressure(Pressure *p) {
    uint64_t n;
    if (!p->measured || !p->feature || !p->psi || !p->data || !p->meta ||
        !(p->recent>=0 && p->recent<=100) ||
        p->used>p->committed || p->committed>p->data || p->occupied>p->charged || p->charged>p->meta ||
        p->held>p->pool || p->full>p->io ||
        (p->grouped && (!p->groups || p->group_used!=p->used)) ||
        ckd_mul(&n,p->meta,2) || ckd_add(&n,n,p->data) ||
        ckd_add(&n,n,p->system) || ckd_sub(&p->unallocated,p->capacity,n)) return false;
    return true;
}

/* Local campaign bounds. Existing allocations must absorb the remaining
 * budget if device slack falls below target. Avoid counting DUP twice. */
static const char *admission(Pressure *p,const Pressure *prior,uint64_t remaining) {
    if (!account_pressure(p)) return "unknown accounting";
    if (p->errors || p->held!=p->pool) return "device error or global reserve in use";
    if (p->meta-p->charged<2*GIB) return "metadata";
    if (prior && (p->uptime<prior->uptime || p->io<prior->io || p->full<prior->full))
        return "counter reset";
    /* bytes_may_use includes transient delayed-allocation reservations.
       Count them against headroom, never as on-disk growth. */
    if (prior && ((p->occupied>prior->occupied && p->occupied-prior->occupied>=2*GIB) ||
                  (p->charged>prior->charged && p->charged-prior->charged>=2*GIB &&
                   p->meta-p->charged<=4*GIB)))
        return "metadata burst";
    if (p->unallocated<50*GIB &&
        (p->meta-p->charged<4*GIB || p->data-p->committed<GIB ||
         p->data-p->committed-GIB<remaining || p->recent>=10 ||
         (prior && p->unallocated<prior->unallocated))) return "below target with pressure";
    return nullptr;
}

static bool parse_gib(const char *text, uint64_t *bytes) {
    if (!*text || strspn(text, "0123456789") != strlen(text)) return false;
    uintmax_t gib = strtoumax(text, nullptr, 10);
    if (!gib || gib > UINT64_MAX / GIB) return false;
    *bytes = gib * GIB;
    return true;
}
static bool room(uint64_t start,uint64_t reserve,uint64_t budget) {
    return start>reserve && start-reserve>GIB && start-reserve-GIB>=budget;
}
static bool within_budget(uint64_t now,uint64_t limit) {
    return now>=limit;
}
static bool current_sample(uint64_t stamp,uint64_t last,uint64_t sampled) {
    return stamp && stamp>=last && stamp>=sampled &&
        stamp-last<=250000000 && stamp-sampled<=6000000000ULL;
}
