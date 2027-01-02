# Safe C23 Compiler — Deterministic Fil-C Build System
#
# All compiler binaries and test artifacts are built into build/ (never /tmp,
# which may be mounted noexec).

# No implicit host compilation or linking, including remake of makefiles.
override MAKEFLAGS += -rR
.SUFFIXES:
ifneq ($(origin CC),default)
ifneq ($(origin CC),undefined)
ifneq ($(value CC),/opt/fil/bin/filcc)
$(error Fil-C policy: invalid CC)
endif
endif
endif
override CC := /opt/fil/bin/filcc
FILCC ?= /opt/fil/bin/filcc
ifneq ($(value FILCC),/opt/fil/bin/filcc)
$(error Fil-C policy: invalid FILCC)
endif
override FILCC := /opt/fil/bin/filcc
export FILCC
export CC
$(foreach v,STD WARN INC HOST_DEBUG CFLAGS_RELEASE CFLAGS_DEBUG VERIFY_FLAGS ARENA_C_FLAGS ARENA_C_CODEGEN \
	STORAGE_DIR STORAGE_INPUTS STORAGE_OUTPUTS STORAGE_PARTS STORAGE_OBJS STORAGE_HOSTS STORAGE_UNITS \
	BUILD_DIR SELFHOST_DIR BIN_STAGE0 OBJ_REL_DIR OBJ_DBG_DIR COMMON_SRCS COMPILER_SRCS \
	STAGE0_TWINS STAGE0_SRCS STAGE0_OBJS REL_OBJS DBG_OBJS COMMON_REL_OBJS LIB_REL_OBJS \
	SELFHOST_HOSTS SELFHOST_HEADERS SELFHOST_UNITS EMIT_SELFHOST BITSET_UNITS EXITS_UNITS GD17_ROWS GD17_UNITS GD19_INPUTS,$(if $(filter-out undefined,$(origin $(v))),$(error Fil-C policy: externally set $(v))))
ifneq ($(shell test -x /opt/fil/bin/filcc && echo ok),ok)
$(error Fil-C policy: missing or unrecognized driver)
endif
override FILC_ID := $(shell /opt/fil/bin/filcc --version)
ifeq ($(and $(findstring Fil-C 0.687,$(FILC_ID)),$(or $(findstring 36f07a2f8f8141b3488d7ca20a680fd629886eeb,$(FILC_ID)),$(findstring e7947f079c976fb167108f7407c20240bca0ca89,$(FILC_ID)))),)
$(error Fil-C policy: incompatible revision ($(FILC_ID)))
endif
$(info Fil-C policy: $(FILCC) $(FILC_ID))

PREFIX ?= /usr/local
DESTDIR ?=
DIST_REV ?= HEAD
# Respect a supplied epoch. Source archives have no Git metadata and may
# have been unpacked inside an unrelated checkout.
ifeq ($(origin SOURCE_DATE_EPOCH),undefined)
export SOURCE_DATE_EPOCH := $(or $(if $(wildcard .git),$(shell git log -1 --format=%ct 2>/dev/null)),0)
endif

STD   := -std=c23
WARN  := -Wall -Wextra -Werror -Wdate-time
BUILD_DIR := build
SELFHOST_DIR := $(BUILD_DIR)/selfhost
INC   := -Isrc -Iinclude -I$(SELFHOST_DIR)

# Normalize absolute filenames in debug records and source macros.
override HOST_MAPS := -ffile-prefix-map="$(CURDIR)"=. -fdebug-prefix-map="$(CURDIR)"=.
override HOST_MACRO_MAP := -fmacro-prefix-map="$(CURDIR)"=.
HOST_DEBUG := -g -fdebug-compilation-dir=. $(HOST_MAPS) $(HOST_MACRO_MAP)
CFLAGS_RELEASE := $(STD) -O2 $(HOST_DEBUG) $(WARN) $(INC) -MMD -MP
CFLAGS_DEBUG   := $(STD) -O0 $(HOST_DEBUG) -fno-inline $(WARN) $(INC) -MMD -MP

# Fil-C diagnoses preprocessor-only options as unused on .i inputs.
override CPP_ONLY := -MMD -MP -I% -D% -U% -fmacro-prefix-map=%

OBJ_REL_DIR := $(BUILD_DIR)/obj-release
OBJ_DBG_DIR := $(BUILD_DIR)/obj-debug
TEST_DIR    := $(BUILD_DIR)/tests
NATIVE_COVERAGE_DIR := $(BUILD_DIR)/native-coverage
NATIVE_COVERAGE_TARGETS := x86_64-linux-gnu aarch64-linux-gnu x86_64-windows-msvc
NATIVE_COVERAGE_OBJECTS := $(foreach target,$(NATIVE_COVERAGE_TARGETS),$(addprefix $(NATIVE_COVERAGE_DIR)/$(target)/,entry.o entry_data.o alloc.o))
SC_FUZZ_REPLAY ?= $(BUILD_DIR)/m6c-baseline

BIN_RELEASE := $(BUILD_DIR)/safec23
BIN_DEBUG   := $(BUILD_DIR)/safec23-debug
BIN_STAGE0  := $(BUILD_DIR)/safec23-stage0

COMMON_SRCS := \
	src/common/arena_host.c \
	src/common/intern_host.c \
	src/common/span_host.c \
	src/common/diag_host.c \
	src/common/diag_codes.c \
	src/common/bitset_host.c \
	src/common/target_host.c

FRONT_SRCS := \
	src/front/lex_host.c \
	src/front/pp_host.c \
	src/front/pp_eval_host.c \
	src/front/pp_expand_host.c \
	src/front/parse_host.c

SEMA_SRCS := \
	src/sema/layout_host.c \
	src/sema/builtins.c \
	src/sema/ast_query_host.c \
	src/sema/checks_host.c \
	src/sema/exits_host.c \
	src/sema/ctype_host.c \
	src/sema/typeck_host.c

MIR_SRCS := \
	src/mir/lower_host.c

CHECK_SRCS := \
	src/check/moveck.c \
	src/check/borrowck.c \
	src/check/regionck.c \
	src/check/flowck_host.c \
	src/check/vrp.c \
	src/check/threadck.c \
	src/check/lockck_host.c

CODEGEN_SRCS := \
	src/codegen/emit_c23.c

BACKEND_SRCS := \
	src/backend/abi.c \
	src/backend/native_storage.c \
	src/backend/lir.c \
	src/backend/lir_builtins.c \
	src/backend/lir_op.c \
	src/backend/lir_loops.c \
	src/backend/vector.c \
	src/backend/cfg.c \
	src/backend/loop.c \
	src/backend/inline.c \
	src/backend/opt.c \
	src/backend/select_aarch64.c \
	src/backend/regalloc.c \
	src/backend/native.c \
	src/backend/codeobj.c \
	src/backend/enc_driver.c \
	src/backend/enc_x86_64.c \
	src/backend/enc_aarch64.c \
	src/backend/cfi.c \
	src/backend/dwarf.c \
	src/backend/sha256.c \
	src/backend/link_elf.c \
	src/backend/link_pe.c \
	src/backend/link_macho.c \
	src/backend/link_obj.c

DRIVER_SRCS := \
	src/driver/frontend.c \
	src/driver/options.c \
	src/driver/review.c \
	src/driver/cbackend.c \
	src/driver/output.c \
	src/driver/build.c \
	src/driver/library.c

PKG_SRCS := \
	src/pkg/toml.c \
	src/pkg/semver.c \
	src/pkg/index.c \
	src/pkg/manifest.c \
	src/pkg/cache.c \
	src/pkg/fetch.c \
	src/pkg/resolve.c \
	src/pkg/lockfile.c \
	src/pkg/graph.c \
	src/pkg/pack.c \
	src/pkg/registry.c \
	src/pkg/pkg.c

TOOLS_SRCS := \
	src/tools/bindgen.c

COMPILER_SRCS := $(COMMON_SRCS) $(FRONT_SRCS) $(SEMA_SRCS) $(MIR_SRCS) $(CHECK_SRCS) $(CODEGEN_SRCS) $(BACKEND_SRCS) $(TOOLS_SRCS) $(DRIVER_SRCS) $(PKG_SRCS) src/main.c

# Compiler modules written in Safe C23, one word each: the C file that includes the module's
# header. src/DIR/NAME.c or src/DIR/NAME_host.c goes with src/DIR/NAME.sc, which stage 0 emits
# as NAME_sc.c and NAME_sc.h. A NAME_host.c is not in stage 0, which has src/DIR/NAME.c. The
# list that must also have a new module is MODULES in tests/selfhost_wf_test.c, and
# verification/filc_policy.c keeps its own to check this one.
SELFHOST_HOSTS := pkg/semver backend/sha256 pkg/toml pkg/index pkg/resolve common/target_host common/bitset_host front/lex_host front/pp_eval_host front/pp_expand_host common/span_host common/diag_host front/pp_host front/parse_host sema/layout_host sema/ctype_host sema/ast_query_host sema/checks_host sema/exits_host sema/typeck_host mir/lower_host check/flowck_host check/lockck_host
SELFHOST_UNITS := $(patsubst %,%_sc,$(notdir $(SELFHOST_HOSTS:_host=)))
SELFHOST_HEADERS = $(SELFHOST_UNITS:%=$(SELFHOST_DIR)/%.h)

# Storage alone shares a checked interface across two partitions.
STORAGE_DIR := $(SELFHOST_DIR)/storage
STORAGE_INPUTS := src/common/arena.sc src/common/intern.sc
STORAGE_PARTS := arena_sc intern_sc
STORAGE_HOSTS := common/arena_host common/intern_host
STORAGE_OUTPUTS := $(addprefix $(STORAGE_DIR)/,selfhost_types.h selfhost_internal.h $(STORAGE_PARTS:%=%.h) $(STORAGE_PARTS:%=%.c))
STORAGE_OBJS := $(STORAGE_PARTS:%=$(OBJ_REL_DIR)/selfhost/storage/%.o)
STORAGE_UNITS := $(STORAGE_HOSTS:%=$(OBJ_REL_DIR)/%.i) $(STORAGE_OBJS:.o=.i)

REL_OBJS := $(patsubst src/%.c,$(OBJ_REL_DIR)/%.o,$(COMPILER_SRCS)) $(SELFHOST_UNITS:%=$(OBJ_REL_DIR)/selfhost/%.o) $(STORAGE_OBJS)
DBG_OBJS := $(patsubst src/%.c,$(OBJ_DBG_DIR)/%.o,$(COMPILER_SRCS)) $(SELFHOST_UNITS:%=$(OBJ_DBG_DIR)/selfhost/%.o) $(STORAGE_PARTS:%=$(OBJ_DBG_DIR)/selfhost/storage/%.o)
# The target table: target_host.c over target.sc.
TARGET_OBJS := $(OBJ_REL_DIR)/common/target_host.o $(OBJ_REL_DIR)/selfhost/target_sc.o
COMMON_REL_OBJS := $(patsubst src/%.c,$(OBJ_REL_DIR)/%.o,$(COMMON_SRCS)) $(OBJ_REL_DIR)/selfhost/bitset_sc.o $(OBJ_REL_DIR)/selfhost/target_sc.o $(OBJ_REL_DIR)/selfhost/span_sc.o $(OBJ_REL_DIR)/selfhost/diag_sc.o $(STORAGE_OBJS)
LIB_REL_OBJS := $(filter-out $(OBJ_REL_DIR)/main.o,$(REL_OBJS))

# SHA-256 for the tools that do not link the whole compiler.
SHA256_OBJS := $(OBJ_REL_DIR)/backend/sha256.o $(OBJ_REL_DIR)/selfhost/sha256_sc.o

# The bootstrap compiler: the C23 sources behind `emit-c --lib`, without src/pkg and
# src/backend. It cannot link the modules it is about to emit, so each NAME_host.c is
# replaced by the C23 module NAME.c, which build/safec23 does not link.
STAGE0_TWINS := $(patsubst %_host,src/%.c,$(filter %_host,$(SELFHOST_HOSTS))) src/common/arena.c src/common/intern.c
STAGE0_SRCS := $(patsubst %_host.c,%.c,$(COMMON_SRCS) $(FRONT_SRCS) $(SEMA_SRCS) $(MIR_SRCS) $(CHECK_SRCS)) $(CODEGEN_SRCS) \
	src/driver/frontend.c src/driver/options.c src/driver/output.c src/driver/library.c src/stage0.c
STAGE0_OBJS := $(patsubst src/%.c,$(OBJ_REL_DIR)/%.o,$(STAGE0_SRCS))
DEPS := $(sort $(REL_OBJS:.o=.d) $(DBG_OBJS:.o=.d) $(STAGE0_OBJS:.o=.d))
DEPS += $(OBJ_REL_DIR)/common/union_find.d

# What the proofs of the bit sets read: the two units that are linked, and stage 0's
# bitset.c, which they must refuse.
BITSET_UNITS := $(OBJ_REL_DIR)/selfhost/bitset_sc.i $(OBJ_REL_DIR)/common/bitset_host.i $(OBJ_REL_DIR)/common/bitset.i
EXITS_UNITS := $(OBJ_REL_DIR)/selfhost/exits_sc.i $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/exits.i

.PHONY: all release debug install dist test safety-test bench bench-sc-wav bench-sc-img bench-sc-pack fuzz fuzz-runtime fuzz-replay pre-tag spec-limits release-facts check-release verify-release codegen-identity clean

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

