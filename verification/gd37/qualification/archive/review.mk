.PHONY: stage-A stage-B stage-C
stage-A stage-B stage-C: stage-%:
	mkdir review-stage/review37/$*
	cd $* && sha256sum --quiet -c $(CURDIR)/source-files.sha256 $(CURDIR)/implementation.sha256
	cd $* && build/tests/gd36_check --inputs >$(CURDIR)/stage-$*.inputs
	cmp stage-$*.inputs $*/build/gd36/replay.inputs
	LC_ALL=C sort -u package.list stage-$*.inputs >stage-$*.list
	tar -cf stage-$*.tar -C $* -T stage-$*.list
	cd review-stage/review37/$* && tar -xpf ../../../stage-$*.tar
	cd review-stage/review37/$* && sha256sum --quiet -c ../../../source-files.sha256 ../../../implementation.sha256
	cd review-stage/review37/$* && build/tests/gd36_check --inputs >../../../staged-$*.inputs
	cmp stage-$*.inputs staged-$*.inputs
	cd review-stage/review37/$* && build/tests/gd36_check --conditional build/gd36/operand.cert >../../../stage-$*.status
	cmp stage-$*.status $*/build/gd36/status.tsv
	cd review-stage/review37/$* && build/tests/gd37_check --check build/gd37/argument.cert >../../../stage-$*.status37
	cmp stage-$*.status37 $*/build/gd37/status.tsv
