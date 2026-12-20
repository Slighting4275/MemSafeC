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

$(TEST_DIR)/gd22_derive $(TEST_DIR)/gd22_history: $(TEST_DIR)/%: verification/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd22_history: verification/gd22_index.h verification/gd22_fields.h verification/gd22_observer.h verification/gd22_transition.h verification/gd22_production.h verification/gd21_source.h verification/gd18_source.c verification/gd18_collect.h verification/gd18_kernel.h verification/gd16_subject.h verification/affine_consequence.h src/common/intern.h
$(TEST_DIR)/gd22_history.cert: $(TEST_DIR)/gd22_derive
	$< >$@.new && mv $@.new $@
.PHONY: verify-interner-history verify-gd22
verify-interner-history: $(TEST_DIR)/gd22_history $(TEST_DIR)/gd22_history.cert verify-storage-provenance
	@mkdir -p $(BUILD_DIR)/gd22
	$< $(TEST_DIR)/gd22_history.cert >$(BUILD_DIR)/gd22/history.new
	mv $(BUILD_DIR)/gd22/history.new $(BUILD_DIR)/gd22/history.tsv
	tail -2 $(BUILD_DIR)/gd22/history.tsv
verify-interner-invariant: verify-interner-history
verify-gd22: verify-interner-invariant
