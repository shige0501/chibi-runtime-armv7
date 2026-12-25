//! Splits text into sentences and turns the reading into the ids of chibi-tts: a port of the parts of chibi-runtime's js/frontend.js this needs.
//! Derived from chibi-runtime (Apache-2.0), rewritten in Rust and changed.
const ENDS: &str = "。．！？!?…";
const OPENING: &str = "「『（(【〈《“‘";
const CLOSING: &str = "」』）)】〉》\"'”’";

/// Splits after the marks that end a sentence, but not inside brackets
pub fn sentences(text: &str) -> Vec<String> {
    let mut parts: Vec<String> = Vec::new();
    for line in text.split(['\r', '\n']) {
        let chars: Vec<char> = line.split_whitespace().collect::<Vec<_>>().join(" ").chars().collect();
        let (mut current, mut depth, mut ended) = (String::new(), 0, false);
        for (i, &c) in chars.iter().enumerate() {
            if ended && (CLOSING.contains(c) || ENDS.contains(c)) { parts.last_mut().unwrap().push(c); continue; }
            ended = false;
            current.push(c);
            let point = c == '．' && i > 0 && i + 1 < chars.len() && chars[i - 1].is_numeric() && chars[i + 1].is_numeric();
            if OPENING.contains(c) { depth += 1 }
            else if CLOSING.contains(c) && depth > 0 { depth -= 1 }
            else if ENDS.contains(c) && depth == 0 && !point { parts.push(std::mem::take(&mut current)); ended = true }
        }
        if !current.trim().is_empty() { parts.push(current) }
    }
    let spoken = |s: &str| s.chars().any(char::is_alphanumeric);
    let mut merged: Vec<String> = Vec::new();
    for p in parts {
        if !spoken(&p) && let Some(last) = merged.last_mut() { last.push_str(&p) } else { merged.push(p) }
    }
    merged.retain(|p| spoken(p));
    merged.iter().map(|p| { let p = p.trim(); if p.ends_with(|c| ENDS.contains(c) || CLOSING.contains(c) || "、，,".contains(c)) { p.to_string() } else { format!("{p}。") } }).collect()
}

/// Splits a sentence that is too long
pub fn shorter(text: &str) -> Vec<String> {
    let pieces: Vec<String> = text.split_inclusive(['、', '，', ',', '；', ';', '：', ':']).map(String::from).collect();
    if pieces.len() > 1 { return pieces }
    let c: Vec<char> = text.chars().collect();
    if c.len() < 2 { return vec![] }
    let half = c.len().div_ceil(2);
    vec![c[..half].iter().collect(), c[half..].iter().collect()]
}

const FALL: usize = 3;
const VOICELESS: [&str; 15] = ["k", "s", "t", "h", "p", "f", "sh", "ch", "ts", "ky", "hy", "py", "fy", "ty", "kw"];
const FRICATIVES: [&str; 6] = ["s", "sh", "h", "f", "hy", "fy"];
const MORA_END: [&str; 12] = ["a", "i", "u", "e", "o", "A", "I", "U", "E", "O", "N", "cl"];
const SPECIALS: [&str; 8] = ["<pad>", "<bos>", "<eos>", "<sp>", "<unk>", "_", "?", "!"];
fn last(s: &str) -> bool { matches!(s, "_" | "?" | "!" | "<eos>") }

struct Mora { onset: Vec<String>, end: usize, pitch: usize, after: String }

/// Devoices vowels (rule devoice-v2)
fn devoice(symbols: &[String], stress: &[usize], phone: impl Fn(&str) -> bool) -> Vec<String> {
    let mut morae: Vec<Mora> = Vec::new();
    let mut onset = Vec::new();
    for (i, s) in symbols.iter().enumerate() {
        if s == "<sp>" || last(s) {
            if let Some(m) = morae.last_mut() && (m.after.is_empty() || m.after == "<sp>") { m.after = s.clone() }
        } else if MORA_END.contains(&s.as_str()) {
            morae.push(Mora { onset: std::mem::take(&mut onset), end: i, pitch: stress[i], after: String::new() });
        } else if phone(s) { onset.push(s.clone()) }
    }
    let candidate = |m: &Mora| matches!(symbols[m.end].as_str(), "i" | "u") && m.onset.last().is_some_and(|o| VOICELESS.contains(&o.as_str()));
    let can = |k: usize| {
        let m = &morae[k];
        if last(&m.after) || k + 1 == morae.len() { return m.onset.last().is_some_and(|o| o == "s") && symbols[m.end] == "u" }
        let next = &morae[k + 1];
        m.pitch != FALL && symbols[next.end] != "cl" && next.onset.first().is_some_and(|o| VOICELESS.contains(&o.as_str()))
    };
    let mut done = vec![false; morae.len()];
    let mut k = 0;
    while k < morae.len() {
        if !candidate(&morae[k]) || (k > 0 && done[k - 1]) || !can(k) { k += 1; continue }
        if let Some(next) = morae.get(k + 1) && !last(&morae[k].after)
            && next.onset.first().is_some_and(|o| FRICATIVES.contains(&o.as_str())) && candidate(next) && can(k + 1) {
            done[k + 1] = true; k += 2; continue;
        }
        done[k] = true; k += 1;
    }
    let mut out = symbols.to_vec();
    for (m, d) in morae.iter().zip(done) { if d { out[m.end] = out[m.end].to_uppercase() } }
    out
}

/// Symbols and pitch of the reading -> ids and pitch for chibi-tts
pub fn ids(symbols: &[String], pitch: &[usize], known: &[String], levels: usize) -> Option<(Vec<usize>, Vec<usize>)> {
    let id = |s: &str| known.iter().position(|k| k == s);
    let phone = |s: &str| !SPECIALS.contains(&s) && id(s).is_some();
    let named: Vec<String> = symbols.iter().map(|s| if id(s).is_some() { s.clone() } else { "<unk>".into() }).collect();
    if !named.iter().any(|s| phone(s) || s == "<unk>") { return None }
    let out = devoice(&named, pitch, phone);
    Some((out.iter().map(|s| id(s).unwrap()).collect(), pitch.iter().map(|&p| if levels != 4 && p == FALL { 2 } else { p }).collect()))
}
