G35 := verification/gd35
D35 := $(BUILD_DIR)/gd35
T35 := $(TEST_DIR)/gd35
$(D35)/subject.inc: $(D34)/subject.inc $(G35)/subject.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G35)/subject.patch && mv -f $@.new.$$$$ $@
$(D35)/physical.h: $(G34)/physical.h $(G35)/physical.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G35)/physical.patch && mv -f $@.new.$$$$ $@
$(D35)/events.h: $(G34)/events.h
	@mkdir -p $(dir $@)
	cp $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(T35)_control: override FLAGS35 := -DOMIT_DESCRIPTOR35
$(T35)_orders: override FLAGS35 := -DORDER34
$(T35)_observe $(T35)_orders $(T35)_control: $(G35)/observe.c $(D35)/subject.inc $(D35)/events.h $(D35)/physical.h $(G35)/witness.h $(G35)/lineage.h $(G34)/derive.c $(G34)/retain.h $(G32)/events.h $(G30)/events.h $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) $(FLAGS35) -I$(D35) -I$(G35) -Iverification -I$(G34) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T35)_regression: $(G35)/regression.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< tests/test_process.c && mv -f $@.new.$$$$ $@
$(T35)_descriptors: $(G35)/descriptors.c $(G35)/bound.h $(G28_SHARED) $(G28_PARENT) $(G28)/paste_source.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28_SHARED) && mv -f $@.new.$$$$ $@
$(T35)_derive: $(G35)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T35)_replay: $(G35)/replay.c $(G35)/join.h $(G32)/source.c $(G28_SHARED) $(wildcard $(G31)/*.[ch]) $(wildcard $(G30)/*.[ch]) $(G29_COMMON) $(G29)/source.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G32)/source.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd35 $(addprefix gd35-,$(ORDERS34))
$(addprefix gd35-,$(ORDERS34)): gd35-%: $(T35)_orders $(T34)_replay verify-gd34
	$< $* >$(D35)/$*.cert 2>$(D35)/$*.err
	cmp $(D35)/$*.cert $(D34)/$*.cert
	cmp $(D35)/$*.err $(D34)/$*.err
	$(T34)_replay $(D35)/$*.cert >$(D35)/$*.tsv
	cmp $(D35)/$*.tsv $(D34)/check.tsv
verify-gd35: verify-gd34 $(addprefix gd35-,$(ORDERS34)) $(T35)_observe $(T35)_control $(T35)_regression $(T35)_descriptors $(T35)_derive $(T35)_replay $(BIN_RELEASE)
	$(T35)_derive >$(D35)/fold.cert
	$(T35)_replay $(D35)/fold.cert >$(D35)/proof.tsv
	$(T35)_descriptors >$(D35)/descriptors.tsv
	$(T35)_observe >$(D35)/word.cert 2>$(D35)/word.err
	cmp $(D35)/word.cert $(D34)/word.cert
	cmp $(D35)/word.err $(D34)/word.cert.err
	$(T34)_replay $(D35)/word.cert >$(D35)/check.tsv
	cmp $(D35)/check.tsv $(D34)/check.tsv
	$(T35)_regression
	sha256sum --quiet -c $(G35)/inputs.sha256
verify-proofs verify-bindgen-route: verify-gd35
