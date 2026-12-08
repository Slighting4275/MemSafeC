# sc_wav

`sc_wav` streams mono or stereo signed 16-bit PCM in a little-endian RIFF/WAVE container. It applies half, unity, or double gain, then writes a canonical PCM16 WAV on stdout and reports frame count, peak magnitude, and sum of squares for each output channel on stderr. Unity is the default. It uses binary32 for the gain step and clips and truncates toward zero when converting back to PCM16.

```sh
make
./build/safec23 build --backend=native --target=x86_64-linux-gnu -o build/sc_wav \
    tools/sc_wav/main.sc tools/sc_wav/riff.sc tools/sc_wav/dsp.sc
./build/sc_wav input.wav half > filtered.wav
```

Use `--cpu-features=avx2` for AVX2-capable x86-64 systems. For Linux AArch64 use `--target=aarch64-linux-gnu`. For Win64 use `--target=x86_64-windows-msvc` and an `.exe` output. The same three translation units build with Backend A or `verify-filc`.

The parser requires one PCM format chunk before one data chunk, validates frame size and byte rate, and skips ancillary chunks with their RIFF padding. The output retains the sample rate, channel count, and frame count. Exit status `2` indicates invalid CLI usage, `3` indicates an I/O error, and `4` indicates malformed or unsupported WAV input. Check the exit status before using a redirected WAV. A late read or format error can occur after output has already been streamed. [RIFF chunk layout](https://learn.microsoft.com/en-us/windows/win32/xaudio2/resource-interchange-file-format--riff-)

- `main.sc` handles argument parsing, bounded file and stdout transfers, arena allocation, and reporting.
- `riff.sc` validates RIFF/WAVE input and writes the canonical header.
- `dsp.sc` decodes and quantizes PCM16, applies gain, measures peak and sum of squares, and interleaves the output.
- `wav.h` supplies shared declarations to all three translation units.

The arena holds one reusable set of buffers for blocks of up to 1,024 frames. The nested channel views borrow their storage for each block. `wav_channel` returns the two sub-slices across a translation-unit boundary. Native SIMD covers PCM16 decode, gain, clamp and pack, peak and sum of squares, contiguous mono serialization, and stereo little-endian interleaving. The stereo path checks both input ranges against the full output range and uses scalar code for overlap, address wrap, and tails. For `-32768`, the peak is computed after widening the sample to `int32_t`, so the result is 32,768.

Run `make test` for six-backend parity and native Linux DWARF/GDB verification. The Fil-C-compiled fixture generator provides independently calculated WAV bytes, reports, and exit statuses. The parity runner records output SHA-256 checksums under `build/m14b/parity.*/results.tsv`. The debugger checks record readelf, LLVM DWARF, and GDB results under `build/m14b/debug.*/`. [Compiler friction](FRICTION.md)

The same suite disassembles the production SIMD loops on SSE2, AVX2, and Linux and macOS NEON. The Mach-O audit links the production DSP source with a minimal entry point because the Mach-O CRT lacks checked CLI arguments. It compares the Linux and Mach-O loop bytes directly and checks AVX2 upper-lane cleanup at vector exits and along paths to calls and returns.

Run `make bench-sc-wav` on an AVX2 Linux x86-64 host with logical CPU 1 available. The benchmark builds a standalone Plain C `-O3` reference with GCC on x86-64 and with an AArch64 GCC cross compiler or Zig's C compiler for QEMU AArch64. It runs 11 alternating pairs per target and workload on CPU 1. The two workloads process about 16 MiB of mono PCM at half gain and stereo PCM at double gain. Wall times include process startup and streaming I/O. The runner checks the WAV SHA-256 and stderr after each pair, outside the timed intervals, against an independent integer oracle. It records the medians, raw pairs, and expected output metrics under `build/m14c/bench.*/`.

QEMU AArch64 uses TCG emulation. Its elapsed-time ratios are directional measurements on the benchmark host. [v16.0.0 results](../../docs/RELEASE-v16.0.0.md#paired-benchmarks) · [v15.0.0 results](../../CHANGELOG.md#m15d-sc_wav-benchmarks)
