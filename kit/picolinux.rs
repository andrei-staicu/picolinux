//! What a Rust program needs on PicoLinux: printing, memory (so `alloc` works: Vec, String, Box), arguments, files, pins.
#![no_std]
extern crate alloc;
use alloc::{string::String, vec::Vec};
use core::{alloc::{GlobalAlloc, Layout}, ffi::{c_char, CStr}, fmt};

extern "C" {
    fn malloc(n: usize) -> *mut u8; fn free(p: *mut u8); fn realloc(p: *mut u8, n: usize) -> *mut u8;
    fn write(fd: i32, p: *const u8, n: usize) -> i32; fn read(fd: i32, p: *mut u8, n: usize) -> i32; fn open(p: *const c_char, flags: i32, mode: i32) -> i32; fn close(fd: i32) -> i32;
    fn exit(code: i32) -> !; fn system(p: *const c_char) -> i32;
    fn gpio_mode(p: i32, m: i32); fn gpio_write(p: i32, v: i32); fn gpio_read(p: i32) -> i32; fn gpio_toggle(p: i32); fn adc_read(c: i32) -> i32; #[link_name = "led"] fn c_led(on: i32); #[link_name = "millis"] fn c_millis() -> u32; #[link_name = "micros"] fn c_micros() -> u32; fn usleep(us: u32) -> i32;
}

struct Heap;
unsafe impl GlobalAlloc for Heap {
    unsafe fn alloc(&self, l: Layout) -> *mut u8 { if l.align() > 8 { core::ptr::null_mut() } else { malloc(l.size()) } }
    unsafe fn dealloc(&self, p: *mut u8, _: Layout) { free(p) }
    unsafe fn realloc(&self, p: *mut u8, _: Layout, n: usize) -> *mut u8 { realloc(p, n) }
}
#[global_allocator]
static HEAP: Heap = Heap;

/// Output for `print!`; a line goes out in one piece.
pub struct Out(pub i32);
static mut LINE: ([u8; 128], usize) = ([0; 128], 0);
impl fmt::Write for Out {
    fn write_str(&mut self, s: &str) -> fmt::Result {
        if self.0 != 1 { put(self.0, s.as_bytes()); return Ok(()); }
        unsafe { let l = &mut *core::ptr::addr_of_mut!(LINE); for &b in s.as_bytes() { l.0[l.1] = b; l.1 += 1; if b == b'\n' || l.1 == 128 { put(1, &l.0[..l.1]); l.1 = 0; } } }
        Ok(())
    }
}
/// Sends out what `print!` has kept so far.
pub fn flush() { unsafe { let l = &mut *core::ptr::addr_of_mut!(LINE); put(1, &l.0[..l.1]); l.1 = 0; } }
fn put(fd: i32, mut b: &[u8]) { while !b.is_empty() { let n = unsafe { write(fd, b.as_ptr(), b.len()) }; if n <= 0 { return; } b = &b[n as usize..]; } }
#[macro_export] macro_rules! print { ($($a:tt)*) => {{ use core::fmt::Write; let _ = write!($crate::Out(1), $($a)*); }}; }
#[macro_export] macro_rules! println { () => { $crate::print!("\n") }; ($($a:tt)*) => {{ use core::fmt::Write; let _ = writeln!($crate::Out(1), $($a)*); }}; }
#[macro_export] macro_rules! eprintln { ($($a:tt)*) => {{ use core::fmt::Write; let _ = writeln!($crate::Out(2), $($a)*); }}; }

#[panic_handler]
fn panic(i: &core::panic::PanicInfo) -> ! { use fmt::Write; flush(); let _ = writeln!(Out(2), "{i}"); unsafe { exit(101) } }

static mut ARGS: (i32, *const *const c_char) = (0, core::ptr::null());
#[doc(hidden)] pub fn begin(c: i32, v: *const *const c_char, f: fn()) -> i32 { unsafe { ARGS = (c, v); } f(); flush(); 0 }
/// `entry!(run);` makes `fn run()` the program.
#[macro_export] macro_rules! entry { ($f:path) => { #[no_mangle] pub extern "C" fn main(c: i32, v: *const *const core::ffi::c_char) -> i32 { $crate::begin(c, v, $f) } }; }
/// The words of the command line; the first is the program's name.
pub fn args() -> impl Iterator<Item = &'static str> { let (c, v) = unsafe { ARGS }; (0..c as usize).map(move |i| unsafe { CStr::from_ptr(*v.add(i)).to_str().unwrap_or("?") }) }
pub fn quit(code: i32) -> ! { flush(); unsafe { exit(code) } }

fn cstr(s: &str) -> Vec<u8> { let mut v = Vec::from(s.as_bytes()); v.push(0); v }
fn drain(fd: i32) -> Vec<u8> { let mut v = Vec::new(); let mut b = [0u8; 256]; loop { let n = unsafe { read(fd, b.as_mut_ptr(), 256) }; if n <= 0 { return v; } v.extend_from_slice(&b[..n as usize]); } }
pub fn read_file(path: &str) -> Option<Vec<u8>> { let p = cstr(path); let fd = unsafe { open(p.as_ptr() as _, 0, 0) }; if fd < 0 { return None; } let v = drain(fd); unsafe { close(fd); } Some(v) }
pub fn write_file(path: &str, data: &[u8]) -> bool { let p = cstr(path); let fd = unsafe { open(p.as_ptr() as _, 0o1101, 0o644) }; if fd < 0 { return false; } put(fd, data); unsafe { close(fd); } true }
/// A line from the keyboard, without its end; None when there are no more.
pub fn read_line() -> Option<String> { let mut v = Vec::new(); let mut b = [0u8]; flush(); loop { if unsafe { read(0, b.as_mut_ptr(), 1) } <= 0 { if v.is_empty() { return None; } break; } if b[0] == b'\n' { break; } v.push(b[0]); } Some(String::from_utf8_lossy(&v).into_owned()) }
/// Runs a shell command: its exit status.
pub fn shell(cmd: &str) -> i32 { let p = cstr(cmd); flush(); let r = unsafe { system(p.as_ptr() as _) }; if r < 0 { r } else { r >> 8 & 255 } }

pub fn sleep_ms(ms: u32) { flush(); unsafe { usleep(ms * 1000); } }
pub fn millis() -> u32 { unsafe { c_millis() } }
pub fn micros() -> u32 { unsafe { c_micros() } }
pub fn led(on: bool) { unsafe { c_led(on as i32) } }
/// A pin, 0 to 22 or 26 to 28.
#[derive(Clone, Copy)] pub struct Pin(pub u8);
impl Pin {
    pub fn output(n: u8) -> Pin { unsafe { gpio_mode(n as i32, 1); } Pin(n) }
    pub fn input(n: u8) -> Pin { unsafe { gpio_mode(n as i32, 0); } Pin(n) }
    pub fn input_pullup(n: u8) -> Pin { unsafe { gpio_mode(n as i32, 2); } Pin(n) }
    pub fn set(self, on: bool) { unsafe { gpio_write(self.0 as i32, on as i32) } }
    pub fn toggle(self) { unsafe { gpio_toggle(self.0 as i32) } }
    pub fn high(self) -> bool { unsafe { gpio_read(self.0 as i32) != 0 } }
}
/// 0 to 4095 on GP26, GP27 or GP28 (channels 0 to 2).
pub fn analog(channel: u8) -> u16 { unsafe { adc_read(channel as i32) as u16 } }
