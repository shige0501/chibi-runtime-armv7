//! chibi-say <model folder> [voice [speed]]: reads each line of stdin aloud. For every sentence it writes the number of samples (4 bytes, LE) and
//! 16-bit 24 kHz mono samples to stdout, and a length of 0 at the end of the line. Times go to stderr.
use std::io::{BufRead, Write};
use std::time::Instant;

fn fail(e: &str) -> ! { eprintln!("ERROR {e}"); std::process::exit(1) }

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let dir = a.get(1).unwrap_or_else(|| fail("usage: chibi-say <model folder> [voice [speed]]"));
    let speed = a.get(3).map_or(Ok(1.0), |s| s.parse()).unwrap_or_else(|_| fail("speed must be a number"));
    let t = Instant::now();
    let mut speaker = chibi_say::Speaker::open(dir, a.get(2).map_or("mio", |s| s), speed).unwrap_or_else(|e| fail(&e));
    speaker.log(true);
    eprintln!("READY {:.2}s", t.elapsed().as_secs_f32());
    let mut out = std::io::stdout().lock();
    let mut input = std::io::stdin().lock();
    loop {
        let mut line = Vec::new();
        match input.read_until(b'\n', &mut line) { Ok(0) => break, Ok(_) => {} Err(e) => fail(&e.to_string()) }
        let line = String::from_utf8_lossy(&line);
        if line.contains('\u{fffd}') { eprintln!("ERROR the text is not UTF-8") }
        let mut lost = false; // nobody reads the output any more
        let said = speaker.say(&line, |pcm| {
            let mut b = Vec::with_capacity(4 + pcm.len() * 2);
            b.extend_from_slice(&(pcm.len() as u32).to_le_bytes());
            for v in pcm { b.extend_from_slice(&v.to_le_bytes()) }
            lost = out.write_all(&b).and_then(|_| out.flush()).is_err();
            !lost
        });
        if let Err(e) = said { eprintln!("ERROR {e}") }
        if lost || out.write_all(&[0; 4]).and_then(|_| out.flush()).is_err() { break }
    }
}
