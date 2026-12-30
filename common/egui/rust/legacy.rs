use std::ffi::{CStr, c_char};
use std::sync::Arc;

use egui::{
    Align2, Color32, Context, FontData, FontDefinitions, FontFamily, FontId, RawInput, Rect, Vec2,
    pos2,
};

use crate::abi::{CafeEguiFrameOutput, CafeEguiInput};
use crate::frame::CafeFrameBuffers;

const SCREEN_WIDTH: f32 = 854.0;
const SCREEN_HEIGHT: f32 = 480.0;

pub const DRAW_CLEAR: u32 = 1;
pub const DRAW_FILL_RECT: u32 = 2;
pub const DRAW_TEXT: u32 = 3;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct BookDrawCommand {
    pub kind: u32,
    pub x: f32,
    pub y: f32,
    pub width: f32,
    pub height: f32,
    pub color_rgba: u32,
    pub text_utf8: *const c_char,
    pub font_size: u32,
}

impl BookDrawCommand {
    pub const fn empty() -> Self {
        Self {
            kind: 0,
            x: 0.0,
            y: 0.0,
            width: 0.0,
            height: 0.0,
            color_rgba: 0,
            text_utf8: std::ptr::null(),
            font_size: 0,
        }
    }

    pub const fn clear(color_rgba: u32) -> Self {
        Self {
            kind: DRAW_CLEAR,
            color_rgba,
            ..Self::empty()
        }
    }

    pub const fn rect(x: f32, y: f32, width: f32, height: f32, color_rgba: u32) -> Self {
        Self {
            kind: DRAW_FILL_RECT,
            x,
            y,
            width,
            height,
            color_rgba,
            ..Self::empty()
        }
    }

    pub fn text(text: &[u8], x: f32, y: f32, font_size: u32, color_rgba: u32) -> Self {
        Self {
            kind: DRAW_TEXT,
            x,
            y,
            color_rgba,
            text_utf8: text.as_ptr().cast(),
            font_size,
            ..Self::empty()
        }
    }
}

pub struct LegacyEguiRenderer {
    context: Context,
    frame_buffers: CafeFrameBuffers,
    time_seconds: f64,
}

impl LegacyEguiRenderer {
    pub fn new(font: Vec<u8>) -> Self {
        let context = Context::default();
        let mut fonts = FontDefinitions::empty();
        let font_name = "wii-u-system".to_owned();
        fonts
            .font_data
            .insert(font_name.clone(), Arc::new(FontData::from_owned(font)));
        fonts
            .families
            .insert(FontFamily::Proportional, vec![font_name.clone()]);
        fonts
            .families
            .insert(FontFamily::Monospace, vec![font_name]);
        context.set_fonts(fonts);

        Self {
            context,
            frame_buffers: CafeFrameBuffers::default(),
            time_seconds: 0.0,
        }
    }

    pub fn run_frame(
        &mut self,
        input: &CafeEguiInput,
        commands: &[BookDrawCommand],
        output: &mut CafeEguiFrameOutput,
    ) -> Result<(), ()> {
        let dt = input.delta_time_ms.min(100) as f32 / 1_000.0;
        self.time_seconds += f64::from(dt);
        let raw_input = RawInput {
            screen_rect: Some(Rect::from_min_size(
                pos2(0.0, 0.0),
                Vec2::new(SCREEN_WIDTH, SCREEN_HEIGHT),
            )),
            time: Some(self.time_seconds),
            predicted_dt: dt.max(1.0 / 120.0),
            ..Default::default()
        };

        let clear_color = commands
            .iter()
            .find(|command| command.kind == DRAW_CLEAR)
            .map_or(0x101827ff, |command| command.color_rgba);
        let context = self.context.clone();
        let mut invalid_text = false;
        let full_output = context.run(raw_input, |context| {
            let painter = context.layer_painter(egui::LayerId::background());
            for command in commands {
                match command.kind {
                    DRAW_CLEAR => {}
                    DRAW_FILL_RECT => {
                        painter.rect_filled(
                            Rect::from_min_size(
                                pos2(command.x, command.y),
                                Vec2::new(command.width, command.height),
                            ),
                            0.0,
                            decode_color(command.color_rgba),
                        );
                    }
                    DRAW_TEXT => {
                        if command.text_utf8.is_null() {
                            invalid_text = true;
                            continue;
                        }
                        let text = unsafe { CStr::from_ptr(command.text_utf8) };
                        let Ok(text) = text.to_str() else {
                            invalid_text = true;
                            continue;
                        };
                        painter.text(
                            pos2(command.x, command.y),
                            Align2::LEFT_TOP,
                            text,
                            FontId::proportional(command.font_size as f32),
                            decode_color(command.color_rgba),
                        );
                    }
                    _ => {}
                }
            }
        });
        if invalid_text {
            return Err(());
        }

        let primitives = context.tessellate(full_output.shapes, full_output.pixels_per_point);
        self.frame_buffers.rebuild_with_clear_color(
            clear_color,
            full_output.textures_delta,
            primitives,
            output,
        );
        Ok(())
    }
}

fn decode_color(rgba: u32) -> Color32 {
    Color32::from_rgba_premultiplied(
        (rgba >> 24) as u8,
        (rgba >> 16) as u8,
        (rgba >> 8) as u8,
        rgba as u8,
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn packed_rgba_is_preserved() {
        assert_eq!(
            decode_color(0x12345678).to_array(),
            [0x12, 0x34, 0x56, 0x78]
        );
    }
}
