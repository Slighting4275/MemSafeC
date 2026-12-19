/* Decode offsets as coefficients of the layout width W relative to
 * the allocation cursor. Origin registration does not allocate slots. */
static bool roots(const char *p){
    if(!take(&p,"ScRegionView recent = { .layout = layout, .slot = check->slot_count, .origin = check->origin_count };\n"
                "                ScRegionOrigin origin = { .kind = SC_REGION_ARENA, .arena = arena };\n"))return false;
    unsigned end=0,recent=end;
    if(take(&p,"                check->slot_count += layout->slots;\n"))end++;
    if(!take(&p,"                sc_region_address_object(check, recent, origin);\n"
                "                ScRegionView older = { .layout = layout, .slot = check->slot_count,\n"
                "                                       .origin = check->origin_count, .weak = "))return false;
    unsigned older=end;
    bool weak;
    if(!alt(&p,"true","false",&weak)||!take(&p," };\n"))return false;
    if(take(&p,"                check->slot_count += layout->slots;\n"))end++;
    if(!take(&p,"                sc_region_address_object(check, older, origin);\n"
                "                check->allocations[local] = (ScRegionAllocation){ .arena = arena, .recent = recent, .older = older };\n"))return false;
    /* W>0: (older-recent-1)*W+(W-i-1)+j >= 0 for i<W and j>=0.
       The same inequality separates older from the following root.
       Empty layouts export no lanes. */
    return weak&&recent+1<=older&&older+1<=end;
}
