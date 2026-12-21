.PHONY: all pre A B C post
all: post
pre:
	sha256sum --quiet -c SHA256SUMS
	find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
	sha256sum --quiet -c analysis/runtime.sha256
	find A B C -path '*/gd32/*.h' -links +1 | cmp - /dev/null
A B C: pre
	mkdir ../run-$@
	cp -a --reflink=auto $@/. ../run-$@/
	find ../run-$@ -type f -links +1 | cmp - /dev/null
	cd ../run-$@ && sha256sum --quiet -c verification/gd34/inputs.sha256
	cd ../run-$@ && build/tests/gd34_extract >../$@.inc
	cmp $@/build/gd34/subject.inc ../$@.inc
	cd ../run-$@ && build/tests/gd34_derive >../$@.cert 2>../$@.err
	cmp $@/build/gd33/word.cert ../$@.cert
	cmp $@/build/gd33/word.cert.err ../$@.err
	cd ../run-$@ && build/tests/gd34_replay ../$@.cert >../$@.tsv
	cmp $@/build/gd33/check.tsv ../$@.tsv
	cd ../run-$@ && build/tests/gd34_prefix >../$@.prefix 2>../$@.prefix.err
	cmp $@/build/gd34/prefix.tsv ../$@.prefix
	cmp $@/build/gd34/prefix.tsv.err ../$@.prefix.err
	cd ../run-$@ && build/tests/gd34_adjacent build/tests/gd34_replay
	cd ../run-$@ && build/tests/gd34_repro build/tests/gd34_replay verification/gd34/early.cert
	cd ../run-$@ && build/tests/gd34_regression build/tests/gd34_derive build/tests/gd34_copy
	cd ../run-$@ && build/tests/gd34_regression build/tests/gd34_derive build/tests/gd34_registered
	cd ../run-$@ && build/tests/gd34_regression build/tests/gd34_derive build/tests/gd34_cleanup
	cd ../run-$@ && sha256sum --quiet -c verification/gd35/inputs.sha256
	cd ../run-$@ && sha256sum --quiet -c ../review37/analysis/implementation.sha256
	cd ../run-$@ && build/tests/gd35_descriptors >../$@.descriptors
	cmp $@/build/gd35/descriptors.tsv ../$@.descriptors
	cd ../run-$@ && build/tests/gd35_derive >../$@.fold
	cmp $@/build/gd35/fold.cert ../$@.fold
	cd ../run-$@ && build/tests/gd35_replay ../$@.fold >../$@.proof
	cmp $@/build/gd35/proof.tsv ../$@.proof
	cd ../run-$@ && build/tests/gd35_regression
	cd ../run-$@ && build/tests/gd35_observe min >../$@.min
	cmp analysis/min-new.cert ../$@.min
	cd ../run-$@ && build/tests/gd35_observe >../$@.observed 2>../$@.diagnostic
	cmp $@/build/gd34/word.cert ../$@.observed
	cmp $@/build/gd34/word.cert.err ../$@.diagnostic
	cd ../run-$@ && build/tests/gd34_replay ../$@.observed >../$@.checked
	cmp $@/build/gd34/check.tsv ../$@.checked
	$(MAKE) -rR -C ../run-$@ -f ../review37/orders.mk ROOT=$@ orders
	cd ../run-$@ && sha256sum --quiet -c verification/gd35/resources.sha256
	cd ../run-$@ && build/tests/gd35_replay --resources build/gd35/fold.cert >../$@.resources
	cmp $@/build/gd35/resources.tsv ../$@.resources
	cd ../run-$@ && build/tests/gd35_observe --record ../$@.min.live min >../$@.min.word
	cd ../run-$@ && build/tests/gd35_observe --record ../$@.pair.live >../$@.word 2>../$@.err2
	cmp $@/build/gd35/min.live ../$@.min.live
	cmp $@/build/gd35/min.word ../$@.min.word
	cmp $@/build/gd35/pair.live ../$@.pair.live
	cmp $@/build/gd35/word.cert ../$@.word
	cmp $@/build/gd35/word.err ../$@.err2
	cd ../run-$@ && build/tests/gd35_replay --live min ../$@.min.live
	cd ../run-$@ && build/tests/gd35_replay --live pair ../$@.pair.live
	cd ../run-$@ && sha256sum --quiet -c verification/gd35/resources.sha256
	cd ../run-$@ && build/tests/gd36_derive >../$@.operand
	cmp $@/build/gd36/operand.cert ../$@.operand
	cd ../run-$@ && build/tests/gd36_check --conditional ../$@.operand >../$@.gd36
	cmp $@/build/gd36/status.tsv ../$@.gd36
	cd ../run-$@ && build/tests/gd36_check --instance ../$@.operand
	cd ../run-$@ && build/tests/gd36_regress
	cd ../run-$@ && sha256sum --quiet -c ../review37/analysis/certificates.sha256
	cd ../run-$@ && build/tests/gd36_check --inputs >../$@.inputs
	cmp $@/build/gd36/replay.inputs ../$@.inputs
	cd ../run-$@ && build/tests/gd36_regress --stage build/gd36/standalone
	cd ../run-$@ && build/tests/gd37_derive >../$@.argument
	cmp $@/build/gd37/argument.cert ../$@.argument
	cd ../run-$@ && build/tests/gd37_check --check ../$@.argument >../$@.status
	cmp $@/build/gd37/status.tsv ../$@.status
	cd ../run-$@ && build/tests/gd37_check --services ../$@.argument >../$@.services
	cmp $@/build/gd37/services.tsv ../$@.services
	cd ../run-$@ && build/tests/gd37_regress
post: A B C
	sha256sum --quiet -c SHA256SUMS
	find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
