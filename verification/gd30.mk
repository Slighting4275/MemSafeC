G30 := verification/gd30
D30 := $(BUILD_DIR)/gd30
T30 := $(TEST_DIR)/gd30
J30 := $(OBJ_REL_DIR)/backend/sha256.o
$(T30)_generate: $(G30)/generate.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T30)_isolation $(T30)_private: $(T30)_%: $(G30)/%.c $(J30)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@
$(D30)/%.inc: $(T30)_generate src/front/pp.c $(G29)/route.c
	@mkdir -p $(dir $@)
	$< $* >$@.new && mv -f $@.new $@
$(T30)_totals: $(G30)/totals.c $(D30)/route.inc $(G30)/totals.h $(G29_OBJS)
	$(FILCC) $(VERIFY_FLAGS) -I$(G30) -I$(D30) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T30)_trace: $(G30)/trace.c $(D30)/trace.inc $(D30)/ordered.inc $(G30)/events.h $(G29_OBJS)
	$(FILCC) $(VERIFY_FLAGS) -I$(G30) -I$(D30) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T30)_proof: $(G30)/proof.c $(G30)/source.c $(G30)/scanner.h $(G30)/frame.h $(G30)/ownership.h $(G30)/first.h $(G29_COMMON) $(G29)/source.c $(G28_SHARED)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G30)/source.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd30 verify-gd30-private verify-bindgen-frames
verify-gd30-private: $(T30)_private verify-write-preservation
	@$< "$(GD29_REVIEW)" "$(GD29_SOURCE)"
$(D30)/%.tsv: $(T30)_% verify-gd29
	@mkdir -p $(dir $@)
	$< >$@.new 2>$@.err && mv -f $@.new $@
	tail -1 $@
verify-bindgen-frames: $(D30)/proof.tsv $(D30)/trace.tsv
verify-gd30: verify-bindgen-frames $(D30)/totals.tsv $(T30)_isolation $(T30)_private
	cmp $(D30)/totals.tsv $(D29)/route.tsv
	cmp $(D30)/totals.tsv.err $(D29)/route.tsv.err
	sha256sum --quiet -c $(G30)/inputs.sha256
verify-proofs verify-bindgen-route: verify-gd30
