use std::sync::Arc;

use egui::{
    Color32, ColorImage, Context, Event, FontData, FontDefinitions, FontFamily, Key, Modifiers,
    PointerButton, RawInput, Rect, Sense, Stroke, StrokeKind, TextureHandle, TextureOptions,
    TouchDeviceId, TouchId, TouchPhase, Vec2, pos2, vec2,
};

use crate::abi::{
    ACTION_EXIT, ACTION_OPEN_KEYBOARD, BUTTON_A, BUTTON_B, BUTTON_DOWN, BUTTON_LEFT, BUTTON_PLUS,
    BUTTON_RIGHT, BUTTON_UP, CafeEguiFrameOutput, CafeEguiInput, DEVICE_GAMEPAD_CONNECTED,
    KEYBOARD_CANCEL, KEYBOARD_COMMIT, KEYBOARD_MODE_NUMPAD, KEYBOARD_MODE_TEXT, TOUCH_DOWN,
    TOUCH_HELD, TOUCH_MOVE, TOUCH_UP,
};
use crate::frame::CafeFrameBuffers;

const SCREEN_WIDTH: f32 = 854.0;
const SCREEN_HEIGHT: f32 = 480.0;
const RECT_WIDTH: f32 = 128.0;
const RECT_HEIGHT: f32 = 74.0;
const MOVE_AREA_WIDTH: f32 = SCREEN_WIDTH - 16.0;
const MOVE_AREA_HEIGHT: f32 = 180.0;
const MOVE_SPEED: f32 = 240.0;
const COLORS: [Color32; 3] = [
    Color32::from_rgb(232, 93, 104),
    Color32::from_rgb(79, 193, 140),
    Color32::from_rgb(85, 148, 232),
];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum KeyboardTarget {
    X,
    Y,
    Name,
    Notes,
}

pub struct CafeEguiApp {
    context: Context,
    frame_buffers: CafeFrameBuffers,
    image: TextureHandle,
    x: f32,
    y: f32,
    color_index: usize,
    touch_x: f32,
    touch_y: f32,
    touching: bool,
    gamepad_connected: bool,
    show_window: bool,
    enabled: bool,
    choice: usize,
    name: String,
    notes: String,
    keyboard_target: Option<KeyboardTarget>,
    keyboard_requested: bool,
    time_seconds: f64,
}

impl CafeEguiApp {
    pub fn new(font: Vec<u8>) -> Result<Self, ()> {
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

        let image = context.load_texture(
            "cafe-checkerboard",
            checkerboard_image(),
            TextureOptions::NEAREST,
        );

        Ok(Self {
            context,
            frame_buffers: CafeFrameBuffers::default(),
            image,
            x: (MOVE_AREA_WIDTH - RECT_WIDTH) * 0.5,
            y: (MOVE_AREA_HEIGHT - RECT_HEIGHT) * 0.5,
            color_index: 0,
            touch_x: 0.5,
            touch_y: 0.5,
            touching: false,
            gamepad_connected: false,
            show_window: false,
            enabled: true,
            choice: 0,
            name: "Wii U".to_owned(),
            notes: "GamePadからeguiを操作できます。".to_owned(),
            keyboard_target: None,
            keyboard_requested: false,
            time_seconds: 0.0,
        })
    }

    pub fn run_frame(&mut self, input: &CafeEguiInput, output: &mut CafeEguiFrameOutput) -> u32 {
        if input.pressed & BUTTON_PLUS != 0 {
            return ACTION_EXIT;
        }

        self.keyboard_requested = false;
        self.apply_keyboard_result(input);
        let dt = (input.delta_time_ms.min(100) as f32) / 1_000.0;
        self.time_seconds += f64::from(dt);
        self.gamepad_connected = input.device_flags & DEVICE_GAMEPAD_CONNECTED != 0;
        self.update_demo_state(input, dt);

        let raw_input = self.raw_input(input, dt);
        let context = self.context.clone();
        let full_output = context.run(raw_input, |context| {
            egui::CentralPanel::default().show(context, |ui| self.ui(ui));
        });
        let primitives = context.tessellate(full_output.shapes, full_output.pixels_per_point);
        self.frame_buffers
            .rebuild(full_output.textures_delta, primitives, output);
        if self.keyboard_requested {
            ACTION_OPEN_KEYBOARD
        } else {
            0
        }
    }

