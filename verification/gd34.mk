G34 := verification/gd34
D34 := $(BUILD_DIR)/gd34
T34 := $(TEST_DIR)/gd34
$(T34)_%: $(G34)/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(D34)/subject.inc: $(T34)_extract $(D32)/subject.inc
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(D34)/%/subject.inc: $(D34)/subject.inc $(G34)/%.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G34)/$*.patch && mv -f $@.new.$$$$ $@
$(T34)_derive: $(D34)/subject.inc
$(T34)_copy: $(D34)/copy/subject.inc
$(T34)_cleanup: $(D34)/cleanup/subject.inc
$(T34)_registered: $(D34)/registered/subject.inc
$(T34)_derive $(T34)_copy $(T34)_registered $(T34)_cleanup: $(G34)/derive.c $(G34)/events.h $(G34)/physical.h $(G34)/retain.h $(G32)/events.h $(G30)/events.h $(G29_OBJS)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -I$(G34) -I$(D34)/$(patsubst $(T34)_%,%,$@) -I$(D34) -o $@.new.$$$$ $(G34)/derive.c $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T34)_replay: $(G34)/replay.c $(G33)/laws.c $(G33)/source.h $(G34)/storage.h $(G34)/controls.h $(G34)/retain.h $(G29)/vector.h $(G31)/resource.h $(G31)/frames.h $(G32)/relation.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G33)/laws.c && mv -f $@.new.$$$$ $@
.PHONY: verify-gd34
verify-gd34: verify-gd33 $(T34)_derive $(T34)_replay $(T34)_copy $(T34)_registered $(T34)_cleanup $(T34)_regression $(T34)_adjacent $(T34)_repro
	sha256sum --quiet -c $(G34)/inputs.sha256
	$(T34)_derive >$(D34)/word.cert 2>$(D34)/word.cert.err
	cmp $(D33)/word.cert $(D34)/word.cert
	cmp $(D33)/word.cert.err $(D34)/word.cert.err
	$(T34)_replay $(D34)/word.cert >$(D34)/check.tsv
	cmp $(D33)/check.tsv $(D34)/check.tsv
	$(T34)_repro $(T34)_replay $(G34)/early.cert
	$(T34)_adjacent $(T34)_replay
	$(T34)_regression $(T34)_derive $(T34)_copy
	$(T34)_regression $(T34)_derive $(T34)_registered
	$(T34)_regression $(T34)_derive $(T34)_cleanup
verify-proofs verify-bindgen-route: verify-gd34
$(T34)_orders: $(G34)/derive.c $(D34)/subject.inc $(G34)/events.h $(G34)/physical.h $(G34)/retain.h $(G32)/events.h $(G30)/events.h $(G29_OBJS)
	$(FILCC) $(VERIFY_FLAGS) -DORDER34 -Iverification -I$(G34) -I$(D34) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
ORDERS34 := ABC ACB BAC BCA CAB CBA
.PHONY: $(addprefix gd34-,$(ORDERS34))
$(addprefix gd34-,$(ORDERS34)): gd34-%: $(T34)_orders $(T34)_replay verify-gd33
	$< $* >$(D34)/$*.cert 2>$(D34)/$*.err
	cmp $(D34)/$*.cert $(D33)/word.cert
	cmp $(D34)/$*.err $(D33)/word.cert.err
	$(T34)_replay $(D34)/$*.cert >$(D34)/$*.tsv
	cmp $(D34)/$*.tsv $(D33)/check.tsv
verify-gd34: $(addprefix gd34-,$(ORDERS34))
$(T34)_prefix: $(G34)/prefix.c src/front/pp.c $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(D34)/prefix.tsv: $(T34)_prefix $(D34)/subject.inc
	$< >$@.new 2>$@.err && mv -f $@.new $@
verify-gd34: $(D34)/prefix.tsv
