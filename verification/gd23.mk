$(TEST_DIR)/gd23_generate $(TEST_DIR)/gd23_check: $(TEST_DIR)/%: verification/%.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(OBJ_REL_DIR)/backend/sha256.o && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd23_check: verification/gd23_syntax.h verification/gd23_eval.h verification/gd23_kernel.h verification/gd23_contract.h verification/affine_consequence.h src/common/intern.h
$(TEST_DIR)/gd23_witness: verification/gd23_witness.c $(OBJ_REL_DIR)/common/intern.o $(OBJ_REL_DIR)/common/arena.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd23.cert: $(TEST_DIR)/gd23_generate $(H_DIR)/common/intern.i
	$< <$(H_DIR)/common/intern.i >$@.new && mv -f $@.new $@
.PHONY: verify-gd23 verify-production-component
verify-production-component: verify-interner-invariant $(TEST_DIR)/gd23_check $(TEST_DIR)/gd23.cert $(TEST_DIR)/gd23_witness $(TEST_DIR)/gd23_origin
	@mkdir -p $(BUILD_DIR)/gd23
	$(TEST_DIR)/gd23_witness >$(BUILD_DIR)/gd23/witness.tsv
	$(TEST_DIR)/gd23_origin >$(BUILD_DIR)/gd23/origin.tsv
	$(TEST_DIR)/gd23_check $(TEST_DIR)/gd23.cert >$(BUILD_DIR)/gd23/component.new
	mv $(BUILD_DIR)/gd23/component.new $(BUILD_DIR)/gd23/component.tsv
	tail -1 $(BUILD_DIR)/gd23/component.tsv
verify-gd23 verify-proofs: verify-production-component
$(TEST_DIR)/gd23_origin: verification/gd23_origin.c verification/gd23_origin.h verification/gd18_source.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
