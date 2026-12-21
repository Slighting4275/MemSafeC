SHELL := /bin/bash
TAR := tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1'
KIT := build/final
.PHONY: seal rebuild
seal:
	cd $(KIT)/probes && find abi alignment core layout -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum >hardware.sha256
	cd $(KIT)/probes && cut -c67- hardware.sha256 | cmp - <(cut -c67- ../../../inherited/hardware.sha256)
	cd $(KIT)/probes && touch MODES payload.sha256 && find . -printf '%m %p\n' | LC_ALL=C sort >MODES
	cd $(KIT)/probes && find . -type f ! -path ./payload.sha256 -print0 | LC_ALL=C sort -z | xargs -0 sha256sum >payload.sha256
	cd $(KIT) && $(TAR) -cf hardware-5b1e117.tar.gz probes
rebuild: seal
	mkdir $(KIT)/hardware-check
	cd $(KIT)/hardware-check && tar -xzpf ../hardware-5b1e117.tar.gz && $(TAR) -cf rebuilt.tar.gz probes
	cd $(KIT) && cmp hardware-5b1e117.tar.gz hardware-check/rebuilt.tar.gz && sha256sum hardware-5b1e117.tar.gz
	cd $(KIT)/hardware-check/probes && wc -l payload.sha256 hardware.sha256 runtime.sha256 MODES && sha256sum --quiet -c payload.sha256 hardware.sha256 runtime.sha256 && find . -printf '%m %p\n' | LC_ALL=C sort | cmp - MODES
