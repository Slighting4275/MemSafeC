TAR := tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1'
.PHONY: seal primary compact check-primary check-compact
seal:
	cd review-stage/review37 && touch MODES SHA256SUMS && find . -printf '%m %p\n' | LC_ALL=C sort >MODES
	cd review-stage/review37 && find . -type f ! -path ./SHA256SUMS -print0 | LC_ALL=C sort -z | xargs -0 sha256sum >SHA256SUMS
	wc -l review-stage/review37/MODES review-stage/review37/SHA256SUMS
primary: seal
	cd review-stage && $(TAR) -cf ../primary.tar.gz review37
compact: seal
	mkdir compact-stage
	cp -a --reflink=auto review-stage/review37 compact-stage/
	cd compact-stage/review37 && hardlink -f -t --reflink=never A/build/tests B/build/tests C/build/tests
	cd compact-stage && $(TAR) -cf ../compact.tar.gz review37
check-primary check-compact: check-%: %
	mkdir $@
	cd $@ && tar -xzpf ../$*.tar.gz
	cd $@ && $(TAR) -cf rebuilt.tar.gz review37
	cmp $@/rebuilt.tar.gz $*.tar.gz
	sha256sum $*.tar.gz
	$(MAKE) -rR -j3 --output-sync=target -C $@/review37 -f replay.mk all >$@/replay.log 2>&1
