GD26_SRC := verification/gd26_check.c verification/gd26_cuts.c verification/gd25_subject.c verification/gd24_subject.c
GD26_INPUTS := $(GD25_INPUTS) verification/gd25_check.c $(wildcard verification/gd26*.h)
$(TEST_DIR)/gd26_generate: verification/gd26_generate.c verification/gd26_wire.h verification/gd25_wire.h $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd26_check: $(GD26_SRC) $(GD26_INPUTS) $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(GD26_SRC) $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd26_fault: verification/gd26_fault.c src/front/lex.c src/front/pp.c src/common/span.c $(filter-out $(OBJ_REL_DIR)/front/lex.o $(OBJ_REL_DIR)/front/lex_host.o $(OBJ_REL_DIR)/selfhost/lex_sc.o $(OBJ_REL_DIR)/front/pp.o $(OBJ_REL_DIR)/common/span.o,$(LIB_REL_OBJS))
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd26_lexer.cert: $(TEST_DIR)/gd26_generate $(TEST_DIR)/gd25_lifetime.cert
	$< lexer >$@.new && mv $@.new $@
$(TEST_DIR)/gd26_route.cert: $(TEST_DIR)/gd26_generate $(TEST_DIR)/gd26_lexer.cert
	$< route >$@.new && mv $@.new $@
.PHONY: verify-gd26 verify-bindgen-vector verify-bindgen-lexer verify-bindgen-dynamic verify-bindgen-consumers
verify-bindgen-vector: $(TEST_DIR)/gd26_fault
	@mkdir -p $(BUILD_DIR)/gd26
	$< >$(BUILD_DIR)/gd26/fault.new && mv $(BUILD_DIR)/gd26/fault.new $(BUILD_DIR)/gd26/fault.tsv
verify-bindgen-lexer: verify-bindgen-lifetime $(TEST_DIR)/gd26_check $(TEST_DIR)/gd26_lexer.cert
	@mkdir -p $(BUILD_DIR)/gd26
	sha256sum --quiet -c verification/gd26-base.sha256
	$(TEST_DIR)/gd26_check lexer >$(BUILD_DIR)/gd26/lexer.new && mv $(BUILD_DIR)/gd26/lexer.new $(BUILD_DIR)/gd26/lexer.tsv
	tail -1 $(BUILD_DIR)/gd26/lexer.tsv
verify-bindgen-dynamic: verify-bindgen-lexer
verify-bindgen-consumers: verify-bindgen-dynamic $(TEST_DIR)/gd26_route.cert
	$(TEST_DIR)/gd26_check route >$(BUILD_DIR)/gd26/route.new && mv $(BUILD_DIR)/gd26/route.new $(BUILD_DIR)/gd26/route.tsv
	tail -1 $(BUILD_DIR)/gd26/route.tsv
verify-gd26 verify-bindgen-route verify-proofs: verify-bindgen-vector verify-bindgen-consumers
