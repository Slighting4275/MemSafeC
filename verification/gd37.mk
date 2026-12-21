G37 := verification/gd37
D37 := $(BUILD_DIR)/gd37
T37 := $(TEST_DIR)/gd37
GD37_SUBJECT := src/front/pp.c src/front/token.h src/front/lex.c src/tools/bindgen.c \
    $(foreach name,intern arena span diag,src/common/$(name).c src/common/$(name).h)
GD37_TOOLS := $(T37)_check $(T37)_derive $(T37)_regress
$(T37)_derive: $(G37)/derive.c $(G36)/rules.h $(G36)/witness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T37)_check: $(G37)/check.c $(G37)/transport.h $(G37)/ports.h $(G37)/frame.h $(G37)/collection.h $(G37)/calls.h \
    $(G36)/mentions.h $(G36)/linear.h $(G36)/rules.h $(G36)/witness.h $(G36)/rejection.h $(G31)/resource.h \
    $(G37)/source.sha256 $(GD37_SUBJECT) tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< tests/test_process.c && mv -f $@.new.$$$$ $@
$(T37)_regress: $(G37)/regress.c tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

.PHONY: verify-gd37 verify-gd37-dependencies
verify-gd37-dependencies: $(GD37_TOOLS) $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(GD37_TOOLS) $(SEED37_TOOLS)
verify-gd37: verify-gd36 verify-gd37-dependencies
	@mkdir -p $(D37)
	$(T37)_derive >$(D37)/argument.cert.new && mv -f $(D37)/argument.cert.new $(D37)/argument.cert
	$(T37)_check --check $(D37)/argument.cert >$(D37)/status.tsv.new && mv -f $(D37)/status.tsv.new $(D37)/status.tsv
	$(T37)_check --services $(D37)/argument.cert >$(D37)/services.tsv.new && mv -f $(D37)/services.tsv.new $(D37)/services.tsv
	$(T37)_regress
	cat $(D37)/status.tsv
verify-proofs verify-bindgen-route: verify-gd37

# Physical timestamp trial in a disposable source root, including GD36
# triggers and deletion of a generated GD35 observation dependency.
.PHONY: verify-gd37-incremental
verify-gd37-incremental: private trial := $(D37)/incremental
verify-gd37-incremental:
	@mkdir -p $(D37)
	mkdir $(trial)
	cp -a Makefile src include stdlib tests tools verification docs $(trial)/
	$(MAKE) -C $(trial) verify-gd37
	cd $(trial) && sha256sum build/gd35/*.tsv build/gd35/*.live build/gd35/*.cert build/gd36/*.tsv build/gd36/*.cert build/gd37/*.tsv build/gd37/*.cert >decisions.sha256
	cd $(trial) && touch src/tools/bindgen.c src/front/token.h src/front/pp.c verification/gd36/linear.h verification/gd37/collection.h verification/gd37/check.c
	$(MAKE) -C $(trial) verify-gd37
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	cd $(trial) && mv build/gd35/live missing && mv build/gd37/argument.cert saved
	$(MAKE) -C $(trial) verify-gd37
	cd $(trial) && sha256sum --quiet -c decisions.sha256
	mv $(trial) $(trial).passed.$$$$

# Verification-only insertion points on the pinned preprocessing route.
SEED37 := $(G37)/seed
SEED37_HEADERS := $(addprefix $(SEED37)/,direct.h failure.h nested.h failed_child.h)
$(D37)/seed.inc: src/front/pp.c $(SEED37)/observe.patch
	@mkdir -p $(dir $@)
	patch -s -F0 --output=$@.new.$$$$ $< <$(SEED37)/observe.patch && mv -f $@.new.$$$$ $@
$(T37)_seed_observe: $(SEED37)/observe.c $(D37)/seed.inc $(SEED37)/observe.h $(GD37_SUBJECT) \
    $(wildcard src/*/*.h) $(G29_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -I$(SEED37) -I$(D37) -o $@.new.$$$$ $< $(G29_OBJS) && mv -f $@.new.$$$$ $@
$(T37)_seed_replay: $(SEED37)/replay.c $(G31)/resource.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T37)_seed_regress: $(SEED37)/regress.c tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
SEED37_TOOLS := $(addprefix $(T37)_,seed_observe seed_replay seed_regress)
.PHONY: verify-gd37-seed
verify-gd37-seed: $(SEED37_TOOLS) $(SEED37_HEADERS) $(G37)/source.sha256 $(SEED37)/diagnostics.txt
	sha256sum --quiet -c $(G37)/source.sha256
	$(T37)_seed_observe >$(D37)/seed.cert.new 2>$(D37)/seed.stderr && mv -f $(D37)/seed.cert.new $(D37)/seed.cert
	cmp $(D37)/seed.stderr $(SEED37)/diagnostics.txt
	$(T37)_seed_replay $(D37)/seed.cert >$(D37)/seed.tsv.new && mv -f $(D37)/seed.tsv.new $(D37)/seed.tsv
	$(T37)_seed_regress
	cat $(D37)/seed.tsv
verify-gd37: verify-gd37-seed
verify-gd37-dependencies: $(SEED37_TOOLS)

include verification/gd37/qualification.mk
