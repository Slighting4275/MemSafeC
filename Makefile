# Safe C23 Compiler — Deterministic Fil-C Build System
#
# All compiler binaries and test artifacts are built into build/ (never /tmp,
# which may be mounted noexec).

FILCC ?= /opt/fil/bin/filcc
PREFIX ?= /usr/local
DESTDIR ?=
DIST_REV ?= HEAD
STD   := -std=c23
WARN  := -Wall -Wextra -Werror
INC   := -Isrc -Iinclude

CFLAGS_RELEASE := $(STD) -O2 -g $(WARN) $(INC) -MMD -MP
CFLAGS_DEBUG   := $(STD) -O0 -g -fno-inline $(WARN) $(INC) -MMD -MP

BUILD_DIR   := build
OBJ_REL_DIR := $(BUILD_DIR)/obj-release
OBJ_DBG_DIR := $(BUILD_DIR)/obj-debug
TEST_DIR    := $(BUILD_DIR)/tests
NATIVE_COVERAGE_DIR := $(BUILD_DIR)/native-coverage
NATIVE_COVERAGE_TARGETS := x86_64-linux-gnu aarch64-linux-gnu x86_64-windows-msvc
NATIVE_COVERAGE_OBJECTS := $(foreach target,$(NATIVE_COVERAGE_TARGETS),$(addprefix $(NATIVE_COVERAGE_DIR)/$(target)/,entry.o entry_data.o alloc.o))
SC_FUZZ_REPLAY ?= $(BUILD_DIR)/m6c-baseline

BIN_RELEASE := $(BUILD_DIR)/safec23
BIN_DEBUG   := $(BUILD_DIR)/safec23-debug

COMMON_SRCS := \
	src/common/arena.c \
	src/common/intern.c \
	src/common/span.c \
	src/common/diag.c \
	src/common/bitset.c \
	src/common/union_find.c \
	src/common/target.c

FRONT_SRCS := \
	src/front/lex.c \
	src/front/pp.c \
	src/front/parse.c

SEMA_SRCS := \
	src/sema/layout.c \
	src/sema/typeck.c

MIR_SRCS := \
	src/mir/lower.c

CHECK_SRCS := \
	src/check/moveck.c \
	src/check/borrowck.c \
	src/check/regionck.c \
	src/check/flowck.c \
	src/check/vrp.c \
	src/check/threadck.c

CODEGEN_SRCS := \
	src/codegen/emit_c23.c

BACKEND_SRCS := \
	src/backend/abi.c \
	src/backend/lir.c \
	src/backend/lir_op.c \
	src/backend/lir_loops.c \
	src/backend/vector.c \
	src/backend/cfg.c \
	src/backend/loop.c \
	src/backend/inline.c \
	src/backend/opt.c \
	src/backend/regalloc.c \
	src/backend/native.c \
	src/backend/enc_x86_64.c \
	src/backend/enc_aarch64.c \
	src/backend/cfi.c \
	src/backend/dwarf.c \
	src/backend/sha256.c \
	src/backend/link_elf.c \
	src/backend/link_pe.c \
	src/backend/link_macho.c \
	src/backend/link_obj.c

TOOLS_SRCS := \
	src/tools/bindgen.c

COMPILER_SRCS := $(COMMON_SRCS) $(FRONT_SRCS) $(SEMA_SRCS) $(MIR_SRCS) $(CHECK_SRCS) $(CODEGEN_SRCS) $(BACKEND_SRCS) $(TOOLS_SRCS) src/main.c

REL_OBJS := $(patsubst src/%.c,$(OBJ_REL_DIR)/%.o,$(COMPILER_SRCS))
DBG_OBJS := $(patsubst src/%.c,$(OBJ_DBG_DIR)/%.o,$(COMPILER_SRCS))

COMMON_REL_OBJS := $(patsubst src/%.c,$(OBJ_REL_DIR)/%.o,$(COMMON_SRCS))
LIB_REL_OBJS := $(filter-out $(OBJ_REL_DIR)/main.o,$(REL_OBJS))
DEPS := $(REL_OBJS:.o=.d) $(DBG_OBJS:.o=.d)

.PHONY: all release debug install dist test bench bench-sc-wav bench-sc-img bench-sc-pack fuzz fuzz-replay pre-tag spec-limits release-facts verify-release codegen-identity clean

all: release

release: $(BIN_RELEASE)

debug: $(BIN_DEBUG)

