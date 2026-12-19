/* Interpret the complete instantiation loop over one arbitrary formal
 * copy, actual destination ID and source ID in the caller environment. */
typedef struct {
    bool member,bind_dst,correlate,stop,bind_src,collapse_dst,collapse_src;
    bool direct,indirect,sticky;
} Inst;
static bool instantiate(const char *p,Inst *r){
    return take(&p,"static void sc_drop_instantiate(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt,\n"
        "                                ScRegionView view, ScRegionCheck *body, ScDiagEngine *diag) {\n"
        "    if (sc_region_width(view) && (!view.slot || view.slot >= check->slot_count ||\n"
        "        sc_region_width(view) > check->slot_count - view.slot)) abort();\n"
        "    sc_drop_collect(body);\n    bool changed;\n    do {\n        changed = false;\n"
        "        for (const struct ScDropCopy *p = body->summary.copies; p; p = p->next) {\n"
        "            if (p->destination >= sc_region_width(view) || p->value.member >= sc_region_width(view)) continue;\n"
        "            uint32_t source = view.slot + p->")
        &&alt(&p,"value.member","destination",&r->member)
        &&take(&p,";\n            for (uint32_t id = 0; id < check->origin_count; ++id) {\n"
        "                if (!sc_bitset_test(&state[view.slot+p->destination], id)) continue;\n"
        "                ScRegionView dst = id == SC_REGION_UNKNOWN ? check->unknown_memory : check->origins[")
        &&alt(&p,"id","0",&r->bind_dst)
        &&take(&p,"].view;\n                if (!sc_region_width(dst)) continue;\n"
        "                if (!dst.slot || dst.slot >= check->slot_count ||\n"
        "                    sc_region_width(dst) > check->slot_count - dst.slot) abort();\n"
        "                uint32_t index = dst.layout->coarse ? ")
        &&alt(&p,"0","1",&r->collapse_dst)
        &&take(&p," : p->source;\n                if (index >= sc_region_width(dst)) continue;\n"
        "                if (p->value.leaf == SC_LOCAL_NONE) {\n"
        "                    changed |= sc_drop_union(check, state, stmt, id, dst.slot+index, ")
        &&alt(&p,"source","index",&r->direct)
        &&take(&p,", diag);\n                    continue;\n                }\n"
        "                bool same = p->destination == p->value.member;\n"
        "                for (uint32_t k = same ? ")
        &&alt(&p,"id","0",&r->correlate)
        &&take(&p," : 0; k < check->origin_count; ++k) {\n                    if (same && k ")
        &&alt(&p,"!=","==",&r->stop)
        &&take(&p," id) break;\n                    if (!sc_bitset_test(&state[source], k)) continue;\n"
        "                    ScRegionView src = k == SC_REGION_UNKNOWN ? check->unknown_memory : check->origins[")
        &&alt(&p,"k","id",&r->bind_src)
        &&take(&p,"].view;\n                    if (!sc_region_width(src)) continue;\n"
        "                    if (!src.slot || src.slot >= check->slot_count ||\n"
        "                        sc_region_width(src) > check->slot_count - src.slot) abort();\n"
        "                    uint32_t leaf = src.layout->coarse ? ")
        &&alt(&p,"0","1",&r->collapse_src)
        &&take(&p," : p->value.leaf;\n                    if (leaf < sc_region_width(src))\n"
        "                        changed |= sc_drop_union(check, state, stmt, id, dst.slot+index, ")
        &&alt(&p,"src.slot+leaf","source",&r->indirect)
        &&take(&p,", diag);\n                }\n            }\n        }\n    } while (")
        &&alt(&p,"changed","false",&r->sticky)&&take(&p,");\n}\n");
}
static bool substitute(Inst r){
    /* The arbitrary member and leaf names below are distinct free
     * terms. Equality for distinct names specializes to all aliases.
     * The same-member loop starts at id and must exit before id+1. */
    enum { SELF, OTHER, POINTER, FIELD, ZERO, WRONG, EXACT };
    for(unsigned v=0;v<512;v++){
        bool same=v&1,equal=v&2,through=v&4,dst_live=v&8,src_live=v&16;
        bool coarse_d=v&32,coarse_s=v&64,nonzero=v&128,growth=v&256;
        bool in_domain=dst_live&&(!through||(src_live&&(!same||equal)));
        bool visits=dst_live;
        if(through){
            bool selected=!same;
            if(same){
                bool start_equal=r.correlate||!nonzero;
                selected=equal?(start_equal&&r.stop):(!start_equal&&!r.stop);
            }
            visits&=src_live&&selected;
        }
        if(visits!=in_domain||(growth&& !r.sticky))return false;
        if(!visits)continue;
        unsigned src=r.member||same?SELF:OTHER;
        unsigned dst=coarse_d?(r.collapse_dst?ZERO:WRONG):EXACT;
        unsigned leaf=coarse_s?(r.collapse_src?ZERO:WRONG):EXACT;
        unsigned term=through?(r.indirect?FIELD:POINTER):(r.direct?POINTER:WRONG);
        if(src!=SELF||(!r.bind_dst&&nonzero)||dst!=(coarse_d?ZERO:EXACT))return false;
        if(through&&((!r.bind_src&&!equal)||leaf!=(coarse_s?ZERO:EXACT)))return false;
        if(term!=(through?FIELD:POINTER))return false;
    }
    return true;
}

