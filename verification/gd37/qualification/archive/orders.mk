orders: ABC ACB BAC BCA CAB CBA
.PHONY: orders ABC ACB BAC BCA CAB CBA
ABC ACB BAC BCA CAB CBA:
	build/tests/gd35_orders $@ ../$(ROOT)-$@.live >../$(ROOT)-$@.cert 2>../$(ROOT)-$@.err
	cmp ../$(ROOT)-$@.cert build/gd33/word.cert
	cmp ../$(ROOT)-$@.err build/gd33/word.cert.err
	build/tests/gd34_replay ../$(ROOT)-$@.cert >../$(ROOT)-$@.tsv
	cmp ../$(ROOT)-$@.tsv build/gd33/check.tsv
	cmp ../$(ROOT)-$@.live build/gd35/$@.live
	build/tests/gd35_replay --live pair ../$(ROOT)-$@.live