    fn update_demo_state(&mut self, input: &CafeEguiInput, dt: f32) {
        if input.pressed & BUTTON_B != 0 {
            self.reset_demo();
        }
        if input.pressed & BUTTON_A != 0 && !self.context.wants_keyboard_input() {
            self.color_index = (self.color_index + 1) % COLORS.len();
        }

        let digital_x = f32::from((input.held & BUTTON_RIGHT != 0) as u8)
            - f32::from((input.held & BUTTON_LEFT != 0) as u8);
        let digital_y = f32::from((input.held & BUTTON_DOWN != 0) as u8)
            - f32::from((input.held & BUTTON_UP != 0) as u8);
        let axis_x = if input.left_x.abs() >= 0.18 {
            input.left_x
        } else {
            0.0
        };
        let axis_y = if input.left_y.abs() >= 0.18 {
            input.left_y
        } else {
            0.0
        };
        self.x += (digital_x + axis_x).clamp(-1.0, 1.0) * MOVE_SPEED * dt;
        self.y += (digital_y + axis_y).clamp(-1.0, 1.0) * MOVE_SPEED * dt;
        self.x = self.x.clamp(0.0, MOVE_AREA_WIDTH - RECT_WIDTH);
        self.y = self.y.clamp(0.0, MOVE_AREA_HEIGHT - RECT_HEIGHT);

        if input.touch_flags & (TOUCH_DOWN | TOUCH_MOVE | TOUCH_HELD) != 0 {
            self.touch_x = input.touch_x.clamp(0.0, 1.0);
            self.touch_y = input.touch_y.clamp(0.0, 1.0);
            self.touching = true;
        }
        if input.touch_flags & TOUCH_UP != 0 {
            self.touching = false;
        }
    }

    fn reset_demo(&mut self) {
        self.x = (MOVE_AREA_WIDTH - RECT_WIDTH) * 0.5;
        self.y = (MOVE_AREA_HEIGHT - RECT_HEIGHT) * 0.5;
        self.color_index = 0;
    }

    fn apply_keyboard_result(&mut self, input: &CafeEguiInput) {
        if input.keyboard_flags & KEYBOARD_CANCEL != 0 {
            self.keyboard_target = None;
            return;
        }
        if input.keyboard_flags & KEYBOARD_COMMIT == 0 {
            return;
        }

        let length = (input.keyboard_text_length as usize).min(input.keyboard_text_utf8.len());
        if let (Some(target), Ok(text)) = (
            self.keyboard_target.take(),
            std::str::from_utf8(&input.keyboard_text_utf8[..length]),
        ) {
            match target {
                KeyboardTarget::X => {
                    if let Some(value) = parse_coordinate(text, MOVE_AREA_WIDTH - RECT_WIDTH) {
                        self.x = value;
                    }
                }
                KeyboardTarget::Y => {
                    if let Some(value) = parse_coordinate(text, MOVE_AREA_HEIGHT - RECT_HEIGHT) {
                        self.y = value;
                    }
                }
                KeyboardTarget::Name => text.clone_into(&mut self.name),
                KeyboardTarget::Notes => text.clone_into(&mut self.notes),
            }
        }
    }

    fn request_keyboard(&mut self, target: KeyboardTarget) {
        self.keyboard_target = Some(target);
        self.keyboard_requested = true;
    }

    pub fn keyboard_initial_text(&self) -> String {
        match self.keyboard_target {
            Some(KeyboardTarget::X) => format!("{:.0}", self.x),
            Some(KeyboardTarget::Y) => format!("{:.0}", self.y),
            Some(KeyboardTarget::Name) => self.name.clone(),
            Some(KeyboardTarget::Notes) => self.notes.clone(),
            None => String::new(),
        }
    }

    pub fn keyboard_mode(&self) -> u32 {
        match self.keyboard_target {
            Some(KeyboardTarget::X | KeyboardTarget::Y) => KEYBOARD_MODE_NUMPAD,
            _ => KEYBOARD_MODE_TEXT,
        }
    }

