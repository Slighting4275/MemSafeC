G28 := verification/gd28
G28_PARENT := $(GD27_INPUTS) $(GD27_SRC) $(wildcard verification/gd2[2-4]*.h)
G28_SHARED := verification/gd27_frames.c verification/gd25_subject.c verification/gd24_subject.c $(OBJ_REL_DIR)/backend/sha256.o
G28_RUNS := pointers process payload frontier paste nested
$(TEST_DIR)/gd28_nested $(TEST_DIR)/gd28_paste: $(TEST_DIR)/gd28_%: $(G28)/%.c $(G28)/%_source.c $(G28_SHARED) $(G28_PARENT)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28)/$*_source.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd28_frontier: $(G28)/frontier.c $(G28)/frontier_source.c $(G28)/process.c $(G28_PARENT)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28)/frontier_source.c && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd28_pointers $(TEST_DIR)/gd28_process $(TEST_DIR)/gd28_payload: $(TEST_DIR)/gd28_%: $(G28)/%.c $(G28_PARENT)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(BUILD_DIR)/gd28/%.tsv: $(TEST_DIR)/gd28_% verify-bindgen-child
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
	tail -1 $@
.PHONY: verify-gd28-supplements
verify-gd28-supplements: $(addprefix $(BUILD_DIR)/gd28/,$(addsuffix .tsv,$(G28_RUNS)))
$(TEST_DIR)/gd28_check: $(G28)/check.c $(G28)/returns.h $(G28)/construct.h $(G28)/step.h $(G28)/escape.h $(G28)/wire.h $(G28)/source.c $(G28)/paste.c $(G28)/paste_source.c $(G28_SHARED) $(G28_PARENT)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28)/source.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
G28_PROD := $(filter-out $(OBJ_REL_DIR)/front/pp.o,$(LIB_REL_OBJS))
$(TEST_DIR)/gd28_generate: $(G28)/generate.c $(G28)/wire.h src/front/pp.c $(G28_PROD)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28_PROD) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd28_words.cert: $(TEST_DIR)/gd28_generate $(TEST_DIR)/gd27_child.cert
	$< >$@.new && mv -f $@.new $@
$(BUILD_DIR)/gd28/check.tsv: $(TEST_DIR)/gd28_words.cert verify-gd28-supplements
$(TEST_DIR)/gd28_regress: $(G28)/regress.c src/front/pp.c $(G28_PROD)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28_PROD) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd28 verify-gd28-wide verify-bindgen-spelling verify-bindgen-format verify-bindgen-scan verify-bindgen-constructors verify-bindgen-recursion verify-bindgen-queries verify-bindgen-last-use
verify-gd28-wide: $(TEST_DIR)/gd28_regress
	@mkdir -p $(BUILD_DIR)/gd28
	$< wide >$(BUILD_DIR)/gd28/wide.new && mv -f $(BUILD_DIR)/gd28/wide.new $(BUILD_DIR)/gd28/wide.tsv
verify-bindgen-spelling verify-bindgen-format verify-bindgen-scan verify-bindgen-constructors verify-bindgen-recursion verify-bindgen-queries verify-bindgen-last-use: $(BUILD_DIR)/gd28/check.tsv
verify-gd28: $(BUILD_DIR)/gd28/check.tsv $(BUILD_DIR)/gd28/regress.tsv verify-gd27
verify-proofs verify-bindgen-route: verify-gd28
verify-gd28:
	sha256sum --quiet -c $(G28)/inputs.sha256
