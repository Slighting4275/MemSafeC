G32 := verification/gd32
D32 := $(BUILD_DIR)/gd32
T32 := $(TEST_DIR)/gd32
$(T32)_derive $(T32)_extract: $(T32)_%: $(G32)/%.c $(G32)/relation.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(D32)/joint.cert: $(T32)_derive
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(D32)/subject.inc: $(T32)_extract $(D30)/trace.inc
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(T32)_observe: $(G32)/observe.c $(G32)/events.h $(D32)/subject.inc $(G30)/events.h $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G32) -I$(D32) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(D32)/observe.tsv: $(T32)_observe $(G32)/selected.h $(G32)/partial.h
	$< >$@.new 2>$@.err && mv -f $@.new $@
$(T32)_check: $(G32)/check.c $(G32)/cache.c $(G32)/source.c $(wildcard $(G32)/*.h) $(G28_SHARED) $(wildcard $(G31)/*.[ch]) $(wildcard $(G30)/*.[ch]) $(G29_COMMON)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(G32)/check.c $(G32)/cache.c $(G32)/source.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
$(D32)/check.tsv: $(T32)_check $(D32)/joint.cert $(D32)/observe.tsv verify-gd31
	$< >$@.new && mv -f $@.new $@
	tail -1 $@
.PHONY: verify-gd32 verify-bindgen-induction
verify-bindgen-induction: $(D32)/check.tsv $(D32)/observe.tsv
verify-gd32: verify-bindgen-induction
	sha256sum --quiet -c $(G32)/inputs.sha256
verify-proofs verify-bindgen-route: verify-gd32
