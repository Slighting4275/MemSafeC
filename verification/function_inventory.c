/* Inventory of compiler definitions from Fil-C's own checked C23 AST dumps.
 * It records only direct function definitions (a CompoundStmt child).
 * The original, unmodified dumps and preprocessing inputs remain evidence. */
#include "test_process.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

enum { CAP=16384, NAME_CAP=160, PATH_CAP=512 };
typedef struct Definition {
    char file[PATH_CAP], name[NAME_CAP];
    unsigned line;
} Definition;
static Definition entries[CAP];
static size_t count;

static bool top_level(const char *line) {
    return (line[0]=='|' || line[0]=='`') && line[1]=='-';
}
static bool direct_body(const char *line) {
    return (line[0]=='|' || line[0]==' ') && line[1]==' ' &&
        (line[2]=='|' || line[2]=='`') && !strncmp(line+3,"-CompoundStmt ",14);
}
static bool word(char c) { return isalnum((unsigned char)c)||c=='_'; }

static void save_definition(Definition definition) {
    for (size_t i=0;i<count;++i)
        if (!strcmp(entries[i].file,definition.file) && !strcmp(entries[i].name,definition.name)) {
            REQUIRE(entries[i].line==definition.line);
            return;
        }
    REQUIRE(count<CAP);
    entries[count++]=definition;
}

static void parse_dump(const char *path) {
    FILE *file=fopen(path,"r");
    REQUIRE(file);
    char line[32768], location[PATH_CAP]={};
    unsigned source_line=0;
    Definition current={};
    bool pending=false;
    while (fgets(line,sizeof line,file)) {
        REQUIRE(strchr(line,'\n') || feof(file));
        if (top_level(line)) {
            pending=false;
            char *range=strchr(line,'<');
            if (range) {
                ++range;
                if (!strncmp(range,"line:",5)) source_line=(unsigned)strtoul(range+5,nullptr,10);
                else if (strncmp(range,"col:",4)) {
                    const char *colon=strchr(range,':'), *end=strchr(range,'>');
                    if (colon && end && colon<end && (size_t)(colon-range)<sizeof location) {
                        memcpy(location,range,(size_t)(colon-range));
                        location[colon-range]=0;
                        source_line=(unsigned)strtoul(colon+1,nullptr,10);
                    } else location[0]=0;
                }
            }
            if (strncmp(line+2,"FunctionDecl ",13) || strncmp(location,"src/",4)) continue;
            const char *quote=strchr(line,'\'');
            if (!quote) continue;
            const char *name_end=quote;
            while (name_end>line && name_end[-1]==' ') --name_end;
            const char *name=name_end;
            while (name>line && word(name[-1])) --name;
            size_t length=(size_t)(name_end-name);
            REQUIRE(length>0 && length<sizeof current.name && source_line);
            memset(&current,0,sizeof current);
            strcpy(current.file,location);
            memcpy(current.name,name,length);
            current.line=source_line;
            pending=true;
        } else if (pending && direct_body(line)) {
            save_definition(current);
            pending=false;
        }
    }
    REQUIRE(!ferror(file) && fclose(file)==0);
}
static int order(const void *a,const void *b) {
    const Definition *x=a,*y=b;
    int file=strcmp(x->file,y->file);
    if (file) return file;
    if (x->line!=y->line) return x->line<y->line?-1:1;
    return strcmp(x->name,y->name);
}

/* Narrow directory-independent recognition of explicit whole-body grammar
 * subjects in the production source rule headers. A scoped dispatch or
 * unnamed fragment remains in its existing, separately maintained table. */
static bool body_pattern(const char *rules,const char *name) {
    const char *p=rules;
    while ((p=strstr(p,"cleanup_body("))!=nullptr) {
        const char *signature=strchr(p,'"');
        if (!signature) return false;
        const char *end=strchr(signature+1,'"');
        if (!end) return false;
        if (!strncmp(signature+1,"case ",5) || !strncmp(signature+1,"typedef ",8)) {
            p=end+1;
            continue;
        }
        const char *paren=strchr(signature+1,'(');
        if (paren && paren<end) {
            const char *start=paren;
            while (start>signature+1 && start[-1]==' ') --start;
            const char *last=start;
            while (start>signature+1 && word(start[-1])) --start;
            if ((size_t)(last-start)==strlen(name) && !memcmp(start,name,strlen(name))) return true;
        }
        p=end+1;
    }
    return false;
}

