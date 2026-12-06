# Building ImageOptim for AROS

ImageOptim is built on a desktop computer (macOS or Linux) with AROS cross compilers. The
build makes one program, `ImageOptim` (window, Shell command and ARexx port in one), and
the ten compressors it runs, for two targets:

| Target | Name in the scripts | Archive |
|---|---|---|
| Mainline AROS (ABIv1), x86_64 PC | `v1` | `ImageOptim-<version>-r<N>-aros-x86_64-abiv1-pc.zip` |
| AROS on the Raspberry Pi (AArch64, ABIv1) | `raspi` | `ImageOptim-<version>-r<N>-aros-aarch64-abiv1-raspi.zip` |

## What you need

- For `v1`: the mainline GCC 10.5 cross toolchain (`x86_64-aros-gcc`, `-g++`, `-ar`,
  `-nm`) and the Developer SDK of a nightly from 2026-11-24 or later.
- For `raspi`: the Raspberry Pi `aarch64-aros-clang` toolchain, the Pi Developer SDK of a
  nightly from 2026-11-24 or later, and LLVM libc++, libc++abi and libunwind 20.1 built
  for AROS (zopflipng, advpng and Guetzli are C++).
- [rust-aros](https://github.com/tomaszstaniak/rust-aros) with its rustup toolchains, for
  oxipng, pngquant and svgcleaner (profiles `x86_64-v1-pc` and `aarch64-v1-raspi-unix`).
- CMake, Python 3 and Git.
- To package: `apkg-pack` from [arospkg](https://github.com/tomaszstaniak/arospkg).

Copy `local.env.example` to `local.env` and fill in the paths; the example explains each
value.

## Steps

```sh
scripts/bootstrap.sh            # fetch every source at its pin into upstream/, patch into work/
T=v1                            # or raspi
for t in zopflipng advpng pngcrush mozjpeg jpegoptim gifsicle guetzli oxipng pngquant svgcleaner imageoptim; do
  scripts/build-$t.sh $T
done
packaging/make-package.sh $T 1  # dist/ImageOptim-<version>-r1-<target>.zip
```

`upstreams.json` pins every source: ImageOptim 1.9.3 and the compressor versions it uses,
and the revision of [zunekit](https://github.com/tomaszstaniak/zunekit) whose classes the
window is built with. The AROS changes to these sources are the patches in `patches/<id>/`,
applied in the order of each `series` file; [patching](patching.md) explains how to change
them. Results go to `build/<target>/bin/`.

On mainline, toolchains built before AROS commit 52bab89955 (2026-09-13) cannot catch C++
exceptions. `scripts/build-unwind-fix-v1.sh` then rebuilds libgcc's unwinder from the
toolchain's own GCC build tree (`IO_V1_HOST_BUILD`) and the C++ tools link it; a toolchain
built from a later mainline revision does not need it.

## Testing on AROS

`tests/v1/` holds the AROS Shell scripts used to check a build: `make-payload.sh <script>
<target>` puts the program, its tools, test pictures and the script into one drawer to copy
to the test machine. The scripts say at the top what they check and what is done by hand.
