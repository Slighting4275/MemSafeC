include Makefile
PROOF21_UNITS := gd21_check gd21_generate gd21_fault gd21_parse_test gd21_inventory
EXTRA_FILES := $(addprefix build/gd21/,$(addsuffix .i,$(PROOF21_UNITS)))
.PHONY: subjects21
subjects21: $(EXTRA_FILES)
$(EXTRA_FILES): build/gd21/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA22 := $(addprefix build/gd22/,$(addsuffix .i,gd22_check gd22_generate gd22_derive gd22_history))
.PHONY: subjects22
subjects22: subjects21 $(EXTRA22) $(TEST_DIR)/compare_host $(TEST_DIR)/host_dependencies
$(EXTRA22): build/gd22/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA23 := $(addprefix build/gd23/,$(addsuffix .i,gd23_check gd23_generate gd23_witness gd23_origin))
.PHONY: subjects23
subjects23: subjects22 $(EXTRA23)
$(EXTRA23): build/gd23/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA24 := $(addprefix build/gd24/,$(addsuffix .i,gd24_check gd24_generate gd24_subject gd24_witness))
.PHONY: subjects24
subjects24: subjects23 $(EXTRA24)
$(EXTRA24): build/gd24/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA25 := $(addprefix build/gd25/,$(addsuffix .i,gd25_check gd25_generate gd25_subject gd25_witness))
.PHONY: subjects25
subjects25: subjects24 $(EXTRA25)
$(EXTRA25): build/gd25/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA26 := $(addprefix build/gd26/,$(addsuffix .i,gd26_check gd26_generate gd26_cuts gd26_fault))
.PHONY: subjects26
subjects26: subjects25 $(EXTRA26)
$(EXTRA26): build/gd26/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA27 := $(addprefix build/gd27/,$(addsuffix .i,gd27_check gd27_frames gd27_source gd27_generate gd27_regress))
.PHONY: subjects27
subjects27: subjects26 $(EXTRA27)
$(EXTRA27): build/gd27/%.i: verification/%.c
	$(FILCC) $(VERIFY_FLAGS) -MF $@.d -MT $@ -E $< -o $@
EXTRA28 := $(patsubst verification/gd28/%.c,build/gd28/%.i,$(wildcard verification/gd28/*.c))
.PHONY: subjects28
subjects28: subjects27 $(EXTRA28)
$(EXTRA28): build/gd28/%.i: verification/gd28/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -MF $@.d -MT $@ -E $< -o $@
EXTRA29 := $(patsubst verification/gd29/%.c,build/gd29/%.i,$(wildcard verification/gd29/*.c))
.PHONY: subjects29
subjects29: subjects28 $(EXTRA29)
$(EXTRA29): build/gd29/%.i: verification/gd29/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -Iverification/gd29 -Ibuild/gd29 -MF $@.d -MT $@ -E $< -o $@
EXTRA30 := $(patsubst verification/gd30/%.c,build/gd30/%.i,$(wildcard verification/gd30/*.c))
.PHONY: subjects30
subjects30: subjects29 $(EXTRA30)
$(EXTRA30): build/gd30/%.i: verification/gd30/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -Iverification/gd30 -Ibuild/gd30 -MF $@.d -MT $@ -E $< -o $@
EXTRA31 := $(patsubst verification/gd31/%.c,build/gd31/%.i,$(wildcard verification/gd31/*.c))
.PHONY: subjects31
subjects31: subjects30 $(EXTRA31)
$(EXTRA31): build/gd31/%.i: verification/gd31/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -Iverification/gd30 -Ibuild/gd31 -MF $@.d -MT $@ -E $< -o $@
EXTRA32 := $(patsubst verification/gd32/%.c,build/gd32/%.i,$(wildcard verification/gd32/*.c))
.PHONY: subjects32
subjects32: subjects31 $(EXTRA32)
$(EXTRA32): build/gd32/%.i: verification/gd32/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -Iverification/gd32 -Ibuild/gd32 -MF $@.d -MT $@ -E $< -o $@
EXTRA33 := $(patsubst verification/gd33/%.c,build/gd33/%.i,$(wildcard verification/gd33/*.c))
.PHONY: subjects33
subjects33: subjects32 $(EXTRA33)
$(EXTRA33): build/gd33/%.i: verification/gd33/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -Iverification/gd33 -Ibuild/gd33 -MF $@.d -MT $@ -E $< -o $@
EXTRA34 := $(patsubst verification/gd34/%.c,build/gd34/%.i,$(wildcard verification/gd34/*.c))
.PHONY: subjects34
subjects34: subjects33 $(EXTRA34)
$(EXTRA34): build/gd34/%.i: verification/gd34/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -Iverification/gd34 -Ibuild/gd34 -MF $@.d -MT $@ -E $< -o $@
EXTRA35 := $(patsubst verification/gd35/%.c,build/gd35/%.i,$(wildcard verification/gd35/*.c))
.PHONY: subjects35
subjects35: subjects34 $(EXTRA35) build/tests/gd9_cost build/tests/codegen_identity build/package
$(EXTRA35): build/gd35/%.i: verification/gd35/%.c
	$(FILCC) $(VERIFY_FLAGS) -Ibuild/gd35/live -Iverification/gd35 -Iverification -Iverification/gd34 -MF $@.d -MT $@ -E $< -o $@
EXTRA36 := $(patsubst verification/gd36/%.c,build/gd36/%.i,$(wildcard verification/gd36/*.c))
.PHONY: subjects36
subjects36: subjects35 $(EXTRA36)
$(EXTRA36): build/gd36/%.i: verification/gd36/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -MF $@.d -MT $@ -E $< -o $@
EXTRA37 := $(patsubst verification/gd37/%.c,build/gd37/%.i,$(wildcard verification/gd37/*.c))
.PHONY: subjects37
subjects37: subjects36 $(EXTRA37)
$(EXTRA37): build/gd37/%.i: verification/gd37/%.c
	$(FILCC) $(VERIFY_FLAGS) -Iverification -MF $@.d -MT $@ -E $< -o $@
