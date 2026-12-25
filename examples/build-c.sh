#!/bin/sh
# Links say.c with libchibi_say.a into a static binary for 32-bit ARM. Run ../build.sh first. The C library is musl, which Rust brings along
set -e
NDK=$(cd "${NDK:?set NDK to the Android NDK}" && pwd)
cd "$(dirname "$0")/.."
B=$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin | tail -1)
C="$(rustc --print sysroot)/lib/rustlib/armv7-unknown-linux-musleabi/lib/self-contained"; O=target/armv7-unknown-linux-musleabi/release
"$B/clang" --target=armv7a-linux-androideabi19 -mcpu=cortex-a8 -mfloat-abi=softfp -marm -O2 -fno-pic -fno-stack-protector -Wall -Ilib/include -c examples/say.c -o target/say.o
"$B/ld.lld" -static -s --gc-sections -o target/say "$C/crt1.o" "$C/crti.o" target/say.o "$O/libchibi_say.a" "$C/libunwind.a" "$C/libc.a" "$C/crtn.o"
ls -l target/say
ls -l target/say
