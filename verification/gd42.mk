G42 := verification/gd42
D42 := $(BUILD_DIR)/gd42
T42 := $(TEST_DIR)/gd42
GD42_TOOLS := $(addprefix $(T42)_,derive check regress observe)
$(D42)/observed.inc: src/front/pp.c $(G42)/observe.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G42)/observe.patch && mv -f $@.new.$$$$ $@
$(T42)_observe: $(G42)/observe.c $(D42)/observed.inc $(G42)/trace.h $(GD37_SUBJECT) $(wildcard src/*/*.h) $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G42) -I$(D42) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@

$(T42)_derive: $(G42)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T42)_check: $(G42)/check.c $(G42)/history.h $(G42)/scanner.h $(G42)/route.h $(G42)/transfer.h $(G42)/services.h $(wildcard src/common/*.h) $(G41)/check.c $(G41)/stack.h $(G41)/production.h $(G38)/kernel.h $(G38)/source.h $(G38)/route.h $(G36)/linear.h $(G31)/resource.h $(G31)/frames.h \
    verification/gd26_wire.h verification/gd25_wire.h $(G37)/source.sha256 $(GD37_SUBJECT)
$(T42)_regress: $(G42)/regress.c
$(T42)_check $(T42)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G42)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd42 verify-gd42-dependencies
verify-gd42-dependencies: $(GD42_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD42_TOOLS)
verify-gd42: verify-gd41 verify-gd42-dependencies $(G42)/expected.tsv
	@mkdir -p $(D42)
	$(T41)_receipts --markers
	$(T42)_derive >$(D42)/service.cert.new && mv -f $(D42)/service.cert.new $(D42)/service.cert
	$(T42)_check $(D42)/service.cert >$(D42)/status.tsv.new && mv -f $(D42)/status.tsv.new $(D42)/status.tsv
	$(T42)_derive --rename >$(D42)/rename.proof
	$(T42)_check $(D42)/rename.proof >$(D42)/rename.out && cmp $(D42)/rename.out $(D42)/status.tsv
	$(T42)_regress
	$(T42)_observe >$(D42)/observations.tsv.new && mv -f $(D42)/observations.tsv.new $(D42)/observations.tsv
	cmp $(D42)/observations.tsv $(G42)/expected.tsv
	cat $(D42)/status.tsv
verify-proofs verify-bindgen-route: verify-gd42
.PHONY: verify-gd42-incremental
verify-gd42-incremental: private trial := $(D42)/incremental
verify-gd42-incremental:
	@mkdir -p $(D42)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd42
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert build/gd39/*.tsv build/gd39/*.cert build/gd40/*.tsv build/gd40/*.cert build/gd41/*.tsv build/gd41/*.cert build/gd42/*.tsv build/gd42/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/kernel.h verification/gd39/frame.h verification/gd39/check.c verification/gd40/retire.h verification/gd40/check.c verification/gd41/stack.h $(G41)/production.h verification/gd41/check.c src/common/intern.c src/common/arena.c verification/gd42/*.[ch] verification/gd42/observe.patch
	$(MAKE) -C $(trial) verify-gd42
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert old && mv build/gd39/suffix.cert proposed && mv build/gd40/continuation.cert next && mv build/gd41/stack.cert stack && mv build/gd42/service.cert service && mv build/gd42/observed.inc observed
	$(MAKE) -C $(trial) verify-gd42
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$