install: private export PREFIX := $(PREFIX)
install: private export DESTDIR := $(DESTDIR)
install: $(BIN_RELEASE)
	install -d -- "$$DESTDIR$$PREFIX/bin" "$$DESTDIR$$PREFIX/share/safec23/include" "$$DESTDIR$$PREFIX/share/safec23/stdlib"
	install -m 644 -- include/safec23.h "$$DESTDIR$$PREFIX/share/safec23/include/"
	install -m 644 -- stdlib/*.h "$$DESTDIR$$PREFIX/share/safec23/stdlib/"
	install -m 755 -- "$(BIN_RELEASE)" "$$DESTDIR$$PREFIX/bin/safec23"

# Archive the committed tree rather than any local edits or build artifacts.
dist: private export DIST_REV := $(DIST_REV)
dist: $(BUILD_DIR)/package
	./$(BUILD_DIR)/package "$(BUILD_DIR)"

$(BUILD_DIR)/package: tools/package.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

# Release record written by `make dist`: build/safec23-<commit>.release.
RELEASE_RECORD ?= $(BUILD_DIR)/safec23-$(shell git rev-parse --verify --quiet $(DIST_REV)^{commit} 2>/dev/null).release

$(BUILD_DIR)/release: tools/release.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

# Markdown commit, archive, and SHA-256 lines for the release notes and both wikis.
release-facts: $(BUILD_DIR)/release
	./$(BUILD_DIR)/release facts "$(RELEASE_RECORD)"

# RELEASE_URLS: one entry per host, either a base URL serving both assets or
# ARCHIVE_URL,CHECKSUM_URL when the host stores each upload separately (GitLab).
verify-release: $(BUILD_DIR)/release
	@test -n "$(RELEASE_URLS)" || { echo "usage: make verify-release RELEASE_URLS='<github-asset-base> <gitlab-archive-url>,<gitlab-checksum-url>'" >&2; exit 2; }
	./$(BUILD_DIR)/release verify "$(RELEASE_RECORD)" $(RELEASE_URLS)

$(BIN_RELEASE): $(REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(BIN_DEBUG): $(DBG_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -o $@ $^

$(OBJ_REL_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -c -o $@ $<

$(OBJ_DBG_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -c -o $@ $<

# ---------------------------------------------------------------------------
# Test targets (unit + Fil-C C23 smoke + Fil-C OOB oracle + M1 end-to-end)
# ---------------------------------------------------------------------------
$(TEST_DIR)/m0_common_test: tests/m0_common_test.c $(COMMON_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/m1_5_target_layout_test: tests/m1_5_target_layout_test.c $(OBJ_REL_DIR)/common/target.o $(OBJ_REL_DIR)/sema/layout.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/smoke_c23: tests/filc_oracle/smoke_c23.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

$(TEST_DIR)/oob_panic: tests/filc_oracle/oob_panic.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -o $@ $<

$(TEST_DIR)/run_m1_tests: tests/run_m1_tests.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

$(TEST_DIR)/run_m4_tests: tests/run_m4_tests.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/run_m5a_abi_tests: tests/run_m5a_abi_tests.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

$(TEST_DIR)/run_m5b_bitfield_tests: tests/run_m5b_bitfield_tests.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

$(TEST_DIR)/run_m5d_stress_tests: tests/run_m5d_stress_tests.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/run_m5c_audit_tests: tests/run_m5c_audit_tests.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

$(TEST_DIR)/run_m9a_tests: tests/run_m9a_tests.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/run_m10a_tests: tests/run_m10a_tests.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/run_m11a_locations: tests/run_m11a_locations.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/run_m13_tests: tests/run_m13_tests.c tests/test_process.c tests/m13c/inspect.c tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -ffp-contract=off -o $@ $(filter %.c,$^)

$(TEST_DIR)/m14a_wave_fixtures: tests/m14a/fixtures.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

WORKFLOW_SRCS := tests/filcc_workflows.c tests/test_process.c tests/filcc_io.c tests/filcc_image.c tests/filcc_pack.c tests/filcc_simd.c \
                 tests/filcc_inspector.c tests/filcc_lifetime.c tests/filcc_debug.c tests/filcc_audit.c

$(TEST_DIR)/filcc_workflows: $(WORKFLOW_SRCS) tests/filcc_workflows.h tests/m13c/harness.h tests/lifetime_cases.inc tools/sc_pack/format.h $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $(filter %.c %.o,$^)

define native_coverage_rule
$(NATIVE_COVERAGE_DIR)/$(1)/%.o: tests/native_coverage/%.c
	@mkdir -p $$(dir $$@)
	clang --target=$(1) -std=c23 -O1 -ffreestanding -fno-builtin -fno-stack-protector \
	  -fno-unwind-tables -fno-asynchronous-unwind-tables $$(if $$(filter x86_64-windows-msvc,$(1)),-mno-stack-arg-probe,-fPIE -fvisibility=hidden) \
	  -c $$< -o $$@
endef
$(foreach target,$(NATIVE_COVERAGE_TARGETS),$(eval $(call native_coverage_rule,$(target))))

test bench pre-tag: export SC_BACKEND_WERROR := 1

$(TEST_DIR)/lir_op_test: tests/lir_op_test.c $(OBJ_REL_DIR)/backend/lir_op.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

$(TEST_DIR)/spec_limits: tests/spec_limits.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

spec-limits: $(TEST_DIR)/spec_limits
	./$(TEST_DIR)/spec_limits docs/SPEC.md src tools

# Fast behavioral gate to run before tagging, ahead of the full `make test` matrix.
# It covers the checks that found defects after v18.0.0 had passed the full suite.
pre-tag: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows spec-limits
	@echo "==> Pre-tag: sc_pack failed stdout returns an I/O error"
	./$(TEST_DIR)/filcc_workflows pack-stdout "./$(BIN_RELEASE)"
	@echo "==> Pre-tag: byte-window traps report the failing operand in GDB"
	./$(TEST_DIR)/filcc_workflows pack-traps "./$(BIN_RELEASE)"
	@echo "==> Pre-tag: M18b guarded bounds and M18c byte-window trap order"
	./$(TEST_DIR)/filcc_workflows pack-bounds "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows pack-windows "./$(BIN_RELEASE)"

test: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows $(TEST_DIR)/m0_common_test $(TEST_DIR)/m1_5_target_layout_test $(TEST_DIR)/smoke_c23 $(TEST_DIR)/oob_panic $(TEST_DIR)/run_m1_tests $(TEST_DIR)/run_m4_tests $(TEST_DIR)/run_m5a_abi_tests $(TEST_DIR)/run_m5b_bitfield_tests $(TEST_DIR)/run_m5c_audit_tests $(TEST_DIR)/run_m5d_stress_tests $(TEST_DIR)/run_m9a_tests $(TEST_DIR)/run_m10a_tests $(TEST_DIR)/run_m11a_locations $(TEST_DIR)/run_m13_tests $(TEST_DIR)/m14a_wave_fixtures $(NATIVE_COVERAGE_OBJECTS) $(TEST_DIR)/spec_limits $(TEST_DIR)/lir_op_test
	@echo "==> Checking approved coverage limits against the specification"
	./$(TEST_DIR)/spec_limits docs/SPEC.md src tools
	@echo "==> Checking that every LIR op is described"
	./$(TEST_DIR)/lir_op_test
	@echo "==> Running CLI version & help checks"
	./$(BIN_RELEASE) --version
	./$(BIN_RELEASE) --help >/dev/null
	@echo "==> Running M0 common unit tests (compiled with filcc)"
	./$(TEST_DIR)/m0_common_test
	@echo "==> Running M1.5 TargetInfo & Layout unit tests (compiled with filcc)"
	./$(TEST_DIR)/m1_5_target_layout_test
	@echo "==> Running Fil-C C23 smoke test"
	./$(TEST_DIR)/smoke_c23
	@echo "==> Running Fil-C OOB panic oracle test (expecting SIGTRAP / filc panic)"
	./$(TEST_DIR)/filcc_workflows oob-oracle "./$(TEST_DIR)/oob_panic"
	@echo "==> Running M1/M2/M3 end-to-end pass, fail, and Fil-C differential tests (Fil-C C23 runner)"
	./$(TEST_DIR)/run_m1_tests
	@echo "==> Running M4 4-tier native cross-compilation verification matrix (Fil-C C23 runner)"
	./$(TEST_DIR)/run_m4_tests
	@echo "==> Running M5a full struct-by-value C-ABI differential matrix (Fil-C C23 runner)"
	./$(TEST_DIR)/run_m5a_abi_tests
	@echo "==> Running M5b C23 bitfield layout, codegen and safety matrix (Fil-C C23 runner)"
	./$(TEST_DIR)/run_m5b_bitfield_tests
	@echo "==> Running M5c drift & soundness audit gate (Fil-C C23 runner)"
	./$(TEST_DIR)/run_m5c_audit_tests
	@echo "==> Running M5d real-world stress gate (Fil-C C23 runner)"
	./$(TEST_DIR)/filcc_workflows missing-tools "./$(TEST_DIR)/run_m5d_stress_tests"
	./$(TEST_DIR)/run_m5d_stress_tests
	@echo "==> Running M6c native external entry and allocator regressions"
	./$(TEST_DIR)/filcc_workflows native-coverage "./$(BIN_RELEASE)" "$(NATIVE_COVERAGE_DIR)" $(NATIVE_COVERAGE_TARGETS)
	@echo "==> Running M7 CRT argument and file-I/O regressions"
	./$(TEST_DIR)/filcc_workflows cli-io "./$(BIN_RELEASE)"
	@echo "==> Running M7d sc_inspect native image and cross-backend parity gate"
	./$(TEST_DIR)/filcc_workflows inspect "./$(BIN_RELEASE)"
	@echo "==> Running M9a vector loop legality and lowering regressions"
	./$(TEST_DIR)/run_m9a_tests
	./$(BIN_RELEASE) build --backend=native -o $(TEST_DIR)/m9a_vector_loops tests/m9a/vector_loops.sc
	./$(TEST_DIR)/m9a_vector_loops
	@echo "==> Running M9b SIMD encoding and register-pressure fallback regressions"
	./$(BIN_RELEASE) build --backend=native -o $(TEST_DIR)/m9b_simd_x64 tests/m9b/simd_codegen.sc
	./$(TEST_DIR)/m9b_simd_x64
	./$(BIN_RELEASE) build --backend=native --target=aarch64-linux-gnu --static-syscall -o $(TEST_DIR)/m9b_simd_a64 tests/m9b/simd_codegen.sc
	qemu-aarch64 ./$(TEST_DIR)/m9b_simd_a64
	@echo "==> Running M9c SIMD edge cases and cross-backend trap regressions"
	./$(TEST_DIR)/run_m9a_tests --m9c
	./$(TEST_DIR)/filcc_workflows m9c "./$(BIN_RELEASE)"
	@echo "==> Running M10a inliner legality and trap-order regressions"
	./$(TEST_DIR)/run_m10a_tests
	./$(TEST_DIR)/filcc_workflows m10a "./$(BIN_RELEASE)"
	@echo "==> Running M10b multi-slice SIMD legality and cross-backend regressions"
	./$(TEST_DIR)/run_m9a_tests --m10b
	./$(TEST_DIR)/filcc_workflows m10b "./$(BIN_RELEASE)"
	@echo "==> Running M10c AVX2 target, LIR width and call-boundary regressions"
	./$(TEST_DIR)/run_m9a_tests --m10c
	./$(TEST_DIR)/filcc_workflows m10c "./$(BIN_RELEASE)"
	@echo "==> Running M11a native source location, CFI and backtrace regressions"
	./$(TEST_DIR)/filcc_workflows m11a "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m11a_locations"
	@echo "==> Running M11b DWARF, debugger and code byte-identity regressions"
	./$(TEST_DIR)/filcc_workflows m11b "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m11a_locations"
	@echo "==> Running M11c sc_inspect parity with debug info"
	./$(TEST_DIR)/filcc_workflows inspect-debug "./$(BIN_RELEASE)"
	@echo "==> Running M11c multi-file DWARF, unwind and GDB verification"
	./$(TEST_DIR)/filcc_workflows m11c "./$(BIN_RELEASE)"
	@echo "==> Running M12a lexical lifetime and escape regressions"
	./$(TEST_DIR)/filcc_workflows m12a "./$(BIN_RELEASE)"
	@echo "==> Running M12b struct provenance and arena lifetime regressions"
	./$(TEST_DIR)/filcc_workflows m12b "./$(BIN_RELEASE)"
	@echo "==> Running M12c interprocedural lifetime and cross-backend regressions"
	./$(TEST_DIR)/filcc_workflows m12c "./$(BIN_RELEASE)"
	@echo "==> Running M13 floating-point SIMD codegen, IEEE-754 edge cases, and DWARF regressions"
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests"
	@echo "==> Running M14b sc_wav cross-backend parity"
	./$(TEST_DIR)/filcc_workflows wav-parity "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures"
	@echo "==> Running M14b multi-input tags, slice extent, and field borrow regressions"
	./$(TEST_DIR)/filcc_workflows wav-friction "./$(BIN_RELEASE)"
	@echo "==> Running M14b sc_wav DWARF, unwind byte identity, and GDB checks"
	./$(TEST_DIR)/filcc_workflows wav-debug "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures"
	@echo "==> Running M14c sc_wav production SIMD disassembly audit"
	./$(TEST_DIR)/filcc_workflows wav-audit "./$(BIN_RELEASE)"
	@echo "==> Running M15a scalar loop hardening and trap parity"
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests" --m15a
	@echo "==> Running M15b through M16a narrow PCM disassembly, differential and trap checks"
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests" --m15b
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests" --m16a
	./$(TEST_DIR)/filcc_workflows stereo-debug "./$(BIN_RELEASE)"
	@echo "==> Running M16b sc_img format, pixel and debugger checks"
	./$(TEST_DIR)/filcc_workflows img-parity "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows img-debug "./$(BIN_RELEASE)"
	@echo "==> Running M16c planar SIMD boundary, overlap, and trap checks"
	./$(TEST_DIR)/filcc_workflows img-simd "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows img-audit "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows planar-debug "./$(BIN_RELEASE)"
	@echo "==> Running M16c2 post-truncation pack and unsigned byte metrics checks"
	./$(TEST_DIR)/filcc_workflows img-metrics "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows img-metrics-audit "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows metrics-debug "./$(BIN_RELEASE)"

	@echo "==> Running M17a DWARF types, stack homes, and Mach-O dSYM checks"
	./$(TEST_DIR)/filcc_workflows m17a "./$(BIN_RELEASE)"
	@echo "==> Running M17b DWARF live register and split slice checks"
	./$(TEST_DIR)/filcc_workflows m17b "./$(BIN_RELEASE)"
	@echo "==> Running M17c optimized multi-TU tool debugger checks"
	./$(TEST_DIR)/filcc_workflows m17c "./$(BIN_RELEASE)"
	@echo "==> Running M17c standalone lexical and SIMD stack location regressions"
	./$(TEST_DIR)/filcc_workflows m17c-scope "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows m17c-simd-stack "./$(BIN_RELEASE)"

	@echo "==> Running M18a sc_pack differential, bounds, and DWARF checks"
	./$(TEST_DIR)/filcc_workflows pack-parity "./$(BIN_RELEASE)"
	./$(TEST_DIR)/filcc_workflows pack-debug "./$(BIN_RELEASE)"
	@echo "==> Running M18b scalar narrowing, guarded bounds, and wraparound regressions"
	./$(TEST_DIR)/filcc_workflows pack-bounds "./$(BIN_RELEASE)"
	@echo "==> Running M18c byte-window and trap-order regressions"
	./$(TEST_DIR)/filcc_workflows pack-windows "./$(BIN_RELEASE)"

$(TEST_DIR)/bench_suite: tests/bench/bench_suite.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

bench: $(BIN_RELEASE) $(TEST_DIR)/bench_suite
	./$(TEST_DIR)/bench_suite

$(TEST_DIR)/bench_sc_wav: tests/bench/sc_wav_pairs.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

bench-sc-wav: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows $(TEST_DIR)/m14a_wave_fixtures $(TEST_DIR)/bench_sc_wav
	./$(TEST_DIR)/filcc_workflows wav-bench "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures" "./$(TEST_DIR)/bench_sc_wav"

bench-sc-img: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows
	taskset -c 1 ./$(TEST_DIR)/filcc_workflows img-bench "./$(BIN_RELEASE)"

bench-sc-pack: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows
	taskset -c 1 ./$(TEST_DIR)/filcc_workflows pack-bench "./$(BIN_RELEASE)"

$(TEST_DIR)/fuzz_m3: tests/fuzz_m3.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

fuzz: $(TEST_DIR)/fuzz_m3 $(TEST_DIR)/filcc_workflows
	./$(TEST_DIR)/filcc_workflows missing-corpus "./$(TEST_DIR)/fuzz_m3"
	@echo "==> Running Fil-C compiler fuzz harness (per-target front end and native encoding; SC_FUZZ_ITERS defaults to 2000)"
	./$(TEST_DIR)/fuzz_m3

fuzz-replay: $(TEST_DIR)/fuzz_m3 $(NATIVE_COVERAGE_OBJECTS)
	./$(TEST_DIR)/fuzz_m3 --replay "$(SC_FUZZ_REPLAY)" "$(NATIVE_COVERAGE_DIR)"

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)

# Refactor guard: every unit under tests/ and tools/ must compile byte-identically
# with IDENTITY_BASELINE across all targets, debug and code-generation modes.
IDENTITY_BASELINE ?= $(BUILD_DIR)/arch/safec23-baseline

$(TEST_DIR)/codegen_identity: tests/codegen_identity.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

codegen-identity: $(BIN_RELEASE) $(TEST_DIR)/codegen_identity
	./$(TEST_DIR)/codegen_identity "$(IDENTITY_BASELINE)" "./$(BIN_RELEASE)" "$(BUILD_DIR)/codegen-identity"
