GD17_TOOLS := gd17_generate gd17_check gd17_source
$(addprefix $(TEST_DIR)/,$(GD17_TOOLS)): $(TEST_DIR)/%: verification/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd17_source: verification/gd17_drop.h verification/gd17_storage.h verification/gd17_check.c verification/gd16_check.c verification/gd15_helpers.c verification/gd11_drop.c verification/gd15_view.h verification/gd16_subject.h verification/gd15_graph.c
$(TEST_DIR)/gd17.cert: $(TEST_DIR)/gd17_generate
	./$< >$@.new.$$$$ && mv -f $@.new.$$$$ $@
GD17_ROWS := $(addprefix $(OBJ_REL_DIR)/,common/bitset.i check/borrowck.i check/regionck.i common/arena.i)
GD17_UNITS := $(addprefix $(OBJ_REL_DIR)/,common/intern.i front/parse.i mir/lower.i backend/lir.i sema/typeck.i check/borrowck.i check/regionck.i sema/exits.i check/moveck.i codegen/emit_c23.i)
.PHONY: verify-gd17-certificates verify-row-validity verify-drop-transfer-refinement verify-gd17
verify-gd17-certificates: $(TEST_DIR)/gd17_check $(TEST_DIR)/gd17.cert
	./$^
verify-row-validity: $(TEST_DIR)/check_validator_input $(GD17_ROWS) $(GD17_UNITS)
	./$< --ownership $(GD17_UNITS)
	./$< --bitset $(word 1,$(GD17_ROWS))
	./$< --loan-state $(wordlist 1,2,$(GD17_ROWS))
	./$< --borrow-transfer $(wordlist 1,3,$(GD17_ROWS))
	./$< --storage $(OBJ_REL_DIR)/mir/lower.i $(word 3,$(GD17_ROWS)) $(word 2,$(GD17_ROWS))
verify-drop-transfer-refinement: $(TEST_DIR)/gd17_source verify-row-validity verify-gd17-certificates verify-gd16-certificates verify-region-target-view verify-padding-discharge verify-loan-multiplicity-proof verify-gd15-certificates
	sha256sum -c verification/gd17.sha256
	./$< $(GD17_ROWS) $(TEST_DIR)/gd16.cert $(TEST_DIR)/gd17.cert >$(TEST_DIR)/gd17.tsv.new.$$$$ && mv -f $(TEST_DIR)/gd17.tsv.new.$$$$ $(TEST_DIR)/gd17.tsv
verify-assumption-discharge: verify-drop-transfer-refinement
verify-gd17: verify-gd16
verify-proofs: verify-gd17
$(TEST_DIR)/gd17_rows: verification/gd17_rows.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
verify-gd17: $(TEST_DIR)/gd17_rows
	./$(TEST_DIR)/gd17_rows
