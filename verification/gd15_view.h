/* Interpret the path fold and emitted range weakness. Layout bounds
 * and correspondence of the input path to the source remain premises. */
typedef struct {bool coarse,slice,prior,index,overlay,exported;} ViewOps;
static bool path(const char *s,ViewOps *v){
    return take(&s,"static ScRegionView sc_region_child(ScRegionView view, uint32_t field) {\n"
        "    if (view.layout == nullptr) return view;\n"
        "    if (view.layout->coarse) {\n        view.weak = ")
        &&alt(&s,"true","false",&v->coarse)
        &&take(&s,";\n        return view;\n    }\n    bool element = field == SC_FIELD_ELEMENT;\n"
        "    if (element && view.layout->type->kind != SC_TY_ARRAY) {\n\n        view.weak = ")
        &&alt(&s,"true","false",&v->slice)
        &&take(&s,";\n        return view;\n    }\n    if (element) field = 0;\n"
        "    if (field >= view.layout->field_count) return (ScRegionView){};\n"
        "    ScRegionField child = view.layout->fields[field];\n    return (ScRegionView){\n"
        "        .layout = child.layout,\n        .slot = view.slot + child.slot,\n"
        "        .origin = view.origin + child.origin,\n        .weak = ")
        &&alt(&s,"view.weak","false",&v->prior)&&take(&s," || ")
        &&alt(&s,"element","false",&v->index)&&take(&s," || ")
        &&alt(&s,"(view.layout->type->kind == SC_TY_STRUCT && view.layout->type->record->is_union)","false",&v->overlay)
        &&take(&s,",\n    };\n}\n\n"
        "static ScRegionView sc_region_project(ScRegionView view, const ScMirFieldPath *path) {\n"
        "    if (path == nullptr) return view;\n"
        "    return sc_region_child(sc_region_project(view, path->parent), path->field);\n}\n");
}
static bool range(const char *s,ViewOps *v){
    return take(&s,"static void sc_region_range(ScRegionCheck *check, ScLoanRange **list, ScRegionView view, bool weak) {\n"
        "    uint32_t width = sc_region_width(view);\n    if (!width) return;\n"
        "    ScLoanRange *range = ((ScLoanRange *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScLoanRange), alignof(ScLoanRange)));\n"
        "    *range = (ScLoanRange){ .first = check->holders[view.slot], .width = width,\n"
        "                            .weak = weak ")
        &&alt(&s,"||","&&",&v->exported)
        &&take(&s," view.weak, .next = *list };\n    *list = range;\n}\n");
}
static bool preserves(ViewOps v){
    enum { FIELD, ARRAY, UNION, SLICE, COARSE };
    for(unsigned tag=FIELD;tag<=COARSE;tag++)for(unsigned m=0;m<32;m++){
        bool before=m&1,alias=m&2,peer=m&4,incoming=m&8,needed=m&16;
        bool after=tag==COARSE?v.coarse:tag==SLICE?v.slice:
            ((before&&v.prior)||(tag==ARRAY&&v.index)||(tag==UNION&&v.overlay));
        bool weak=v.exported?(alias||after):(alias&&after);
        bool shared=before||tag!=FIELD;
        if(shared!=after||weak!=(shared||alias))return false;
        /* A peer in a collapsed or may-alias range survives an update.
           Incoming support may be from another activation. */
        bool row=incoming||(peer&&weak);
        if((shared||alias)&&peer&&!row)return false;
        bool demand_old=needed&&weak,demand_in=needed;
        if((row&&needed)!=((peer&&demand_old)||(incoming&&demand_in)))return false;
    }
    return true;
}
