$(TEST_DIR)/gd18_events: verification/gd18_events.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(LIB_REL_OBJS) && mv -f $@.new.$$$$ $@
GD18_TOOLS := gd18_generate gd18_check gd18_source
$(addprefix $(TEST_DIR)/,$(GD18_TOOLS)): $(TEST_DIR)/%: verification/%.c verification/gd18_kernel.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd18_source: verification/gd18_collect.h verification/gd18_export.h verification/gd16_subject.h
$(TEST_DIR)/gd18.cert: $(TEST_DIR)/gd18_generate
	./$< >$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd18 verify-gd18-certificates verify-cleanup-extraction $(addprefix gd18-, $(GD13_TARGETS))
$(addprefix gd18-, $(GD13_TARGETS)): gd18-%: $(TEST_DIR)/gd18_events
	./$< $* verification/gd18.sc
	./$< $* verification/gd18_return.sc
verify-gd18-certificates: $(TEST_DIR)/gd18_check $(TEST_DIR)/gd18.cert
	./$^
verify-cleanup-extraction: $(TEST_DIR)/gd18_source $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(TEST_DIR)/gd18.cert verify-gd18-certificates verify-drop-transfer-refinement
	./$< $(wordlist 2,4,$^) >$(TEST_DIR)/gd18.tsv.new.$$$$ && mv -f $(TEST_DIR)/gd18.tsv.new.$$$$ $(TEST_DIR)/gd18.tsv
verify-gd18: verify-cleanup-extraction verify-gd17 $(addprefix gd18-, $(GD13_TARGETS)) $(BIN_RELEASE)
	./$(BIN_RELEASE) build --backend=native --no-review -o $(TEST_DIR)/gd18.native verification/gd18.sc
	test "$$(./$(TEST_DIR)/gd18.native)" = 199299399
verify-proofs: verify-gd18
