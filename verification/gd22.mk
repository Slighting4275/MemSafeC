$(TEST_DIR)/gd22_generate $(TEST_DIR)/gd22_check: $(TEST_DIR)/%: verification/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd22_check: verification/affine_consequence.h
$(TEST_DIR)/gd22.cert: $(TEST_DIR)/gd22_generate
	$< >$@.new && mv $@.new $@
.PHONY: verify-interner-invariant
verify-interner-invariant: $(TEST_DIR)/gd22_check $(TEST_DIR)/gd22.cert verify-storage-provenance
	$< $(TEST_DIR)/gd22.cert $(H_DIR)/common/intern.i
verify-proofs: verify-interner-invariant
