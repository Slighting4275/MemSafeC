G29 := verification/gd29
D29 := $(BUILD_DIR)/gd29
T29 := $(TEST_DIR)/gd29
G29_COMMON := $(wildcard $(G29)/*.h) $(wildcard $(G28)/*.[ch]) $(G28_PARENT)
G29_OBJS := $(filter-out $(OBJ_REL_DIR)/tools/bindgen.o,$(G28_PROD))
G29_ROWS := prefix domains unwind route check observe
$(T29)_prefix $(T29)_domains $(T29)_unwind $(T29)_derive: $(T29)_%: $(G29)/%.c $(G29_COMMON)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T29)_route: $(G29)/route.c src/tools/bindgen.c src/front/pp.c $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(D29)/trace.inc: $(T29)_derive src/front/pp.c
	@mkdir -p $(dir $@)
	$< observe >$@.new && mv -f $@.new $@
$(D29)/ops.cert: $(T29)_derive $(BUILD_DIR)/gd20/front/pp.i
	@mkdir -p $(dir $@)
	$< >$@.new && mv -f $@.new $@
$(T29)_observe: $(G29)/observe.c $(G29)/events.h $(D29)/trace.inc $(G28_PROD)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(G29) -I$(D29) -o $@.new.$$$$ $< $(G28_PROD) && mv -f $@.new.$$$$ $@
$(T29)_check: $(G29)/check.c $(G29)/source.c $(G29_COMMON) $(G28_SHARED)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< $(G29)/source.c $(filter-out verification/gd27_frames.c,$(G28_SHARED)) && mv -f $@.new.$$$$ $@
$(D29)/%.tsv: $(T29)_% verify-gd28
	@mkdir -p $(dir $@)
	$< >$@.new 2>$@.err && mv -f $@.new $@
	tail -1 $@
$(D29)/check.tsv: $(D29)/ops.cert $(D29)/unwind.tsv
.PHONY: verify-gd29 verify-bindgen-append verify-bindgen-trace verify-bindgen-retirement
verify-bindgen-append verify-bindgen-retirement: $(D29)/check.tsv
verify-bindgen-trace: $(D29)/observe.tsv
verify-gd29: $(addprefix $(D29)/,$(addsuffix .tsv,$(G29_ROWS)))
	grep -F 'for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);' $(BUILD_DIR)/gd20/front/pp.i
	sha256sum --quiet -c $(G29)/inputs.sha256
verify-proofs verify-bindgen-route: verify-gd29
