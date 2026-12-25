# chibi-tts on 32-bit ARM (ARMv7 + NEON)

Runs [chibi-tts and chibi-yomi](https://github.com/simulacra-inc/chibi-runtime) faster than real time on a phone from 2010, with no libraries to
install: Japanese text in, 24 kHz audio out. For programs in C and Rust, for Android from 1.6 on, and from a shell. An unofficial port, not made or endorsed by the authors of chibi-runtime.

## Speed

Sharp IS01 (2010): one Snapdragon S1 core at 998 MHz, 158 MB of RAM, Android 1.6. int4 models, voice mio, one thread, 2026-12-25 (plain Rust: 2026-12-24).

| Sentence | Length | Plain Rust (vfp) | With these kernels |
|---|---|---|---|
| 原因は、設定ファイルの読み込み順だったので、直してから、もう一度確かめました。 | 6.7 s | 0.18x real time | 1.34x |
| 原因は、設定ファイルの読み込み順です。 | 3.2 s | 0.25x | 1.85x |
| テストが2つ失敗しました。 | 2.2 s | 0.28x | 2.04x |

"x real time" is the length of the audio divided by the time it took, reading included. The last column is the middle of three runs, the one before it a single run, with nothing else busy on the phone and the models already in memory;
with other apps working at the same time it drops to about half.

## What is here

- `neon/kernels.c`: the kernels, in C with NEON intrinsics and two of them in assembly. 32-bit ARM's NEON intrinsics are not in stable Rust.
- `patches/armv7-neon.patch`: calls them from chibi-core, chibi-tts and chibi-yomi, only under `cfg(target_arch = "arm")`. Other targets build as before.
- `lib/`: the library. `Speaker` in Rust, `include/chibi_say.h` in C, with the text front end ported from `js/frontend.js`.
- `cli/`: `chibi-say`, a small program around the library.
- `android/`: `ChibiVoice.java`, which an app copies in, and a sample app.
- `examples/say.c`: the smallest C program.

## Build and run

```sh
rustup target add armv7-unknown-linux-musleabi
NDK=~/Library/Android/sdk/ndk/25.x.x sh build.sh     # clones chibi-runtime at the commit the patch is for
adb push target/armv7-unknown-linux-musleabi/release/chibi-say /data/local/tmp/
echo 'こんにちは。' | ./chibi-say <folder> mio > out.bin   # on the phone
```

It needs Rust 1.88 or later (tried with 1.98; the flags that turn NEON on are unstable, so a later Rust may refuse them) and the Android NDK (r23 to r28). `out.bin` is not plain PCM: each sentence is its number of samples (4 bytes, little-endian) and then the
samples, and a 0 ends each line of text.

`build.sh` also writes `libchibi_say.a`. The same crates build for the computer at hand with `cargo build --release`, once `build.sh` has fetched the sources.

The folder holds `chibi-tts-int4.gguf`, `chibi-yomi-int4.gguf` and `words.tsv`. They come from the authors' Hugging Face repositories, are not included and have licenses of their own: read those before you ship an app with the models in it.

### C

```c
chibi_speaker *s = chibi_open("models", "mio", 1, error, sizeof error);
chibi_say(s, "こんにちは。", on_audio, user, error, sizeof error);   /* on_audio gets the samples of one sentence at a time */
chibi_close(s);
```

`sh examples/build-c.sh` links the example into a static binary for ARM. Rust's musl target is static only, so `libchibi_say.a` cannot go into a `.so` that
an Android app loads. An app runs the program instead, as the next part does.

### Android 1.6 and later

```java
ChibiVoice.unpack(this, getFilesDir());             // the program and the models, from assets; takes seconds, so call it from a thread
ChibiVoice voice = new ChibiVoice(getFilesDir(), "mio", 1, listener);
voice.say("こんにちは。");                            // returns at once; the next sentence is made while one is playing
voice.stop();
```

`SDK=<Android SDK> MODELS=<folder> sh android/build.sh` builds the sample app (11 MB with the models). It needs JDK 17 and build-tools 34. Store the models uncompressed (`aapt -0 ""`):
Android 1.6 cannot open a large compressed asset. An app that targets Android 10 or later may not run a program from its files folder,
and recent Androids refuse to install an app made for a version as old as the sample is.

The process used about 11 MB of memory on the IS01 while speaking. The first sentence after a while is slow, because the OS has dropped the models from
memory: reading took 2.7 s instead of 0.3 s.

## What made the difference

- The compiler split each multiply-accumulate in two and spilled values to memory. Written in assembly, the attention products ran twice as fast.
- Large products copy the weights into small tiles first, so that they stay in the cache.
- int4 weights are unpacked once for four outputs and reused for every row.

## Limits

- The output is not bit-identical to plain chibi-runtime: `exp`, `gelu`, softmax, the pulse train and the noise use faster approximations, ties round the other way,
  and block scales below 6.1e-5 count as 0. A speech recognizer read the same words
  from both. One person compared 12 pairs without being told which was which, and found most of them alike and a few different; the answers were not kept,
  so there are no counts, nor which one sounded better.
- `cfg(target_arch = "arm")` assumes NEON. A CPU without it will crash.
- Tried only on the IS01, and the C interface also on a Mac.
- In Java, `stop` silences at once, but new text waits until the one or two sentences already given to the program are made. In C, returning non-zero from the
  callback stops before the next sentence.
- What has no Japanese reading, such as an emoji or Hangul, is skipped without an error.

## License

Apache-2.0, as chibi-runtime. `lib/src/text.rs` and the patch are derived from it and change it.
