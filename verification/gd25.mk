GD25_INPUTS := $(wildcard verification/gd25*.h verification/gd24*.h verification/gd23*.h verification/gd22*.h verification/gd21*.h) verification/gd24_check.c verification/gd23_origin.c verification/gd23_check.c verification/gd22_history.c verification/gd18_source.c verification/affine_consequence.h
GD25_SRC := verification/gd25_check.c verification/gd25_subject.c verification/gd24_subject.c
GD25_UNITS := $(addprefix $(OBJ_REL_DIR)/,common/arena.i common/intern.i common/span.i common/diag.i front/lex.i front/pp.i front/parse.i tools/bindgen.i driver/frontend.i)
$(TEST_DIR)/gd25_generate: verification/gd25_generate.c verification/gd25_wire.h src/front/token.h $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd25_check: $(GD25_SRC) $(GD25_INPUTS) $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(GD25_SRC) $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd25_prefix.cert: $(TEST_DIR)/gd25_generate $(TEST_DIR)/gd24_join.cert
	$< prefix >$@.new && mv $@.new $@
$(TEST_DIR)/gd25_lifetime.cert: $(TEST_DIR)/gd25_generate $(TEST_DIR)/gd25_prefix.cert
	$< lifetime >$@.new && mv $@.new $@
.PHONY: verify-gd25 verify-bindgen-orders verify-bindgen-lifetime verify-bindgen-route
verify-bindgen-orders: verify-component-composition $(GD25_UNITS) $(TEST_DIR)/gd25_check $(TEST_DIR)/gd25_prefix.cert
	@mkdir -p $(BUILD_DIR)/gd25
	sha256sum --quiet -c verification/gd25-base.sha256
	cmp $(H_DIR)/common/arena.i $(OBJ_REL_DIR)/common/arena.i
	cmp $(H_DIR)/common/intern.i $(OBJ_REL_DIR)/common/intern.i
	cmp $(H_DIR)/common/span.i $(OBJ_REL_DIR)/common/span.i
	cmp $(H_DIR)/common/diag.i $(OBJ_REL_DIR)/common/diag.i
	cmp $(H_DIR)/front/lex.i $(OBJ_REL_DIR)/front/lex.i
	cmp $(H_DIR)/front/pp.i $(OBJ_REL_DIR)/front/pp.i
	cmp $(H_DIR)/front/parse.i $(OBJ_REL_DIR)/front/parse.i
	cmp $(H_DIR)/tools/bindgen.i $(OBJ_REL_DIR)/tools/bindgen.i
	cmp $(H_DIR)/driver/frontend.i $(OBJ_REL_DIR)/driver/frontend.i
	$(TEST_DIR)/gd25_check prefix >$(BUILD_DIR)/gd25/orders.new && mv $(BUILD_DIR)/gd25/orders.new $(BUILD_DIR)/gd25/orders.tsv
	tail -1 $(BUILD_DIR)/gd25/orders.tsv
verify-bindgen-lifetime: verify-bindgen-orders $(TEST_DIR)/gd25_lifetime.cert
	$(TEST_DIR)/gd25_check lifetime >$(BUILD_DIR)/gd25/lifetime.new && mv $(BUILD_DIR)/gd25/lifetime.new $(BUILD_DIR)/gd25/lifetime.tsv
	tail -1 $(BUILD_DIR)/gd25/lifetime.tsv
verify-bindgen-route verify-gd25 verify-proofs: verify-bindgen-lifetime
$(TEST_DIR)/gd25_witness: verification/gd25_witness.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-bindgen-witness
verify-bindgen-witness: $(TEST_DIR)/gd25_witness $(BIN_RELEASE)
	@mkdir -p $(BUILD_DIR)/gd25
	$(TEST_DIR)/gd25_witness >$(BUILD_DIR)/gd25/witness.new && mv $(BUILD_DIR)/gd25/witness.new $(BUILD_DIR)/gd25/witness.tsv
verify-bindgen-route verify-gd25 verify-proofs: verify-bindgen-witness
