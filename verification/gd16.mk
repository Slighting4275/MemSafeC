$(TEST_DIR)/gd16_events: verification/gd16_events.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@

GD16_TOOLS := gd16_generate gd16_check gd16_source gd16_discharge
$(addprefix $(TEST_DIR)/,$(GD16_TOOLS)): $(TEST_DIR)/%: verification/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd15_helpers $(TEST_DIR)/gd16_source: verification/gd16_subject.h verification/gd11_drop.c verification/gd15_view.h
$(TEST_DIR)/gd16_source: verification/gd16_check.c verification/gd16_roots.h
$(TEST_DIR)/gd16_discharge: verification/gd11_alloc.c verification/gd15_graph.c verification/alignment_rules.h
$(TEST_DIR)/gd16.cert: $(TEST_DIR)/gd16_generate
	./$< >$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd16 verify-gd16-certificates verify-occurrence-correspondence verify-strong-update-soundness verify-region-target-view verify-padding-discharge $(addprefix gd16-, $(GD13_TARGETS))
$(addprefix gd16-, $(GD13_TARGETS)): gd16-%: $(TEST_DIR)/gd16_events verification/gd16.sc
	./$< $*
verify-gd16-certificates: $(TEST_DIR)/gd16_check $(TEST_DIR)/gd16.cert
	./$^
verify-padding-discharge: $(TEST_DIR)/gd16_discharge $(TEST_DIR)/gd11.i verify-mathematical-assumptions
	./$< $(TEST_DIR)/gd11.i >$(TEST_DIR)/gd16.tsv.new.$$$$ && mv -f $(TEST_DIR)/gd16.tsv.new.$$$$ $(TEST_DIR)/gd16.tsv
verify-assumption-discharge: verify-padding-discharge
verify-region-target-view: $(TEST_DIR)/gd16_source $(addprefix $(OBJ_REL_DIR)/,check/regionck.i check/borrowck.i)
	./$^
verify-occurrence-correspondence: $(addprefix gd16-, $(GD13_TARGETS)) verify-region-target-view
verify-strong-update-soundness: verify-gd16-certificates verify-occurrence-correspondence verify-gd15
verify-gd16: verify-strong-update-soundness $(BIN_RELEASE)
	./$(BIN_RELEASE) build --backend=native --no-review -o $(TEST_DIR)/gd16.native verification/gd16.sc
	./$(TEST_DIR)/gd16.native
verify-general-release-authority: verify-gd16
verify-proofs: verify-gd16
