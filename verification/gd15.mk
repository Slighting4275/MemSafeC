GD15_TOOLS := gd14_multiplicity gd15_graph gd15_helpers gd15_generate gd15_check gd15_prefix
$(addprefix $(TEST_DIR)/,$(GD15_TOOLS)): $(TEST_DIR)/%: verification/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd15_helpers: verification/gd11_drop.c verification/gd15_view.h verification/bitset_units.h
$(TEST_DIR)/gd15.cert: $(TEST_DIR)/gd15_generate
	./$< >$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd15 verify-mathematical-assumptions verify-assumption-discharge verify-gd15-certificates verify-loan-multiplicity-proof verify-runtime-failure-theorem
verify-mathematical-assumptions: $(TEST_DIR)/gd15_graph
	sha256sum -c verification/gd15.sha256
	./$< >$(TEST_DIR)/gd15.tsv.new.$$$$ && mv -f $(TEST_DIR)/gd15.tsv.new.$$$$ $(TEST_DIR)/gd15.tsv
verify-assumption-discharge: $(TEST_DIR)/gd15_helpers $(BITSET_UNITS) $(addprefix $(OBJ_REL_DIR)/,check/borrowck.i check/regionck.i) verify-mathematical-assumptions
	./$< $(filter %.i,$^)
verify-gd15-certificates: $(TEST_DIR)/gd15_check $(TEST_DIR)/gd15.cert
	./$^
verify-loan-multiplicity-proof: $(TEST_DIR)/gd14_multiplicity
	./$<
$(TEST_DIR)/gd15_prefix: verification/gd12_service.c verification/gd13_open.h
verify-runtime-failure-theorem: $(TEST_DIR)/gd15_prefix $(TEST_DIR)/gd11.i
	./$^
verify-gd15: verify-assumption-discharge verify-gd15-certificates verify-loan-multiplicity-proof verify-runtime-failure-theorem
verify-general-release-authority: verify-gd15
verify-proofs: verify-gd15
