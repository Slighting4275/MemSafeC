.PHONY: links
links:
	$(MAKE) BIN_RELEASE=build/final/relinks/one release
	$(MAKE) BIN_RELEASE=build/final/relinks/two release
	$(MAKE) BIN_RELEASE=build/final/relinks/three release
	cmp build/final/relinks/one build/final/relinks/two
	cmp build/final/relinks/one build/final/relinks/three
	sha256sum build/final/relinks/*
