# Fil-C build policy

Use the repository Makefile on Linux x86-64 with /opt/fil/bin/filcc 0.687, revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. The accepted driver SHA-256 is 3adfd123321cffc83bf9b81f56023afdc3e667247937bde0eee5a1ed3a8635cc. A different installation needs explicit review of the pin before use. Do not set CC or FILCC to any other path or supply project flag variables. Leave the installed compiler and its protections intact.

The Makefile clears suffix rules and adds -rR to MAKEFLAGS. It checks effective compiler paths and blocks externally supplied project flag groups before compiling, checks the driver hash before running its version query and records that query. Release and verification utilities use C23, -Wall -Wextra -Werror, -O2 -g and the existing debug path mapping. Debug retains -O0 -g -fno-inline. Existing specialized arena and generated C options still apply. Direct experiments and evidence processors must also use the absolute driver and strict flags. Always use explicit rules for temporary objects and links. A separate supplemental makefile must also disable built-ins from the start with make -rR and explicit recipes.

Run `make verify-filc-policy` in both development and extracted trees. The verifier tests ten invalid overrides in dry runs, checks two absent implicit rules, examines release, debug and checker command lines, and inspects Makefile recipes. Recursive reporter builds and distribution rebuilds parse the same policy. No alternate driver is executed to test rejection. The compiler driver checks the Fil-C path and mode again before building generated C. Native images still use the standalone MemSafeC emitter. Legacy command parsing is retained for compatibility tests.

The [legacy matrix](verification/gd3-legacy.tsv) lists six migrated targets. Legacy harnesses select the pinned driver for generated C and host references. Only generated code uses the existing narrow unused-function exception. Unused variables remain errors. Foreign inputs are retained data for rejection checks. A missing object cannot trigger a compiler fallback. Missing foreign comparisons keep the full target incomplete. The historical 126 dry-run commands now extend to 134 with GD3, workflows and WAV. The dedicated policy target checks Make routes. It cannot inspect every runtime child process.

Scope is project Make entry points, normal recursive builds and the generated C driver. The probes sample effective commands and inspect selected patterns. They cannot prove absence of hidden invocations in arbitrary utilities, user makefiles, nested recipe languages, toolchain subprocesses or a compromised environment. The SHA check assumes trusted filesystem, hash utility and stable driver between check and use. Run only the supported workflows in a trusted environment.

## GD4 build isolation

The previous independent Make processes could link directly over an executable in use. Direct executable links now write a process-specific sibling and rename it only after success. Existing readers keep the earlier inode. New readers see a complete file. This does not pin one revision across multiple opens. Give independent builds separate output trees, preserve the compiler hash, and let Make schedule verify-historical-decisions after verify-proofs. GD3 and GD4 also have separate runtime filenames. Respect the same isolation for mutable objects, generated fixtures, Wine prefixes and certificates.

Run `make verify-filc-policy verify-build-dependencies` to inspect the pinned commands and record hashes. GD4 checked 139 dry-run commands and rejected ten overrides and two implicit recipes. The policy does not attest every subprocess. With the saved corpus and native entry objects present, `make verify-saved-decisions` checks their historical decisions after verifying the source manifest. The stricter `make fuzz-replay` still requires every subject to encode.

## Legacy rejection inputs

The eight GD4 rejection objects are inert negative fixtures. Supply the directory containing m5a_abi and m5b_bf through GD4_INPUTS. For example, from a new extracted source tree beside an extracted GD5 review tree named review run the following.

~~~text
make verify-historical-artifacts GD4_INPUTS=../review/build/final/B/build
cp -a ../review/build/native-coverage build/
make test GD4_INPUTS=../review/build/final/B/build
~~~

The first command is also a prerequisite of test. It stages the objects with temporary names and verifies [the checksum list](../verification/gd5_rejection.sha256). Without the external input directory Make looks under build/gd4-inputs. The separate native-coverage directory provides the archived M6c support objects. The 107 saved source files are in the review build/m6c-baseline directory. Preserve its permissions when copying it into a scratch build for verify-saved-decisions. Do not compile replacements using a foreign toolchain. Initialize a dedicated Wine prefix before legacy checks to keep setup diagnostics separate.

GD5 adds the extractor, standalone checker, runtime check and debug preprocessing to the policy probe, totaling 143 dry-run commands. The release and debug builds exclude the dynamic loan observer. Recipe inspection checks driver selection and flags. The host, internal compiler components and file system remain trusted.

For [GD7](verification/cfbea8e.md) the policy probe inspected 155 dry-run commands and rejected ten overrides and two implicit-rule probes. It covers the standalone checker, extraction, emitted heap harness, native interpreter and cut tests. Use the same project driver and verification flags when rebuilding review helpers. The runtime manifest binds 17 installed components.

The [GD8 check](verification/d307b29.md) adds the independent checker, solver extractor, release and debug range subjects, differential and scaling programs, heap harness and LIR interpreter to dry-run coverage. The checker uses C23 `#embed` for the reviewed source. Preserve the separate source and certificate manifest.

GD9 adds four checked build routes for the producer, standalone checker, generated-C harness and instrumented scaling test. The independent checker uses the same mandatory Fil-C flags. It has no production compiler linkage.
