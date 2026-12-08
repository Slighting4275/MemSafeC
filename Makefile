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
	src/backend/vector.c \
	src/backend/cfg.c \
	src/backend/loop.c \
	src/backend/inline.c \
	src/backend/opt.c \
	src/backend/regalloc.c \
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

.PHONY: all release debug install dist test bench bench-sc-wav fuzz fuzz-replay clean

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
dist:
	@set -eu; \
	export LC_ALL=C; \
	unset TAR_OPTIONS GZIP; \
	rev=$$(git rev-parse --verify --end-of-options "$$DIST_REV^{commit}"); \
	epoch=$${SOURCE_DATE_EPOCH:-$$(git show -s --format=%ct "$$rev")}; \
	case "$$epoch" in *[!0-9]*) echo 'SOURCE_DATE_EPOCH must be a nonnegative integer' >&2; exit 2;; esac; \
	name=safec23-$$rev; \
	archive="$(BUILD_DIR)/$$name.tar.gz"; \
	mkdir -p -- "$(BUILD_DIR)"; \
	work=$$(mktemp -d "$(BUILD_DIR)/.dist.XXXXXX"); \
	trap 'rm -rf -- "$$work"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	git -c tar.umask=0022 archive --format=tar --prefix="$$name/" "$$rev" > "$$work/tree.tar"; \
	tar -xf "$$work/tree.tar" -C "$$work" --no-same-owner --same-permissions; \
	tar --format=gnu --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$$epoch" \
	  -C "$$work" -cf "$$work/dist.tar" -- "$$name"; \
	gzip -n -9 -c "$$work/dist.tar" > "$$work/dist.tar.gz"; \
	mv -f -- "$$work/dist.tar.gz" "$$archive"; \
	printf '%s\n' "$$archive"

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

$(TEST_DIR)/run_m13_tests: tests/run_m13_tests.c tests/m13c/inspect.c tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -ffp-contract=off -o $@ $(filter %.c,$^)

$(TEST_DIR)/m14a_wave_fixtures: tests/m14a/fixtures.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

define native_coverage_rule
$(NATIVE_COVERAGE_DIR)/$(1)/%.o: tests/native_coverage/%.c
	@mkdir -p $$(dir $$@)
	clang --target=$(1) -std=c23 -O1 -ffreestanding -fno-builtin -fno-stack-protector \
	  -fno-unwind-tables -fno-asynchronous-unwind-tables $$(if $$(filter x86_64-windows-msvc,$(1)),-mno-stack-arg-probe,-fPIE -fvisibility=hidden) \
	  -c $$< -o $$@
endef
$(foreach target,$(NATIVE_COVERAGE_TARGETS),$(eval $(call native_coverage_rule,$(target))))

test bench: export SC_BACKEND_WERROR := 1

