Q37 := $(G37)/qualification
E37 := $(D37)/qualification
Q37_TOOLS := $(addprefix $(T37)_,subjects triples compare_plan audit35 run labels)
$(Q37_TOOLS): $(T37)_%: $(Q37)/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(T37)_solver: $(Q37)/solver.c src/check/borrowck.c $(wildcard src/*/*.h) $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS))
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: verify-gd37-corpus verify-gd37-preflight verify-gd37-solver verify-gd37-qualified-inputs
# The two existing producers emit the 294 generated files, including
# joint-generated.sc, primitive.sc and gd4-width.sc, in their normal layout.
verify-gd37-corpus: $(BIN_RELEASE) $(TEST_DIR)/lifetime_control $(TEST_DIR)/gd4_width $(T37)_subjects $(Q37)/subjects.sha256
	@mkdir -p $(E37)
	cd $(Q37) && printf '%s  subjects.sha256\n' 5a3141fd238546d45012a08cd559486603b8f33763b7070a2df02a0d9d2c97e6 | sha256sum --quiet -c -
	cd $(E37) && $(abspath $(T37)_subjects) <$(abspath $(Q37)/subjects.sha256)
	$(TEST_DIR)/lifetime_control
	$(TEST_DIR)/gd4_width
	sha256sum --quiet -c $(E37)/generated.sha256
	@echo 'GD37 generated subjects verified (294)'

verify-gd37-preflight: verify-gd37-corpus verify-write-preservation verify-gd37-seed
	@echo 'GD37 local prerequisites ready. Private inputs and historical corpora require separate checks.'

# In a fresh build, stage alias8 and corpus12 from preserved evidence.
# Keep any existing inputs and reject a mismatch before the first export.
verify-gd37-solver: verify-gd37-corpus $(T37)_solver
	@mkdir -p build/final
ifdef GD37_CORPORA
	@cp -Rn -- "$(GD37_CORPORA)/alias8" "$(GD37_CORPORA)/corpus12" build/final/
endif
	sha256sum --quiet -c $(Q37)/subjects.sha256
	$(T37)_solver $$(cat $(E37)/subjects) >$(E37)/after.tsv 2>$(E37)/after.err
	$(T37)_solver $$(cat $(E37)/subjects12) >$(E37)/after12.tsv 2>$(E37)/after12.err
	$(T37)_solver $$(cat $(E37)/subjects13) >$(E37)/after13.tsv 2>$(E37)/after13.err
	$(T37)_solver $$(cat $(E37)/subjects919) >$(E37)/after919.tsv 2>$(E37)/after919.err
	cd $(E37) && sha256sum --quiet -c $(abspath docs/verification/gd35/solver.sha256)
	@echo 'GD37 historical subjects verified (1433), four exports and four diagnostics matched'

verify-gd37-qualified-inputs: verify-gd37-preflight verify-gd37-solver verify-gd30-private

$(T37)_inspect: $(Q37)/inspect.c verification/report.c verification/gd42/markers.h tests/test_process.c tests/test_process.h \
    tests/m13c/harness.h src/backend/sha256.h $(J30)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Iverification -o $@.new.$$$$ $< tests/test_process.c $(J30) && mv -f $@.new.$$$$ $@
.PHONY: gd37-qualification-tools
gd37-qualification-tools: $(Q37_TOOLS) $(T37)_inspect $(T37)_solver

$(T37)_publication $(T37)_publication_pair: $(T37)_%: $(Q37)/%.c tests/test_process.c tests/test_process.h tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
gd37-qualification-tools: $(T37)_publication $(T37)_publication_pair
.PHONY: verify-gd37-base verify-gd37-publication
GD37_BASE ?= HEAD
verify-gd37-base:
	@git merge-base --is-ancestor a358f5ce0c10b78ae3b0022c016f1ced618041fd "$(GD37_BASE)"
	@git show -s --format='%H %s' "$(GD37_BASE)"
	@git for-each-ref --format='%(refname:short) %(objectname) %(worktreepath)' refs/heads/main refs/heads/verification/msc024-bindgen-argument-preservation
verify-gd37-publication: $(T37)_publication
	@$< "$(SOURCE_TIP)" "$(GITHUB_WIKI_TIP)" "$(GITLAB_WIKI_TIP)"

.PHONY: verify-gd37-tools
verify-gd37-tools: gd37-qualification-tools $(T36)_dependencies
	$(T36)_dependencies BUILD_DIR=$(BUILD_DIR) $(Q37_TOOLS) $(T37)_inspect $(T37)_solver $(T37)_publication $(T37)_publication_pair
