G35 := verification/gd35
D35 := $(BUILD_DIR)/gd35
T35 := $(TEST_DIR)/gd35
LIVE35 := $(D35)/live
$(D35)/subject.inc: $(D34)/subject.inc $(G35)/subject.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G35)/subject.patch && mv -f $@.new.$$$$ $@
$(D35)/physical.h: $(G34)/physical.h $(G35)/physical.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(G35)/physical.patch && mv -f $@.new.$$$$ $@
$(D35)/events.h: $(G34)/events.h
	@mkdir -p $(dir $@)
	cp $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
# Keep the original generated GD35 subjects under their historical pins.
$(LIVE35)/subject.inc $(LIVE35)/physical.h: $(LIVE35)/%: $(D35)/% $(G35)/%.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(word 2,$^) && mv -f $@.new.$$$$ $@
$(LIVE35)/events.h: $(D35)/events.h
	@mkdir -p $(dir $@)
	cp $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(T35)_control: override FLAGS35 := -DOMIT_DESCRIPTOR35
$(T35)_orders: override FLAGS35 := -DORDER34
# The reference images and the three observer variants include the same bindgen TU.
GD34_COMPARATORS := $(addprefix $(T34)_,derive copy registered cleanup orders)
GD35_OBSERVERS := $(T35)_observe $(T35)_orders $(T35)_control
$(GD34_COMPARATORS) $(GD35_OBSERVERS): $(G31)/resource.h $(G31)/frames.h src/tools/bindgen.c src/tools/bindgen.h
$(GD34_COMPARATORS) $(GD35_OBSERVERS): src/common/arena.h src/common/diag.h src/common/span.h src/common/intern.h \
    src/front/pp.h src/front/lex.h src/front/token.h src/front/parse.h src/front/ast.h
$(GD35_OBSERVERS): $(G35)/observe.c $(LIVE35)/subject.inc $(LIVE35)/events.h $(LIVE35)/physical.h $(G35)/witness.h $(G35)/lineage.h $(G35)/access.h $(G35)/spelling.h $(G34)/derive.c $(G34)/retain.h $(G32)/events.h $(G30)/events.h $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) $(FLAGS35) -I$(LIVE35) -I$(G35) -Iverification -I$(G34) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T35)_regression: $(G35)/regression.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< tests/test_process.c && mv -f $@.new.$$$$ $@
$(T35)_descriptors: $(G35)/descriptors.c $(G35)/bound.h $(G28_SHARED) $(G28_PARENT) $(G28)/paste_source.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G28_SHARED) && mv -f $@.new.$$$$ $@
$(T35)_derive: $(G35)/derive.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T35)_replay: $(G35)/replay.c $(G35)/live.c $(G35)/retirement.h $(G34)/retain.h $(G35)/join.h $(G35)/transport.h $(G35)/services.c $(G32)/source.c $(G28_SHARED) $(wildcard $(G31)/*.[ch]) $(wildcard $(G30)/*.[ch]) $(G29_COMMON) $(G29)/source.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G35)/services.c $(G35)/live.c $(G28_SHARED) && mv -f $@.new.$$$$ $@
.PHONY: verify-gd35 $(addprefix gd35-,$(ORDERS34))
$(addprefix gd35-,$(ORDERS34)): gd35-%: $(T35)_orders $(T34)_replay $(T35)_replay verify-gd34
	$< $* $(D35)/$*.live.new.$$$$ >$(D35)/$*.cert 2>$(D35)/$*.err && mv -f $(D35)/$*.live.new.$$$$ $(D35)/$*.live
	$(T35)_replay --live pair $(D35)/$*.live
	cmp $(D35)/$*.cert $(D34)/$*.cert
	cmp $(D35)/$*.err $(D34)/$*.err
	$(T34)_replay $(D35)/$*.cert >$(D35)/$*.tsv
	cmp $(D35)/$*.tsv $(D34)/check.tsv
verify-gd35: verify-gd34 $(addprefix gd35-,$(ORDERS34)) $(T35)_observe $(T35)_control $(T35)_regression $(T35)_descriptors $(T35)_derive $(T35)_replay $(BIN_RELEASE)
	$(T35)_derive >$(D35)/fold.cert
	$(T35)_replay $(D35)/fold.cert >$(D35)/proof.tsv
	$(T35)_replay --resources $(D35)/fold.cert >$(D35)/resources.tsv
	$(T35)_descriptors >$(D35)/descriptors.tsv
	$(T35)_observe --record $(D35)/min.live.new.$$$$ min >$(D35)/min.word && mv -f $(D35)/min.live.new.$$$$ $(D35)/min.live
	$(T35)_replay --live min $(D35)/min.live
	$(T35)_observe --record $(D35)/pair.live.new.$$$$ >$(D35)/word.cert 2>$(D35)/word.err && mv -f $(D35)/pair.live.new.$$$$ $(D35)/pair.live
	$(T35)_replay --live pair $(D35)/pair.live
	cmp $(D35)/word.cert $(D34)/word.cert
	cmp $(D35)/word.err $(D34)/word.cert.err
	$(T34)_replay $(D35)/word.cert >$(D35)/check.tsv
	cmp $(D35)/check.tsv $(D34)/check.tsv
	$(T35)_regression
	sha256sum --quiet -c $(G35)/inputs.sha256
	sha256sum --quiet -c $(G35)/resources.sha256
verify-proofs verify-bindgen-route: verify-gd35
.PHONY: verify-gd35-replay
verify-gd35-replay: verify-gd35

# The GD28 shared sources import the older grammar and production types.
$(T32)_check $(T35)_descriptors $(T35)_replay: verification/gd16_subject.h verification/gd18_kernel.h \
    verification/gd18_collect.h verification/gd18_export.h src/common/intern.h \
    src/common/arena.h src/common/span.h
$(T32)_check: $(G29)/source.c src/backend/sha256.h src/front/token.h
$(T35)_descriptors: src/front/token.h
$(T35)_regression: tests/m13c/harness.h
