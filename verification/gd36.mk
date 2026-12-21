G36 := verification/gd36
D36 := $(BUILD_DIR)/gd36
T36 := $(TEST_DIR)/gd36
$(T36)_dependencies: $(G36)/dependencies.c tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

GD36_AUDIT := $(GD34_COMPARATORS) $(T34)_replay $(T36)_derive $(T36)_check $(T36)_regress $(T30)_generate $(T32)_check $(T32)_extract $(T34)_extract $(addprefix $(T35)_,observe orders control descriptors regression replay derive) $(T36)_dependencies
.PHONY: verify-gd36-dependencies
verify-gd36-dependencies: $(GD36_AUDIT)
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD36_AUDIT)

# A second source root is necessary for physical timestamp edits. Invoke
# explicitly, outside the reporter's in-place proof gate.
.PHONY: verify-gd36-incremental
verify-gd36-incremental: private trial := $(D36)/incremental
verify-gd36-incremental:
	@mkdir -p $(D36)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd36
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h
	$(MAKE) -C $(trial) verify-gd36
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing
	$(MAKE) -C $(trial) verify-gd36
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$

$(T36)_derive: $(G36)/derive.c $(G36)/rules.h $(G36)/witness.h tests/test_process.h tests/test_process.c tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< tests/test_process.c && mv -f $@.new.$$$$ $@
$(T36)_check: $(G36)/check.c $(G36)/rules.h $(G36)/source.h $(G36)/mentions.h $(G36)/algebra.h $(G36)/linear.h $(G36)/witness.h $(G36)/composition.h $(G36)/lineage.h $(G36)/transition.h $(G36)/rejection.h $(G31)/resource.h \
    $(G36)/inputs.h src/front/pp.c src/front/pp.h src/front/lex.h src/front/token.h src/common/arena.h src/common/intern.h \
    src/common/diag.h src/common/span.h tests/test_process.c tests/test_process.h tests/m13c/harness.h $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< tests/test_process.c $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T36)_regress: $(G36)/regress.c $(G36)/transcripts.h $(G36)/stage.h tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

.PHONY: verify-gd36
verify-gd36: verify-gd35-replay verify-gd36-dependencies $(G36)/source.sha256
	@mkdir -p $(D36)
	$(T36)_derive >$(D36)/operand.cert.new && mv -f $(D36)/operand.cert.new $(D36)/operand.cert
	$(T36)_check --conditional $(D36)/operand.cert >$(D36)/status.tsv.new && mv -f $(D36)/status.tsv.new $(D36)/status.tsv
	cat $(D36)/status.tsv
	$(T36)_check --instance $(D36)/operand.cert
	$(T36)_regress
	$(T36)_check --inputs >$(D36)/replay.inputs.new && mv -f $(D36)/replay.inputs.new $(D36)/replay.inputs
	@echo 'GD35 finite replay retained. GD36 local rules passed. Original production 12b remains open.'
verify-proofs verify-bindgen-route: verify-gd36

.PHONY: verify-gd36-stage
verify-gd36-stage: verify-gd36
	$(T36)_regress --stage $(D36)/standalone.$$$$