test: $(BIN_RELEASE) $(TEST_DIR)/m0_common_test $(TEST_DIR)/m1_5_target_layout_test $(TEST_DIR)/smoke_c23 $(TEST_DIR)/oob_panic $(TEST_DIR)/run_m1_tests $(TEST_DIR)/run_m4_tests $(TEST_DIR)/run_m5a_abi_tests $(TEST_DIR)/run_m5b_bitfield_tests $(TEST_DIR)/run_m5c_audit_tests $(TEST_DIR)/run_m5d_stress_tests $(TEST_DIR)/run_m9a_tests $(TEST_DIR)/run_m10a_tests $(TEST_DIR)/run_m11a_locations $(TEST_DIR)/run_m13_tests $(TEST_DIR)/m14a_wave_fixtures $(NATIVE_COVERAGE_OBJECTS)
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
	@set +e; \
	out=$$(./$(TEST_DIR)/oob_panic 2>&1); \
	rc=$$?; \
	if [ $$rc -ne 133 ]; then \
		echo "FAIL: expected exit 133 (SIGTRAP), got $$rc"; \
		echo "$$out"; \
		exit 1; \
	fi; \
	echo "$$out" | grep -q "filc safety error" || { echo "FAIL: missing 'filc safety error'"; echo "$$out"; exit 1; }; \
	echo "PASS: Fil-C OOB oracle trapped with exit $$rc (filc safety error)"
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
	@out=$$(PATH=/nonexistent ./$(TEST_DIR)/run_m5d_stress_tests 2>&1) && rc=0 || rc=$$?; \
	if [ $$rc -ne 1 ] || ! printf '%s\n' "$$out" | grep -Fq 'FAIL [M5d tools] required tool missing: qemu-aarch64'; then \
		printf 'FAIL: M5d gate accepted missing tools or failed unexpectedly (exit %s)\n%s\n' "$$rc" "$$out"; exit 1; \
	fi
	./$(TEST_DIR)/run_m5d_stress_tests
	@echo "==> Running M6c native external entry and allocator regressions"
	sh tests/native_coverage/run_tests.sh "./$(BIN_RELEASE)" "$(NATIVE_COVERAGE_DIR)" $(NATIVE_COVERAGE_TARGETS)
	@echo "==> Running M7 CRT argument and file-I/O regressions"
	sh tests/cli_io/run_tests.sh "./$(BIN_RELEASE)"
	@echo "==> Running M7d sc_inspect native image and cross-backend parity gate"
	python3 tests/sc_inspect_parity.py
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
	python3 -B tests/run_m9c_tests.py
	@echo "==> Running M10a inliner legality and trap-order regressions"
	./$(TEST_DIR)/run_m10a_tests
	python3 -B tests/run_m10a_runtime.py
	@echo "==> Running M10b multi-slice SIMD legality and cross-backend regressions"
	./$(TEST_DIR)/run_m9a_tests --m10b
	python3 -B tests/run_m10b_tests.py
	@echo "==> Running M10c AVX2 target, LIR width and call-boundary regressions"
	./$(TEST_DIR)/run_m9a_tests --m10c
	python3 -B tests/run_m10c_tests.py
	@echo "==> Running M11a native source location, CFI and backtrace regressions"
	python3 -B tests/run_m11a_tests.py "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m11a_locations"
	@echo "==> Running M11b DWARF, debugger and code byte-identity regressions"
	python3 -B tests/run_m11b_tests.py "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m11a_locations"
	@echo "==> Running M11c sc_inspect parity with debug info"
	python3 -B tests/sc_inspect_parity.py --debug
	@echo "==> Running M11c multi-file DWARF, unwind and GDB verification"
	python3 -B tests/run_m11c_tests.py "./$(BIN_RELEASE)"
	@echo "==> Running M12a lexical lifetime and escape regressions"
	python3 -B tests/run_m12a_tests.py "./$(BIN_RELEASE)"
	@echo "==> Running M12b struct provenance and arena lifetime regressions"
	python3 -B tests/run_m12b_tests.py "./$(BIN_RELEASE)"
	@echo "==> Running M12c interprocedural lifetime and cross-backend regressions"
	python3 -B tests/run_m12c_tests.py "./$(BIN_RELEASE)"
	@echo "==> Running M13 floating-point SIMD codegen, IEEE-754 edge cases, and DWARF regressions"
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests"
	@echo "==> Running M14b sc_wav cross-backend parity"
	sh tests/run_m14a_tests.sh "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures"
	@echo "==> Running M14b multi-input tags, slice extent, and field borrow regressions"
	sh tests/run_m14b_friction.sh "./$(BIN_RELEASE)"
	@echo "==> Running M14b sc_wav DWARF, unwind byte identity, and GDB checks"
	sh tests/run_m14b_debug.sh "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures"
	@echo "==> Running M14c sc_wav production SIMD disassembly audit"
	sh tests/run_m14c_audit.sh "./$(BIN_RELEASE)"
	@echo "==> Running M15a scalar loop hardening and trap parity"
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests" --m15a
	@echo "==> Running M15b and M15c narrow PCM disassembly, differential and trap checks"
	./$(TEST_DIR)/run_m13_tests "./$(BIN_RELEASE)" "./$(TEST_DIR)/run_m9a_tests" --m15b

$(TEST_DIR)/bench_suite: tests/bench/bench_suite.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $<

bench: $(BIN_RELEASE) $(TEST_DIR)/bench_suite
	./$(TEST_DIR)/bench_suite

$(TEST_DIR)/bench_sc_wav: tests/bench/sc_wav_pairs.c $(OBJ_REL_DIR)/backend/sha256.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

bench-sc-wav: $(BIN_RELEASE) $(TEST_DIR)/m14a_wave_fixtures $(TEST_DIR)/bench_sc_wav
	sh tests/bench/run_sc_wav.sh "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures" "./$(TEST_DIR)/bench_sc_wav"

$(TEST_DIR)/fuzz_m3: tests/fuzz_m3.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@ $^

fuzz: $(TEST_DIR)/fuzz_m3
	@dir=$$(mktemp -d "$(BUILD_DIR)/fuzz-missing.XXXXXX") || exit 1; \
	out=$$(cd "$$dir" && "$(CURDIR)/$(TEST_DIR)/fuzz_m3" 2>&1) && rc=0 || rc=$$?; \
	rmdir "$$dir"; \
	if [ $$rc -ne 1 ] || ! printf '%s\n' "$$out" | grep -Fq 'FAIL [fuzz corpus] cannot open tests/pass'; then \
		printf 'FAIL: fuzz harness accepted a missing corpus or failed unexpectedly (exit %s)\n%s\n' "$$rc" "$$out"; exit 1; \
	fi
	@echo "==> Running Fil-C compiler fuzz harness (per-target front end and native encoding; SC_FUZZ_ITERS defaults to 2000)"
	./$(TEST_DIR)/fuzz_m3

fuzz-replay: $(TEST_DIR)/fuzz_m3 $(NATIVE_COVERAGE_OBJECTS)
	./$(TEST_DIR)/fuzz_m3 --replay "$(SC_FUZZ_REPLAY)" "$(NATIVE_COVERAGE_DIR)"

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
