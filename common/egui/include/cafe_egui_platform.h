#ifndef WIIU_BOOK_CAFE_EGUI_PLATFORM_H
#define WIIU_BOOK_CAFE_EGUI_PLATFORM_H

#include "cafe_egui_app.h"

#include <stdbool.h>

bool cafe_platform_init(void);
void cafe_platform_shutdown(void);

bool cafe_platform_system_font(const uint8_t **data, uint32_t *size);
bool cafe_platform_poll_input(CafeEguiInput *input, bool *quit_requested);
bool cafe_platform_open_keyboard(const char *initial_text, uint32_t mode);
bool cafe_platform_render(const CafeEguiFrameOutput *frame);

const char *cafe_platform_last_error(void);
void cafe_platform_log_error(const char *context, const char *detail);
_Noreturn void cafe_platform_fatal(const char *message);

#endif
