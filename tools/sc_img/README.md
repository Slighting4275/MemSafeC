# sc_img

`sc_img` processes one image in bounded scanline tiles and writes binary image data to stdout. It reports the pixel count, maximum eight-bit luma, and sum of eight-bit luma values on stderr.

```sh
make
./build/safec23 build -o build/sc_img tools/sc_img/main.sc tools/sc_img/codec.sc tools/sc_img/pixels.sc
./build/sc_img input.ppm color > output.ppm
./build/sc_img input.tga gray > output.tga
```

The default Fil-C build and the Linux and Win64 native backends support the same command line. Add `--backend=native` for native code generation. `color` is the default mode.

The codec accepts raw P6 PPM with maxval 255 and uncompressed true-color 24-bit or 32-bit TGA, with dimensions from 1 through 65,535. PPM comments and whitespace are accepted before maxval. A single separator byte follows maxval. TGA accepts an image ID and either a legacy file ending at the last pixel or a metadata-free TGA 2.0 footer. TGA output preserves pixel order and origin orientation and writes a canonical header. [Netpbm PPM specification](https://netpbm.sourceforge.net/doc/ppm.html) · [Truevision TGA 2.0 specification](https://raw.githubusercontent.com/DEAKSoftware/Truevision-TGA/master/truevision-tga.pdf)

The pixel pipeline converts packed bytes to planar binary32 values and applies `1.25 × value − 16`. An eight-bit TGA alpha channel composites over RGB `(32, 64, 96)` and writes opaque output. Gray mode applies the luma weights `(77, 150, 29) / 256` to the transformed RGB values. Output values clamp to `[0, 255]` and truncate toward zero. The stderr luma statistics use the same weights on output bytes with rounding to the nearest integer.

Exit status 2 indicates invalid arguments, 3 indicates I/O failure, and 4 indicates a malformed or unsupported image. A streaming error can leave a partial image on stdout, so check the exit status before using the output.

`make test` checks the image CLI across six backend configurations, including both unproven-access traps in the pixel fixture. `make bench-sc-img` runs 66 checksum-verified alternating pairs against the independent Plain C `-O3` reference on CPU 1. AArch64 timings use QEMU TCG emulation.
