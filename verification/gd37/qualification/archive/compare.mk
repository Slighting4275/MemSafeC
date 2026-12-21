TOOLS := $(abspath A/build/tests)
REV := 5b1e11724e1588bbeb0b3fb1925237d18f605645
.PHONY: subjects-A subjects-B subjects-C compare preserved-B preserved-C archive-B archive-C archive-A
subjects-A subjects-B subjects-C: subjects-%:
	$(MAKE) -rR -j2 -C $* -f ../additional.mk TRANSLATION_REV=$(REV) subjects37 >resume/$*.subjects 2>&1
preserved-B preserved-C: preserved-%:
	cd $* && sha256sum --quiet -c ../source-files.sha256
	cd $* && find . -path ./build -prune -o -printf '%m %p\n' | LC_ALL=C sort | cmp - ../source.modes
	cd $* && find . -path ./build -prune -o -type f -links +1 -print | cmp - /dev/null
	cd $* && sha256sum --quiet -c ../certificates.sha256 ../implementation.sha256 verification/gd35/inputs.sha256 verification/gd35/resources.sha256
archive-A archive-B archive-C: archive-%:
	$(TOOLS)/gd37_triples gd35 $* check-primary/review37/$* check-compact/review37/$* <review-current.list >resume/$*.post
	tail -1 resume/$*.post
	grep -x 'TOTAL[[:space:]]gd35[[:space:]]170[[:space:]]170[[:space:]]170[[:space:]]170[[:space:]]170' resume/$*.post
compare: preserved-B preserved-C
	$(TOOLS)/gd37_triples gd35 A B C <review.list >resume/old-review.tsv
	$(TOOLS)/gd37_triples gd35 A B C <review-current.list >resume/review.tsv
	$(TOOLS)/gd37_triples gd35 A B C <resume/reference.list >resume/reference.tsv
	$(TOOLS)/gd37_triples gd35 A B C <resume/expanded.list >resume/extended.tsv
	$(TOOLS)/gd37_triples syntax A B C <ast.list >resume/ast.tsv
	tail -n1 resume/old-review.tsv resume/review.tsv resume/reference.tsv resume/extended.tsv resume/ast.tsv
	$(TOOLS)/gd37_audit35 <resume/extended.tsv >resume/raw.list 2>resume/raw.count
	$(TOOLS)/gd37_audit35 <resume/review.tsv >resume/review-raw.list 2>resume/review-raw.count
	xargs sha256sum <resume/raw.list >resume/raw.sha256
	xargs sha256sum <resume/review-raw.list >resume/review-raw.sha256
	sed 's|^|A/|' ast.list >resume/asts
	sed 's|^|B/|' ast.list >>resume/asts
	sed 's|^|C/|' ast.list >>resume/asts
	xargs sha256sum <resume/asts >resume/ast.sha256
	cp A/build/gd20/front/pp.ast resume/dump/A
	cp B/build/gd20/front/pp.ast resume/dump/B
	cp C/build/gd20/front/pp.ast resume/dump/C
	test -x $(TOOLS)/gd37_labels
	cd resume/dump && $(TOOLS)/gd37_labels A B C >labels.tsv && sha256sum gd33 A B C >dump.sha256
	cat resume/raw.count resume/review-raw.count resume/dump/labels.tsv
