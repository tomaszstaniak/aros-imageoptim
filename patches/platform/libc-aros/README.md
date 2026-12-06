# libc-aros patches

Applied to `std-groundwork/libc-aros` of rust-aros (commit `IO_RUST_AROS_COMMIT`
in `local.env`) before Rust programs are built. Empty: the open() errno fix that the
eza and Craft ports carry is part of rust-aros main since 0b967a4, and FILE was
added there for libpng-sys. A patch that is already applied stops the build.
