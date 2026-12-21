G39 := verification/gd39
D39 := $(BUILD_DIR)/gd39
T39 := $(TEST_DIR)/gd39
GD39_TOOLS := $(addprefix $(T39)_,derive check regress)
$(T39)_derive: $(G39)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T39)_check: $(G39)/check.c $(G39)/frame.h $(G38)/kernel.h $(G38)/source.h $(G38)/route.h $(G36)/linear.h $(G31)/resource.h $(G31)/frames.h \
    verification/gd26_wire.h verification/gd25_wire.h $(G37)/source.sha256 $(GD37_SUBJECT)
$(T39)_regress: $(G39)/regress.c
$(T39)_check $(T39)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G39)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd39 verify-gd39-dependencies
verify-gd39-dependencies: $(GD39_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD39_TOOLS)
verify-gd39: verify-gd38 verify-gd39-dependencies
	@mkdir -p $(D39)
	$(T39)_derive >$(D39)/suffix.cert.new && mv -f $(D39)/suffix.cert.new $(D39)/suffix.cert
	$(T39)_check $(D39)/suffix.cert >$(D39)/status.tsv.new && mv -f $(D39)/status.tsv.new $(D39)/status.tsv
	$(T39)_regress
	cat $(D39)/status.tsv
verify-proofs verify-bindgen-route: verify-gd39

.PHONY: verify-gd39-incremental
verify-gd39-incremental: private trial := $(D39)/incremental
verify-gd39-incremental:
	@mkdir -p $(D39)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd39
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert build/gd39/*.tsv build/gd39/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/kernel.h verification/gd39/frame.h verification/gd39/check.c
	$(MAKE) -C $(trial) verify-gd39
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert old && mv build/gd39/suffix.cert proposed
	$(MAKE) -C $(trial) verify-gd39
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$
