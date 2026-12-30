#ifndef WIIU_BOOK_CAFE_EGUI_APP_H
#define WIIU_BOOK_CAFE_EGUI_APP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAFE_EGUI_ABI_VERSION 3u
#define CAFE_EGUI_KEYBOARD_TEXT_CAPACITY 512u

enum CafeEguiButton {
   CAFE_EGUI_BUTTON_A     = 1u << 0,
   CAFE_EGUI_BUTTON_B     = 1u << 1,
   CAFE_EGUI_BUTTON_PLUS  = 1u << 2,
   CAFE_EGUI_BUTTON_LEFT  = 1u << 3,
   CAFE_EGUI_BUTTON_UP    = 1u << 4,
   CAFE_EGUI_BUTTON_RIGHT = 1u << 5,
   CAFE_EGUI_BUTTON_DOWN  = 1u << 6,
};

enum CafeEguiDeviceFlag {
   CAFE_EGUI_DEVICE_GAMEPAD_CONNECTED = 1u << 0,
   CAFE_EGUI_DEVICE_APP_FOREGROUND     = 1u << 1,
};

enum CafeEguiTouchFlag {
   CAFE_EGUI_TOUCH_DOWN = 1u << 0,
   CAFE_EGUI_TOUCH_MOVE = 1u << 1,
   CAFE_EGUI_TOUCH_UP   = 1u << 2,
   CAFE_EGUI_TOUCH_HELD = 1u << 3,
};

enum CafeEguiAction {
   CAFE_EGUI_ACTION_NONE          = 0,
   CAFE_EGUI_ACTION_EXIT          = 1u << 0,
   CAFE_EGUI_ACTION_OPEN_KEYBOARD = 1u << 1,
   CAFE_EGUI_ACTION_ERROR         = 1u << 31,
};

enum CafeEguiKeyboardFlag {
   CAFE_EGUI_KEYBOARD_COMMIT = 1u << 0,
   CAFE_EGUI_KEYBOARD_CANCEL = 1u << 1,
};

enum CafeEguiKeyboardMode {
   CAFE_EGUI_KEYBOARD_TEXT          = 0,
   CAFE_EGUI_KEYBOARD_NUMPAD        = 1,
   CAFE_EGUI_KEYBOARD_NUMPAD_SECRET = 2,
};

enum CafeEguiTextureKind {
   CAFE_EGUI_TEXTURE_MANAGED = 0,
   CAFE_EGUI_TEXTURE_USER    = 1,
};

enum CafeEguiTextureFilter {
   CAFE_EGUI_FILTER_NEAREST = 0,
   CAFE_EGUI_FILTER_LINEAR  = 1,
};

enum CafeEguiTextureWrap {
   CAFE_EGUI_WRAP_CLAMP           = 0,
   CAFE_EGUI_WRAP_REPEAT          = 1,
   CAFE_EGUI_WRAP_MIRRORED_REPEAT = 2,
};

typedef struct CafeEguiInput {
   uint32_t delta_time_ms;
   uint32_t pressed;
   uint32_t held;
   uint32_t released;
   uint32_t device_flags;
   uint32_t touch_flags;
   float touch_x;
   float touch_y;
   float left_x;
   float left_y;
   uint32_t keyboard_flags;
   uint32_t keyboard_text_length;
   uint8_t keyboard_text_utf8[CAFE_EGUI_KEYBOARD_TEXT_CAPACITY];
} CafeEguiInput;

typedef struct CafeEguiTextureId {
   uint32_t kind;
   uint32_t reserved;
   uint64_t value;
} CafeEguiTextureId;

typedef struct CafeEguiVertex {
   float pos[2];
   float uv[2];
   uint8_t color[4];
} CafeEguiVertex;

typedef struct CafeEguiTextureUpdate {
   CafeEguiTextureId texture;
   uint32_t x;
   uint32_t y;
   uint32_t width;
   uint32_t height;
   const uint8_t *pixels_rgba;
   uint32_t row_bytes;
   uint32_t magnification;
   uint32_t minification;
   uint32_t wrap_mode;
   uint32_t is_whole;
} CafeEguiTextureUpdate;

typedef struct CafeEguiDraw {
   float clip_rect[4];
   CafeEguiTextureId texture;
   const CafeEguiVertex *vertices;
   uint32_t vertex_count;
   const uint32_t *indices;
   uint32_t index_count;
} CafeEguiDraw;

typedef struct CafeEguiFrameOutput {
   uint32_t clear_color_rgba;
   const CafeEguiTextureUpdate *texture_updates;
   uint32_t texture_update_count;
   const CafeEguiDraw *draws;
   uint32_t draw_count;
   const CafeEguiTextureId *texture_frees;
   uint32_t texture_free_count;
   uint32_t skipped_callback_count;
} CafeEguiFrameOutput;

uint32_t cafe_egui_abi_version(void);
int32_t cafe_egui_init(const uint8_t *font_data, uint32_t font_size);
uint32_t cafe_egui_run_frame(const CafeEguiInput *input, CafeEguiFrameOutput *output);
uint32_t cafe_egui_keyboard_initial_text(uint8_t *buffer, uint32_t capacity);
uint32_t cafe_egui_keyboard_mode(void);
void cafe_egui_shutdown(void);

_Noreturn void platform_rust_panic(const uint8_t *message, size_t length);

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(CafeEguiInput) == 560, "CafeEguiInput ABI size mismatch");
_Static_assert(offsetof(CafeEguiInput, left_x) == 32, "CafeEguiInput ABI offset mismatch");
_Static_assert(offsetof(CafeEguiInput, keyboard_text_utf8) == 48, "CafeEguiInput text offset mismatch");
_Static_assert(sizeof(CafeEguiTextureId) == 16, "CafeEguiTextureId ABI size mismatch");
_Static_assert(offsetof(CafeEguiTextureId, value) == 8, "CafeEguiTextureId ABI offset mismatch");
_Static_assert(sizeof(CafeEguiVertex) == 20, "CafeEguiVertex ABI size mismatch");
_Static_assert(offsetof(CafeEguiVertex, color) == 16, "CafeEguiVertex ABI offset mismatch");
_Static_assert(sizeof(CafeEguiTextureUpdate) == 56, "CafeEguiTextureUpdate ABI size mismatch");
_Static_assert(offsetof(CafeEguiTextureUpdate, pixels_rgba) == 32, "CafeEguiTextureUpdate ABI offset mismatch");
_Static_assert(sizeof(CafeEguiDraw) == 48, "CafeEguiDraw ABI size mismatch");
_Static_assert(offsetof(CafeEguiDraw, vertices) == 32, "CafeEguiDraw ABI offset mismatch");
_Static_assert(sizeof(CafeEguiFrameOutput) == 32, "CafeEguiFrameOutput ABI size mismatch");
#endif

#ifdef __cplusplus
}
#endif

#endif
