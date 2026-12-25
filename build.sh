#!/bin/sh
# Builds chibi-say for 32-bit ARM with NEON: the program (one static binary) and the static library libchibi_say.a.
# Needs: git, Rust with the armv7-unknown-linux-musleabi target, and NDK=<path to the Android NDK (tried with r23 to r28)>
set -e
NDK=$(cd "${NDK:?set NDK to the Android NDK}" && pwd)
cd "$(dirname "$0")"
REV=238638e7cd3e41da7103c5b9353b23d0d6eef1b4
PATCH=patches/armv7-neon.patch; NEW=chibi-runtime.part
if [ ! -d chibi-runtime ]; then # moved into place last, so that an interrupted run cannot leave sources without the kernels
  [ ! -e $NEW ] || { echo "an earlier run was interrupted: delete $NEW and try again" >&2; exit 1; }
  git clone "${CHIBI_RUNTIME:-https://github.com/simulacra-inc/chibi-runtime.git}" $NEW
  git -C $NEW checkout -q $REV
  git -C $NEW apply ../$PATCH
  cp $PATCH $NEW/.git/applied.patch
  mv $NEW chibi-runtime
fi
cmp -s $PATCH chibi-runtime/.git/applied.patch || { echo "chibi-runtime/ was made with another patch: move it away and try again" >&2; exit 1; }
B=$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin | tail -1)
mkdir -p target/neon
# slowfpvmlx: the compiler otherwise splits multiply-accumulate in two on cortex-a8
"$B/clang" --target=armv7a-linux-androideabi19 -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp -marm -O3 -ffast-math -Xclang -target-feature -Xclang -slowfpvmlx -fno-pic -ffreestanding -fno-stack-protector -Wall -c neon/kernels.c -o target/neon/kernels.o
"$B/llvm-ar" rcs target/neon/libchibi_neon.a target/neon/kernels.o
touch -c chibi-runtime/crates/core/src/neon.rs # cargo does not notice a changed .a
# The target assumes no FPU. Keep its calling convention, but let the compiler use the instructions
# The encoded form allows a space in the path
CARGO_ENCODED_RUSTFLAGS=$(printf '%s\037' -Ctarget-cpu=cortex-a8 -Ctarget-feature=-soft-float,+vfp3,+neon -Clinker=rust-lld -Clinker-flavor=ld.lld)-L$PWD/target/neon \
  cargo build --release --target armv7-unknown-linux-musleabi
ls -l target/armv7-unknown-linux-musleabi/release/chibi-say target/armv7-unknown-linux-musleabi/release/libchibi_say.a
