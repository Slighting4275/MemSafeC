G38 := verification/gd38
D38 := $(BUILD_DIR)/gd38
T38 := $(TEST_DIR)/gd38
GD38_TOOLS := $(addprefix $(T38)_,derive check regress)
$(T38)_derive: $(G38)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T38)_check: $(G38)/check.c $(G38)/kernel.h $(G38)/source.h $(G38)/route.h $(G36)/linear.h $(G31)/resource.h $(G31)/frames.h \
    verification/gd26_wire.h verification/gd25_wire.h $(G37)/source.sha256 $(GD37_SUBJECT)
$(T38)_regress: $(G38)/regress.c
$(T38)_check $(T38)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G38)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd38 verify-gd38-dependencies
verify-gd38-dependencies: $(GD38_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD38_TOOLS)
verify-gd38: verify-gd37 verify-bindgen-lexer verify-bindgen-spelling verify-gd38-dependencies
	@mkdir -p $(D38)
	$(T38)_derive >$(D38)/lexical.cert.new && mv -f $(D38)/lexical.cert.new $(D38)/lexical.cert
	$(T38)_check $(D38)/lexical.cert >$(D38)/status.tsv.new && mv -f $(D38)/status.tsv.new $(D38)/status.tsv
	$(T38)_regress
	cat $(D38)/status.tsv
verify-proofs verify-bindgen-route: verify-gd38

.PHONY: verify-gd38-incremental
verify-gd38-incremental: private trial := $(D38)/incremental
verify-gd38-incremental:
	@mkdir -p $(D38)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd38
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/check.c
	$(MAKE) -C $(trial) verify-gd38
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert proposed
	$(MAKE) -C $(trial) verify-gd38
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$