/* Explicit reviewed subject assignments. The numerical historical scopes
 * stay in their original reports. Complete unrestricted host executable
 * correspondence remains outside every row. */
enum { STRUCTURAL=1, TRANSFER=2, ADMITTED=4, FINITE=8 };
static unsigned classification(const Definition *d) {
    static const struct { const char *file,*name; unsigned evidence; } subjects[]={
        {"src/backend/native_storage.c","sc_native_aligned_extent",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/backend/native_storage.c","sc_native_plan_arena",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/backend/lir.c","lir_trap_unless",STRUCTURAL},
        {"src/backend/lir.c","lir_arena_map",STRUCTURAL},
        {"src/backend/lir.c","lir_free_arena_chain",STRUCTURAL},
        {"src/backend/lir.c","lir_reset_arena",STRUCTURAL},
        {"src/backend/lir.c","lir_lower_arena_alloc",STRUCTURAL},
        {"src/backend/lir.c","lir_lower_arena_stmt",STRUCTURAL},
        {"src/backend/lir.c","lir_lower_arena_exit",STRUCTURAL},
        {"src/backend/lir.c","lir_lower_expr_impl",STRUCTURAL},
        {"src/backend/lir.c","lir_lower_stmt_impl",STRUCTURAL},
        {"src/backend/lir.c","lir_lower_exit",STRUCTURAL},
        {"src/mir/lower.c","sc_mir_emit",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_mir_store",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_ref_snapshot",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_ref_array",STRUCTURAL|FINITE},
        {"src/mir/lower.c","sc_ref_member",STRUCTURAL|FINITE},
        {"src/mir/lower.c","sc_computed_pointer",STRUCTURAL|FINITE},
        {"src/sema/checks.c","sc_subslice_capture_first",STRUCTURAL|FINITE},
        {"src/sema/typeck.c","sc_is_assign_tok",STRUCTURAL|TRANSFER|FINITE},
        {"src/mir/lower.c","sc_add_pred",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_build_preds",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_lookup_decl",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/sema/typeck.c","sc_lookup_sym",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_lookup_var",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_leave_scope",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_enter_scope",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_push_var",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_mir_add_block",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_mir_term_goto",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_mir_term_branch",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_mir_term_return",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_mir_term_condition",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_lower_stmt",STRUCTURAL|FINITE},
        {"src/sema/typeck.c","sc_check_stmt",STRUCTURAL|FINITE},
        {"src/mir/lower.c","sc_lower_stmt_impl",STRUCTURAL},
        {"src/mir/lower.c","sc_lower_exit",STRUCTURAL},
        {"src/mir/lower.c","sc_lower_expr_impl",STRUCTURAL},
        {"src/common/bitset.c","sc_bitset_union_with",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_bitset_equals",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_words_for_bits",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_bitset_new",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_bitset_test",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_bitset_intersects",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/mir.h","sc_place_conflicts",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_bstate_alloc",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_invalidate_conflicting",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_report_if_invalid",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_solve_borrow_states",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_extend_ancestry",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_ancestor_in_region",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_ancestor_conflict",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_return_sources",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_bstate_copy",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_bstate_join",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_bstate_equals",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/moveck.c","sc_mark_drop_flags",TRANSFER|FINITE},
        {"src/check/moveck.c","sc_record_owns",TRANSFER|FINITE},
        {"src/check/borrowck.c","sc_transfer_borrow_block",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_check_borrows_func",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_check_borrows",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_bitset_clear_all",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/common/bitset.c","sc_bitset_set",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/mir.h","sc_place_local",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_ref_project",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/mir/lower.c","sc_named_field_read",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_width",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_copy",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_write_values",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_layout",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_project",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_child",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_load",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_substitute_input",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_scope_encloses",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_apply_effect",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_call_writes",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_call",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_solve",TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_seed_arguments",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_storage",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_address",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_projected_conflict",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_drop_reads",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_mutations",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_covered",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_same_leaf",STRUCTURAL|TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_replaced",STRUCTURAL|TRANSFER|FINITE},
        {"src/sema/exits.c","sc_exits_plan",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/sema/exits.c","sc_exit_drop_plan",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/sema/typeck.c","sc_type_reaches_destructor",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/sema/typeck.c","sc_glue_settle_destructors",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_add_summary",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_record_write",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_exit_summary",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_shared_member",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_nonempty",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_binding",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_add_writer",STRUCTURAL|TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_index_writers",STRUCTURAL|TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_call_inputs",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_substitute",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_store",STRUCTURAL|TRANSFER|FINITE},
        {"src/check/borrowck.c","sc_loan_assign",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/borrowck.c","sc_apply_loan_flow",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/moveck.c","sc_mv_join",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/moveck.c","sc_mv_join_may",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/moveck.c","sc_check_partial_move",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/sema/ctype.c","sc_address_calls",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/borrowck.c","sc_apply_loan_call",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_bind_holders",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_range",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_leaf_holder",STRUCTURAL|TRANSFER|ADMITTED|FINITE},
        {"src/check/regionck.c","sc_region_input_holders",STRUCTURAL|FINITE},
        {"src/check/regionck.c","sc_region_export_flow",STRUCTURAL|TRANSFER|FINITE},
        {"src/check/regionck.c","sc_region_target_view",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_walk.h","sc_walk_insert",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_walk.h","sc_walk_select",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_walk.h","sc_walk_store",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_walk.h","sc_drop_walk",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_path_add",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_copy_add",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_collect_call",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_collect_stmt",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_collect",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_union",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/drop_substitution.h","sc_drop_instantiate",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/borrowck.c","sc_apply_drop_transfers",STRUCTURAL|TRANSFER|ADMITTED},
        {"src/check/regionck.c","sc_region_export_call",STRUCTURAL|FINITE},
    };
    for (size_t i=0;i<sizeof subjects/sizeof subjects[0];++i)
        if (!strcmp(d->file,subjects[i].file) && !strcmp(d->name,subjects[i].name)) return subjects[i].evidence;
    return 0;
}

int main(int argc,char **argv) {
    REQUIRE(argc>=2);
    for (int i=1;i<argc;++i) parse_dump(argv[i]);
    REQUIRE(count);
    qsort(entries,count,sizeof entries[0],order);
    static const char *paths[]={"verification/flow_source_rules.h","verification/ownership_source_rules.h",
        "verification/cleanup_source_rules.h","verification/drop_flag_source_rules.h","verification/borrow_projection_rules.h"};
    Blob rules[sizeof paths/sizeof paths[0]];
    for (size_t i=0;i<sizeof paths/sizeof paths[0];++i) rules[i]=read_file(paths[i]);
    unsigned matched=0, regional=0, structural=0, transfer=0, admitted=0, finite=0;
    printf("source\tline\tfunction\texplicit_body_pattern\tstructural_scope\tchecked_transfer\tadmitted_source_refinement\tfinite_production_execution\tcomplete_executable_correspondence\topen_assumptions\n");
    for (size_t i=0;i<count;++i) {
        const Definition *entry=&entries[i];
        unsigned duplicates=0;
        for (size_t j=0;j<count;++j) duplicates+=!strcmp(entry->name,entries[j].name);
        bool token=false;
        if (duplicates==1) for (size_t r=0;r<sizeof paths/sizeof paths[0];++r)
            token|=body_pattern(rules[r].data,entry->name);
        bool region=!strcmp(entry->file,"src/check/regionck.c");
        regional+=region && strcmp(entry->name,"sc_region_return_sources")!=0;
        unsigned evidence=classification(entry);
        bool pattern=token||region||(evidence&STRUCTURAL && !(strstr(entry->name,"_impl") ||
            !strcmp(entry->name,"lir_lower_exit") || !strcmp(entry->name,"sc_lower_exit")));
        matched+=pattern;
        structural+=(evidence&STRUCTURAL)!=0;
        transfer+=(evidence&TRANSFER)!=0;
        admitted+=(evidence&ADMITTED)!=0;
        finite+=(evidence&FINITE)!=0;
        printf("%s\t%u\t%s\t%s\t%s\t%s\t%s\t%s\tno\tyes\n",entry->file,entry->line,entry->name,
            pattern?"yes":"unclassified",evidence&STRUCTURAL?"admitted":"unclassified",
            evidence&TRANSFER?"restricted":"unclassified",evidence&ADMITTED?"conditional":"unclassified",
            evidence&FINITE?"bounded":"unclassified");
    }
    for (size_t r=0;r<sizeof paths/sizeof paths[0];++r) free(rules[r].data);
    fprintf(stderr,"definitions=%zu pattern=%u region=%u structural=%u transfer=%u admitted=%u finite=%u complete-executable=0 outstanding=%zu\n",
        count,matched,regional,structural,transfer,admitted,finite,count);
    REQUIRE(regional==57+6+2+1+4+4 && count==1323+1+7+1+6 && matched==244 && structural==120 &&
            transfer==108 && admitted==92 && finite==99);
}
