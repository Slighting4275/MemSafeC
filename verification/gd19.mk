GD19_INPUTS := $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/common/arena_host.i $(OBJ_REL_DIR)/selfhost/storage/arena_sc.i verification/primitive_registry.tsv $(OBJ_REL_DIR)/driver/frontend.i $(OBJ_REL_DIR)/check/regionck.i
$(TEST_DIR)/gd19_check $(TEST_DIR)/gd19_generate: $(TEST_DIR)/%: verification/%.c $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(SHA256_OBJS) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd19_check: verification/gd19_scope.h verification/gd19_walk.h verification/gd19_graph.h verification/gd17_storage.h verification/storage_units.h verification/gd18_source.c verification/gd18_kernel.h verification/gd18_collect.h verification/gd18_export.h
$(TEST_DIR)/gd19.cert: $(TEST_DIR)/gd19_generate $(GD19_INPUTS) verification/gd19.mk
	./$< $(GD19_INPUTS) >$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd19-certificates verify-gd19
verify-gd19-certificates: $(TEST_DIR)/gd19_check $(TEST_DIR)/gd19.cert
	sha256sum -c verification/gd19.sha256
	./$< $(GD19_INPUTS) $(TEST_DIR)/gd19.cert
verify-gd19: verify-gd18 verify-gd19-certificates
verify-proofs: verify-gd19
.PHONY: $(addprefix gd19-,$(GD13_TARGETS))
$(addprefix gd19-,$(GD13_TARGETS)): gd19-%: $(TEST_DIR)/gd18_events
	./$< $* verification/gd19.sc
	./$< $* verification/gd19_return.sc
	./$< $* verification/gd19_outer.sc
verify-gd19: $(addprefix gd19-,$(GD13_TARGETS)) $(BIN_RELEASE)
	./$(BIN_RELEASE) build --backend=native --no-review -o $(TEST_DIR)/gd19.native verification/gd19.sc
	test "$$(./$(TEST_DIR)/gd19.native)" = 199299399
	./$(BIN_RELEASE) build --backend=filcc --no-review -o $(TEST_DIR)/gd19.fil verification/gd19.sc
	test "$$(./$(TEST_DIR)/gd19.fil)" = 199299399
