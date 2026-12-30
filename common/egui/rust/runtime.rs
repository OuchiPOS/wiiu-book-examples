use std::cell::UnsafeCell;
#[cfg(target_arch = "powerpc")]
use std::panic;

pub use abi::{CafeEguiFrameOutput, CafeEguiInput};
use app::CafeEguiApp;

const ABI_VERSION: u32 = 3;

struct GlobalState(UnsafeCell<Option<CafeEguiApp>>);

// The C ABI is main-thread-only. All exported functions are serialized by the
// sample's main loop, so the UnsafeCell is never concurrently accessed.
unsafe impl Sync for GlobalState {}

static STATE: GlobalState = GlobalState(UnsafeCell::new(None));

fn with_app_mut<T>(f: impl FnOnce(&mut CafeEguiApp) -> T) -> Result<T, ()> {
    let state = unsafe { &mut *STATE.0.get() };
    state.as_mut().map(f).ok_or(())
}

#[unsafe(no_mangle)]
pub extern "C" fn cafe_egui_abi_version() -> u32 {
    ABI_VERSION
}

#[unsafe(no_mangle)]
/// Initializes egui using the Wii U system font supplied by the C platform layer.
///
/// # Safety
///
/// `font_data` must point to `font_size` readable bytes for the duration of
/// this call. All exported functions must be called from the main thread.
pub unsafe extern "C" fn cafe_egui_init(font_data: *const u8, font_size: u32) -> i32 {
    if font_data.is_null() || font_size == 0 {
        return -1;
    }

    let state = unsafe { &mut *STATE.0.get() };
    if state.is_some() {
        return -2;
    }

    #[cfg(target_arch = "powerpc")]
    panic::set_hook(Box::new(|info| {
        // Report source location only: panic payloads can contain payment data.
        let message = match info.location() {
            Some(location) => {
                let mut parts = location.file().rsplit('/');
                let file = parts.next().unwrap_or("unknown");
                let dir = parts.next().unwrap_or("unknown");
                format!("Rust panic in Wii U egui application\n{dir}/{file}:{}:{}", location.line(), location.column())
            }
            None => "Rust panic in Wii U egui application".to_owned(),
        };
        unsafe { platform_rust_panic(message.as_ptr(), message.len()) }
    }));

    let font = unsafe { std::slice::from_raw_parts(font_data, font_size as usize) }.to_vec();
    match CafeEguiApp::new(font) {
        Ok(app) => {
            *state = Some(app);
            0
        }
        Err(()) => -3,
    }
}

#[unsafe(no_mangle)]
/// Runs one egui frame and returns renderer-facing buffers owned by Rust.
///
/// # Safety
///
/// `input` and `output` must be valid for one readable/writable value. Returned
/// pointers remain valid until the next frame or shutdown.
pub unsafe extern "C" fn cafe_egui_run_frame(
    input: *const CafeEguiInput,
    output: *mut CafeEguiFrameOutput,
) -> u32 {
    let (Some(input), Some(output)) = (unsafe { input.as_ref() }, unsafe { output.as_mut() })
    else {
        return abi::ACTION_ERROR;
    };

    match with_app_mut(|app| app.run_frame(input, output)) {
        Ok(action) => action,
        Err(()) => abi::ACTION_ERROR,
    }
}

#[unsafe(no_mangle)]
/// Copies the pending software-keyboard field value as nul-terminated UTF-8.
///
/// # Safety
///
/// `buffer` must point to `capacity` writable bytes. This must be called from
/// the main thread after `cafe_egui_run_frame` requests the keyboard.
pub unsafe extern "C" fn cafe_egui_keyboard_initial_text(buffer: *mut u8, capacity: u32) -> u32 {
    if buffer.is_null() || capacity == 0 {
        return 0;
    }
    let Ok(text) = with_app_mut(|app| app.keyboard_initial_text()) else {
        unsafe { buffer.write(0) };
        return 0;
    };

    let maximum = capacity.saturating_sub(1) as usize;
    let mut length = text.len().min(maximum);
    while !text.is_char_boundary(length) {
        length -= 1;
    }
    unsafe {
        std::ptr::copy_nonoverlapping(text.as_ptr(), buffer, length);
        buffer.add(length).write(0);
    }
    length as u32
}

#[unsafe(no_mangle)]
pub extern "C" fn cafe_egui_keyboard_mode() -> u32 {
    with_app_mut(|app| app.keyboard_mode()).unwrap_or(abi::KEYBOARD_MODE_TEXT)
}

#[unsafe(no_mangle)]
pub extern "C" fn cafe_egui_shutdown() {
    let state = unsafe { &mut *STATE.0.get() };
    *state = None;
}

#[cfg(target_arch = "powerpc")]
unsafe extern "C" {
    fn platform_rust_panic(message: *const u8, length: usize) -> !;
}

#[cfg(all(target_pointer_width = "32", target_arch = "powerpc"))]
const _: () = {
    assert!(std::mem::size_of::<CafeEguiInput>() == 560);
    assert!(std::mem::size_of::<abi::CafeEguiTextureId>() == 16);
    assert!(std::mem::size_of::<abi::CafeEguiVertex>() == 20);
    assert!(std::mem::size_of::<abi::CafeEguiTextureUpdate>() == 56);
    assert!(std::mem::size_of::<abi::CafeEguiDraw>() == 48);
    assert!(std::mem::size_of::<CafeEguiFrameOutput>() == 32);
};

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn exported_abi_version_is_stable() {
        assert_eq!(cafe_egui_abi_version(), 3);
    }

    #[test]
    fn null_init_is_rejected() {
        assert_eq!(unsafe { cafe_egui_init(std::ptr::null(), 0) }, -1);
    }
}