    fn raw_input(&mut self, input: &CafeEguiInput, dt: f32) -> RawInput {
        let mut events = Vec::new();
        push_key_events(input, BUTTON_LEFT, Key::ArrowLeft, &mut events);
        push_key_events(input, BUTTON_UP, Key::ArrowUp, &mut events);
        push_key_events(input, BUTTON_RIGHT, Key::ArrowRight, &mut events);
        push_key_events(input, BUTTON_DOWN, Key::ArrowDown, &mut events);
        push_key_events(input, BUTTON_A, Key::Enter, &mut events);
        push_key_events(input, BUTTON_B, Key::Escape, &mut events);

        let touch_pos = pos2(
            input.touch_x.clamp(0.0, 1.0) * SCREEN_WIDTH,
            input.touch_y.clamp(0.0, 1.0) * SCREEN_HEIGHT,
        );
        if input.touch_flags & (TOUCH_DOWN | TOUCH_MOVE | TOUCH_HELD) != 0 {
            events.push(Event::PointerMoved(touch_pos));
        }
        if input.touch_flags & TOUCH_DOWN != 0 {
            events.push(Event::PointerButton {
                pos: touch_pos,
                button: PointerButton::Primary,
                pressed: true,
                modifiers: Modifiers::NONE,
            });
            events.push(Event::Touch {
                device_id: TouchDeviceId(0),
                id: TouchId(0),
                phase: TouchPhase::Start,
                pos: touch_pos,
                force: None,
            });
        } else if input.touch_flags & (TOUCH_MOVE | TOUCH_HELD) != 0 {
            events.push(Event::Touch {
                device_id: TouchDeviceId(0),
                id: TouchId(0),
                phase: TouchPhase::Move,
                pos: touch_pos,
                force: None,
            });
        }
        if input.touch_flags & TOUCH_UP != 0 {
            events.push(Event::PointerButton {
                pos: touch_pos,
                button: PointerButton::Primary,
                pressed: false,
                modifiers: Modifiers::NONE,
            });
            events.push(Event::Touch {
                device_id: TouchDeviceId(0),
                id: TouchId(0),
                phase: TouchPhase::End,
                pos: touch_pos,
                force: None,
            });
            events.push(Event::PointerGone);
        }

        RawInput {
            screen_rect: Some(Rect::from_min_size(
                pos2(0.0, 0.0),
                vec2(SCREEN_WIDTH, SCREEN_HEIGHT),
            )),
            max_texture_side: Some(2048),
            time: Some(self.time_seconds),
            predicted_dt: dt.max(1.0 / 120.0),
            events,
            focused: true,
            ..Default::default()
        }
    }

    fn ui(&mut self, ui: &mut egui::Ui) {
        ui.heading("RustでWii Uアプリを作る — egui / SDL2");
        ui.label("十字・左stick: 移動/Focus   A: 決定・色変更   B: reset   +: 終了");

        let (response, painter) =
            ui.allocate_painter(vec2(ui.available_width(), MOVE_AREA_HEIGHT), Sense::hover());
        painter.rect_filled(response.rect, 8.0, Color32::from_rgb(19, 31, 49));
        let demo_origin = response.rect.min + vec2(self.x, self.y);
        painter.rect_filled(
            Rect::from_min_size(demo_origin, vec2(RECT_WIDTH, RECT_HEIGHT)),
            10.0,
            COLORS[self.color_index],
        );
        if self.touching {
            let marker = pos2(
                response.rect.left() + self.touch_x * response.rect.width(),
                response.rect.top() + self.touch_y * response.rect.height(),
            );
            painter.circle_filled(marker, 8.0, Color32::from_rgb(255, 228, 107));
        }
        response.on_hover_text("Painterで描画した領域です");

        ui.horizontal(|ui| {
            ui.checkbox(&mut self.enabled, "機能を有効化");
            ui.radio_value(&mut self.choice, 0, "赤");
            ui.radio_value(&mut self.choice, 1, "緑");
            ui.radio_value(&mut self.choice, 2, "青");
            if ui.button("Window").clicked() {
                self.show_window = true;
            }
            if ui.button("Reset").clicked() {
                self.reset_demo();
            }
            ui.image((self.image.id(), Vec2::splat(34.0)));
        });

        ui.horizontal(|ui| {
            ui.label("X");
            ui.add(
                egui::Slider::new(&mut self.x, 0.0..=(MOVE_AREA_WIDTH - RECT_WIDTH))
                    .integer()
                    .show_value(false),
            );
            let mut x_text = format!("{:.0}", self.x);
            let x_field = ui.add_sized(
                [54.0, 24.0],
                egui::TextEdit::singleline(&mut x_text)
                    .interactive(false)
                    .horizontal_align(egui::Align::Center),
            );
            let x_button = ui.interact(
                x_field.rect,
                x_field.id.with("software-numpad"),
                Sense::click(),
            );
            paint_keyboard_field_feedback(
                ui,
                &x_button,
                self.keyboard_target == Some(KeyboardTarget::X),
            );
            if x_button.clicked() {
                self.request_keyboard(KeyboardTarget::X);
            }

            ui.label("Y");
            ui.add(
                egui::Slider::new(&mut self.y, 0.0..=(MOVE_AREA_HEIGHT - RECT_HEIGHT))
                    .integer()
                    .show_value(false),
            );
            let mut y_text = format!("{:.0}", self.y);
            let y_field = ui.add_sized(
                [54.0, 24.0],
                egui::TextEdit::singleline(&mut y_text)
                    .interactive(false)
                    .horizontal_align(egui::Align::Center),
            );
            let y_button = ui.interact(
                y_field.rect,
                y_field.id.with("software-numpad"),
                Sense::click(),
            );
            paint_keyboard_field_feedback(
                ui,
                &y_button,
                self.keyboard_target == Some(KeyboardTarget::Y),
            );
            if y_button.clicked() {
                self.request_keyboard(KeyboardTarget::Y);
            }
        });

        ui.horizontal(|ui| {
            ui.label("名前");
            let text_edit = ui.add(egui::TextEdit::singleline(&mut self.name).interactive(false));
            let keyboard_button = ui.interact(
                text_edit.rect,
                text_edit.id.with("software-keyboard"),
                Sense::click(),
            );
            let editing = self.keyboard_target == Some(KeyboardTarget::Name);
            paint_keyboard_field_feedback(ui, &keyboard_button, editing);
            if keyboard_button.clicked() {
                self.request_keyboard(KeyboardTarget::Name);
            }
            if editing {
                ui.colored_label(Color32::from_rgb(112, 196, 255), "編集中…");
            }
            let status = if self.gamepad_connected {
                "接続中"
            } else {
                "未接続"
            };
            ui.colored_label(
                Color32::from_rgb(243, 207, 114),
                format!("GamePad: {status}"),
            );
        });

        egui::ScrollArea::horizontal()
            .max_height(52.0)
            .show(ui, |ui| {
                ui.horizontal(|ui| {
                    for index in 0..18 {
                        ui.label(format!("egui item {index:02}"));
                    }
                });
            });

        if self.show_window {
            let context = ui.ctx().clone();
            let mut open = self.show_window;
            egui::Window::new("egui Window")
                .open(&mut open)
                .default_size(vec2(360.0, 170.0))
                .show(&context, |ui| {
                    ui.label("日本語TextEdit / multiline");
                    let text_edit =
                        ui.add(egui::TextEdit::multiline(&mut self.notes).interactive(false));
                    let keyboard_button = ui.interact(
                        text_edit.rect,
                        text_edit.id.with("software-keyboard"),
                        Sense::click(),
                    );
                    let editing = self.keyboard_target == Some(KeyboardTarget::Notes);
                    paint_keyboard_field_feedback(ui, &keyboard_button, editing);
                    if keyboard_button.clicked() {
                        self.request_keyboard(KeyboardTarget::Notes);
                    }
                    if editing {
                        ui.colored_label(Color32::from_rgb(112, 196, 255), "編集中…");
                    }
                    ui.spinner();
                });
            self.show_window = open;
        }
    }
}

