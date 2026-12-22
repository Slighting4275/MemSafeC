G43 := verification/gd43
D43 := $(BUILD_DIR)/gd43
T43 := $(TEST_DIR)/gd43
GD43_TOOLS := $(addprefix $(T43)_,derive check regress observe)
$(D43)/observed.inc: src/front/pp.c $(G43)/observe.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G43)/observe.patch && mv -f $@.new.$$$$ $@
$(T43)_observe: $(G43)/observe.c $(D43)/observed.inc $(G43)/trace.h $(GD37_SUBJECT) $(wildcard src/*/*.h) $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G43) -I$(D43) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T43)_derive: $(G43)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T43)_check: $(G43)/check.c $(G43)/ports.h $(G43)/closure.h $(G43)/pending.h $(G43)/world.h $(G43)/publication.h $(G43)/family.h $(G36)/linear.h \
    $(G31)/resource.h $(G31)/frames.h $(G37)/source.sha256 docs/verification/gd42/services.tsv $(GD37_SUBJECT) $(wildcard src/common/*.h)
$(T43)_regress: $(G43)/regress.c
$(T43)_check $(T43)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G43)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd43 verify-gd43-dependencies
verify-gd43-dependencies: $(GD43_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD43_TOOLS)
verify-gd43: verify-gd42 verify-gd43-dependencies $(G43)/expected.tsv
	@mkdir -p $(D43)
	$(T43)_derive >$(D43)/pending.cert.new && mv -f $(D43)/pending.cert.new $(D43)/pending.cert
	$(T43)_check $(D43)/pending.cert >$(D43)/status.tsv.new && mv -f $(D43)/status.tsv.new $(D43)/status.tsv
	$(T43)_derive --rename >$(D43)/rename.proof
	$(T43)_check $(D43)/rename.proof >$(D43)/rename.out && cmp $(D43)/rename.out $(D43)/status.tsv
	$(T43)_check $(D43)/pending.cert --direct
	$(T43)_check $(D43)/pending.cert --inductive
	$(T43)_check $(D43)/pending.cert --origins
	$(T43)_regress
	$(T43)_observe >$(D43)/observations.tsv.new && mv -f $(D43)/observations.tsv.new $(D43)/observations.tsv
	cmp $(D43)/observations.tsv $(G43)/expected.tsv
	cat $(D43)/status.tsv
verify-proofs verify-bindgen-route: verify-gd43
.PHONY: verify-gd43-incremental
verify-gd43-incremental: private trial := $(D43)/incremental
verify-gd43-incremental:
	@mkdir -p $(D43)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd43
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert build/gd39/*.tsv build/gd39/*.cert build/gd40/*.tsv build/gd40/*.cert build/gd41/*.tsv build/gd41/*.cert build/gd42/*.tsv build/gd42/*.cert build/gd43/*.tsv build/gd43/*.cert >decisions.sha256
	cd $(trial) && head -45 decisions.sha256 | cmp - docs/verification/gd42/incremental.sha256
	cd $(trial) && test "$$(wc -l <decisions.sha256)" -eq 48
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/kernel.h verification/gd39/frame.h verification/gd39/check.c verification/gd40/retire.h verification/gd40/check.c verification/gd41/stack.h $(G41)/production.h verification/gd41/check.c src/common/intern.c src/common/arena.c verification/gd42/*.[ch] verification/gd42/observe.patch $(G43)/*.[ch] $(G43)/observe.patch $(G43)/expected.tsv
	$(MAKE) -C $(trial) verify-gd43
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert old && mv build/gd39/suffix.cert proposed && mv build/gd40/continuation.cert next && mv build/gd41/stack.cert stack && mv build/gd42/service.cert service && mv build/gd42/observed.inc observed && mv build/gd43/pending.cert pending && mv build/gd43/observed.inc observed43
	$(MAKE) -C $(trial) verify-gd43
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$
