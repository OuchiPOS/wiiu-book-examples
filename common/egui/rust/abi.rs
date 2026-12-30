#![allow(dead_code)]

pub const BUTTON_A: u32 = 1 << 0;
pub const BUTTON_B: u32 = 1 << 1;
pub const BUTTON_PLUS: u32 = 1 << 2;
pub const BUTTON_LEFT: u32 = 1 << 3;
pub const BUTTON_UP: u32 = 1 << 4;
pub const BUTTON_RIGHT: u32 = 1 << 5;
pub const BUTTON_DOWN: u32 = 1 << 6;

pub const DEVICE_GAMEPAD_CONNECTED: u32 = 1 << 0;
pub const DEVICE_APP_FOREGROUND: u32 = 1 << 1;

pub const TOUCH_DOWN: u32 = 1 << 0;
pub const TOUCH_MOVE: u32 = 1 << 1;
pub const TOUCH_UP: u32 = 1 << 2;
pub const TOUCH_HELD: u32 = 1 << 3;

pub const ACTION_EXIT: u32 = 1 << 0;
pub const ACTION_OPEN_KEYBOARD: u32 = 1 << 1;
pub const ACTION_ERROR: u32 = 1 << 31;

pub const KEYBOARD_COMMIT: u32 = 1 << 0;
pub const KEYBOARD_CANCEL: u32 = 1 << 1;
pub const KEYBOARD_TEXT_CAPACITY: usize = 512;
pub const KEYBOARD_MODE_TEXT: u32 = 0;
pub const KEYBOARD_MODE_NUMPAD: u32 = 1;
pub const KEYBOARD_MODE_NUMPAD_SECRET: u32 = 2;

pub const TEXTURE_MANAGED: u32 = 0;
pub const TEXTURE_USER: u32 = 1;
pub const FILTER_NEAREST: u32 = 0;
pub const FILTER_LINEAR: u32 = 1;
pub const WRAP_CLAMP: u32 = 0;
pub const WRAP_REPEAT: u32 = 1;
pub const WRAP_MIRRORED_REPEAT: u32 = 2;

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CafeEguiInput {
    pub delta_time_ms: u32,
    pub pressed: u32,
    pub held: u32,
    pub released: u32,
    pub device_flags: u32,
    pub touch_flags: u32,
    pub touch_x: f32,
    pub touch_y: f32,
    pub left_x: f32,
    pub left_y: f32,
    pub keyboard_flags: u32,
    pub keyboard_text_length: u32,
    pub keyboard_text_utf8: [u8; KEYBOARD_TEXT_CAPACITY],
}

impl Default for CafeEguiInput {
    fn default() -> Self {
        Self {
            delta_time_ms: 0,
            pressed: 0,
            held: 0,
            released: 0,
            device_flags: 0,
            touch_flags: 0,
            touch_x: 0.0,
            touch_y: 0.0,
            left_x: 0.0,
            left_y: 0.0,
            keyboard_flags: 0,
            keyboard_text_length: 0,
            keyboard_text_utf8: [0; KEYBOARD_TEXT_CAPACITY],
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct CafeEguiTextureId {
    pub kind: u32,
    pub reserved: u32,
    pub value: u64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct CafeEguiVertex {
    pub pos: [f32; 2],
    pub uv: [f32; 2],
    pub color: [u8; 4],
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CafeEguiTextureUpdate {
    pub texture: CafeEguiTextureId,
    pub x: u32,
    pub y: u32,
    pub width: u32,
    pub height: u32,
    pub pixels_rgba: *const u8,
    pub row_bytes: u32,
    pub magnification: u32,
    pub minification: u32,
    pub wrap_mode: u32,
    pub is_whole: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CafeEguiDraw {
    pub clip_rect: [f32; 4],
    pub texture: CafeEguiTextureId,
    pub vertices: *const CafeEguiVertex,
    pub vertex_count: u32,
    pub indices: *const u32,
    pub index_count: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct CafeEguiFrameOutput {
    pub clear_color_rgba: u32,
    pub texture_updates: *const CafeEguiTextureUpdate,
    pub texture_update_count: u32,
    pub draws: *const CafeEguiDraw,
    pub draw_count: u32,
    pub texture_frees: *const CafeEguiTextureId,
    pub texture_free_count: u32,
    pub skipped_callback_count: u32,
}
