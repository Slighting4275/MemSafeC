# Migrate to MemSafeC v20.0.0

MemSafeC v20.0.0 checks the source of every program module. If your v19 build used an `__unsafe` block or linked a helper object with `--link-obj`, port the helper to Safe C23 and compile it with the caller. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.0)

| v19 code or build option | v20 migration |
| --- | --- |
| `__unsafe` blocks or declarations (`SC0241`) | Use checked source and built-ins. Allocate scratch storage with `arena_alloc` inside a lexical `arena` block. |
| `--link-obj helper.o` (`SC0008`) | Port the helper to `helper.sc`. Give the caller and helper a shared header, and pass both `.sc` files to the same compiler invocation. |
| Calls to foreign functions | Port the needed functionality or use a supported built-in. Foreign contracts and `safec23 bindgen` output document interfaces. The checker rejects foreign calls and attempts to take their addresses. |

## Move scratch storage and the helper into checked source

- [main.sc](examples/v20-migration/main.sc) allocates a `Samples` record in `arena Scratch` and passes a borrow to the checked helper while the arena is live.
- [samples.h](examples/v20-migration/samples.h) shares the record and the helper's read-only pointer parameter.
- [samples.sc](examples/v20-migration/samples.sc) reads the two fields and returns the sum. Only the integer result survives the arena block. Leaving the block releases its scratch storage.

## Run the example

Run these commands from a MemSafeC source tree on x86-64 Linux with Fil-C installed at `/opt/fil/bin/filcc`. In the current Git checkout, the example files are at `docs/examples/v20-migration`.

To use the published compiler source, download its `safec23-<commit>.tar.gz` and matching `.sha256` file from either release page. Run `sha256sum --check` with the checksum filename and extract the verified archive. Save the three example files above in a directory named `v20-migration` beside the extracted source directory. Run the commands from the extracted source directory and change the `example` assignment to `example=../v20-migration`.

```sh
make -j4
example=docs/examples/v20-migration

./build/safec23 verify-filc --no-review -o build/migration-filc \
  "$example/main.sc" "$example/samples.sc"
./build/safec23 build --backend=native --target=x86_64-linux-gnu \
  --static-syscall --no-review -o build/migration-native \
  "$example/main.sc" "$example/samples.sc"

./build/migration-filc
./build/migration-native
```

Each executable prints `42` followed by a newline and exits with status zero. Both commands were verified with a compiler built from the published v20.0.0 archive.
