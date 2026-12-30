macro_rules! egui_exports {
    ($panic_message:expr) => {
        #[unsafe(no_mangle)]
        pub extern "C" fn cafe_egui_abi_version() -> u32 {
            3
        }

        #[unsafe(no_mangle)]
        /// Initializes the shared egui renderer and the sample state.
        ///
        /// # Safety
        ///
        /// `font_data` must point to `font_size` readable bytes for this call.
        /// All exported functions must be called from the main thread.
        pub unsafe extern "C" fn cafe_egui_init(font_data: *const u8, font_size: u32) -> i32 {
            if font_data.is_null() || font_size == 0 {
                return -1;
            }
            let egui_state = unsafe { &mut *EGUI_STATE.0.get() };
            if egui_state.is_some() {
                return -2;
            }

            #[cfg(target_arch = "powerpc")]
            panic::set_hook(Box::new(|_| {
                let message: &[u8] = $panic_message;
                unsafe { platform_rust_panic(message.as_ptr(), message.len()) }
            }));

            if book_app_init() != 0 {
                return -3;
            }
            let font =
                unsafe { std::slice::from_raw_parts(font_data, font_size as usize) }.to_vec();
            *egui_state = Some(legacy::LegacyEguiRenderer::new(font));
            0
        }

        #[unsafe(no_mangle)]
        /// Advances the sample and produces one renderer-facing egui frame.
        ///
        /// # Safety
        ///
        /// `input` and `output` must point to valid readable/writable values.
        /// Returned frame pointers remain valid until the next frame or shutdown.
        pub unsafe extern "C" fn cafe_egui_run_frame(
            input: *const abi::CafeEguiInput,
            output: *mut abi::CafeEguiFrameOutput,
        ) -> u32 {
            let (Some(input), Some(output)) =
                (unsafe { input.as_ref() }, unsafe { output.as_mut() })
            else {
                return ACTION_ERROR;
            };

            let book_input = BookInput {
                delta_time_ms: input.delta_time_ms,
                pressed: input.pressed,
                held: input.held,
                released: input.released,
                device_flags: input.device_flags,
                touch_flags: input.touch_flags,
                touch_x: input.touch_x,
                touch_y: input.touch_y,
            };
            let action = unsafe { book_app_update(&book_input) };
            if action & ACTION_ERROR != 0 {
                return action;
            }

            let mut commands = [BookDrawCommand::empty(); MAX_DRAW_COMMANDS];
            let count = unsafe { book_app_render(commands.as_mut_ptr(), MAX_DRAW_COMMANDS as u32) };
            if count < 0 {
                return ACTION_ERROR;
            }
            let renderer = unsafe { &mut *EGUI_STATE.0.get() };
            let Some(renderer) = renderer.as_mut() else {
                return ACTION_ERROR;
            };
            if renderer
                .run_frame(input, &commands[..count as usize], output)
                .is_err()
            {
                return ACTION_ERROR;
            }
            action
        }

        #[unsafe(no_mangle)]
        /// Writes the initial software-keyboard text, which these samples do not use.
        ///
        /// # Safety
        ///
        /// If non-null, `buffer` must point to `capacity` writable bytes.
        pub unsafe extern "C" fn cafe_egui_keyboard_initial_text(
            buffer: *mut u8,
            capacity: u32,
        ) -> u32 {
            if !buffer.is_null() && capacity != 0 {
                unsafe { buffer.write(0) };
            }
            0
        }

        #[unsafe(no_mangle)]
        pub extern "C" fn cafe_egui_keyboard_mode() -> u32 {
            abi::KEYBOARD_MODE_TEXT
        }

        #[unsafe(no_mangle)]
        pub extern "C" fn cafe_egui_shutdown() {
            let egui_state = unsafe { &mut *EGUI_STATE.0.get() };
            *egui_state = None;
            book_app_shutdown();
        }

        #[cfg(all(target_pointer_width = "32", target_arch = "powerpc"))]
        const _: () = {
            assert!(std::mem::size_of::<abi::CafeEguiInput>() == 560);
            assert!(std::mem::size_of::<abi::CafeEguiTextureId>() == 16);
            assert!(std::mem::size_of::<abi::CafeEguiVertex>() == 20);
            assert!(std::mem::size_of::<abi::CafeEguiTextureUpdate>() == 56);
            assert!(std::mem::size_of::<abi::CafeEguiDraw>() == 48);
            assert!(std::mem::size_of::<abi::CafeEguiFrameOutput>() == 32);
        };
    };
}

pub(crate) use egui_exports;
