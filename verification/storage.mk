# Local operations only. Inherit the pinned driver and flag checks.
include Makefile

.PHONY: storage-guard
storage-guard: $(TEST_DIR)/storage_guard
$(TEST_DIR)/storage_guard: verification/storage_guard.c verification/storage_pressure.h verification/storage_limits.h verification/storage.mk Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

.PHONY: verify-storage-guard
verify-storage-guard: storage-guard $(TEST_DIR)/storage_guard_test
	./$(TEST_DIR)/storage_guard_test
$(TEST_DIR)/storage_guard_test: verification/storage_guard_test.c $(TEST_DIR)/storage_guard $(VERIFY_RUNNER) tests/m13c/harness.h verification/storage_pressure.h verification/storage_limits.h verification/storage.mk Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
