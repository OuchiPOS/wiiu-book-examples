#![no_std]

extern crate alloc;

mod allocator;

use alloc::{ffi::CString, format};
use core::ffi::{c_char, c_int};

unsafe extern "C" {
    fn WHBProcInit();
    fn WHBLogConsoleInit() -> c_int;
    fn WHBLogPrint(message: *const c_char) -> c_int;
    fn WHBLogConsoleDraw();
    fn run_clock();
}

#[unsafe(no_mangle)]
pub extern "C" fn main(_argc: c_int, _argv: *mut *mut c_char) -> c_int {
    unsafe {
        WHBProcInit();
        WHBLogConsoleInit();
        let lang = "Rust";
        let message = CString::new(format!("Hello world from {lang}!")).unwrap();
        WHBLogPrint(message.as_ptr());
        WHBLogConsoleDraw();
        run_clock();
    }
    0
}

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    loop { core::hint::spin_loop(); }
}