fn parse_coordinate(text: &str, maximum: f32) -> Option<f32> {
    text.trim()
        .parse::<f32>()
        .ok()
        .filter(|value| value.is_finite())
        .map(|value| value.round().clamp(0.0, maximum))
}

fn paint_keyboard_field_feedback(ui: &egui::Ui, response: &egui::Response, editing: bool) {
    let pressed = response.is_pointer_button_down_on();
    if !pressed && !editing {
        return;
    }
    let (width, color) = if pressed {
        (3.0_f32, Color32::from_rgb(255, 218, 106))
    } else {
        (2.0_f32, Color32::from_rgb(112, 196, 255))
    };
    ui.painter().rect_stroke(
        response.rect.expand(1.0),
        4.0,
        Stroke::new(width, color),
        StrokeKind::Outside,
    );
}

fn push_key_events(input: &CafeEguiInput, mask: u32, key: Key, events: &mut Vec<Event>) {
    if input.pressed & mask != 0 {
        events.push(Event::Key {
            key,
            physical_key: Some(key),
            pressed: true,
            repeat: false,
            modifiers: Modifiers::NONE,
        });
    }
    if input.released & mask != 0 {
        events.push(Event::Key {
            key,
            physical_key: Some(key),
            pressed: false,
            repeat: false,
            modifiers: Modifiers::NONE,
        });
    }
}

fn checkerboard_image() -> ColorImage {
    let size = [16, 16];
    let pixels = (0..size[1])
        .flat_map(|y| {
            (0..size[0]).map(move |x| {
                if (x / 4 + y / 4) % 2 == 0 {
                    Color32::from_rgb(85, 148, 232)
                } else {
                    Color32::from_rgb(232, 93, 104)
                }
            })
        })
        .collect();
    ColorImage::new(size, pixels)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn checkerboard_has_expected_size() {
        let image = checkerboard_image();
        assert_eq!(image.size, [16, 16]);
        assert_eq!(image.pixels.len(), 256);
    }

    #[test]
    fn key_edges_become_egui_events() {
        let input = CafeEguiInput {
            pressed: BUTTON_A,
            released: BUTTON_A,
            ..Default::default()
        };
        let mut events = Vec::new();
        push_key_events(&input, BUTTON_A, Key::Enter, &mut events);
        assert_eq!(events.len(), 2);
    }

    #[test]
    fn numeric_keyboard_value_is_rounded_and_clamped() {
        assert_eq!(parse_coordinate("42.6", 100.0), Some(43.0));
        assert_eq!(parse_coordinate("999", 100.0), Some(100.0));
        assert_eq!(parse_coordinate("-8", 100.0), Some(0.0));
        assert_eq!(parse_coordinate("not a number", 100.0), None);
    }
}
