G33 := verification/gd33
D33 := $(BUILD_DIR)/gd33
T33 := $(TEST_DIR)/gd33
$(T33)_extract: $(G33)/extract.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(D33)/subject.inc: $(T33)_extract $(D32)/subject.inc
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(T33)_derive: $(G33)/derive.c $(G33)/events.h $(D33)/subject.inc $(G32)/events.h $(G30)/events.h $(G29_OBJS)
	$(FILCC) $(VERIFY_FLAGS) -I$(G33) -I$(D33) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(D33)/word.cert: $(T33)_derive $(G32)/selected.h $(G32)/partial.h
	$< >$@.new 2>$@.err && mv -f $@.new $@
$(T33)_replay: $(G33)/replay.c $(G33)/laws.c $(G33)/source.h $(G33)/storage.h $(G29)/vector.h $(G31)/resource.h $(G31)/frames.h $(G32)/relation.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $(G33)/replay.c $(G33)/laws.c && mv -f $@.new.$$$$ $@
$(D33)/check.tsv: $(T33)_replay $(D33)/word.cert verify-gd32
	$< >$@.new && mv -f $@.new $@
	tail -2 $@
.PHONY: verify-gd33 verify-bindgen-refinement
verify-bindgen-refinement: $(D33)/check.tsv
verify-gd33: verify-bindgen-refinement
	sha256sum --quiet -c $(G33)/inputs.sha256
verify-proofs verify-bindgen-route: verify-gd33