$(BUILD_DIR)/package: tools/package.c $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

# Release record written by `make dist`: build/safec23-<commit>.release.
RELEASE_RECORD ?= $(BUILD_DIR)/safec23-$(shell git rev-parse --verify --quiet $(DIST_REV)^{commit} 2>/dev/null).release

$(BUILD_DIR)/release: tools/release.c $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

# Markdown commit, archive, and SHA-256 lines for the release notes and both wikis.
release-facts: $(BUILD_DIR)/release
	./$(BUILD_DIR)/release facts "$(RELEASE_RECORD)"

# Build the archive intended for publication and compare its banners with its tag.
check-release: private export DIST_REV := $(DIST_REV)
check-release: $(BUILD_DIR)/release
	@set -eu; \
	if ! printf '%s\n' "$$DIST_REV" | grep -Eq '^v[0-9]+\.[0-9]+\.[0-9]+$$'; then \
		printf '%s\n' 'check-release requires DIST_REV=vMAJOR.MINOR.PATCH' >&2; exit 2; \
	fi; \
	commit=$$(git rev-parse --verify "refs/tags/$$DIST_REV^{commit}"); \
	base="$(BUILD_DIR)/safec23-$$commit"; \
	./$(BUILD_DIR)/release facts "$$base.release"; \
	work=$$(mktemp -d "$(BUILD_DIR)/check-release.XXXXXX"); \
	trap 'rm -rf -- "$$work"' EXIT; \
	tar -xzf "$$base.tar.gz" -C "$$work" --strip-components=1; \
	$(MAKE) -C "$$work" BUILD_DIR=build release; \
	expected="safec23 $${DIST_REV#v} "; \
	for flag in --version -V --help; do \
		output=$$("$$work/build/safec23" "$$flag"); \
		banner=$$(printf '%s\n' "$$output" | sed -n '1p'); \
		case "$$banner" in \
			"$$expected"*) ;; \
			*) printf 'FAIL %s %s: expected %s, got %s\n' "$$DIST_REV" "$$flag" "$$expected" "$$banner" >&2; exit 1 ;; \
		esac; \
	done; \
	printf 'PASS %s archive banners match for --version, -V, and --help\n' "$$DIST_REV"

# RELEASE_URLS: one entry per host, either a base URL serving both assets or
# ARCHIVE_URL,CHECKSUM_URL when the host stores each upload separately (GitLab).
verify-release: $(BUILD_DIR)/release
	@test -n "$(RELEASE_URLS)" || { echo "usage: make verify-release RELEASE_URLS='<github-asset-base> <gitlab-archive-url>,<gitlab-checksum-url>'" >&2; exit 2; }
	./$(BUILD_DIR)/release verify "$(RELEASE_RECORD)" $(RELEASE_URLS)

$(BIN_RELEASE): $(REL_OBJS) Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.o,$^) && mv -f $@.new.$$$$ $@

$(BIN_DEBUG): $(DBG_OBJS) Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -o $@.new.$$$$ $(filter %.o,$^) && mv -f $@.new.$$$$ $@

# Stage 0 is linked from C23 sources only and emits the Safe C23 modules that
# every other compiler binary links. A generated unit reaches its final path only
# complete, with its header.
$(BIN_STAGE0): $(STAGE0_OBJS) Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.o,$^) && mv -f $@.new.$$$$ $@

EMIT_SELFHOST = new=$(SELFHOST_DIR)/new.$$$$ && mkdir -p $$new && ./$(BIN_STAGE0) emit-c --lib --lib-header=$$new/$*_sc.h -o $$new/$*_sc.c $< && mv -f $$new/$*_sc.h $$new/$*_sc.c $(SELFHOST_DIR)/ && rmdir $$new

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/pkg/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/backend/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/common/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/front/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/sema/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/mir/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

$(SELFHOST_DIR)/%_sc.c $(SELFHOST_DIR)/%_sc.h: src/check/%.sc $(BIN_STAGE0)
	$(EMIT_SELFHOST)

# One writer, including on a partial deletion. Re-stat each output after
# the stamp recipe. The emitter preserves mtimes for identical contents.
ifneq ($(words $(wildcard $(STORAGE_OUTPUTS))),$(words $(STORAGE_OUTPUTS)))
.PHONY: force-storage
$(STORAGE_DIR)/.generated: force-storage
endif
$(STORAGE_DIR)/.generated: $(BIN_STAGE0) $(STORAGE_INPUTS) src/common/storage_api.h src/common/storage.exports Makefile
	@mkdir -p $(STORAGE_DIR)
	@rm -f $@
	./$(BIN_STAGE0) emit-c --lib --lib-root=. --lib-exports=src/common/storage.exports --lib-split=$(STORAGE_DIR) $(STORAGE_INPUTS)
	@for file in $(STORAGE_OUTPUTS); do test -s "$$file" || exit 1; done
	@touch $@

$(STORAGE_OUTPUTS): $(STORAGE_DIR)/.generated ;

