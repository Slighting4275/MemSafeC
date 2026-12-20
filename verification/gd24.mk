$(TEST_DIR)/gd24_generate: verification/gd24_generate.c verification/gd24_wire.h $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(OBJ_REL_DIR)/backend/sha256.o && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd24_check: verification/gd24_check.c verification/gd24_subject.c $(wildcard verification/gd24_*.h) verification/gd22_history.c verification/gd23_check.c $(wildcard verification/gd2[123]_*.h) verification/gd18_source.c verification/affine_consequence.h $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter verification/gd24_%.c %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd24_witness: verification/gd24_witness.c verification/gd24_input.h src/front/pp.c $(filter-out $(OBJ_REL_DIR)/front/pp.o,$(LIB_REL_OBJS))
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd24_keep.cert $(TEST_DIR)/gd24_grow.cert: $(TEST_DIR)/gd24_%.cert: $(TEST_DIR)/gd24_generate $(TEST_DIR)/gd22_history.cert $(TEST_DIR)/gd23.cert $(H_DIR)/units.sha256
	$< $* >$@.new && mv -f $@.new $@
$(TEST_DIR)/gd24_join.cert: $(TEST_DIR)/gd24_generate $(TEST_DIR)/gd24_keep.cert $(TEST_DIR)/gd24_grow.cert
	$< join >$@.new && mv -f $@.new $@

.PHONY: verify-gd24 verify-t2-incoming-edges verify-t2-caller-applicability verify-component-composition verify-pp-text
verify-t2-incoming-edges: $(OBJ_REL_DIR)/common/intern.i verify-production-component $(TEST_DIR)/gd24_check $(TEST_DIR)/gd24_keep.cert $(TEST_DIR)/gd24_grow.cert
	@mkdir -p $(BUILD_DIR)/gd24
	cmp $(H_DIR)/common/intern.i $(OBJ_REL_DIR)/common/intern.i
	$(TEST_DIR)/gd24_check keep >$(BUILD_DIR)/gd24/keep.new && mv $(BUILD_DIR)/gd24/keep.new $(BUILD_DIR)/gd24/keep.tsv
	$(TEST_DIR)/gd24_check grow >$(BUILD_DIR)/gd24/grow.new && mv $(BUILD_DIR)/gd24/grow.new $(BUILD_DIR)/gd24/grow.tsv
verify-t2-caller-applicability: verify-t2-incoming-edges
	$(TEST_DIR)/gd24_check callers >$(BUILD_DIR)/gd24/callers.new && mv $(BUILD_DIR)/gd24/callers.new $(BUILD_DIR)/gd24/callers.tsv
verify-component-composition: verify-t2-caller-applicability $(TEST_DIR)/gd24_join.cert $(TEST_DIR)/gd24_witness
	$(TEST_DIR)/gd24_witness >$(BUILD_DIR)/gd24/witness.tsv
	$(TEST_DIR)/gd24_check join >$(BUILD_DIR)/gd24/join.new && mv $(BUILD_DIR)/gd24/join.new $(BUILD_DIR)/gd24/join.tsv
	tail -1 $(BUILD_DIR)/gd24/join.tsv
verify-pp-text verify-gd24 verify-proofs: verify-component-composition
