G41 := verification/gd41
D41 := $(BUILD_DIR)/gd41
T41 := $(TEST_DIR)/gd41
GD41_TOOLS := $(addprefix $(T41)_,derive check regress observe attempt audit receipts)
$(T41)_derive: $(G41)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T41)_check: $(G41)/check.c $(G41)/stack.h $(G41)/production.h $(G38)/kernel.h $(G38)/source.h $(G38)/route.h $(G36)/linear.h $(G31)/resource.h $(G31)/frames.h \
    verification/gd26_wire.h verification/gd25_wire.h $(G37)/source.sha256 $(GD37_SUBJECT)
$(T41)_regress: $(G41)/regress.c
$(T41)_check $(T41)_regress: tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(filter $(G41)/%.c tests/test_process.c,$^) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd41 verify-gd41-dependencies
verify-gd41-dependencies: $(GD41_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD41_TOOLS)
verify-gd41: verify-gd40 verify-gd41-dependencies $(G41)/expected.tsv
	@mkdir -p $(D41)
	$(T41)_derive >$(D41)/stack.cert.new && mv -f $(D41)/stack.cert.new $(D41)/stack.cert
	$(T41)_check $(D41)/stack.cert >$(D41)/status.tsv.new && mv -f $(D41)/status.tsv.new $(D41)/status.tsv
	$(T41)_derive --rename >$(D41)/rename.proof
	$(T41)_check $(D41)/rename.proof >$(D41)/rename.out && cmp $(D41)/rename.out $(D41)/status.tsv
	$(T41)_regress
	$(T41)_observe >$(D41)/observations.tsv.new && mv -f $(D41)/observations.tsv.new $(D41)/observations.tsv
	cmp $(D41)/observations.tsv $(G41)/expected.tsv
	cat $(D41)/status.tsv
verify-proofs verify-bindgen-route: verify-gd41

.PHONY: verify-gd41-incremental
verify-gd41-incremental: private trial := $(D41)/incremental
verify-gd41-incremental:
	@mkdir -p $(D41)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd41
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert build/gd38/*.tsv build/gd38/*.cert build/gd39/*.tsv build/gd39/*.cert build/gd40/*.tsv build/gd40/*.cert build/gd41/*.tsv build/gd41/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c src/common/span.c src/front/lex.c verification/gd36/linear.h verification/gd37/collection.h verification/gd38/route.h verification/gd38/kernel.h verification/gd39/frame.h verification/gd39/check.c verification/gd40/retire.h verification/gd40/check.c verification/gd41/stack.h $(G41)/production.h verification/gd41/check.c
	$(MAKE) -C $(trial) verify-gd41
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved && mv build/gd38/lexical.cert old && mv build/gd39/suffix.cert proposed && mv build/gd40/continuation.cert next && mv build/gd41/stack.cert stack
	$(MAKE) -C $(trial) verify-gd41
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$

$(D41)/observed.inc: src/front/pp.c $(G41)/observe.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G41)/observe.patch && mv -f $@.new.$$$$ $@
$(T41)_observe: $(G41)/observe.c $(D41)/observed.inc $(G41)/trace.h $(GD37_SUBJECT) $(wildcard src/*/*.h) $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G41) -I$(D41) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@

$(T41)_attempt: $(G41)/attempt.c tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(T41)_audit: $(G41)/audit.c verification/gd42/markers.h verification/report.c tests/test_process.c tests/test_process.h \
    tests/m13c/harness.h src/backend/sha256.h $(J30) | $(T41)_attempt
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< tests/test_process.c $(J30) && mv -f $@.new.$$$$ $@
$(T41)_receipts: $(G41)/receipts.c $(G41)/attempt.c verification/gd42/markers.h tests/test_process.c tests/test_process.h tests/m13c/harness.h | $(T41)_audit
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< tests/test_process.c && mv -f $@.new.$$$$ $@