$(STORAGE_HOSTS:%=$(OBJ_REL_DIR)/%.i): $(OBJ_REL_DIR)/%.i: src/%.c Makefile | $(STORAGE_OUTPUTS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -I$(STORAGE_DIR) -MF $(@:.i=.d) -MT $@ -E $< -o $@

$(STORAGE_OBJS:.o=.i): $(OBJ_REL_DIR)/selfhost/storage/%.i: $(STORAGE_DIR)/%.c Makefile | $(STORAGE_OUTPUTS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -fwrapv -fvisibility=hidden -Istdlib -MF $(@:.i=.d) -MT $@ -E $< -o $@

$(STORAGE_HOSTS:%=$(OBJ_REL_DIR)/%.o): %.o: %.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -c -o $@ $<

$(STORAGE_OBJS): %.o: %.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -fwrapv -fvisibility=hidden -c -o $@ $<

$(STORAGE_HOSTS:%=$(OBJ_DBG_DIR)/%.o): $(OBJ_DBG_DIR)/%.o: src/%.c Makefile | $(STORAGE_OUTPUTS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -I$(STORAGE_DIR) -c -o $@ $<

$(STORAGE_PARTS:%=$(OBJ_DBG_DIR)/selfhost/storage/%.o): $(OBJ_DBG_DIR)/selfhost/storage/%.o: $(STORAGE_DIR)/%.c Makefile | $(STORAGE_OUTPUTS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -fwrapv -fvisibility=hidden -Istdlib -c -o $@ $<

# Kept: the fixed-point gate compares them with what the finished compiler emits.
.SECONDARY: $(SELFHOST_UNITS:%=$(SELFHOST_DIR)/%.c) $(SELFHOST_HEADERS)

# The headers must exist before the first compile. After it, the .d files say which object
# needs which header.
$(SELFHOST_HOSTS:%=$(OBJ_REL_DIR)/%.o) $(SELFHOST_HOSTS:%=$(OBJ_DBG_DIR)/%.o) $(OBJ_REL_DIR)/common/bitset_host.i $(OBJ_REL_DIR)/front/parse_host.i $(OBJ_REL_DIR)/sema/ctype_host.i $(OBJ_REL_DIR)/sema/ast_query_host.i $(OBJ_REL_DIR)/sema/checks_host.i $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/mir/lower_host.i: | $(SELFHOST_HEADERS)

$(OBJ_REL_DIR)/selfhost/%.o: $(SELFHOST_DIR)/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -fwrapv -Istdlib -c -o $@ $<

# The proofs of the bit sets read this unit and common/bitset_host.i, so both objects
# are compiled from those files.
$(OBJ_REL_DIR)/selfhost/bitset_sc.i: $(SELFHOST_DIR)/bitset_sc.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -fwrapv -Istdlib -MF $(@:.i=.d) -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/selfhost/bitset_sc.o: $(OBJ_REL_DIR)/selfhost/bitset_sc.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -fwrapv -c -o $@ $<

$(OBJ_REL_DIR)/selfhost/exits_sc.i: $(SELFHOST_DIR)/exits_sc.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -fwrapv -Istdlib -MF $(@:.i=.d) -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/selfhost/exits_sc.o: $(OBJ_REL_DIR)/selfhost/exits_sc.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -fwrapv -c -o $@ $<

$(OBJ_DBG_DIR)/selfhost/%.o: $(SELFHOST_DIR)/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -fwrapv -Istdlib -c -o $@ $<

$(OBJ_REL_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -c -o $@ $<

$(OBJ_DBG_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -c -o $@ $<

$(OBJ_REL_DIR)/backend/native_storage.i: src/backend/native_storage.c src/backend/native_storage.h
	@mkdir -p $(dir $@)
	$(FILCC) $(filter-out -MMD -MP,$(CFLAGS_RELEASE)) -E -P $< -o $@

$(OBJ_REL_DIR)/backend/native_storage.o: $(OBJ_REL_DIR)/backend/native_storage.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -c -o $@ $<

# Preprocess the actual lowering subject and keep its header dependencies.
$(OBJ_REL_DIR)/backend/lir.i: src/backend/lir.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/backend/lir.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/backend/lir.o: $(OBJ_REL_DIR)/backend/lir.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -c -o $@ $<

$(OBJ_REL_DIR)/check/regionck.i: src/check/regionck.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/check/regionck.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/check/regionck.o: $(OBJ_REL_DIR)/check/regionck.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -c -o $@ $<

$(OBJ_REL_DIR)/mir/lower.i: src/mir/lower.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/mir/lower.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/mir/lower.o: $(OBJ_REL_DIR)/mir/lower.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -c -o $@ $<

# These are also the actual release compiler inputs consumed by the cleanup
# source rules. Keep the preprocessing header dependencies.
$(OBJ_REL_DIR)/sema/exits.i: src/sema/exits.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/sema/exits.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/check/moveck.i: src/check/moveck.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/check/moveck.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/check/borrowck.i: src/check/borrowck.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/check/borrowck.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/sema/typeck.i: src/sema/typeck.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/sema/typeck.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/codegen/emit_c23.i: src/codegen/emit_c23.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(OBJ_REL_DIR)/codegen/emit_c23.d -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/common/span.i $(OBJ_REL_DIR)/common/diag.i $(OBJ_REL_DIR)/front/lex.i $(OBJ_REL_DIR)/front/pp.i $(OBJ_REL_DIR)/tools/bindgen.i $(OBJ_REL_DIR)/driver/frontend.i $(OBJ_REL_DIR)/common/arena.i $(OBJ_REL_DIR)/sema/checks_host.i $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/common/bitset.i $(OBJ_REL_DIR)/common/bitset_host.i $(OBJ_REL_DIR)/front/parse.i $(OBJ_REL_DIR)/front/parse_host.i $(OBJ_REL_DIR)/common/intern.i $(OBJ_REL_DIR)/sema/ast_query_host.i $(OBJ_REL_DIR)/sema/ctype_host.i: $(OBJ_REL_DIR)/%.i: src/%.c Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -MF $(@:.i=.d) -MT $@ -E $< -o $@

$(OBJ_REL_DIR)/common/span.o $(OBJ_REL_DIR)/common/diag.o $(OBJ_REL_DIR)/front/lex.o $(OBJ_REL_DIR)/front/pp.o $(OBJ_REL_DIR)/tools/bindgen.o $(OBJ_REL_DIR)/driver/frontend.o $(OBJ_REL_DIR)/common/arena.o $(OBJ_REL_DIR)/sema/checks_host.o $(OBJ_REL_DIR)/sema/exits_host.o $(OBJ_REL_DIR)/sema/typeck_host.o $(OBJ_REL_DIR)/mir/lower_host.o $(OBJ_REL_DIR)/common/bitset.o $(OBJ_REL_DIR)/common/bitset_host.o $(OBJ_REL_DIR)/front/parse.o $(OBJ_REL_DIR)/front/parse_host.o $(OBJ_REL_DIR)/common/intern.o $(OBJ_REL_DIR)/sema/exits.o $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o $(OBJ_REL_DIR)/sema/typeck.o $(OBJ_REL_DIR)/codegen/emit_c23.o $(OBJ_REL_DIR)/sema/ast_query_host.o $(OBJ_REL_DIR)/sema/ctype_host.o: $(OBJ_REL_DIR)/%.o: $(OBJ_REL_DIR)/%.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(CFLAGS_RELEASE)) -c -o $@ $<

# ---------------------------------------------------------------------------
# Test targets (unit + Fil-C C23 smoke + Fil-C OOB oracle + M1 end-to-end)
# ---------------------------------------------------------------------------
$(TEST_DIR)/m0_common_test: tests/m0_common_test.c $(COMMON_REL_OBJS) $(OBJ_REL_DIR)/common/union_find.o Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/m1_5_target_layout_test: tests/m1_5_target_layout_test.c $(TARGET_OBJS) $(OBJ_REL_DIR)/sema/layout_host.o $(OBJ_REL_DIR)/selfhost/layout_sc.o $(OBJ_REL_DIR)/backend/abi.o $(OBJ_REL_DIR)/backend/native_storage.o $(STORAGE_UNITS:.i=.o) Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/smoke_c23: tests/filc_oracle/smoke_c23.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/oob_panic: tests/filc_oracle/oob_panic.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m1_tests: tests/run_m1_tests.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

NATIVE_HARNESS := tests/native_harness.c tests/native_harness.h tests/test_process.c tests/test_process.h $(SHA256_OBJS)

$(TEST_DIR)/run_m4_tests: tests/run_m4_tests.c $(NATIVE_HARNESS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m5a_abi_tests: tests/run_m5a_abi_tests.c $(NATIVE_HARNESS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m5b_bitfield_tests: tests/run_m5b_bitfield_tests.c $(NATIVE_HARNESS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m5d_stress_tests: tests/run_m5d_stress_tests.c $(NATIVE_HARNESS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m5c_audit_tests: tests/run_m5c_audit_tests.c $(NATIVE_HARNESS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m9a_tests: tests/run_m9a_tests.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m10a_tests: tests/run_m10a_tests.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m11a_locations: tests/run_m11a_locations.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/run_m13_tests: tests/run_m13_tests.c tests/test_process.c tests/m13c/inspect.c tests/m13c/harness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -ffp-contract=off -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/m14a_wave_fixtures: tests/m14a/fixtures.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

WORKFLOW_SRCS := tests/filcc_workflows.c tests/test_plan.c tests/test_process.c tests/filcc_io.c tests/filcc_image.c tests/filcc_pack.c tests/filcc_simd.c tests/m19/macho.c \
                 tests/filcc_inspector.c tests/filcc_lifetime.c tests/filcc_types.c tests/filcc_expressions.c tests/filcc_temporaries.c tests/filcc_debug.c tests/filcc_audit.c

$(TEST_DIR)/filcc_workflows: $(WORKFLOW_SRCS) tests/filcc_workflows.h tests/m13c/harness.h tests/lifetime_cases.inc tools/sc_pack/format.h $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(NATIVE_COVERAGE_OBJECTS):
	@echo "UNSUPPORTED missing retained foreign object $@" >&2
	@exit 2

test bench pre-tag: export SC_BACKEND_WERROR := 1

# The tests that ask the front end about a program in memory: test_check over test_process.
CHECK_HARNESS := tests/test_check.c tests/test_check.h tests/test_process.c tests/test_process.h

$(TEST_DIR)/ast_query_test: tests/ast_query_test.c tests/test_process.c tests/test_process.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/diag_codes_test: tests/diag_codes_test.c $(CHECK_HARNESS) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/builtins_test: tests/builtins_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/pp_wf_test: tests/pp_wf_test.c src/front/pp_host.c $(SELFHOST_DIR)/pp_sc.h src/front/pp_eval.h src/front/pp_expand.h src/front/pp_expand_host.h $(filter-out $(OBJ_REL_DIR)/front/pp_host.o,$(LIB_REL_OBJS))
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$(filter-out src/front/pp_host.c,$^)) && mv -f $@.new.$$$$ $@

.PHONY: pp-wf-test
pp-wf-test: $(TEST_DIR)/pp_wf_test
	./$(TEST_DIR)/pp_wf_test

$(TEST_DIR)/parse_wf_test: tests/parse_wf_test.c src/front/parse_host.c $(SELFHOST_DIR)/parse_sc.h $(filter-out $(OBJ_REL_DIR)/front/parse_host.o,$(LIB_REL_OBJS))
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$(filter-out src/front/parse_host.c,$^)) && mv -f $@.new.$$$$ $@

.PHONY: parse-wf-test
parse-wf-test: $(TEST_DIR)/parse_wf_test
	./$(TEST_DIR)/parse_wf_test

$(TEST_DIR)/thread_wf_test: tests/thread_wf_test.c tests/reference_cases.inc $(CHECK_HARNESS) stdlib/sync.h include/safec23.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -Istdlib -pthread -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: thread-wf-test
thread-wf-test: $(BIN_RELEASE) $(TEST_DIR)/thread_wf_test
	./$(TEST_DIR)/thread_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/builtins_wf_test: tests/builtins_wf_test.c $(CHECK_HARNESS) include/safec23.h stdlib/sync.h stdlib/vec.h stdlib/slice.h stdlib/str.h stdlib/arena.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -Istdlib -pthread -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: builtins-wf-test
builtins-wf-test: $(BIN_RELEASE) $(TEST_DIR)/builtins_wf_test
	./$(TEST_DIR)/builtins_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/opt_wf_test: tests/opt_wf_test.c tests/test_process.c tests/test_process.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: opt-wf-test
opt-wf-test: $(BIN_RELEASE) $(TEST_DIR)/opt_wf_test
	./$(TEST_DIR)/opt_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/intern_wf_test: tests/intern_wf_test.c src/common/intern.c src/common/intern.h src/common/intern_host.c $(STORAGE_UNITS:.i=.o) Makefile
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -I$(STORAGE_DIR) -o $@.new.$$$$ $< $(filter %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: intern-wf-test
intern-wf-test: $(TEST_DIR)/intern_wf_test
	./$(TEST_DIR)/intern_wf_test

$(TEST_DIR)/runtime_contract_test: tests/runtime_contract_test.c tests/runtime_contract_faults.c tests/test_process.c tests/test_process.h include/safec23.h stdlib/arena.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

.PHONY: runtime-contract-test
runtime-contract-test: $(BIN_RELEASE) $(TEST_DIR)/runtime_contract_test
	./$(TEST_DIR)/runtime_contract_test ./$(BIN_RELEASE)

$(TEST_DIR)/arena_exit_wf_test: tests/arena_exit_wf_test.c $(CHECK_HARNESS) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: arena-exit-wf-test
arena-exit-wf-test: $(BIN_RELEASE) $(TEST_DIR)/arena_exit_wf_test
	./$(TEST_DIR)/arena_exit_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/multi_tu_wf_test: tests/multi_tu_wf_test.c $(CHECK_HARNESS) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: multi-tu-wf-test
multi-tu-wf-test: $(BIN_RELEASE) $(TEST_DIR)/multi_tu_wf_test
	./$(TEST_DIR)/multi_tu_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/pkg_wf_test: tests/pkg_wf_test.c tests/test_process.c tests/test_process.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: pkg-wf-test
pkg-wf-test: $(BIN_RELEASE) $(TEST_DIR)/pkg_wf_test
	./$(TEST_DIR)/pkg_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/selfhost_wf_test: $(wildcard tests/selfhost_*.c tests/selfhost_*.h src/common/*.h src/front/*.h src/sema/*.h src/mir/*.h src/check/*.h) $(STAGE0_TWINS) src/front/pp.c tests/test_process.c tests/test_process.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -o $@.new.$$$$ $(filter tests/%.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: selfhost-wf-test
selfhost-wf-test: $(BIN_RELEASE) $(TEST_DIR)/selfhost_wf_test
	./$(TEST_DIR)/selfhost_wf_test ./$(BIN_RELEASE)

$(TEST_DIR)/ctype_test: tests/ctype_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/loop_facts_test: tests/loop_facts_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/drop_overwrite_test: tests/drop_overwrite_test.c $(CHECK_HARNESS) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/lookahead_proof_test: tests/lookahead_proof_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/drop_glue_test: tests/drop_glue_test.c $(CHECK_HARNESS) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/select_test: tests/select_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/lir_values_test: tests/lir_values_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/exits_test: tests/exits_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/driver_test: tests/driver_test.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/test_check_test: tests/test_check_test.c $(CHECK_HARNESS) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/test_process_test: tests/test_process_test.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/lir_op_test: tests/lir_op_test.c $(OBJ_REL_DIR)/backend/lir_op.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

$(TEST_DIR)/spec_limits: tests/spec_limits.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

spec-limits: $(TEST_DIR)/spec_limits
	./$(TEST_DIR)/spec_limits docs/SPEC.md src tools

$(TEST_DIR)/no_unsafe: tests/no_unsafe.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/review_test: tests/review_test.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/runtime_fuzz: tests/runtime_fuzz.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/io_extent_test: tests/io_extent_test.c tests/test_process.c tests/test_process.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/static_init_wf_test: tests/static_init_wf_test.c tests/test_process.c tests/test_process.h
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -Itests -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

.PHONY: static-init-wf-test
static-init-wf-test: $(BIN_RELEASE) $(TEST_DIR)/static_init_wf_test
	./$(TEST_DIR)/static_init_wf_test ./$(BIN_RELEASE)

SAFETY_TEST_BINS := $(TEST_DIR)/no_unsafe $(TEST_DIR)/review_test $(TEST_DIR)/runtime_fuzz $(TEST_DIR)/io_extent_test \
	$(TEST_DIR)/pp_wf_test $(TEST_DIR)/parse_wf_test $(TEST_DIR)/thread_wf_test $(TEST_DIR)/builtins_wf_test $(TEST_DIR)/opt_wf_test $(TEST_DIR)/intern_wf_test $(TEST_DIR)/runtime_contract_test $(TEST_DIR)/arena_exit_wf_test $(TEST_DIR)/multi_tu_wf_test $(TEST_DIR)/pkg_wf_test $(TEST_DIR)/selfhost_wf_test $(TEST_DIR)/static_init_wf_test

safety-test: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows $(SAFETY_TEST_BINS)
	./$(TEST_DIR)/filcc_workflows suite safety "./$(BIN_RELEASE)" "./$(TEST_DIR)" "$(NATIVE_COVERAGE_DIR)" $(NATIVE_COVERAGE_TARGETS)

# Fast behavioral gate to run before tagging, ahead of the full `make test` matrix.
# It covers the safety audit and regressions that block a release.
pre-tag: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows $(TEST_DIR)/spec_limits $(TEST_DIR)/run_m5c_audit_tests $(SAFETY_TEST_BINS)
	./$(TEST_DIR)/filcc_workflows suite pre-tag "./$(BIN_RELEASE)" "./$(TEST_DIR)" "$(NATIVE_COVERAGE_DIR)" $(NATIVE_COVERAGE_TARGETS)

# Every step of `make safety-test`, `make test`, `make pre-tag` and `make fuzz` is listed in
# tests/test_plan.c; this file builds what they run.
test: $(SAFETY_TEST_BINS)
test: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows $(TEST_DIR)/m0_common_test $(TEST_DIR)/m1_5_target_layout_test $(TEST_DIR)/smoke_c23 $(TEST_DIR)/oob_panic $(TEST_DIR)/run_m1_tests $(TEST_DIR)/run_m4_tests $(TEST_DIR)/run_m5a_abi_tests $(TEST_DIR)/run_m5b_bitfield_tests $(TEST_DIR)/run_m5c_audit_tests $(TEST_DIR)/run_m5d_stress_tests $(TEST_DIR)/run_m9a_tests $(TEST_DIR)/run_m10a_tests $(TEST_DIR)/run_m11a_locations $(TEST_DIR)/run_m13_tests $(TEST_DIR)/m14a_wave_fixtures $(TEST_DIR)/spec_limits $(TEST_DIR)/lir_op_test $(TEST_DIR)/test_process_test $(TEST_DIR)/test_check_test $(TEST_DIR)/driver_test $(TEST_DIR)/ctype_test $(TEST_DIR)/exits_test $(TEST_DIR)/lir_values_test $(TEST_DIR)/select_test $(TEST_DIR)/loop_facts_test $(TEST_DIR)/builtins_test $(TEST_DIR)/diag_codes_test $(TEST_DIR)/ast_query_test $(TEST_DIR)/drop_glue_test $(TEST_DIR)/drop_overwrite_test $(TEST_DIR)/lookahead_proof_test
	./$(TEST_DIR)/filcc_workflows suite test "./$(BIN_RELEASE)" "./$(TEST_DIR)" "$(NATIVE_COVERAGE_DIR)" $(NATIVE_COVERAGE_TARGETS)

$(TEST_DIR)/bench_suite: tests/bench/bench_suite.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

bench: $(BIN_RELEASE) $(TEST_DIR)/bench_suite
	./$(TEST_DIR)/bench_suite

$(TEST_DIR)/bench_sc_wav: tests/bench/sc_wav_pairs.c $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

bench-sc-wav: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows $(TEST_DIR)/m14a_wave_fixtures $(TEST_DIR)/bench_sc_wav
	./$(TEST_DIR)/filcc_workflows wav-bench "./$(BIN_RELEASE)" "./$(TEST_DIR)/m14a_wave_fixtures" "./$(TEST_DIR)/bench_sc_wav"

bench-sc-img: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows
	taskset -c 1 ./$(TEST_DIR)/filcc_workflows img-bench "./$(BIN_RELEASE)"

bench-sc-pack: $(BIN_RELEASE) $(TEST_DIR)/filcc_workflows
	taskset -c 1 ./$(TEST_DIR)/filcc_workflows pack-bench "./$(BIN_RELEASE)"

$(TEST_DIR)/fuzz_m3: tests/fuzz_m3.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $^ && mv -f $@.new.$$$$ $@

fuzz: $(BIN_RELEASE) $(TEST_DIR)/fuzz_m3 $(TEST_DIR)/filcc_workflows $(TEST_DIR)/runtime_fuzz
	./$(TEST_DIR)/filcc_workflows suite fuzz "./$(BIN_RELEASE)" "./$(TEST_DIR)" "$(NATIVE_COVERAGE_DIR)" $(NATIVE_COVERAGE_TARGETS)

SC_RUNTIME_FUZZ_SEED ?= 0
SC_RUNTIME_FUZZ_COUNT ?= 132
SC_RUNTIME_FUZZ_START ?= 0
SC_RUNTIME_FUZZ_SUITE ?= baseline
fuzz-runtime: export SC_RUNTIME_FUZZ_SEED := $(SC_RUNTIME_FUZZ_SEED)
fuzz-runtime: export SC_RUNTIME_FUZZ_COUNT := $(SC_RUNTIME_FUZZ_COUNT)
fuzz-runtime: export SC_RUNTIME_FUZZ_START := $(SC_RUNTIME_FUZZ_START)
fuzz-runtime: export SC_RUNTIME_FUZZ_SUITE := $(SC_RUNTIME_FUZZ_SUITE)
fuzz-runtime: $(BIN_RELEASE) $(TEST_DIR)/runtime_fuzz
	@case "$$SC_RUNTIME_FUZZ_SUITE" in \
		baseline) set -- ;; \
		control-flow) set -- --control-flow ;; \
		lifetime) set -- --lifetime ;; \
		*) printf '%s\n' 'SC_RUNTIME_FUZZ_SUITE must be baseline, control-flow, or lifetime' >&2; exit 2 ;; \
	esac; \
	./$(TEST_DIR)/runtime_fuzz "./$(BIN_RELEASE)" "$$@" "$$SC_RUNTIME_FUZZ_SEED" "$$SC_RUNTIME_FUZZ_COUNT" "$$SC_RUNTIME_FUZZ_START"

fuzz-replay: $(TEST_DIR)/fuzz_m3 $(BIN_RELEASE)
	./$(TEST_DIR)/fuzz_m3 --replay "$(SC_FUZZ_REPLAY)" "$(NATIVE_COVERAGE_DIR)"

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)

# Refactor guard: compare every unit with a saved compiler or build one from a
# Git revision in an isolated source and output directory.
IDENTITY_BASELINE ?= $(BUILD_DIR)/arch/safec23-baseline
IDENTITY_BASELINE_REV ?=

$(TEST_DIR)/codegen_identity: tests/codegen_identity.c
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_RELEASE) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

codegen-identity: private export IDENTITY_BASELINE := $(IDENTITY_BASELINE)
codegen-identity: private export IDENTITY_BASELINE_REV := $(IDENTITY_BASELINE_REV)
codegen-identity: private export FILCC := $(FILCC)
codegen-identity: $(BIN_RELEASE) $(TEST_DIR)/codegen_identity
	@set -eu; \
	if [ -z "$$IDENTITY_BASELINE_REV" ]; then \
		exec "./$(TEST_DIR)/codegen_identity" "$$IDENTITY_BASELINE" "./$(BIN_RELEASE)" "$(BUILD_DIR)/codegen-identity"; \
	fi; \
	baseline=$$(git rev-parse --verify --end-of-options "$$IDENTITY_BASELINE_REV^{commit}"); \
	candidate=$$(git rev-parse --verify HEAD); \
	changes=$$(git status --porcelain); \
	printf 'Codegen baseline: %s\nCodegen candidate: %s%s\n' "$$baseline" "$$candidate" "$${changes:+ (working tree changes)}"; \
	if filcc=$$(command -v "$$FILCC"); then \
		case "$$filcc" in /*) ;; *) filcc="$$PWD/$$filcc";; esac; \
	else \
		filcc=$$FILCC; \
	fi; \
	work=$$(mktemp -d "$(abspath $(BUILD_DIR))/codegen-revision.XXXXXX"); \
	printf 'Codegen work directory: %s\n' "$$work"; \
	git archive --format=tar --output="$$work/source.tar" "$$baseline"; \
	tar -xf "$$work/source.tar" -C "$$work"; \
	rm -- "$$work/source.tar"; \
	MAKEFLAGS= MFLAGS= MAKEOVERRIDES= make -C "$$work" FILCC="$$filcc" release; \
	"./$(TEST_DIR)/codegen_identity" "$$work/build/safec23" "./$(BIN_RELEASE)" "$$work/results"; \
	rm -rf -- "$$work"

# Independent verification executables use the same Fil-C C23 build rules.
.VERIFICATION_PHONY := verify-invariants verify-semantics verify-proofs verify-validator-soundness verify-validator-refinement verify-validator-acceptance verify-backends verify-cross-targets verify-optimizations safety-validation verification-report release-validation prepare-hardware-probes
.PHONY: $(.VERIFICATION_PHONY)

VERIFY_RUNNER := tests/test_process.c tests/test_process.h
VERIFY_FLAGS := $(CFLAGS_RELEASE) -Itests

$(TEST_DIR)/compare_host: verification/compare_host.c $(VERIFY_RUNNER) $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/host_dependencies: verification/host_dependencies.c $(VERIFY_RUNNER) $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/function_inventory: verification/function_inventory.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/reference_validation: verification/reference.c verification/core.h verification/certificate.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/verification_model: verification/model.c verification/core.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/proof_certificates: verification/proof_test.c verification/certificate.c verification/certificate.h verification/core.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/verification_report: verification/report.c $(VERIFY_RUNNER) $(SHA256_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

verify-invariants: $(TEST_DIR)/verification_report spec-limits
	./$(TEST_DIR)/verification_report inventory

verify-semantics: $(TEST_DIR)/verification_model $(TEST_DIR)/core5_validation
	./$(TEST_DIR)/verification_model
	./$(TEST_DIR)/core5_validation

verify-backends: $(BIN_RELEASE) $(BIN_DEBUG) $(TEST_DIR)/reference_validation $(TEST_DIR)/core2_validation $(TEST_DIR)/core3_validation $(TEST_DIR)/core4_validation
	./$(TEST_DIR)/reference_validation ./$(BIN_RELEASE)
	./$(TEST_DIR)/reference_validation ./$(BIN_DEBUG)
	./$(TEST_DIR)/core2_validation ./$(BIN_RELEASE)
	./$(TEST_DIR)/core3_validation ./$(BIN_RELEASE)
	./$(TEST_DIR)/core4_validation ./$(BIN_RELEASE)

# QEMU 11.2 needs guest error logging to emit the target signal message
# checked alongside the trap status and exact output in reference.c.
verify-cross-targets: export QEMU_LOG ?= guest_errors
verify-cross-targets: $(BIN_RELEASE) $(TEST_DIR)/reference_validation $(TEST_DIR)/core4_validation $(TEST_DIR)/packed_layout $(TEST_DIR)/native_alignment $(TEST_DIR)/native_abi
	./$(TEST_DIR)/reference_validation ./$(BIN_RELEASE) --cross
	./$(TEST_DIR)/core4_validation ./$(BIN_RELEASE) --cross
	./$(TEST_DIR)/packed_layout ./$(BIN_RELEASE) --cross
	./$(TEST_DIR)/native_alignment --cross ./$(BIN_RELEASE)
	./$(TEST_DIR)/native_abi --cross

verify-optimizations: $(BIN_RELEASE) $(TEST_DIR)/lir_op_test $(TEST_DIR)/lir_values_test $(TEST_DIR)/select_test $(TEST_DIR)/loop_facts_test $(TEST_DIR)/lookahead_proof_test $(TEST_DIR)/runtime_fuzz $(TEST_DIR)/simd_validation
	./$(TEST_DIR)/lir_op_test
	./$(TEST_DIR)/lir_values_test
	./$(TEST_DIR)/select_test
	./$(TEST_DIR)/loop_facts_test
	./$(TEST_DIR)/lookahead_proof_test
	./$(TEST_DIR)/simd_validation
	./$(TEST_DIR)/runtime_fuzz ./$(BIN_RELEASE) --control-flow 0 48

safety-validation: verification-report

verification-report: $(TEST_DIR)/verification_report
	+./$(TEST_DIR)/verification_report run "$(FILCC)"

release-validation: $(TEST_DIR)/verification_report
	+./$(TEST_DIR)/verification_report release "$(FILCC)"

$(TEST_DIR)/simd_validation: verification/simd.c $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

.PHONY: verify-vector-targets

verify-vector-targets: $(TEST_DIR)/simd_validation
	./$(TEST_DIR)/simd_validation --extended

$(TEST_DIR)/check_refinement: verification/check_refinement.c verification/refinement.c verification/refinement.h verification/certificate.c verification/certificate.h verification/core.h verification/evidence.c verification/evidence.h $(SHA256_OBJS) verification/lir_witness.c verification/lir_witness.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/produce_refinement: verification/produce_refinement.c verification/refinement.h verification/core.h $(VERIFY_RUNNER) $(LIB_REL_OBJS) verification/evidence.c verification/evidence.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

# Exercise the private transfer and glue constructors in a separate test.
OWNERSHIP_UNITS := check/borrowck check/regionck check/moveck sema/typeck_host
$(TEST_DIR)/ownership_test: verification/ownership_test.c verification/borrow_decisions.h verification/authority_rules.h verification/frame_reference.h verification/semantic_rules.h verification/lifetime_production.h verification/lifetime_model.h verification/lifetime_cfg.h $(addprefix src/,$(addsuffix .c,$(OWNERSHIP_UNITS))) $(LIB_REL_OBJS) verification/storage_collect.h verification/origin_collect.h verification/root_collect.h verification/call_collect.h verification/surviving_collect.h verification/scaling_model.h verification/validated_closure.h verification/summary_scaling.h | $(SELFHOST_HEADERS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter-out $(addprefix $(OBJ_REL_DIR)/,$(addsuffix .o,$(OWNERSHIP_UNITS))),$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/lifetime_control: verification/lifetime_control.c verification/authority_cases.h verification/lifetime_ast.h $(VERIFY_RUNNER) $(LIB_REL_OBJS) verification/storage_cases.h verification/origin_cases.h verification/root_cases.h verification/call_cases.h verification/destructor_cases.h verification/destructor_trace.sc verification/surviving_cases.h verification/surviving_trace.sc verification/summary_replacement.sc verification/summary_replace_one.sc verification/frontend_model.h verification/frontend.sc verification/expression_scalar.h verification/expression.sc verification/expression_model.h verification/expression_views.h verification/expression_order.sc verification/statement_model.h verification/statement.sc verification/simulation_model.h verification/deferred_return.sc verification/deferred_nested.sc verification/joint_cleanup.sc verification/joint_conflict.sc verification/joint_match.sc verification/joint_fall.sc verification/primitive_source.h verification/primitive_witness.h verification/primitive_cases.h verification/primitive_stop.h verification/primitive_stop.sc verification/primitive_unused.sc verification/primitive_order.sc verification/general.h verification/primitive_state.h verification/general_order.sc src/check/moveck.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter-out src/check/moveck.c $(OBJ_REL_DIR)/check/moveck.o,$(filter %.c %.o,$^)) && mv -f $@.new.$$$$ $@

verify-proofs: verify-arena-rebuild pp-wf-test parse-wf-test thread-wf-test builtins-wf-test opt-wf-test intern-wf-test runtime-contract-test arena-exit-wf-test multi-tu-wf-test pkg-wf-test selfhost-wf-test static-init-wf-test $(TEST_DIR)/ownership_test $(TEST_DIR)/proof_certificates $(TEST_DIR)/check_refinement $(TEST_DIR)/produce_refinement \
               $(TEST_DIR)/check_bounds_theorem $(TEST_DIR)/check_affine_theorems \
               $(TEST_DIR)/check_translation $(TEST_DIR)/check_translation_rules $(TEST_DIR)/produce_translation \
               $(TEST_DIR)/translation_contracts $(TEST_DIR)/produce_regalloc $(TEST_DIR)/check_regalloc \
               $(TEST_DIR)/arena_lifecycle $(TEST_DIR)/arena_lifecycle_native $(TEST_DIR)/arena_lifecycle_scalar \
               $(TEST_DIR)/produce_arena_lir $(TEST_DIR)/check_arena_lir \
               $(TEST_DIR)/check_arena_x86 $(TEST_DIR)/core4_validation $(TEST_DIR)/lifetime_control $(BIN_RELEASE) $(EXITS_UNITS) verify-validator-acceptance
	./$(TEST_DIR)/proof_certificates
	./$(TEST_DIR)/produce_refinement ./$(TEST_DIR)/check_refinement ./$(BIN_RELEASE)
	./$(TEST_DIR)/check_bounds_theorem verification/fixed_array_bounds.cert
	./$(TEST_DIR)/check_bounds_theorem --write verification/fixed_array_write.cert
	./$(TEST_DIR)/check_affine_theorems verification/affine_safety.cert
	./$(TEST_DIR)/check_affine_theorems --alignment verification/alignment_safety.cert
	./$(TEST_DIR)/check_validator_input --native-storage $(OBJ_REL_DIR)/backend/native_storage.i
	./$(TEST_DIR)/check_validator_input --arena $(TEST_DIR)/arena_lifecycle.i $(OBJ_REL_DIR)/backend/lir.i
	./$(TEST_DIR)/check_validator_input --arena-frontend $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --cleanup $(EXITS_UNITS) $(OBJ_REL_DIR)/check/moveck.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/backend/lir.i $(OBJ_REL_DIR)/codegen/emit_c23.i
	./$(TEST_DIR)/check_validator_input --drop-flags $(EXITS_UNITS) $(OBJ_REL_DIR)/check/moveck.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/backend/lir.i $(OBJ_REL_DIR)/codegen/emit_c23.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --borrow-projection $(OBJ_REL_DIR)/check/borrowck.i
	./$(TEST_DIR)/check_validator_input --ownership $(GD17_UNITS)
	./$(TEST_DIR)/check_validator_input --bitset $(BITSET_UNITS)
	./$(TEST_DIR)/check_validator_input --loan-state $(BITSET_UNITS) $(OBJ_REL_DIR)/check/borrowck.i
	./$(TEST_DIR)/check_validator_input --borrow-transfer $(BITSET_UNITS) $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/check/regionck.i
	./$(TEST_DIR)/check_validator_input --storage $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/sema/ast_query_host.i
	./$(TEST_DIR)/check_validator_input --destructor $(EXITS_UNITS) $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --surviving $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --scaling $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --frontend $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(TEST_DIR)/frontend.tsv
	./$(TEST_DIR)/check_validator_input --expressions $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/sema/checks_host.i $(OBJ_REL_DIR)/backend/lir.i $(OBJ_REL_DIR)/codegen/emit_c23.i $(TEST_DIR)/expression-routes.tsv
	./$(TEST_DIR)/check_validator_input --statements $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(TEST_DIR)/statement-routes.tsv
	./$(TEST_DIR)/check_validator_input --derive-simulation $(TEST_DIR)/frontend.cert
	./$(TEST_DIR)/check_validator_input --check-simulation $(TEST_DIR)/frontend.cert $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/codegen/emit_c23.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --derive-atoms $(TEST_DIR)/primitive.rules
	./$(TEST_DIR)/check_validator_input --check-atoms $(TEST_DIR)/primitive.rules $(OBJ_REL_DIR)/mir/lower_host.i verification/primitive_registry.tsv $(TEST_DIR)/primitive.tsv
	./$(TEST_DIR)/ownership_test
	./$(TEST_DIR)/lifetime_control
	./$(TEST_DIR)/gd1_negative
	./$(TEST_DIR)/core4_validation ./$(BIN_RELEASE) --drop-flags
	./$(TEST_DIR)/check_validator_input --liveness
	./$(TEST_DIR)/arena_lifecycle
	./$(TEST_DIR)/arena_lifecycle_native
	./$(TEST_DIR)/check_arena_x86 $(TEST_DIR)/arena_lifecycle_native
	./$(TEST_DIR)/arena_lifecycle_scalar
	./$(TEST_DIR)/check_arena_x86 $(TEST_DIR)/arena_lifecycle_scalar
	./$(TEST_DIR)/check_translation_rules verification/translation_rules.cert
	./$(TEST_DIR)/translation_contracts ./$(TEST_DIR)/check_translation
	./$(TEST_DIR)/check_translation --x86-self-test
	./$(TEST_DIR)/produce_translation ./$(TEST_DIR)/check_translation ./$(BIN_RELEASE) "$(TRANSLATION_REV)"
	./$(TEST_DIR)/produce_arena_lir ./$(TEST_DIR)/check_arena_lir ./$(BIN_RELEASE) "$(TRANSLATION_REV)" $(TEST_DIR)/arena_lifecycle_native
	./$(TEST_DIR)/produce_regalloc ./$(TEST_DIR)/check_regalloc ./$(BIN_RELEASE) "$(TRANSLATION_REV)"

$(TEST_DIR)/check_regalloc: verification/check_regalloc.c verification/translation_x86.c verification/arena_x86_model.h verification/arena_guard_model.h verification/arena_guard_logic.h verification/evidence.c $(SHA256_OBJS) $(TEST_DIR)/translation_input.o $(TEST_DIR)/translation_values.o $(wildcard verification/translation*.h) verification/evidence.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/produce_regalloc: verification/produce_regalloc.c verification/evidence.c verification/evidence.h $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/arena_lifecycle.c: verification/arena_lifecycle.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@ $<

$(TEST_DIR)/arena_lifecycle.i: $(TEST_DIR)/arena_lifecycle.c stdlib/arena.h include/safec23.h
	$(FILCC) $(ARENA_C_FLAGS) $(HOST_MACRO_MAP) -Iinclude -Istdlib -E $< -o $@

# Fil-C 0.687 varies range-check placement in the inlined drain loop.
# Retain the forward check schedule and the full optimized C23 build.
ARENA_C_FLAGS := $(STD) $(WARN) $(HOST_MAPS) -O3 -fwrapv
ARENA_C_CODEGEN := $(ARENA_C_FLAGS) -mllvm -filc-propagate-checks-backward=false
$(TEST_DIR)/arena_lifecycle.o: $(TEST_DIR)/arena_lifecycle.i Makefile
	$(FILCC) $(ARENA_C_CODEGEN) -c $< -o $@

$(TEST_DIR)/arena_lifecycle: $(TEST_DIR)/arena_lifecycle.o
	$(FILCC) $(ARENA_C_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

.PHONY: verify-arena-rebuild
verify-arena-rebuild: $(TEST_DIR)/arena_lifecycle
	$(FILCC) $(ARENA_C_FLAGS) $(HOST_MACRO_MAP) -Iinclude -Istdlib -E $<.c -o $<.repeat.i
	cmp $<.i $<.repeat.i
	$(FILCC) $(ARENA_C_CODEGEN) -c $<.repeat.i -o $<.repeat.o
	cmp $<.o $<.repeat.o
	$(FILCC) $(ARENA_C_FLAGS) -o $<.repeat $<.repeat.o
	cmp $< $<.repeat
	./$<.repeat
	@echo "PASS arena C rebuild: identical preprocessing, object and executable"

$(TEST_DIR)/arena_lifecycle_native: verification/arena_lifecycle.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) build --backend=native --no-review -o $@ $<

$(TEST_DIR)/arena_lifecycle_scalar: verification/arena_lifecycle.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) build --backend=native --retain-bounds-checks --no-review -o $@ $<

$(TEST_DIR)/check_arena_x86: verification/check_arena_x86.c verification/translation_x86.c verification/arena_x86_model.h verification/arena_guard_model.h verification/arena_guard_logic.h verification/evidence.c $(SHA256_OBJS) $(TEST_DIR)/translation_input.o $(TEST_DIR)/translation_values.o $(wildcard verification/translation*.h)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

# An extracted archive can supply its independently verified commit explicitly.
TRANSLATION_REV = $(or $(shell git rev-parse --verify HEAD 2>/dev/null),unbound)

$(TEST_DIR)/check_translation: $(TEST_DIR)/check_translation.o $(TEST_DIR)/translation_input.o verification/translation_x86.c verification/translation_x86.h verification/arena_x86_model.h verification/arena_guard_model.h verification/arena_guard_logic.h verification/evidence.c verification/evidence.h $(SHA256_OBJS) $(TEST_DIR)/translation_values.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/check_translation_rules: verification/check_translation_rules.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

verify-validator-soundness: $(TEST_DIR)/check_translation_soundness
	./$(TEST_DIR)/check_translation_soundness verification/validator_soundness.cert

verify-validator-refinement: $(TEST_DIR)/check_validator_refinement $(TEST_DIR)/translation_values.o
	./$(TEST_DIR)/check_validator_refinement $(TEST_DIR)/translation_values.i

verify-validator-acceptance: verify-validator-soundness verify-validator-refinement $(TEST_DIR)/check_validator_input $(TEST_DIR)/translation_input.o $(TEST_DIR)/check_translation.o
	./$(TEST_DIR)/check_validator_input $(TEST_DIR)/translation_input.i $(TEST_DIR)/check_translation.i

$(TEST_DIR)/check_validator_input: verification/check_validator_input.c verification/arena_frontend_rules.h verification/cleanup_rules.h verification/cleanup_source_rules.h verification/drop_flag_rules.h verification/drop_flag_source_rules.h verification/borrow_projection_rules.h verification/arena_lir_composition.h verification/affine_consequence.h verification/arena_arithmetic_rules.h verification/alignment_rules.h verification/arena_source_rules.h verification/arena_rules.h verification/arena_chain_rules.h verification/ownership_rules.h verification/ownership_source_rules.h verification/storage_units.h verification/depth_source_rules.h verification/depth_rules.h verification/flow_source_rules.h verification/flow_rules.h verification/lifetime_model.h verification/bitset_units.h verification/exits_units.h verification/loan_state_rules.h verification/borrow_transfer_rules.h verification/borrow_solver_rules.h verification/borrow_block_rules.h verification/storage_rules.h verification/origin_rules.h verification/origin_source_rules.h verification/root_rules.h verification/call_rules.h verification/destructor_rules.h verification/surviving_rules.h verification/scaling_rules.h verification/frontend_rules.h verification/expression_rules.h verification/statement_rules.h verification/simulation_rules.h verification/simulation_producer.h verification/simulation_invariant.h verification/primitive_rules.h verification/primitive_state.h verification/primitive_producer.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/translation_input.i: verification/translation_input.c verification/translation_input.h verification/translation_model.h
	@mkdir -p $(dir $@)
	$(FILCC) $(filter-out -MMD -MP,$(VERIFY_FLAGS)) -E -P $< -o $@

$(TEST_DIR)/check_translation.i: verification/check_translation.c verification/translation_input.h verification/translation_model.h verification/translation_x86.h verification/evidence.h
	@mkdir -p $(dir $@)
	$(FILCC) $(filter-out -MMD -MP,$(VERIFY_FLAGS)) -E -P $< -o $@

$(TEST_DIR)/translation_input.o $(TEST_DIR)/check_translation.o: $(TEST_DIR)/%.o: $(TEST_DIR)/%.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(VERIFY_FLAGS)) -c $< -o $@

$(TEST_DIR)/check_validator_refinement: verification/check_validator_refinement.c verification/validator_logic.c verification/validator_logic.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

# The proof subject is the same preprocessed input used to build the validator.
$(TEST_DIR)/translation_values.i: verification/translation_values.c verification/translation_model.h
	@mkdir -p $(dir $@)
	$(FILCC) $(filter-out -MMD -MP,$(VERIFY_FLAGS)) -E -P $< -o $@

$(TEST_DIR)/translation_values.o: $(TEST_DIR)/translation_values.i
	$(FILCC) $(filter-out $(CPP_ONLY),$(VERIFY_FLAGS)) -c $< -o $@

$(TEST_DIR)/check_translation_soundness: verification/check_translation_soundness.c verification/soundness_model.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/translation_contracts: verification/translation_contracts.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/produce_translation: verification/produce_translation.c $(VERIFY_RUNNER) $(LIB_REL_OBJS) verification/evidence.c verification/evidence.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/produce_arena_lir: verification/produce_arena_lir.c verification/arena_frontend_paths.h $(VERIFY_RUNNER) $(LIB_REL_OBJS) verification/evidence.c verification/evidence.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/check_arena_lir: verification/check_arena_lir.c verification/arena_lir.h verification/arena_paths.h verification/arena_lir_construction.h verification/arena_lir_passes.h verification/arena_lir_composition.h verification/arena_arithmetic_rules.h verification/affine_consequence.h verification/arena_chain_rules.h verification/arena_rules.h verification/alignment_rules.h verification/arena_guard_logic.h verification/evidence.c $(SHA256_OBJS) $(TEST_DIR)/translation_input.o $(TEST_DIR)/translation_values.o
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/verification_coverage: verification/coverage.c stdlib/arena.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

.PHONY: verify-coverage

verify-coverage: $(BIN_RELEASE) $(TEST_DIR)/verification_coverage $(TEST_DIR)/runtime_contracts $(TEST_DIR)/packed_layout $(TEST_DIR)/native_alignment $(TEST_DIR)/native_abi \
                 $(TEST_DIR)/m1_5_target_layout_test $(TEST_DIR)/builtins_test $(TEST_DIR)/exits_test \
                 $(TEST_DIR)/ctype_test $(TEST_DIR)/drop_glue_test $(TEST_DIR)/drop_overwrite_test $(TEST_DIR)/driver_test
	./$(TEST_DIR)/verification_coverage ./$(BIN_RELEASE)
	./$(TEST_DIR)/runtime_contracts ./$(BIN_RELEASE)
	./$(TEST_DIR)/packed_layout ./$(BIN_RELEASE)
	./$(TEST_DIR)/native_alignment ./$(BIN_RELEASE) "$(FILCC)"
	./$(TEST_DIR)/native_abi
	./$(TEST_DIR)/m1_5_target_layout_test
	./$(TEST_DIR)/builtins_test include/safec23.h stdlib/sync.h
	./$(TEST_DIR)/exits_test
	./$(TEST_DIR)/ctype_test
	./$(TEST_DIR)/drop_glue_test
	./$(TEST_DIR)/drop_overwrite_test
	./$(TEST_DIR)/driver_test

$(TEST_DIR)/core2_validation: verification/core2.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/core3_validation: verification/core3.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/check_bounds_theorem: verification/check_bounds_theorem.c verification/core.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/check_affine_theorems: verification/check_affine_theorems.c verification/alignment_rules.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/core4_validation: verification/core4.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/core5_validation: verification/core5.c stdlib/sync.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -pthread -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/runtime_contracts: verification/runtime_contracts.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/packed_layout: verification/packed_layout.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/native_alignment: verification/native_alignment.c stdlib/arena.h $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/native_abi: verification/native_abi.c $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@

prepare-hardware-probes: $(BIN_RELEASE) $(TEST_DIR)/core4_validation $(TEST_DIR)/packed_layout $(TEST_DIR)/native_alignment $(TEST_DIR)/native_abi
	./$(TEST_DIR)/core4_validation ./$(BIN_RELEASE) --prepare
	./$(TEST_DIR)/packed_layout ./$(BIN_RELEASE) --prepare
	./$(TEST_DIR)/native_alignment --prepare "$(TRANSLATION_REV)" ./$(BIN_RELEASE) "$(FILCC)"
	./$(TEST_DIR)/native_abi --prepare "$(TRANSLATION_REV)" ./$(BIN_RELEASE)

.PHONY: benchmark-summary-scaling
benchmark-summary-scaling: $(TEST_DIR)/ownership_test
	./$(TEST_DIR)/ownership_test --benchmark

.PHONY: verify-frontend-simulation verify-frontend-certificates
verify-frontend-simulation: verify-statement-semantics

verify-frontend-certificates: $(BIN_RELEASE) $(TEST_DIR)/check_validator_input
	./$(TEST_DIR)/check_validator_input --derive-simulation $(TEST_DIR)/frontend.cert
	./$(TEST_DIR)/check_validator_input --check-simulation $(TEST_DIR)/frontend.cert $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/codegen/emit_c23.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --derive-atoms $(TEST_DIR)/primitive.rules
	./$(TEST_DIR)/check_validator_input --check-atoms $(TEST_DIR)/primitive.rules $(OBJ_REL_DIR)/mir/lower_host.i verification/primitive_registry.tsv $(TEST_DIR)/primitive.tsv

.PHONY: verify-statement-semantics
verify-statement-semantics: verify-expression-semantics

.PHONY: verify-expression-semantics
verify-expression-semantics: verify-frontend-preservation

.PHONY: verify-frontend-preservation
verify-frontend-preservation: verify-summary-equivalence

.PHONY: verify-summary-equivalence
verify-summary-equivalence: verify-surviving-effects

.PHONY: verify-surviving-effects
verify-surviving-effects: verify-destructor-effects

.PHONY: verify-destructor-effects
verify-destructor-effects: verify-interprocedural

.PHONY: verify-interprocedural
verify-interprocedural: verify-canonical-roots

.PHONY: verify-canonical-roots
verify-canonical-roots: verify-origin-completeness

.PHONY: verify-origin-completeness
verify-origin-completeness: verify-alias-correspondence

.PHONY: verify-alias-correspondence
verify-alias-correspondence: $(BIN_RELEASE) $(BITSET_UNITS) $(EXITS_UNITS) $(TEST_DIR)/check_validator_input $(TEST_DIR)/ownership_test $(TEST_DIR)/lifetime_control
	./$(TEST_DIR)/check_validator_input --bitset $(BITSET_UNITS)
	./$(TEST_DIR)/check_validator_input --loan-state $(BITSET_UNITS) $(OBJ_REL_DIR)/check/borrowck.i
	./$(TEST_DIR)/check_validator_input --borrow-transfer $(BITSET_UNITS) $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/check/regionck.i
	./$(TEST_DIR)/check_validator_input --storage $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/sema/ast_query_host.i
	./$(TEST_DIR)/check_validator_input --destructor $(EXITS_UNITS) $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --surviving $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --scaling $(OBJ_REL_DIR)/sema/exits_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/check/regionck.i $(OBJ_REL_DIR)/check/borrowck.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --frontend $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(TEST_DIR)/frontend.tsv
	./$(TEST_DIR)/check_validator_input --expressions $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/sema/checks_host.i $(OBJ_REL_DIR)/backend/lir.i $(OBJ_REL_DIR)/codegen/emit_c23.i $(TEST_DIR)/expression-routes.tsv
	./$(TEST_DIR)/check_validator_input --statements $(OBJ_REL_DIR)/mir/lower_host.i $(OBJ_REL_DIR)/sema/typeck_host.i $(TEST_DIR)/statement-routes.tsv
	./$(TEST_DIR)/check_validator_input --derive-simulation $(TEST_DIR)/frontend.cert
	./$(TEST_DIR)/check_validator_input --check-simulation $(TEST_DIR)/frontend.cert $(OBJ_REL_DIR)/sema/typeck_host.i $(OBJ_REL_DIR)/codegen/emit_c23.i $(OBJ_REL_DIR)/mir/lower_host.i
	./$(TEST_DIR)/check_validator_input --derive-atoms $(TEST_DIR)/primitive.rules
	./$(TEST_DIR)/check_validator_input --check-atoms $(TEST_DIR)/primitive.rules $(OBJ_REL_DIR)/mir/lower_host.i verification/primitive_registry.tsv $(TEST_DIR)/primitive.tsv
	./$(TEST_DIR)/ownership_test
	./$(TEST_DIR)/lifetime_control

.PHONY: verify-primitive-refinement
verify-primitive-refinement: verify-frontend-certificates $(TEST_DIR)/lifetime_control
	./$(TEST_DIR)/lifetime_control --primitive
	./$(TEST_DIR)/lifetime_control --primitive-replay $(TEST_DIR)/primitive.cert

.PHONY: verify-general-derivation verify-primitive-extraction verify-correlated-state verify-general-certificates verify-production-replay
verify-general-derivation verify-primitive-extraction verify-correlated-state verify-general-certificates: verify-production-replay
verify-production-replay: $(TEST_DIR)/lifetime_control $(BIN_RELEASE)
	./$(TEST_DIR)/lifetime_control --general
	./$(TEST_DIR)/lifetime_control --general-replay $(TEST_DIR)/primitive.sc $(TEST_DIR)/general.cert

.PHONY: verify-filc-policy verify-gd2 verify-independent-semantics verify-gd2-syntax verify-gd2-branches verify-gd2-state verify-gd2-cleanup verify-gd2-replay
$(TEST_DIR)/filc_policy: verification/filc_policy.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
verify-filc-policy: $(TEST_DIR)/filc_policy
	./$(TEST_DIR)/filc_policy

$(TEST_DIR)/gd2: verification/gd2.c verification/gd2_syntax.h verification/gd2_machine.h verification/gd2_order.h verification/gd2_loan.h src/check/borrowck.c src/check/moveck.c $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter-out $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o src/check/borrowck.c src/check/moveck.c,$(filter %.c %.o,$^)) && mv -f $@.new.$$$$ $@

verify-independent-semantics verify-gd2-syntax verify-gd2-branches verify-gd2-state verify-gd2-cleanup verify-gd2-replay: verify-gd2
verify-gd2: $(TEST_DIR)/gd2 $(BIN_RELEASE)
	./$(TEST_DIR)/gd2 derive $(TEST_DIR)/gd2.cert
	./$(TEST_DIR)/gd2 replay $(TEST_DIR)/gd2.cert
	./$(TEST_DIR)/gd2 reject $(TEST_DIR)/gd2.cert

verify-proofs: verify-filc-policy verify-gd2 $(TEST_DIR)/gd1_negative

$(TEST_DIR)/gd1_negative: verification/gd1_negative.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@

GD3_TOOLS := $(addprefix $(TEST_DIR)/gd3_,check extract state address decisions)
$(TEST_DIR)/gd3_check: verification/gd3_check.c verification/gd3_format.h $(wildcard src/*/*.h)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd3_extract: verification/gd3_extract.c verification/gd3_format.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c %.o,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd3_state: verification/gd3_state.c src/check/borrowck.c src/check/moveck.c $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter-out $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o src/check/borrowck.c src/check/moveck.c,$(filter %.c %.o,$^)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd3_address: verification/gd3_address.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd3_decisions: verification/gd3_decisions.c $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
GD3_CHECKS := verify-gd3-predicates verify-predicate-edges verify-cross-projection verify-aggregate-ownership verify-partial-moves verify-destruction-eligibility verify-reborrow-demand verify-gd3-replay
.PHONY: verify-gd3 $(GD3_CHECKS) verify-historical-decisions verify-filc-legacy
$(GD3_CHECKS): verify-gd3
verify-gd3: $(GD3_TOOLS) $(BIN_RELEASE) $(OBJ_REL_DIR)/sema/ctype_host.i
	./$(TEST_DIR)/gd3_address $(OBJ_REL_DIR)/sema/ctype_host.i
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd3.c verification/gd3.sc
	./$(TEST_DIR)/gd3_extract verification/gd3.sc $(TEST_DIR)/gd3.cert
	./$(TEST_DIR)/gd3_check verification/gd3.sc $(TEST_DIR)/gd3.c $(TEST_DIR)/gd3.cert
	./$(TEST_DIR)/gd3_state
verify-filc-legacy: verify-filc-policy $(TEST_DIR)/filcc_workflows $(TEST_DIR)/bench_sc_wav
verify-proofs: verify-gd3 verify-filc-legacy
# The corpus contains outputs of the lifetime, simulation and primitive runs.
verify-historical-decisions: verify-proofs verification/gd3_decisions.list
	./$(TEST_DIR)/gd3_decisions "$(IDENTITY_BASELINE)" ./$(BIN_RELEASE) $(shell cat verification/gd3_decisions.list)

$(TEST_DIR)/gd4_extract: verification/gd4_extract.c verification/gd3_extract.c verification/gd4_format.h verification/gd3_format.h src/mir/lower_host.c src/check/moveck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_CONDITION -o $@.new.$$$$ $< src/mir/lower_host.c $(filter-out $(OBJ_REL_DIR)/mir/lower_host.o $(OBJ_REL_DIR)/check/moveck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd4_check: verification/gd4_check.c verification/gd3_check.c verification/gd4_format.h verification/gd3_format.h $(wildcard src/*/*.h)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd4_flags: verification/gd4_flags.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
.PHONY: verify-gd4
verify-gd4: verify-gd3 $(TEST_DIR)/gd4_check $(TEST_DIR)/gd4_extract $(TEST_DIR)/gd4_flags $(TEST_DIR)/gd4_state $(TEST_DIR)/gd4_width
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd4.c verification/gd4.sc
	./$(TEST_DIR)/gd4_extract verification/gd3.sc $(TEST_DIR)/gd4-base.cert verification/gd4.sc $(TEST_DIR)/gd4.cert
	cmp $(TEST_DIR)/gd3.cert $(TEST_DIR)/gd4-base.cert
	./$(TEST_DIR)/gd4_check verification/gd3.sc $(TEST_DIR)/gd3.c $(TEST_DIR)/gd3.cert verification/gd4.sc $(TEST_DIR)/gd4.c $(TEST_DIR)/gd4.cert
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd4-state.c verification/gd3_state.sc
	./$(TEST_DIR)/gd4_flags verification/gd3_state.sc $(TEST_DIR)/gd4-state.c
	./$(TEST_DIR)/gd4_state
	./$(TEST_DIR)/gd4_width
verify-proofs: verify-gd4
$(TEST_DIR)/gd4_state: verification/gd4_state.c verification/gd3_state.c src/check/borrowck.c src/check/moveck.c src/mir/lower_host.c $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_CONDITION -o $@.new.$$$$ $< src/mir/lower_host.c $(filter %.c,$(VERIFY_RUNNER)) $(filter-out $(OBJ_REL_DIR)/mir/lower_host.o $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@

GD4_CHECKS := verify-condition-witnesses verify-gd4-predicates verify-gd4-mir verify-mixed-width verify-effectful-predicates verify-loop-induction verify-recursive-composition verify-gd4-ownership verify-runtime-flags verify-gd4-demand verify-gd4-replay
.PHONY: $(GD4_CHECKS) verify-saved-decisions verify-build-dependencies
$(GD4_CHECKS): verify-gd4
verify-saved-decisions: $(TEST_DIR)/fuzz_m3
	cd "$(SC_FUZZ_REPLAY)" && sha256sum --quiet -c "$(CURDIR)/verification/gd4_saved.sha256"
	./$(TEST_DIR)/fuzz_m3 --classify "$(SC_FUZZ_REPLAY)" "$(NATIVE_COVERAGE_DIR)"
verify-build-dependencies: verify-filc-policy verify-gd4
	sha256sum $(BIN_RELEASE) $(TEST_DIR)/gd4_* $(TEST_DIR)/gd4.cert
$(TEST_DIR)/gd4_width: verification/gd4_width.c src/mir/lower_host.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_CONDITION -o $@.new.$$$$ $(filter-out $(OBJ_REL_DIR)/mir/lower_host.o,$^) && mv -f $@.new.$$$$ $@

# Data only. SC0008 must reject each foreign object before any linker runs.
GD4_INPUTS ?= $(BUILD_DIR)/gd4-inputs
REJECTION_FILES := $(foreach dir,m5a_abi m5b_bf,$(addprefix $(dir)/,c_a64.o c_win.obj c_x64.o c_x64_gcc.o))
$(addprefix $(BUILD_DIR)/,$(REJECTION_FILES)): $(BUILD_DIR)/%: $(GD4_INPUTS)/%
	@mkdir -p $(dir $@)
	cp "$<" "$@.new.$$$$" && mv -f "$@.new.$$$$" "$@"
.PHONY: verify-historical-artifacts
verify-historical-artifacts: verification/gd5_rejection.sha256 $(addprefix $(BUILD_DIR)/,$(REJECTION_FILES))
	cd $(BUILD_DIR) && sha256sum -c "$(CURDIR)/verification/gd5_rejection.sha256"
test: verify-historical-artifacts

$(TEST_DIR)/gd5_extract: verification/gd5_extract.c verification/gd5_format.h src/check/borrowck.c src/check/moveck.c src/mir/lower_host.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_CONDITION -DSC_VERIFY_DYNAMIC -o $@.new.$$$$ $< src/mir/lower_host.c $(filter-out $(OBJ_REL_DIR)/mir/lower_host.o $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd5_check: verification/gd5_check.c verification/gd5_format.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd5_runtime: verification/gd5_runtime.c verification/gd5_join.h verification/gd5_format.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd5_debug.i: src/check/moveck.c $(OBJ_DBG_DIR)/check/moveck.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -E $< -o $@
$(TEST_DIR)/gd5.cert: verification/gd5.sc $(TEST_DIR)/gd5_extract
	./$(TEST_DIR)/gd5_extract $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd5.c: verification/gd5.sc $(BIN_RELEASE)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
GD5_CHECKS := verify-gd5-identities verify-gd5-state verify-gd5-loop verify-gd5-conditions verify-gd5-transfer verify-gd5-flags verify-gd5-cleanup verify-gd5-demand verify-gd5-generations
.PHONY: verify-gd5 verify-gd5-replay $(GD5_CHECKS)
verify-gd5-replay: $(TEST_DIR)/gd5_check $(TEST_DIR)/gd5.cert $(TEST_DIR)/gd5.c
	sha256sum --quiet -c verification/gd5.sha256
	./$(TEST_DIR)/gd5_check $(TEST_DIR)/gd5.cert
verify-gd5: verify-gd5-replay $(TEST_DIR)/gd5_runtime $(TEST_DIR)/gd5_debug.i
	./$(TEST_DIR)/gd5_runtime
$(GD5_CHECKS): verify-gd5
verify-proofs: verify-gd5
verify-build-dependencies: verify-gd5
$(TEST_DIR)/gd6_extract: verification/gd6_extract.c verification/gd6_format.h src/check/borrowck.c src/check/moveck.c src/mir/lower_host.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_CONDITION -DSC_VERIFY_DYNAMIC -o $@.new.$$$$ $< src/mir/lower_host.c $(filter-out $(OBJ_REL_DIR)/mir/lower_host.o $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6.cert: verification/gd6.sc $(TEST_DIR)/gd6_extract
	./$(TEST_DIR)/gd6_extract $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6.c: verification/gd6.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6_owned.c: verification/gd6_owned.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6_check: verification/gd6_check.c verification/gd6_format.h verification/gd6_c.h verification/gd6_native.h verification/gd6_substitution.h verification/gd6_tokens.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6_nonnull: verification/gd6_nonnull.c $(TEST_DIR)/gd6_owned.c include/safec23.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -I$(TEST_DIR) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6_runtime: verification/gd6_runtime.c verification/gd6_format.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd6_snapshot: verification/gd6_snapshot.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
GD6_CHECKS := verify-gd6-substitution verify-gd6-projections verify-gd6-transfer verify-gd6-demand verify-gd6-identities verify-gd6-generations verify-gd6-storage verify-gd6-c verify-gd6-native verify-gd6-composition verify-gd6-cleanup verify-gd6-recursion
.PHONY: $(GD6_CHECKS) verify-gd6 verify-gd6-replay verify-evidence-preservation prepare-legacy-wine
verify-evidence-preservation: $(TEST_DIR)/gd6_snapshot
	./$< --test
verify-gd6-replay: $(TEST_DIR)/gd6_check $(TEST_DIR)/gd6.cert $(TEST_DIR)/gd6.c $(TEST_DIR)/gd6_owned.c verification/gd6.sha256
	sha256sum -c verification/gd6.sha256
	./$< $(TEST_DIR)/gd6.cert $(TEST_DIR)/gd6.c
# The C that filcc builds compile is private to the build. The evidence keeps a
# copy of it from emit-c, which writes the same bytes.
verify-gd6: verify-gd6-replay $(TEST_DIR)/gd6_nonnull $(TEST_DIR)/gd6_runtime $(TEST_DIR)/gd5_debug.i $(TEST_DIR)/gd6_snapshot
	./$(TEST_DIR)/gd6_nonnull
	./$(TEST_DIR)/gd6_runtime
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd6-fil.c verification/gd6.sc
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd6-owned-fil.c verification/gd6_owned.sc
	printf "%s\n" build/tests/gd6.cert build/tests/gd6.c build/tests/gd6_owned.c build/tests/gd6-fil build/tests/gd6-fil.c build/tests/gd6-native build/tests/gd6-owned-fil build/tests/gd6-owned-fil.c build/tests/gd6-owned-native build/tests/gd6_nonnull build/safec23 | ./$(TEST_DIR)/gd6_snapshot build/gd6-evidence
$(GD6_CHECKS): verify-gd6
verify-proofs verify-build-dependencies: verify-gd6 verify-evidence-preservation
# Initialize Wine before capturing any subject's stderr. Scope prefixes
# to the legacy invocation, preserving an explicitly supplied private one.
test pre-tag: export WINEPREFIX ?= $(CURDIR)/$(BUILD_DIR)/wine-legacy
test pre-tag: prepare-legacy-wine
prepare-legacy-wine: export WINEPREFIX ?= $(CURDIR)/$(BUILD_DIR)/wine-legacy
prepare-legacy-wine:
	@mkdir -p "$$WINEPREFIX"
	flock "$$WINEPREFIX" env WINEDEBUG=-all WINEDLLOVERRIDES=winedbg.exe=d firejail --quiet --deterministic-exit-code /usr/bin/wine cmd /c exit 0
$(TEST_DIR)/gd7_extract: verification/gd7_extract.c verification/gd7_format.h verification/gd7_slots.h src/check/regionck.c src/check/borrowck.c src/check/moveck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -DSC_VERIFY_GD7 -Iverification -o $@.new.$$$$ $< src/check/regionck.c $(filter-out $(OBJ_REL_DIR)/check/regionck.o $(OBJ_REL_DIR)/check/moveck.o $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd7.cert: verification/gd7.sc $(TEST_DIR)/gd7_extract
	./$(TEST_DIR)/gd7_extract $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd7.c: verification/gd7.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd7_debug.i: src/check/borrowck.c $(OBJ_DBG_DIR)/check/borrowck.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -E $< -o $@
$(TEST_DIR)/gd7_check: verification/gd7_check.c verification/gd7_format.h verification/gd7_fragment.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd7_runtime: verification/gd7_runtime.c verification/gd7_format.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd7_heap: verification/gd7_heap.c $(TEST_DIR)/gd7.c include/safec23.h stdlib/arena.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -I$(TEST_DIR) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
GD7_CHECKS := verify-gd7-holders verify-gd7-projections verify-gd7-last-use verify-gd7-multiplicity verify-gd7-demand verify-gd7-authority verify-gd7-solver verify-gd7-heap verify-gd7-generations verify-gd7-calls verify-gd7-cleanup verify-gd7-c verify-gd7-native verify-gd7-composition
.PHONY: $(GD7_CHECKS) verify-gd7 verify-gd7-replay
verify-gd7-replay: $(TEST_DIR)/gd7_check $(TEST_DIR)/gd7.cert $(TEST_DIR)/gd7.c verification/gd7.sha256
	sha256sum -c verification/gd7.sha256
	./$< $(TEST_DIR)/gd7.cert verification/gd7.sc --mutations
verify-gd7: verify-gd7-replay $(TEST_DIR)/gd7_runtime $(TEST_DIR)/gd7_heap $(TEST_DIR)/gd7_debug.i $(TEST_DIR)/gd6_snapshot $(TEST_DIR)/gd7_lir $(TEST_DIR)/gd7_cuts
	./$(TEST_DIR)/gd7_lir
	./$(TEST_DIR)/gd7_cuts
	./$(TEST_DIR)/gd7_heap
	./$(TEST_DIR)/gd7_runtime
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd7-fil.c verification/gd7.sc
	printf "%s\n" build/tests/gd7.cert build/tests/gd7.c build/tests/gd7-fil build/tests/gd7-fil.c build/tests/gd7-native build/tests/gd7_heap build/safec23 | ./$(TEST_DIR)/gd6_snapshot build/gd7-evidence
$(GD7_CHECKS): verify-gd7
verify-proofs verify-build-dependencies: verify-gd7
$(TEST_DIR)/gd7_lir: verification/gd7_lir.c verification/gd7_format.h $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(LIB_REL_OBJS) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd7_cuts: verification/gd7_cuts.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/gd8_extract: verification/gd8_extract.c verification/gd8_wire.h src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd8.cert: verification/gd8.sc $(TEST_DIR)/gd8_extract
	./$(TEST_DIR)/gd8_extract $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd8.c: verification/gd8.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd8_debug.i: src/check/regionck.c $(OBJ_DBG_DIR)/check/regionck.o
	@mkdir -p $(dir $@)
	$(FILCC) $(CFLAGS_DEBUG) -E $< -o $@
$(TEST_DIR)/gd8_check: verification/gd8_check.c verification/gd8_wire.h verification/gd8_paths.h verification/gd8.sc
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd8_runtime: verification/gd8_runtime.c verification/gd8_wire.h verification/gd8_emitted.h verification/gd9_bind.h $(VERIFY_RUNNER)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $(filter %.c,$^) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd8_heap: verification/gd8_heap.c $(TEST_DIR)/gd8.c include/safec23.h stdlib/arena.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -I$(TEST_DIR) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd8_diff $(TEST_DIR)/gd8_scale: $(TEST_DIR)/%: verification/%.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) $(if $(filter %_scale,$@),-DSC_VERIFY_DYNAMIC) -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
GD8_CHECKS := verify-gd8-paths verify-gd8-alias verify-gd8-updates verify-gd8-transfer verify-gd8-cleanup verify-gd8-last-use verify-gd8-multiplicity verify-gd8-solver verify-gd8-loop verify-gd8-heap verify-gd8-destruction verify-gd8-calls verify-gd8-destructors verify-gd8-c verify-gd8-native verify-gd8-composition
.PHONY: $(GD8_CHECKS) verify-gd8 verify-gd8-replay verify-gd8-scaling
verify-gd8-replay: $(TEST_DIR)/gd8_check $(TEST_DIR)/gd8.cert $(TEST_DIR)/gd8.c verification/gd8.sha256
	sha256sum -c verification/gd8.sha256
	./$< $(TEST_DIR)/gd8.cert verification/gd8.sc --mutations
verify-gd8-scaling: $(TEST_DIR)/gd8_scale
	./$<
verify-gd8: verify-gd8-replay $(TEST_DIR)/gd8_lir $(TEST_DIR)/gd8_runtime $(TEST_DIR)/gd8_heap $(TEST_DIR)/gd8_debug.i $(TEST_DIR)/gd6_snapshot $(TEST_DIR)/gd8_diff $(TEST_DIR)/gd8_scale verification/gd8_conflict.sc verification/gd8_defer.sc
	./$(TEST_DIR)/gd8_lir
	./$(TEST_DIR)/gd8_diff
	./$(TEST_DIR)/gd8_scale 16
	./$(TEST_DIR)/gd8_heap
	./$(TEST_DIR)/gd8_runtime
	./$(BIN_RELEASE) emit-c --no-review -o $(TEST_DIR)/gd8-fil.c verification/gd8.sc
	printf "%s\n" build/tests/gd8.cert build/tests/gd8.c build/tests/gd8-fil build/tests/gd8-fil.c build/tests/gd8-native build/tests/gd8_heap build/safec23 | ./$(TEST_DIR)/gd6_snapshot build/gd8-evidence
$(GD8_CHECKS): verify-gd8
verify-proofs verify-build-dependencies: verify-gd8
$(TEST_DIR)/gd8_lir: verification/gd8_lir.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(LIB_REL_OBJS) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/gd9_extract: verification/gd9_extract.c src/check/regionck.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -DSC_VERIFY_GD9 -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/regionck.o $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd9.cert: verification/gd9.sc $(TEST_DIR)/gd9_extract
	./$(TEST_DIR)/gd9_extract $< $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd9_check: verification/gd9_check.c verification/gd9.sc
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd9.c: verification/gd9.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd9_runtime: verification/gd9_runtime.c $(TEST_DIR)/gd9.c include/safec23.h stdlib/arena.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -I$(TEST_DIR) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
.PHONY: verify-gd9 verify-gd9-replay verify-gd9-scaling verify-gd9-solver
verify-gd9-replay: $(TEST_DIR)/gd9_check $(TEST_DIR)/gd9.cert verification/gd9.sha256
	sha256sum -c verification/gd9.sha256
	./$< $(TEST_DIR)/gd9.cert verification/gd9.sc
verify-gd9-scaling: $(TEST_DIR)/gd9_cost
	./$< 1024
verify-gd9-solver: $(TEST_DIR)/ownership_test $(TEST_DIR)/gd8_diff
	./$<
	./$(TEST_DIR)/gd8_diff
verify-gd9: verify-gd9-replay $(TEST_DIR)/gd9_runtime $(TEST_DIR)/gd6_snapshot $(TEST_DIR)/gd8_lir
	./$(TEST_DIR)/gd8_lir --gd9
	./$(TEST_DIR)/gd9_runtime
	printf "%s\n" build/tests/gd9.cert build/tests/gd9.c build/tests/gd9_check build/tests/gd9_extract build/tests/gd9_runtime build/safec23 | ./$(TEST_DIR)/gd6_snapshot build/gd9-evidence
verify-proofs verify-build-dependencies: verify-gd9
$(TEST_DIR)/gd9_cost: verification/gd8_scale.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -DSC_VERIFY_GD9_COST -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@

$(TEST_DIR)/gd10_extract: verification/gd10_extract.c verification/gd10_graph.h src/check/drop_substitution.h src/check/regionck.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -DSC_VERIFY_DYNAMIC -DSC_VERIFY_GD9 -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/regionck.o $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd10_check: verification/gd10_check.c verification/gd10_case.sc
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd10.cert: $(TEST_DIR)/gd10_extract verification/gd10_case.sc $(TEST_DIR)/gd10_services
	./$< >$@.new.$$$$ && ./$(TEST_DIR)/gd10_services >>$@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd10_services: verification/gd10_services.c tests/test_process.c tests/test_process.h include/safec23.h stdlib/arena.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $< tests/test_process.c && mv -f $@.new.$$$$ $@

$(TEST_DIR)/gd10%.c: verification/gd10%.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd10%.fil: $(TEST_DIR)/gd10%.c include/safec23.h stdlib/arena.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd10%.native: verification/gd10%.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) build --backend=native --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

.PHONY: verify-gd10 verify-reference-substitution verify-gd10-certificates verify-runtime-failure-continuations verify-ownership-loop-correspondence
verify-gd10-certificates: $(TEST_DIR)/gd10.cert $(TEST_DIR)/gd10_check verification/gd10.sha256
	sha256sum -c verification/gd10.sha256
	./$(TEST_DIR)/gd10_check verification/gd10_case.sc $< --mutations
verify-runtime-failure-continuations: $(TEST_DIR)/gd10_services
	./$<
verify-reference-substitution: verify-gd10-certificates $(TEST_DIR)/gd10_case.fil $(TEST_DIR)/gd10_case.native
	./$(TEST_DIR)/gd10_case.fil >$(TEST_DIR)/gd10-fil.out && printf 35753537 | cmp - $(TEST_DIR)/gd10-fil.out
	./$(TEST_DIR)/gd10_case.native >$(TEST_DIR)/gd10-native.out && printf 35753537 | cmp - $(TEST_DIR)/gd10-native.out
	! ./$(BIN_RELEASE) check verification/gd10_conflict.sc 2>$(TEST_DIR)/gd10-conflict.log
	test "$$(grep -c 'error\[SC0401\]' $(TEST_DIR)/gd10-conflict.log)" = 2
verify-ownership-loop-correspondence: $(TEST_DIR)/gd10_loop.fil $(TEST_DIR)/gd10_loop.native
	./$(TEST_DIR)/gd10_loop.fil >$(TEST_DIR)/gd10-loop-fil.out && printf 337 | cmp - $(TEST_DIR)/gd10-loop-fil.out
	./$(TEST_DIR)/gd10_loop.native >$(TEST_DIR)/gd10-loop-native.out && printf 337 | cmp - $(TEST_DIR)/gd10-loop-native.out
verify-gd10: verify-reference-substitution verify-runtime-failure-continuations verify-ownership-loop-correspondence
verify-proofs verify-build-dependencies: verify-gd10
.SECONDARY: $(TEST_DIR)/gd10_case.c $(TEST_DIR)/gd10_loop.c

.PHONY: verify-destructor-reference-effects verify-surviving-reference-origins verify-reference-demand verify-runtime-service-contracts verify-loop-reference-conflict
verify-destructor-reference-effects verify-surviving-reference-origins verify-reference-demand: verify-reference-substitution
verify-runtime-service-contracts: verify-runtime-failure-continuations
verify-ownership-loop-correspondence: verify-loop-reference-conflict
verify-loop-reference-conflict: $(BIN_RELEASE) verification/gd10_loop_conflict.sc
	@mkdir -p $(TEST_DIR)
	! ./$(BIN_RELEASE) check verification/gd10_loop_conflict.sc 2>$(TEST_DIR)/gd10-loop-conflict.log
	test "$$(grep -c 'error\[SC0401\]' $(TEST_DIR)/gd10-loop-conflict.log)" = 1

$(TEST_DIR)/gd11_native: verification/gd11_native.c src/backend/native.c $(VERIFY_RUNNER) $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< tests/test_process.c $(filter-out $(OBJ_REL_DIR)/backend/native.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd11_cfg: verification/gd11_cfg.c src/check/borrowck.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(filter-out $(OBJ_REL_DIR)/check/borrowck.o,$(LIB_REL_OBJS)) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd11_closure $(TEST_DIR)/gd11_alloc $(TEST_DIR)/gd11_drop $(TEST_DIR)/gd11_check: $(TEST_DIR)/%: verification/%.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd11.i: $(TEST_DIR)/gd10_loop.c stdlib/arena.h include/safec23.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -E $< -o $@.new.$$$$ && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd11.c: verification/gd11.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd11_trace: verification/gd11_trace.c $(TEST_DIR)/gd11.c stdlib/arena.h include/safec23.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -I$(TEST_DIR) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@

$(TEST_DIR)/gd11.cert: $(TEST_DIR)/gd11_trace $(TEST_DIR)/gd11_native verification/gd11.sc
	./$< >$@.new.$$$$ && ./$(TEST_DIR)/gd11_native >>$@.new.$$$$ && mv -f $@.new.$$$$ $@

.PHONY: verify-gd11 verify-gd11-certificates verify-runtime-release verify-solver-copy-equivalence verify-lowered-callers
verify-gd11-certificates: $(TEST_DIR)/gd11.cert $(TEST_DIR)/gd11_check $(TEST_DIR)/gd11_closure $(TEST_DIR)/gd11.i verification/gd11.sha256 verification/gd11.tsv
	sha256sum -c verification/gd11.sha256
	./$(TEST_DIR)/gd11_check $< $(TEST_DIR)/gd11.i --mutations
	./$(TEST_DIR)/gd11_closure <verification/gd11.tsv >$(TEST_DIR)/gd11.tsv.new.$$$$ && mv -f $(TEST_DIR)/gd11.tsv.new.$$$$ $(TEST_DIR)/gd11.tsv
verify-solver-copy-equivalence: verify-gd9-solver $(TEST_DIR)/gd11_cfg $(TEST_DIR)/gd11_drop $(OBJ_REL_DIR)/check/borrowck.i
	./$(TEST_DIR)/gd11_cfg
	./$(TEST_DIR)/gd11_drop $(OBJ_REL_DIR)/check/borrowck.i
verify-lowered-callers: $(TEST_DIR)/gd11_native verification/gd11.sc
	./$< arm
verify-runtime-release: verify-gd11-certificates $(TEST_DIR)/gd11_alloc $(TEST_DIR)/gd11.i verify-gd10
	./$(TEST_DIR)/gd11_alloc $(TEST_DIR)/gd11.i
verify-gd11: verify-runtime-release verify-solver-copy-equivalence
verify-proofs: verify-gd11
verify-cross-targets: verify-lowered-callers

$(TEST_DIR)/gd12_extract: verification/gd12_extract.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(LIB_REL_OBJS) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd12_service $(TEST_DIR)/gd12_check $(TEST_DIR)/gd12_io: $(TEST_DIR)/%: verification/%.c include/safec23.h
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd12.cert: $(TEST_DIR)/gd12_extract $(TEST_DIR)/gd12_io $(TEST_DIR)/gd12_trace
	./$< >$@.new.$$$$ && ./$(TEST_DIR)/gd12_io >>$@.new.$$$$ && ./$(TEST_DIR)/gd12_trace >>$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd12 verify-gd12-certificates verify-dependent-reference-exclusion verify-release-authority verify-runtime-partial-effects
verify-gd12-certificates: $(TEST_DIR)/gd12.cert $(TEST_DIR)/gd12_check verification/gd12.sha256
	sha256sum -c verification/gd12.sha256
	./$(TEST_DIR)/gd12_check $< --mutations
verify-dependent-reference-exclusion verify-runtime-partial-effects: verify-gd12-certificates
verify-release-authority: verify-dependent-reference-exclusion verify-runtime-release
verify-gd12: verify-release-authority verify-runtime-partial-effects verify-solver-copy-equivalence
verify-proofs: verify-gd12
$(TEST_DIR)/gd12.c: verification/gd12.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd12_trace: verification/gd12_trace.c $(TEST_DIR)/gd12.c stdlib/arena.h include/safec23.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
.PHONY: verify-lowered-release-authority
verify-lowered-release-authority: verify-gd12-certificates $(BIN_RELEASE)
	./$(BIN_RELEASE) build --backend=native --no-review -o $(TEST_DIR)/gd12.native verification/gd12.sc
	./$(TEST_DIR)/gd12.native >$(TEST_DIR)/gd12.out && printf 119229339 | cmp - $(TEST_DIR)/gd12.out
verify-gd12: verify-lowered-release-authority
.PHONY: verify-runtime-continuations
verify-runtime-continuations: $(TEST_DIR)/gd12_service $(TEST_DIR)/gd11.i
	./$< $(TEST_DIR)/gd11.i
verify-runtime-partial-effects: verify-runtime-continuations

$(TEST_DIR)/gd13_lir: verification/gd13_lir.c $(LIB_REL_OBJS)
	@mkdir -p $(TEST_DIR)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(LIB_REL_OBJS) && mv -f $@.new.$$$$ $@

GD13_TARGETS := x86_64-linux-gnu aarch64-linux-gnu x86_64-windows-msvc x86_64-macos aarch64-macos
.PHONY: verify-gd13 verify-destructor-contract-refinement $(addprefix gd13-, $(GD13_TARGETS))
$(addprefix gd13-, $(GD13_TARGETS)): gd13-%: $(TEST_DIR)/gd13_lir verification/gd12.sc
	./$< $*
verify-destructor-contract-refinement: $(addprefix gd13-, $(GD13_TARGETS))
verify-gd13: verify-destructor-contract-refinement
verify-proofs: verify-gd13

$(TEST_DIR)/gd14_events: verification/gd14_events.c $(LIB_REL_OBJS)
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< $(LIB_REL_OBJS) && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd14.c: verification/gd14.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd14_trace: verification/gd14_trace.c $(TEST_DIR)/gd14.c stdlib/arena.h include/safec23.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
.PHONY: verify-gd14 $(addprefix gd14-, $(GD13_TARGETS))
$(addprefix gd14-, $(GD13_TARGETS)): gd14-%: $(TEST_DIR)/gd14_events verification/gd14.sc
	./$< $*
$(TEST_DIR)/gd14_check: verification/gd14_check.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd14.cert: $(TEST_DIR)/gd14_trace
	./$< >$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd14-certificates verify-indirect-ownership-transfer
verify-gd14-certificates: $(TEST_DIR)/gd14_check $(TEST_DIR)/gd14.cert
	./$< $(TEST_DIR)/gd14.cert
verify-indirect-ownership-transfer: $(addprefix gd14-, $(GD13_TARGETS)) $(BIN_RELEASE)
	./$(BIN_RELEASE) build --backend=native --no-review -o $(TEST_DIR)/gd14.native verification/gd14.sc
	./$(TEST_DIR)/gd14.native >$(TEST_DIR)/gd14.out && printf 199299399 | cmp - $(TEST_DIR)/gd14.out
verify-gd14: verify-indirect-ownership-transfer verify-gd14-certificates
verify-proofs: verify-gd14
include verification/gd15.mk
include verification/gd16.mk
include verification/gd17.mk

$(TEST_DIR)/gd13_trace: verification/gd13_trace.c $(TEST_DIR)/gd12.c include/safec23.h stdlib/arena.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd13_check: verification/gd13_check.c
	@mkdir -p $(dir $@)
	$(FILCC) $(VERIFY_FLAGS) -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd13.cert: $(TEST_DIR)/gd13_trace
	./$< >$@.new.$$$$ && mv -f $@.new.$$$$ $@
.PHONY: verify-gd13-certificates verify-general-release-authority
verify-gd13-certificates: $(TEST_DIR)/gd13.cert $(TEST_DIR)/gd13_check verify-gd12-certificates
	sha256sum -c verification/gd13.sha256
	./$(TEST_DIR)/gd13_check $< --mutations
verify-general-release-authority: verify-gd13-certificates verify-destructor-contract-refinement
verify-gd13: verify-general-release-authority
$(TEST_DIR)/gd12_service: verification/gd13_open.h
.PHONY: verify-stream-effect-correspondence
verify-stream-effect-correspondence: verify-runtime-continuations $(TEST_DIR)/gd13-stream/fil
	$(MAKE) -f verification/gd13_stream.mk stream
verify-gd13: verify-stream-effect-correspondence
$(TEST_DIR)/gd13-stream/stream.c: verification/gd13_stream.sc $(BIN_RELEASE)
	@mkdir -p $(dir $@)
	./$(BIN_RELEASE) emit-c --no-review -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
$(TEST_DIR)/gd13-stream/fil: $(TEST_DIR)/gd13-stream/stream.c include/safec23.h
	$(FILCC) $(VERIFY_FLAGS) -Istdlib -o $@.new.$$$$ $< && mv -f $@.new.$$$$ $@
include verification/gd18.mk
include verification/gd19.mk

# Historical pre-refactor archive (whole-tree SHA-256 and line-pinned
# intern.c / pp.c / bindgen.c checks superseded by pp-wf-test, intern-wf-test,
# runtime-contract-test, and arena-exit-wf-test). Kept untouched on disk;
# opt-in via VERIFY_HISTORICAL_ARCHIVE=1.
ifeq ($(VERIFY_HISTORICAL_ARCHIVE),1)
include verification/gd20.mk
include verification/gd21.mk
include verification/gd22.mk
include verification/gd23.mk
include verification/gd24.mk
include verification/gd25.mk
include verification/gd26.mk
include verification/gd27.mk
include verification/gd28.mk
include verification/gd29.mk

include verification/gd30.mk

include verification/gd31.mk
include verification/gd32.mk
include verification/gd33.mk
include verification/gd34.mk

include verification/gd35.mk
include verification/gd36.mk
include verification/gd37.mk
include verification/gd38.mk
include verification/gd39.mk
include verification/gd40.mk
include verification/gd41.mk
include verification/gd42.mk
include verification/gd43.mk
include verification/gd44.mk
endif
