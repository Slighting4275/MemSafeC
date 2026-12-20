G31 := verification/gd31
D31 := $(BUILD_DIR)/gd31
T31 := $(TEST_DIR)/gd31
$(T31)_laws $(T31)_orders $(T31)_propose $(T31)_extract $(T31)_replay $(T31)_graph: $(T31)_%: $(G31)/%.c $(G31)/resource.h $(G31)/frames.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T31)_check: $(G31)/check.c $(G31)/resource.h $(G31)/frames.h $(G31)/induction.h $(G31)/source.c $(wildcard $(G30)/*.[ch]) $(G29_COMMON) $(G28_SHARED)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G31)/source.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
$(D31)/heap.cert: $(T31)_propose $(BUILD_DIR)/gd20/front/pp.i
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(D31)/subject.inc: $(T31)_extract $(D30)/trace.inc
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(T31)_observe: $(G31)/observe.c $(D31)/subject.inc $(G30)/events.h $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G30) -I$(D31) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(D31)/%.tsv: $(T31)_% verify-gd30
	@mkdir -p $(dir $@)
	$< >$@.new 2>$@.err && mv -f $@.new $@
	tail -1 $@
$(D31)/check.tsv: $(D31)/heap.cert $(D31)/laws.tsv $(D31)/orders.tsv
$(D31)/replay.tsv: $(D31)/observe.tsv $(D31)/check.tsv
.PHONY: verify-gd31 verify-bindgen-heap
verify-bindgen-heap: $(D31)/replay.tsv $(D31)/graph.tsv
verify-gd31: verify-bindgen-heap
	sha256sum --quiet -c $(G31)/inputs.sha256
verify-proofs verify-bindgen-route: verify-gd31
