//! The C interface, see include/chibi_say.h
use crate::Speaker;
use std::ffi::{CStr, c_char, c_int, c_void};

type Audio = Option<unsafe extern "C" fn(*mut c_void, *const i16, usize) -> c_int>;

/// Copies as much of the message as fits, cut at a character
unsafe fn tell(message: &str, to: *mut c_char, size: usize) {
    if to.is_null() || size == 0 { return }
    let mut n = message.len().min(size - 1);
    while !message.is_char_boundary(n) { n -= 1 }
    unsafe { std::ptr::copy_nonoverlapping(message.as_ptr(), to as *mut u8, n); *to.add(n) = 0 }
}
unsafe fn string<'a>(p: *const c_char, what: &str) -> Result<&'a str, String> {
    if p.is_null() { return Err(format!("{what} is NULL")) }
    unsafe { CStr::from_ptr(p) }.to_str().map_err(|_| format!("{what} is not UTF-8"))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn chibi_open(dir: *const c_char, voice: *const c_char, speed: f32, error: *mut c_char, error_size: usize) -> *mut Speaker {
    let open = || unsafe { Speaker::open(string(dir, "dir")?, string(voice, "voice")?, speed) };
    match open() {
        Ok(s) => Box::into_raw(Box::new(s)),
        Err(e) => { unsafe { tell(&e, error, error_size) }; std::ptr::null_mut() }
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn chibi_say(s: *const Speaker, text: *const c_char, audio: Audio, user: *mut c_void, error: *mut c_char, error_size: usize) -> c_int {
    let say = || unsafe {
        let s = s.as_ref().ok_or("the speaker is NULL")?;
        let audio = audio.ok_or("the audio function is NULL")?;
        s.say(string(text, "text")?, |pcm| audio(user, pcm.as_ptr(), pcm.len()) == 0)
    };
    match say() { Ok(()) => 0, Err(e) => { unsafe { tell(&e, error, error_size) }; -1 } }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn chibi_close(s: *mut Speaker) { if !s.is_null() { drop(unsafe { Box::from_raw(s) }) } }
