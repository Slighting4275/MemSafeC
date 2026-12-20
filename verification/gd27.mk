GD27_SRC := verification/gd27_check.c verification/gd27_source.c verification/gd27_frames.c verification/gd25_subject.c verification/gd24_subject.c
GD27_INPUTS := $(GD26_SRC) $(GD26_INPUTS) $(wildcard verification/gd27*.h)
$(TEST_DIR)/gd27_check: $(GD27_SRC) $(GD27_INPUTS) $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(GD27_SRC) $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd27_generate: verification/gd27_generate.c $(wildcard verification/gd2[567]_wire.h) $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd27_child.cert: $(TEST_DIR)/gd27_generate $(TEST_DIR)/gd26_route.cert
	$< >$@.new && mv $@.new $@
$(TEST_DIR)/gd27_regress: verification/gd27_regress.c src/front/pp.c $(filter-out $(OBJ_REL_DIR)/front/pp.o,$(LIB_REL_OBJS))
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd27 verify-bindgen-child verify-bindgen-cache verify-bindgen-processing verify-bindgen-final
verify-bindgen-child: verify-bindgen-consumers $(TEST_DIR)/gd27_check $(TEST_DIR)/gd27_child.cert
	@mkdir -p $(BUILD_DIR)/gd27
	sha256sum --quiet -c verification/gd27-production.sha256
	$(TEST_DIR)/gd27_check >$(BUILD_DIR)/gd27/child.new && mv $(BUILD_DIR)/gd27/child.new $(BUILD_DIR)/gd27/child.tsv
	tail -1 $(BUILD_DIR)/gd27/child.tsv
verify-bindgen-cache: $(TEST_DIR)/gd27_regress
	@mkdir -p $(BUILD_DIR)/gd27
	$< >$(BUILD_DIR)/gd27/observed.new && mv $(BUILD_DIR)/gd27/observed.new $(BUILD_DIR)/gd27/observed.tsv
verify-bindgen-processing verify-bindgen-final: verify-bindgen-child
verify-gd27 verify-bindgen-route verify-proofs: verify-bindgen-final verify-bindgen-processing verify-bindgen-cache
