G44 := verification/gd44
D44 := $(BUILD_DIR)/gd44
T44 := $(TEST_DIR)/gd44
GD44_TOOLS := $(addprefix $(T44)_,derive check regress observe)
$(D44)/observed.inc: src/front/pp.c $(G44)/observe.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G44)/observe.patch && mv -f $@.new.$$$$ $@
$(T44)_observe: $(G44)/observe.c $(D44)/observed.inc $(G44)/trace.h $(GD37_SUBJECT) $(wildcard src/*/*.h) $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G44) -I$(D44) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T44)_derive: $(G44)/derive.c $(G44)/model.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T44)_check: $(G44)/check.c $(G44)/coverage.h $(G44)/model.h $(G44)/induction.h $(G44)/transport.h $(G44)/references.h $(G36)/linear.h \
    $(G31)/resource.h $(G37)/source.sha256 docs/verification/gd42/services.tsv $(GD37_SUBJECT) $(wildcard src/common/*.h)
$(T44)_regress: $(G44)/regress.c
$(T44)_check $(T44)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G44)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd44 verify-gd44-dependencies
verify-gd44-dependencies: $(GD44_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD44_TOOLS)
verify-gd44: verify-gd43 verify-gd44-dependencies $(G44)/expected.tsv
	@mkdir -p $(D44)
	$(T44)_derive >$(D44)/forward.cert.new && mv -f $(D44)/forward.cert.new $(D44)/forward.cert
	$(T44)_check $(D44)/forward.cert >$(D44)/status.tsv.new && mv -f $(D44)/status.tsv.new $(D44)/status.tsv
	$(T44)_derive --rename >$(D44)/rename.proof
	$(T44)_check $(D44)/rename.proof --rename >$(D44)/rename.out && cmp $(D44)/rename.out $(D44)/status.tsv
	$(T44)_derive --tight >$(D44)/tight.proof
	$(T44)_check $(D44)/tight.proof --tight >$(D44)/tight.out && cmp $(D44)/tight.out $(D44)/status.tsv
	$(T44)_check $(D44)/forward.cert --induction
	$(T44)_regress
	$(T44)_observe >$(D44)/observations.tsv.new && mv -f $(D44)/observations.tsv.new $(D44)/observations.tsv
	cmp $(D44)/observations.tsv $(G44)/expected.tsv
	cat $(D44)/status.tsv
verify-proofs verify-bindgen-route: verify-gd44
.PHONY: verify-gd44-incremental
verify-gd44-incremental: private trial := $(D44)/incremental
verify-gd44-incremental:
	@mkdir -p $(D44)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd44
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert build/gd39/*.tsv build/gd39/*.cert build/gd40/*.tsv build/gd40/*.cert build/gd41/*.tsv build/gd41/*.cert build/gd42/*.tsv build/gd42/*.cert build/gd43/*.tsv build/gd43/*.cert build/gd44/*.tsv build/gd44/*.cert >decisions.sha256
	cd $(trial) && head -48 decisions.sha256 | cmp - docs/verification/gd43/incremental.sha256
	cd $(trial) && test "$$(wc -l <decisions.sha256)" -eq 51
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/kernel.h verification/gd39/frame.h verification/gd39/check.c verification/gd40/retire.h verification/gd40/check.c verification/gd41/stack.h $(G41)/production.h verification/gd41/check.c src/common/intern.c src/common/arena.c verification/gd42/*.[ch] verification/gd42/observe.patch $(G43)/*.[ch] $(G43)/observe.patch $(G43)/expected.tsv $(G44)/*.[ch] $(G44)/observe.patch $(G44)/expected.tsv
	$(MAKE) -C $(trial) verify-gd44
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert old && mv build/gd39/suffix.cert proposed && mv build/gd40/continuation.cert next && mv build/gd41/stack.cert stack && mv build/gd42/service.cert service && mv build/gd42/observed.inc observed && mv build/gd43/pending.cert pending && mv build/gd43/observed.inc observed43 && mv build/gd44/forward.cert forward && mv build/gd44/observed.inc observed44
	$(MAKE) -C $(trial) verify-gd44
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$
