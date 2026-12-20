GD21_LIB := $(filter-out $(OBJ_REL_DIR)/front/parse.o,$(LIB_REL_OBJS))
GD21_INPUTS := $(H_DIR)/front/parse.i $(H_DIR)/common/intern.i $(H_DIR)/driver/frontend.i $(TEST_DIR)/gd20.cert
$(TEST_DIR)/gd21_generate $(TEST_DIR)/gd21_check: $(TEST_DIR)/%: verification/%.c src/front/parse.c $(GD21_LIB)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(GD21_LIB) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd21_check: verification/gd21_private.h verification/gd19_scope.h verification/gd21_source.h verification/gd21_regions.h verification/gd21_induction.h verification/gd18_source.c verification/gd18_kernel.h verification/gd18_collect.h verification/gd16_subject.h verification/affine_consequence.h
$(TEST_DIR)/gd21.cert: $(TEST_DIR)/gd21_generate
	$< >$@.new && mv $@.new $@
.PHONY: verify-storage-provenance verify-gd21
verify-storage-provenance: $(TEST_DIR)/gd21_check $(TEST_DIR)/gd21.cert verify-universal-scope-entry
	@mkdir -p $(BUILD_DIR)/gd21
	$< $(GD21_INPUTS) $(TEST_DIR)/gd21.cert >$(BUILD_DIR)/gd21/result.new
	mv $(BUILD_DIR)/gd21/result.new $(BUILD_DIR)/gd21/result.tsv
	tail -2 $(BUILD_DIR)/gd21/result.tsv
verify-gd21: verify-storage-provenance
verify-proofs: verify-gd21
$(TEST_DIR)/gd21_fault: verification/gd21_fault.c src/common/intern.c src/front/parse.c $(filter-out $(OBJ_REL_DIR)/common/intern.o,$(GD21_LIB))
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd21_parse_test: verification/gd21_parse_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd21_inventory: verification/gd21_inventory.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
.PHONY: verify-tag-insertion verify-write-preservation
verify-tag-insertion: verify-storage-provenance $(TEST_DIR)/gd21_fault $(TEST_DIR)/gd21_parse_test
	$(TEST_DIR)/gd21_fault
	$(TEST_DIR)/gd21_parse_test
verify-write-preservation: verify-storage-provenance $(TEST_DIR)/gd21_inventory
	$(TEST_DIR)/gd21_inventory $(H_DIR)/result.tsv $(H_DIR)/effects.tsv $(BUILD_DIR)/gd21/writes.tsv $(BUILD_DIR)/gd21/calls.tsv
verify-gd21: verify-tag-insertion verify-write-preservation
