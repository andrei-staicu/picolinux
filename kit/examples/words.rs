// picobuild words.rs      counts the words of the files that are named, or of what is typed
#![no_std]
#![no_main]
extern crate alloc;
use alloc::{collections::BTreeMap, string::String, vec::Vec};
use picolinux::*;

entry!(run);
fn run() {
    let mut count: BTreeMap<String, u32> = BTreeMap::new();
    let mut add = |line: &str| for w in line.split(|c: char| !c.is_alphanumeric()).filter(|w| !w.is_empty()) { *count.entry(w.to_lowercase()).or_insert(0) += 1; };
    let files: Vec<_> = args().skip(1).collect();
    if files.is_empty() { while let Some(l) = read_line() { add(&l); } }
    for f in files { match read_file(f) { Some(b) => add(&String::from_utf8_lossy(&b)), None => { eprintln!("words: cannot read {f}"); quit(1); } } }
    let mut list: Vec<_> = count.iter().collect();
    list.sort_by(|a, b| b.1.cmp(a.1));
    for (w, n) in list.iter().take(10) { println!("{n:6}  {w}"); }
    println!("{} different words, {} ms", list.len(), millis() % 1000);
}
