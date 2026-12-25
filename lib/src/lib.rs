//! Japanese text to speech with chibi-yomi and chibi-tts. `Speaker` is the Rust interface; `include/chibi_say.h` is the same for C.
mod c;
mod text;
use chibi_core::gguf::{self, Gguf};
use std::mem::ManuallyDrop;
use std::time::Instant;
use unicode_normalization::UnicodeNormalization;

/// Samples a second: 16-bit, mono
pub const RATE: u32 = 24000;

unsafe extern "C" {
    fn mmap(at: *mut u8, length: usize, protection: i32, flags: i32, file: i32, offset: i64) -> *mut u8;
    fn munmap(at: *mut u8, length: usize) -> i32;
}
/// A mapped file: the OS can drop its pages when memory is short
struct Map(*mut u8, usize);
impl Map {
    fn open(path: &str) -> Result<Map, String> {
        let at = |e: std::io::Error| format!("{path}: {e}");
        let f = std::fs::File::open(path).map_err(at)?;
        let n = f.metadata().map_err(at)?.len() as usize;
        if n == 0 { return Err(format!("{path}: empty")) }
        let p = unsafe { mmap(std::ptr::null_mut(), n, 1, 2, std::os::fd::AsRawFd::as_raw_fd(&f), 0) }; // PROT_READ, MAP_PRIVATE
        if p as isize == -1 { return Err(at(std::io::Error::last_os_error())) }
        Ok(Map(p, n))
    }
    /// The caller must drop everything that borrows the bytes before the map
    unsafe fn bytes(&self) -> &'static [u8] { unsafe { std::slice::from_raw_parts(self.0, self.1) } }
}
impl Drop for Map { fn drop(&mut self) { unsafe { munmap(self.0, self.1); } } }
unsafe impl Send for Map {} // read-only

struct Models { yomi: chibi_yomi::model::Model<'static>, words: chibi_yomi::words::Words, tts: chibi_tts::model::Model<'static>, voice: usize, speed: f32, log: bool }

/// The loaded models. It holds about the size of the files in address space, most of which the OS can page out
pub struct Speaker { models: ManuallyDrop<Models>, files: ManuallyDrop<Vec<(Gguf<'static>, Map)>> }

impl Drop for Speaker {
    fn drop(&mut self) { unsafe { ManuallyDrop::drop(&mut self.models); ManuallyDrop::drop(&mut self.files) } } // the models borrow the files
}

impl Speaker {
    /// `dir` holds chibi-tts-int4.gguf, chibi-yomi-int4.gguf and words.tsv. `speed` 1.0 is normal
    pub fn open(dir: &str, voice: &str, speed: f32) -> Result<Speaker, String> {
        if !(0.25..=4.0).contains(&speed) { return Err("speed must be 0.25 to 4".into()) }
        let read = |name: &str| { let m = Map::open(&format!("{dir}/{name}"))?; Ok::<_, String>((gguf::read(unsafe { m.bytes() })?, m)) };
        let files = vec![read("chibi-yomi-int4.gguf")?, read("chibi-tts-int4.gguf")?];
        let tts = chibi_tts::model::Model::new(&files[1].0)?;
        let at = tts.config.voices.iter().position(|v| v == voice).ok_or_else(|| format!("voice must be one of {:?}", tts.config.voices))?;
        let tsv: String = std::fs::read_to_string(format!("{dir}/words.tsv")).map_err(|e| format!("words.tsv: {e}"))?.nfkc().collect();
        let models = Models { yomi: chibi_yomi::model::Model::new(&files[0].0)?, words: chibi_yomi::words::Words::parse(&tsv)?, tts, voice: at, speed, log: false };
        Ok(Speaker { models: ManuallyDrop::new(models), files: ManuallyDrop::new(files) })
    }
    /// Writes the time each sentence took to stderr
    pub fn log(&mut self, on: bool) { self.models.log = on }
    /// Reads the text aloud, one sentence at a time, so the first sound comes early. `audio` gets each sentence's samples and returns false to stop.
    /// A sentence that fails is skipped; the last error is returned after the rest was read
    pub fn say(&self, text: &str, mut audio: impl FnMut(&[i16]) -> bool) -> Result<(), String> {
        let mut result = Ok(());
        for line in text.lines() {
            for s in text::sentences(line) {
                match self.models.sentence(&s, &mut audio, 0) { Ok(true) => {} Ok(false) => return result, Err(e) => result = Err(e) }
            }
        }
        result
    }
}

impl Models {
    fn sentence(&self, s: &str, out: &mut dyn FnMut(&[i16]) -> bool, depth: usize) -> Result<bool, String> {
        let t = Instant::now();
        let s: String = s.nfkc().collect::<String>().trim().into();
        let (found, spans) = self.words.find(&s, &Default::default());
        let c = &self.tts.config;
        let input = match self.yomi.read(&found, &spans) {
            Err(_) => None, // too long
            Ok(r) => {
                let l = match chibi_yomi::layer1::layer1(&found, &r.tokens, &r.long) {
                    Err(e) if e == "nothing to read" => return Ok(true), // such as an emoji or Hangul; chibi-runtime skips it too
                    l => l?,
                };
                let symbols: Vec<String> = l.symbols.iter().map(|s| s.to_string()).collect();
                let pitch: Vec<usize> = l.pitch.iter().map(|&p| p as usize).collect();
                match text::ids(&symbols, &pitch, &c.symbols, c.pitch_values) {
                    None => return Ok(true), // nothing to read
                    Some(x) => (x.0.len() <= c.max_tokens - 12).then_some(x),
                }
            }
        };
        let Some((ids, stress)) = input else { return self.pieces(&s, out, depth) };
        let read = t.elapsed();
        let o = chibi_tts::model::Options { voice: self.voice, speed: self.speed, pitch_shift: 0.0, pitch_range: 1.0, seed: 0 };
        let audio = match self.tts.synthesize(&ids, &stress, &o, None, None) {
            Err(e) if e.contains("max_frames") => return self.pieces(&s, out, depth), // over 30 seconds, as at a low speed
            a => a?.audio,
        };
        let peak = audio.iter().fold(0f32, |m, v| m.max(v.abs()));
        let gain = 32767.0 * if peak > 0.99 { 0.99 / peak } else { 1.0 };
        let pcm: Vec<i16> = audio.iter().map(|v| (v * gain) as i16).collect();
        let (total, length) = (t.elapsed().as_secs_f32(), pcm.len() as f32 / RATE as f32);
        if self.log { eprintln!("audio {length:.2}s reading {:.3}s total {total:.3}s {:.2}x real time", read.as_secs_f32(), length / total) }
        Ok(out(&pcm))
    }
    /// A sentence that is too long, in smaller parts. A part that fails does not take the others with it
    fn pieces(&self, s: &str, out: &mut dyn FnMut(&[i16]) -> bool, depth: usize) -> Result<bool, String> {
        let parts = text::shorter(s);
        if depth > 10 || parts.is_empty() { return Err("cannot split the sentence".into()) }
        let mut result = Ok(true);
        for part in parts {
            match self.sentence(&part, out, depth + 1) { Ok(true) => {} Ok(false) => return Ok(false), Err(e) => result = Err(e) }
        }
        result
    }
}
