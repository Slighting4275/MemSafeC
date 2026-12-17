# Physical hardware qualification probes

Build the C23 runner and generate checked-source probes from the clean candidate with `make prepare-hardware-probes`. The output directory `build/hardware-probes.*/` contains four target executables, the checked ownership source, and the two byte-exact expected stdout files. Keep the candidate revision, input manifest, Fil-C version, artifact SHA-256 values and build log with the copied probes.

| Physical target | Probe |
| --- | --- |
| Linux AArch64 | `core4-linux-arm64` |
| Windows x86-64 | `core4-windows.exe` |
| macOS Intel | `core4-macos-intel` |
| macOS Apple Silicon | `core4-macos-arm64` |

On the matching physical system, invoke the probe with no arguments and then with the single argument `move`. Capture raw stdout and stderr and the process exit status. Expect exit zero, empty stderr, and stdout matching `retain.stdout` or `move.stdout` respectively. The stdout includes move/destruction order, conditional overwrite, left-to-right argument evaluation, and arena and scope cleanup. Preserve stdout as bytes when capturing it on Windows. Keep execute permissions when transferring Unix files.

Include system architecture and hardware model, OS and kernel version, virtualization and translation settings, and the candidate and executable digests in the record. Report direct physical execution, virtualization, and emulation separately. Wine, QEMU, Rosetta, and hosted VMs do not count as physical execution. A native probe pair is one part of the target matrix. Full qualification also requires the applicable compiler, SIMD, runtime, ABI, and package evidence listed in the [validation guide](SAFETY_VALIDATION.md). Only ask external reviewers to run binaries they can reproduce and identify from the same candidate.

The first preparation run cross-built all four files. Local direct execution covers Linux x86-64. Same-candidate physical execution of the four remote-target probes remains pending.

`make prepare-hardware-probes` also creates a `build/packed-layout.*/` directory with four `packed-*` target executables, `packed.sc` and `packed.stdout`. Run each corresponding binary once with no arguments. Expect exit zero, empty stderr and the exact measurements printed in `packed.stdout`. Retain the executable checksum and host record alongside the ownership results. [Packed layout contract](PACKED_LAYOUT.md)

The same command creates `build/native-alignment.*/` with a checked source fixture, Fil-C version record, and an `alignment-manifest.json` for optimized and retained-check scalar builds on each of the four targets. Each configuration has a plain image and an observation image. The manifest records the exact source commit, producer and compiler checksums, execution status, target, configuration and both image checksums. Verify the checksums before running the two images. The manifest starts with missing execution evidence.

Run each image with no arguments on the matching system. Preserve all 23 stdout lines as bytes, stderr, and the exit status. Require empty stderr and exit zero. The observation image prints actual addresses and therefore varies with address randomization. On a Fil-C review host, check each captured output with the same-candidate tool:

~~~text
build/tests/native_alignment --check-output <target-triple> plain <plain-stdout>
build/tests/native_alignment --check-output <target-triple> observed <observed-stdout>
~~~

The checker prints a JSON output-verification record. Attach it to the original manifest and the execution record with OS, kernel, hardware, execution method, commands, exit status and artifact digests. Keep raw address logs as local qualification evidence unless a reviewer needs them. Output verification establishes the expected behavior of that capture. Platform classification comes from the execution record. [Frame and allocation evidence](NATIVE_ALIGNMENT.md)

`make prepare-hardware-probes` also creates `build/native-abi.*/`. Its manifest binds the exact source revision, compiler and producer hashes, fixture, expected stdout and two configurations for each of the four physical targets. For each configuration, the plain executable exercises the production callee and the observed executable uses entry probes that read the expected argument carriers and supply a mixed return. Run both without arguments on the matching machine. Require exit zero, empty stderr and exact `abi-expected.stdout`, then independently check captured stdout on the Fil-C review host:

~~~text
build/tests/native_abi --check-output <target-triple> plain <plain-stdout>
build/tests/native_abi --check-output <target-triple> observed <observed-stdout>
~~~

Attach a machine-readable execution record with `source_commit`, `target`, `configuration`, `subject`, `artifact_sha256`, `stdout_sha256`, `stderr_sha256`, `exit_status`, `machine_model`, `cpu`, `os_version`, `kernel_version`, `execution_method` and the checker output. Valid execution classifications are physical, virtualized, emulated, compatibility layer, cross-built and missing. Record any translation software and version. The manifest's missing execution status stays separate from output replay and cross-build records. [ABI and spill evidence](NATIVE_ABI_CORRESPONDENCE.md)
