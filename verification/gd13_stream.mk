include Makefile
SHELL := /bin/bash
.SHELLFLAGS := -o pipefail -c
T := $(TEST_DIR)/gd13-stream
.PHONY: stream
stream:
	@mkdir -p $(T)
	./$(BIN_RELEASE) build --backend=native --no-review -o $(T)/native verification/gd13_stream.sc
	$(MAKE) -f verification/gd13_stream.mk limit-0 limit-3 limit-7
	test ! -s $(T)/native-0
	printf ABC | cmp - $(T)/native-3
	printf ABCDEFG | cmp - $(T)/native-7
	cat $(T)/native-?.out >$(T)/out && printf FPS | cmp - $(T)/out
limit-0 limit-3 limit-7: limit-%:
	env --ignore-signal=XFSZ prlimit --fsize=$*:$* -- $(T)/native $(T)/native-$* | cat >$(T)/native-$*.out
	env --ignore-signal=XFSZ prlimit --fsize=$*:$* -- $(T)/fil $(T)/fil-$* | cat >$(T)/fil-$*.out
	cmp $(T)/native-$* $(T)/fil-$*
	cmp $(T)/native-$*.out $(T)/fil-$*.out
