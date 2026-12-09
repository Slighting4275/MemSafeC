# sc_pack

`sc_pack` compresses or decompresses one named input with bounded 16 KiB blocks. It writes binary output to stdout and one metrics line to stderr on success. The same interface runs on Backend A, native Linux SSE2 and AVX2, Linux AArch64, native Win64, and `--verify-filc`.

```sh
make release
./build/safec23 build --backend=native -o build/sc_pack tools/sc_pack/{main,frame,codec,crc}.sc
./build/sc_pack compress input.bin > input.scp
./build/sc_pack decompress input.scp > recovered.bin
cmp input.bin recovered.bin

gcc -std=c23 -O3 -Wall -Wextra -Werror -o build/sc_pack_plain tools/sc_pack/reference.c
```

Input is read sequentially from the supplied path without seeking or loading the entire file. Output goes to stdout as soon as a block is verified. The native Win64 target uses the shared file argument interface because the frozen compiler's stdin intrinsic uses a Linux syscall. The only unsafe scope in the Safe C23 tool is the bounded byte-to-character pointer view passed to the existing stdout intrinsic.

Metrics use `input_bytes`, `output_bytes`, `ratio`, `blocks`, and `crc32` in that order. `ratio` is the exact `framed_bytes/raw_bytes` fraction in either direction, including all framing bytes. Empty input reports `ratio=na`. `crc32` is the eight-digit lowercase IEEE CRC32 of the full uncompressed stream. For example, the nine ASCII bytes `123456789` compress to a 41-byte frame with this report.

```text
input_bytes=9 output_bytes=41 ratio=41/9 blocks=1 crc32=cbf43926
```

Exit status 2 indicates a usage error, 3 an I/O failure, and 4 a malformed frame or checksum mismatch. A rejected stream may already have emitted validated blocks. Check the exit status before using the output.

## SCPK version 1

All lengths and checksums use little-endian unsigned 32-bit fields.

| Part | Bytes | Meaning |
| --- | ---: | --- |
| Header | 8 | `53 43 50 4b 01 00 00 00` for magic `SCPK`, version 1, and three reserved zero bytes |
| Block record | 12 | Raw length, stored length, and IEEE CRC32 of the raw block |
| Payload | Stored length | Raw bytes if the lengths are equal, otherwise a token sequence |
| Terminator | 12 | Two zero lengths followed by the full-stream IEEE CRC32 |

Every data block has `1 ≤ stored_length ≤ raw_length ≤ 16384`. A literal token from `0x00` through `0x7f` is followed by `token + 1` literal bytes. A match token from `0x80` through `0xff` specifies `(token & 0x7f) + 4` bytes and is followed by a two-byte backward distance. The distance must point into the already decoded prefix of the same block. Forward copying allows length to exceed distance. The decoder requires exact consumption of the payload and exact production of the advertised raw length. The final record must be followed by EOF.

The encoder clears a 4,096-entry hash table per block. It hashes each four-byte sequence with an unsigned multiplicative hash, remembers the most recent position in each bucket, and takes a greedy forward match up to 131 bytes. It advances past an accepted match and retains the raw block when the token sequence would fail to save bytes. The reflected CRC polynomial is `0xedb88320`, with all-ones initialization and final XOR.

`make test` runs the six-backend matrix, including exact CRC checks, handcrafted overlap distances from 1 through 32, malformed frames, deliberate slice traps in the match-copy fixture, and DWARF 4 section checks. `make bench-sc-pack` verifies the output SHA-256 and stderr on 66 alternating pairs against Plain C `-O3` on CPU 1. AArch64 timing uses QEMU TCG and is directional.

To profile compute phases on the generated benchmark input, build the separate phase driver with `tests/m18a/phase.sc` plus `tools/sc_pack/{frame,codec,crc}.sc`. Pass the `mixed.raw` path printed by the benchmark. The driver measures CRC, hash/match search, token emission, and compressed-block decoding separately and checks the reconstructed bytes. Decoder time includes token parsing and forward match copies. CRC of the reconstructed blocks has a separate timer.