typedef struct {bool from,to,or_test,prepend,retain,write,read;} Insert;
static bool insert(const char *p,Insert *r){
    return take(&p,"static bool sc_drop_union(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt,\n"
        "                          uint32_t target, uint32_t dst, uint32_t src, ScDiagEngine *diag) {\n"
        "    if (diag && check->export_fn) {\n        uint32_t from = check->holders[")
        &&alt(&p,"src","dst",&r->from)&&take(&p,"], to = check->holders[")
        &&alt(&p,"dst","src",&r->to)
        &&take(&p,"];\n        ScDropTransfer *row = stmt->drop_transfers;\n"
        "        while (row && (row->from != from ")&&alt(&p,"||","&&",&r->or_test)
        &&take(&p," row->to != to)) row = row->next;\n        if (!row) {\n"
        "            row = ((ScDropTransfer *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScDropTransfer), alignof(ScDropTransfer)));\n"
        "            *row = (ScDropTransfer){")&&alt(&p,"from, to","to, from",&r->prepend)
        &&take(&p,", ")&&alt(&p,"stmt->drop_transfers","nullptr",&r->retain)
        &&take(&p,"};\n            stmt->drop_transfers = row;\n        }\n    }\n"
        "    sc_region_record_write(check, target, dst, &state[src]);\n"
        "    return sc_bitset_union_with(&state[")&&alt(&p,"dst","src",&r->write)
        &&take(&p,"], &state[")&&alt(&p,"src","dst",&r->read)&&take(&p,"]);\n}\n");
}
static bool list_step(Insert r){
    /* Suffix IH is exact membership. Induct independently over a
     * distinguished edge, including an edge unrelated to the query. */
    for(unsigned v=0;v<1024;v++){
        bool head=v&1,left=v&2,right=v&4,suffix=v&8,export=v&16;
        bool query=v&32,other=v&64,self=v&128,s=v&256,d=v&512;
        if(self&&s!=d)continue;
        bool member=head&&((left&&right)||suffix);
        bool skip=r.or_test?(!left||!right):(!left&&!right);
        bool found=head&&(!skip||suffix);
        if(found!=member)return false;
        if(!self&&(!r.from||!r.to))return false;
        bool add=export&&!found;
        bool before=query?member:other;
        bool after=add?((r.retain&&before)||(r.prepend&&query)):before;
        if(after!=(before||(query&&export)))return false;
        bool old=r.write?d:s,in=r.read?s:d;
        if((old||in)!=(d||s)||(!old&&in)!=(!d&&s))return false;
    }
    return true;
}
