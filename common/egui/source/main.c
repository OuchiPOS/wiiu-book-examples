#include "cafe_egui_app.h"
#include "cafe_egui_platform.h"

#include <stdint.h>

int
main(int argc, char **argv)
{
   (void) argc;
   (void) argv;

   int exit_code = 1;
   bool egui_initialized = false;
   const uint8_t *font_data = NULL;
   uint32_t font_size = 0;

   if (!cafe_platform_init()) {
      cafe_platform_log_error("cafe_platform_init", cafe_platform_last_error());
      goto shutdown;
   }
   if (cafe_egui_abi_version() != CAFE_EGUI_ABI_VERSION) {
      cafe_platform_log_error("startup", "Rust/C egui ABI version mismatch");
      goto shutdown;
   }

   if (!cafe_platform_system_font(&font_data, &font_size)) {
      cafe_platform_log_error("system font", cafe_platform_last_error());
      goto shutdown;
   }
   if (cafe_egui_init(font_data, font_size) != 0) {
      cafe_platform_log_error("startup", "cafe_egui_init failed");
      goto shutdown;
   }
   egui_initialized = true;

   while (true) {
      CafeEguiInput input = { 0 };
      bool quit_requested = false;
      if (!cafe_platform_poll_input(&input, &quit_requested)) {
         cafe_platform_log_error("input", cafe_platform_last_error());
         goto shutdown;
      }
      if (quit_requested) {
         break;
      }

      CafeEguiFrameOutput frame = { 0 };
      uint32_t action = cafe_egui_run_frame(&input, &frame);
      if ((action & CAFE_EGUI_ACTION_ERROR) != 0) {
         cafe_platform_log_error("frame", "cafe_egui_run_frame failed");
         goto shutdown;
      }
      if ((action & CAFE_EGUI_ACTION_EXIT) != 0) {
         break;
      }
      if ((action & CAFE_EGUI_ACTION_OPEN_KEYBOARD) != 0) {
         uint8_t initial_text[CAFE_EGUI_KEYBOARD_TEXT_CAPACITY];
         cafe_egui_keyboard_initial_text(initial_text, sizeof(initial_text));
         if (!cafe_platform_open_keyboard(
                (const char *) initial_text,
                cafe_egui_keyboard_mode())) {
            cafe_platform_log_error("software keyboard", cafe_platform_last_error());
         }
      }
      if (!cafe_platform_render(&frame)) {
         cafe_platform_log_error("render", cafe_platform_last_error());
         goto shutdown;
      }
   }

   exit_code = 0;

shutdown:
   if (egui_initialized) {
      cafe_egui_shutdown();
   }
   cafe_platform_shutdown();
   return exit_code;
}
