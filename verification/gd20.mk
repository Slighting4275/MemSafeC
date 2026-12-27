H_DIR := $(BUILD_DIR)/gd20
H_AST := $(patsubst src/%.c,$(H_DIR)/%.ast,$(sort $(COMPILER_SRCS)))
H_PP := $(H_AST:.ast=.i)
-include $(H_PP:.i=.d)
$(H_PP): $(H_DIR)/%.i: src/%.c Makefile verification/gd20.mk
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(@:.i=.d) -MT $@ -E $< -o $@
$(H_DIR)/pkg/semver.i: $(SELFHOST_DIR)/semver_sc.h
$(H_DIR)/pkg/toml.i: $(SELFHOST_DIR)/toml_sc.h
$(H_DIR)/pkg/index.i: $(SELFHOST_DIR)/index_sc.h
$(H_DIR)/pkg/resolve.i: $(SELFHOST_DIR)/resolve_sc.h
$(H_DIR)/common/bitset_host.i: $(SELFHOST_DIR)/bitset_sc.h
$(H_DIR)/common/target_host.i: $(SELFHOST_DIR)/target_sc.h
$(H_DIR)/front/lex_host.i: $(SELFHOST_DIR)/lex_sc.h
$(H_DIR)/front/pp_eval_host.i: $(SELFHOST_DIR)/pp_eval_sc.h
$(H_DIR)/front/pp_expand_host.i: $(SELFHOST_DIR)/pp_expand_sc.h
$(H_DIR)/backend/sha256.i: $(SELFHOST_DIR)/sha256_sc.h
$(H_AST): %.ast: %.i
	$(FILCC) $(STD) $(WARN) -O2 -g -fdebug-compilation-dir=. -Xclang -ast-dump -fsyntax-only $< >$@.new && mv $@.new $@
$(TEST_DIR)/gd20_inventory $(TEST_DIR)/gd20_generate $(TEST_DIR)/gd20_check: $(TEST_DIR)/%: verification/%.c $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(SHA256_OBJS) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd20_fault: verification/gd20_fault.c $(filter-out $(OBJ_REL_DIR)/mir/lower.o,$(LIB_REL_OBJS)) src/mir/lower.c
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@
$(H_DIR)/functions.tsv: $(TEST_DIR)/function_inventory $(H_AST)
	$< $(H_AST) >$@.new && mv $@.new $@
$(H_DIR)/effects.tsv $(H_DIR)/graph.tsv &: $(TEST_DIR)/gd20_inventory $(H_AST)
	$< $(H_DIR)/effects.new $(H_AST) >$(H_DIR)/calls.new
	LC_ALL=C sort -u $(H_DIR)/calls.new >$(H_DIR)/graph.tsv
	mv $(H_DIR)/effects.new $(H_DIR)/effects.tsv
H_EVIDENCE := $(H_DIR)/functions.tsv $(H_DIR)/graph.tsv $(H_DIR)/effects.tsv $(H_DIR)/units.sha256 verification/gd20.domain verification/gd20.tsv docs/verification/gd19/local.tsv docs/verification/gd19/strict.tsv
$(H_DIR)/units.sha256: $(H_PP)
	sha256sum $^ >$@.new && mv $@.new $@
$(TEST_DIR)/gd20.cert: $(TEST_DIR)/gd20_generate $(TEST_DIR)/gd19.cert $(H_EVIDENCE)
	$^ >$@.new && mv $@.new $@
$(TEST_DIR)/gd20_check: verification/gd20_slice.h verification/gd19_check.c verification/gd19_scope.h verification/gd17_storage.h verification/affine_consequence.h
.PHONY: verify-universal-scope-entry verify-gd20
verify-universal-scope-entry: $(TEST_DIR)/gd20_check $(TEST_DIR)/gd20.cert $(TEST_DIR)/gd20_fault verify-gd19-certificates verify-padding-discharge
	sha256sum --quiet -c verification/gd20.sha256
	sha256sum --quiet -c $(H_DIR)/units.sha256
	$(TEST_DIR)/gd20_fault
	$< $(GD19_INPUTS) $(TEST_DIR)/gd19.cert $(H_EVIDENCE) $(TEST_DIR)/gd20.cert >$(H_DIR)/result.new
	mv $(H_DIR)/result.new $(H_DIR)/result.tsv
	tail -2 $(H_DIR)/result.tsv
verify-gd20: verify-universal-scope-entry
verify-proofs: verify-gd20
