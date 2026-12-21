G40 := verification/gd40
D40 := $(BUILD_DIR)/gd40
T40 := $(TEST_DIR)/gd40
GD40_TOOLS := $(addprefix $(T40)_,derive check regress)
$(T40)_derive: $(G40)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T40)_check: $(G40)/check.c $(G40)/retire.h $(G38)/kernel.h $(G38)/source.h $(G38)/route.h $(G36)/linear.h $(G31)/resource.h $(G31)/frames.h \
    verification/gd26_wire.h verification/gd25_wire.h $(G37)/source.sha256 $(GD37_SUBJECT)
$(T40)_regress: $(G40)/regress.c
$(T40)_check $(T40)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G40)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd40 verify-gd40-dependencies
verify-gd40-dependencies: $(GD40_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD40_TOOLS)
verify-gd40: verify-gd39 verify-gd40-dependencies
	@mkdir -p $(D40)
	$(T40)_derive >$(D40)/continuation.cert.new && mv -f $(D40)/continuation.cert.new $(D40)/continuation.cert
	$(T40)_check $(D40)/continuation.cert >$(D40)/status.tsv.new && mv -f $(D40)/status.tsv.new $(D40)/status.tsv
	$(T40)_derive --rename >$(D40)/rename.proof
	$(T40)_check $(D40)/rename.proof >$(D40)/rename.out && cmp $(D40)/rename.out $(D40)/status.tsv
	$(T40)_regress
	cat $(D40)/status.tsv
verify-proofs verify-bindgen-route: verify-gd40

.PHONY: verify-gd40-incremental
verify-gd40-incremental: private trial := $(D40)/incremental
verify-gd40-incremental:
	@mkdir -p $(D40)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd40
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert build/gd39/*.tsv build/gd39/*.cert build/gd40/*.tsv build/gd40/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/kernel.h verification/gd39/frame.h verification/gd39/check.c verification/gd40/retire.h verification/gd40/check.c
	$(MAKE) -C $(trial) verify-gd40
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert old && mv build/gd39/suffix.cert proposed && mv build/gd40/continuation.cert next
	$(MAKE) -C $(trial) verify-gd40
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$
