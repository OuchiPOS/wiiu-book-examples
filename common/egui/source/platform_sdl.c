#include "cafe_egui_platform.h"

#include <SDL.h>
#include <SDL_syswm.h>
#include <coreinit/debug.h>
#include <coreinit/memory.h>
#include <coreinit/time.h>

/* The Cafe Rust standard-library overlay uses these for std::time. */
void cafe_std_clock(int wall, uint64_t *seconds, uint32_t *nanos)
{
   int64_t ticks = wall ? OSGetTime() : OSGetSystemTime();
   uint64_t hz = OSTimerClockSpeed;
   uint64_t value = ticks > 0 ? (uint64_t)ticks : 0;
   *seconds = value / hz + (wall ? 946684800ull : 0);
   *nanos = (uint32_t)((value % hz) * 1000000000ull / hz);
}
#include <whb/log.h>
#include <whb/log_udp.h>

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
   SCREEN_WIDTH = 854,
   SCREEN_HEIGHT = 480,
   TEXTURE_CAPACITY = 128,
   TEXTURE_MAX_SIDE = 2048,
};

enum {
   WIIU_BUTTON_A = 0,
   WIIU_BUTTON_B = 1,
   WIIU_BUTTON_PLUS = 10,
   WIIU_BUTTON_LEFT = 12,
   WIIU_BUTTON_UP = 13,
   WIIU_BUTTON_RIGHT = 14,
   WIIU_BUTTON_DOWN = 15,
   WIIU_AXIS_LEFT_X = 0,
   WIIU_AXIS_LEFT_Y = 1,
};

typedef struct TextureEntry {
   CafeEguiTextureId id;
   SDL_Texture *texture;
   uint32_t width;
   uint32_t height;
   uint8_t *pixels_rgba;
} TextureEntry;

static SDL_Window *s_window;
static SDL_Renderer *s_renderer;
static SDL_Joystick *s_gamepad;
static SDL_JoystickID s_gamepad_id = -1;
static TextureEntry s_textures[TEXTURE_CAPACITY];
static uint32_t s_texture_count;
static uint32_t s_held_buttons;
static bool s_touch_held;
static float s_touch_x;
static float s_touch_y;
static float s_left_x;
static float s_left_y;
static uint32_t s_previous_ticks;
static bool s_visible = true;
static bool s_log_initialized;
static bool s_wrap_warning_printed;
static uint32_t s_font_update_log_count;
static void *s_font_data;
static uint32_t s_font_size;
static bool s_keyboard_collecting;
static uint8_t s_keyboard_text[CAFE_EGUI_KEYBOARD_TEXT_CAPACITY];
static uint32_t s_keyboard_text_length;
static char s_error[256] = "no error";

static void
secure_wipe(void *data, size_t size)
{
   volatile uint8_t *bytes = data;
   while (size > 0) {
      *bytes++ = 0;
      --size;
   }
}

static void
set_sdl_error(const char *context)
{
   const char *detail = SDL_GetError();
   if (detail == NULL || detail[0] == '\0') {
      detail = "unknown error";
   }
   snprintf(s_error, sizeof(s_error), "%s: %s", context, detail);
   WHBLogPrint(s_error);
}

static void
set_error(const char *message)
{
   snprintf(s_error, sizeof(s_error), "%s", message);
   WHBLogPrint(s_error);
}

static bool
texture_id_equal(CafeEguiTextureId left, CafeEguiTextureId right)
{
   return left.kind == right.kind && left.value == right.value;
}

static uint32_t
button_mask(uint8_t button)
{
   switch (button) {
   case WIIU_BUTTON_A:
      return CAFE_EGUI_BUTTON_A;
   case WIIU_BUTTON_B:
      return CAFE_EGUI_BUTTON_B;
   case WIIU_BUTTON_PLUS:
      return CAFE_EGUI_BUTTON_PLUS;
   case WIIU_BUTTON_LEFT:
      return CAFE_EGUI_BUTTON_LEFT;
   case WIIU_BUTTON_UP:
      return CAFE_EGUI_BUTTON_UP;
   case WIIU_BUTTON_RIGHT:
      return CAFE_EGUI_BUTTON_RIGHT;
   case WIIU_BUTTON_DOWN:
      return CAFE_EGUI_BUTTON_DOWN;
   default:
      return 0;
   }
}

static float
normalize_axis(int16_t value)
{
   if (value < 0) {
      return (float) value / 32768.0f;
   }
   return (float) value / 32767.0f;
}

static void
append_keyboard_text(const char *text)
{
   if (!s_keyboard_collecting || text == NULL) {
      return;
   }
   size_t length = strlen(text);
   size_t available = sizeof(s_keyboard_text) - 1 - s_keyboard_text_length;
   if (length > available) {
      WHBLogPrint("software keyboard text exceeded the input buffer; truncating");
      return;
   }
   memcpy(s_keyboard_text + s_keyboard_text_length, text, length);
   s_keyboard_text_length += (uint32_t) length;
   s_keyboard_text[s_keyboard_text_length] = '\0';
}

static void
finish_keyboard_input(CafeEguiInput *input, uint32_t flag)
{
   input->keyboard_flags |= flag;
   if (flag == CAFE_EGUI_KEYBOARD_COMMIT) {
      input->keyboard_text_length = s_keyboard_text_length;
      memcpy(input->keyboard_text_utf8, s_keyboard_text, s_keyboard_text_length);
   }
   s_keyboard_collecting = false;
   s_keyboard_text_length = 0;
   secure_wipe(s_keyboard_text, sizeof(s_keyboard_text));
   SDL_StopTextInput();
}

static void
close_gamepad(void)
{
   if (s_gamepad != NULL) {
      SDL_JoystickClose(s_gamepad);
      s_gamepad = NULL;
   }
   s_gamepad_id = -1;
   s_held_buttons = 0;
   s_left_x = 0.0f;
   s_left_y = 0.0f;
}

static void
try_open_gamepad(int device_index)
{
   if (s_gamepad != NULL) {
      return;
   }
   const char *name = SDL_JoystickNameForIndex(device_index);
   if (!SDL_IsGameController(device_index) &&
       (name == NULL || strstr(name, "Gamepad") == NULL)) {
      return;
   }

   SDL_Joystick *joystick = SDL_JoystickOpen(device_index);
   if (joystick != NULL) {
      s_gamepad = joystick;
      s_gamepad_id = SDL_JoystickInstanceID(joystick);
      WHBLogPrintf("GamePad opened: %s", SDL_JoystickName(joystick));
   }
}

static TextureEntry *
find_texture(CafeEguiTextureId id)
{
   for (uint32_t i = 0; i < s_texture_count; ++i) {
      if (texture_id_equal(s_textures[i].id, id)) {
         return &s_textures[i];
      }
   }
   return NULL;
}

static void
destroy_texture_entry(TextureEntry *entry)
{
   if (entry->pixels_rgba != NULL) {
      size_t pixel_bytes = (size_t) entry->width * entry->height * 4;
      secure_wipe(entry->pixels_rgba, pixel_bytes);
      if (entry->texture != NULL) {
         (void) SDL_UpdateTexture(
            entry->texture,
            NULL,
            entry->pixels_rgba,
            (int) ((size_t) entry->width * 4));
      }
   }
   if (entry->texture != NULL) {
      SDL_DestroyTexture(entry->texture);
   }
   free(entry->pixels_rgba);
   *entry = (TextureEntry) { 0 };
}

static void
remove_texture(CafeEguiTextureId id)
{
   for (uint32_t i = 0; i < s_texture_count; ++i) {
      if (!texture_id_equal(s_textures[i].id, id)) {
         continue;
      }
      destroy_texture_entry(&s_textures[i]);
      --s_texture_count;
      if (i != s_texture_count) {
         s_textures[i] = s_textures[s_texture_count];
         s_textures[s_texture_count] = (TextureEntry) { 0 };
      }
      return;
   }
}

static void
clear_textures(void)
{
   for (uint32_t i = 0; i < s_texture_count; ++i) {
      destroy_texture_entry(&s_textures[i]);
   }
   s_texture_count = 0;
}

static SDL_BlendMode
premultiplied_blend_mode(void)
{
   return SDL_ComposeCustomBlendMode(
      SDL_BLENDFACTOR_ONE,
      SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
      SDL_BLENDOPERATION_ADD,
      SDL_BLENDFACTOR_ONE,
      SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
      SDL_BLENDOPERATION_ADD);
}

static bool
apply_texture_update(const CafeEguiTextureUpdate *update)
{
   if (update->pixels_rgba == NULL || update->width == 0 || update->height == 0 ||
       update->width > TEXTURE_MAX_SIDE || update->height > TEXTURE_MAX_SIDE ||
       update->row_bytes < update->width * 4) {
      set_error("egui emitted an invalid texture update");
      return false;
   }

   TextureEntry *entry = find_texture(update->texture);

   if (update->texture.kind == CAFE_EGUI_TEXTURE_MANAGED &&
       update->texture.value == 0 && s_font_update_log_count < 8) {
      uint32_t nonzero_alpha = 0;
      uint8_t maximum_alpha = 0;
      for (uint32_t row = 0; row < update->height; ++row) {
         const uint8_t *pixels = update->pixels_rgba + (size_t) row * update->row_bytes;
         for (uint32_t column = 0; column < update->width; ++column) {
            uint8_t alpha = pixels[(size_t) column * 4 + 3];
            if (alpha != 0) {
               ++nonzero_alpha;
            }
            if (alpha > maximum_alpha) {
               maximum_alpha = alpha;
            }
         }
      }
      WHBLogPrintf(
         "egui font atlas update full=%lu pos=%lu,%lu size=%lux%lu alpha=%lu/%lu max=%lu",
         (unsigned long) update->is_whole,
         (unsigned long) update->x,
         (unsigned long) update->y,
         (unsigned long) update->width,
         (unsigned long) update->height,
         (unsigned long) nonzero_alpha,
         (unsigned long) (update->width * update->height),
         (unsigned long) maximum_alpha);
      ++s_font_update_log_count;
   }

   if (update->is_whole != 0) {
      remove_texture(update->texture);
      if (s_texture_count >= TEXTURE_CAPACITY) {
         set_error("egui texture cache is full");
         return false;
      }
      if (update->width > SIZE_MAX / 4 / update->height) {
         set_error("egui texture dimensions overflow address space");
         return false;
      }
      size_t pixel_bytes = (size_t) update->width * update->height * 4;
      uint8_t *pixels_rgba = malloc(pixel_bytes);
      if (pixels_rgba == NULL) {
         set_error("could not allocate egui texture shadow");
         return false;
      }
      memset(pixels_rgba, 0, pixel_bytes);
      SDL_Texture *texture = SDL_CreateTexture(
         s_renderer,
         SDL_PIXELFORMAT_RGBA32,
         SDL_TEXTUREACCESS_STREAMING,
         (int) update->width,
         (int) update->height);
      if (texture == NULL) {
         free(pixels_rgba);
         set_sdl_error("SDL_CreateTexture");
         return false;
      }
      if (SDL_SetTextureBlendMode(texture, premultiplied_blend_mode()) != 0) {
         SDL_DestroyTexture(texture);
         free(pixels_rgba);
         set_sdl_error("SDL_SetTextureBlendMode");
         return false;
      }
      SDL_ScaleMode scale_mode = update->magnification == CAFE_EGUI_FILTER_NEAREST
                                    ? SDL_ScaleModeNearest
                                    : SDL_ScaleModeLinear;
      if (SDL_SetTextureScaleMode(texture, scale_mode) != 0) {
         SDL_DestroyTexture(texture);
         free(pixels_rgba);
         set_sdl_error("SDL_SetTextureScaleMode");
         return false;
      }
      entry = &s_textures[s_texture_count++];
      *entry = (TextureEntry) {
         .id = update->texture,
         .texture = texture,
         .width = update->width,
         .height = update->height,
         .pixels_rgba = pixels_rgba,
      };
   }

   if (entry == NULL) {
      set_error("egui partial update references an unknown texture");
      return false;
   }
   if (update->width > entry->width || update->height > entry->height ||
       update->x > entry->width - update->width ||
       update->y > entry->height - update->height) {
      set_error("egui texture update exceeds texture bounds");
      return false;
   }

   if (update->wrap_mode != CAFE_EGUI_WRAP_CLAMP && !s_wrap_warning_printed) {
      WHBLogPrint("SDL egui backend: repeat texture wrapping is not available; clamping");
      s_wrap_warning_printed = true;
   }

   size_t destination_row_bytes = (size_t) entry->width * 4;
   size_t update_row_bytes = (size_t) update->width * 4;
   for (uint32_t row = 0; row < update->height; ++row) {
      uint8_t *destination = entry->pixels_rgba +
                             ((size_t) update->y + row) * destination_row_bytes +
                             (size_t) update->x * 4;
      const uint8_t *source = update->pixels_rgba + (size_t) row * update->row_bytes;
      memcpy(destination, source, update_row_bytes);
   }

   /* The Wii U SDL renderer has been observed accepting partial updates
      without making newly-added egui font-atlas glyphs visible. Keep a CPU
      shadow and upload the complete texture for deterministic behavior. */
   if (SDL_UpdateTexture(
          entry->texture,
          NULL,
          entry->pixels_rgba,
          (int) destination_row_bytes) != 0) {
      set_sdl_error("SDL_UpdateTexture");
      return false;
   }
   return true;
}

bool
cafe_platform_init(void)
{
   s_log_initialized = WHBLogUdpInit();
   WHBLogPrint("wiiu-book egui demo starting");

   if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
      set_sdl_error("SDL_Init");
      return false;
   }
   if (!OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &s_font_data, &s_font_size)) {
      set_error("OSGetSharedData could not load the standard system font");
      return false;
   }

   s_window = SDL_CreateWindow(
      "Wii U Rust egui Demo",
      SDL_WINDOWPOS_UNDEFINED,
      SDL_WINDOWPOS_UNDEFINED,
      SCREEN_WIDTH,
      SCREEN_HEIGHT,
      0);
   if (s_window == NULL) {
      set_sdl_error("SDL_CreateWindow");
      return false;
   }
   s_renderer = SDL_CreateRenderer(
      s_window,
      -1,
      SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
   if (s_renderer == NULL) {
      s_renderer = SDL_CreateRenderer(s_window, -1, 0);
   }
   if (s_renderer == NULL) {
      set_sdl_error("SDL_CreateRenderer");
      return false;
   }
   if (SDL_RenderSetLogicalSize(s_renderer, SCREEN_WIDTH, SCREEN_HEIGHT) != 0) {
      set_sdl_error("SDL_RenderSetLogicalSize");
      return false;
   }
   SDL_ShowCursor(SDL_DISABLE);
   SDL_JoystickEventState(SDL_ENABLE);
   SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);

   for (int i = 0; i < SDL_NumJoysticks() && s_gamepad == NULL; ++i) {
      try_open_gamepad(i);
   }
   s_previous_ticks = SDL_GetTicks();
   return true;
}

void
cafe_platform_shutdown(void)
{
   if (SDL_IsTextInputActive() || SDL_IsTextInputShown()) {
      SDL_StopTextInput();
   }
   secure_wipe(s_keyboard_text, sizeof(s_keyboard_text));
   s_keyboard_text_length = 0;
   s_keyboard_collecting = false;
   close_gamepad();
   clear_textures();
   if (s_renderer != NULL) {
      SDL_DestroyRenderer(s_renderer);
      s_renderer = NULL;
   }
   if (s_window != NULL) {
      SDL_DestroyWindow(s_window);
      s_window = NULL;
   }
   SDL_Quit();
   WHBLogPrint("wiiu-book egui demo stopped");
   if (s_log_initialized) {
      WHBLogUdpDeinit();
      s_log_initialized = false;
   }
}

bool
cafe_platform_system_font(const uint8_t **data, uint32_t *size)
{
   if (data == NULL || size == NULL || s_font_data == NULL || s_font_size == 0) {
      set_error("system font is unavailable");
      return false;
   }
   *data = s_font_data;
   *size = s_font_size;
   return true;
}

bool
cafe_platform_open_keyboard(const char *initial_text, uint32_t mode)
{
   if (s_window == NULL) {
      set_error("software keyboard requested without a window");
      return false;
   }
   if (!SDL_HasScreenKeyboardSupport()) {
      set_error("SDL reports no software keyboard support");
      return false;
   }
   if (SDL_IsTextInputShown()) {
      return true;
   }

   bool numeric = mode == CAFE_EGUI_KEYBOARD_NUMPAD ||
                  mode == CAFE_EGUI_KEYBOARD_NUMPAD_SECRET;
   bool secret = mode == CAFE_EGUI_KEYBOARD_NUMPAD_SECRET;
   SDL_WiiUSetSWKBDKeyboardMode(
      numeric
         ? SDL_WIIU_SWKBD_KEYBOARD_MODE_NUMPAD
         : SDL_WIIU_SWKBD_KEYBOARD_MODE_FULL);
   SDL_WiiUSetSWKBDInitialText(initial_text);
   SDL_WiiUSetSWKBDHintText(
      secret ? "暗証番号を入力" : (numeric ? "数値を入力" : "テキストを入力"));
   SDL_WiiUSetSWKBDOKLabel("決定");
   SDL_WiiUSetSWKBDShowWordSuggestions(numeric ? SDL_FALSE : SDL_TRUE);
   SDL_WiiUSetSWKBDPasswordMode(
      secret ? SDL_WIIU_SWKBD_PASSWORD_MODE_FADE : SDL_WIIU_SWKBD_PASSWORD_MODE_SHOW);
   SDL_WiiUSetSWKBDShowCopyPasteButtons(secret ? SDL_FALSE : SDL_TRUE);
   SDL_WiiUSetSWKBDHighlightInitialText(mode == CAFE_EGUI_KEYBOARD_NUMPAD ? SDL_TRUE : SDL_FALSE);
   SDL_StartTextInput();
   /* The Wii U backend transitions through its fade-in state asynchronously;
      SDL_IsTextInputShown() can still be false in this same frame. */
   WHBLogPrint("Wii U software keyboard requested");
   return true;
}

bool
cafe_platform_poll_input(CafeEguiInput *input, bool *quit_requested)
{
   if (input == NULL || quit_requested == NULL) {
      set_error("cafe_platform_poll_input received NULL");
      return false;
   }

   uint32_t now = SDL_GetTicks();
   input->delta_time_ms = now - s_previous_ticks;
   s_previous_ticks = now;
   input->held = s_held_buttons;
   input->touch_x = s_touch_x;
   input->touch_y = s_touch_y;
   input->left_x = s_left_x;
   input->left_y = s_left_y;
   if (s_touch_held) {
      input->touch_flags |= CAFE_EGUI_TOUCH_HELD;
   }
   *quit_requested = false;

   SDL_Event event;
   while (SDL_PollEvent(&event)) {
      switch (event.type) {
      case SDL_QUIT:
         *quit_requested = true;
         break;
      case SDL_APP_WILLENTERBACKGROUND:
      case SDL_APP_DIDENTERBACKGROUND:
         s_visible = false;
         break;
      case SDL_APP_WILLENTERFOREGROUND:
      case SDL_APP_DIDENTERFOREGROUND:
         s_visible = true;
         break;
      case SDL_JOYDEVICEADDED:
         try_open_gamepad(event.jdevice.which);
         break;
      case SDL_JOYDEVICEREMOVED:
         if (event.jdevice.which == s_gamepad_id) {
            input->released |= s_held_buttons;
            close_gamepad();
         }
         break;
      case SDL_JOYBUTTONDOWN:
         if (event.jbutton.which == s_gamepad_id) {
            uint32_t mask = button_mask(event.jbutton.button);
            input->pressed |= mask & ~s_held_buttons;
            s_held_buttons |= mask;
            input->held = s_held_buttons;
         }
         break;
      case SDL_JOYBUTTONUP:
         if (event.jbutton.which == s_gamepad_id) {
            uint32_t mask = button_mask(event.jbutton.button);
            input->released |= mask;
            s_held_buttons &= ~mask;
            input->held = s_held_buttons;
         }
         break;
      case SDL_JOYAXISMOTION:
         if (event.jaxis.which == s_gamepad_id) {
            if (event.jaxis.axis == WIIU_AXIS_LEFT_X) {
               s_left_x = normalize_axis(event.jaxis.value);
               input->left_x = s_left_x;
            } else if (event.jaxis.axis == WIIU_AXIS_LEFT_Y) {
               s_left_y = normalize_axis(event.jaxis.value);
               input->left_y = s_left_y;
            }
         }
         break;
      case SDL_FINGERDOWN:
         s_touch_held = true;
         s_touch_x = event.tfinger.x;
         s_touch_y = event.tfinger.y;
         input->touch_flags |= CAFE_EGUI_TOUCH_DOWN | CAFE_EGUI_TOUCH_HELD;
         input->touch_x = s_touch_x;
         input->touch_y = s_touch_y;
         break;
      case SDL_FINGERMOTION:
         s_touch_x = event.tfinger.x;
         s_touch_y = event.tfinger.y;
         input->touch_flags |= CAFE_EGUI_TOUCH_MOVE;
         if (s_touch_held) {
            input->touch_flags |= CAFE_EGUI_TOUCH_HELD;
         }
         input->touch_x = s_touch_x;
         input->touch_y = s_touch_y;
         break;
      case SDL_FINGERUP:
         s_touch_held = false;
         s_touch_x = event.tfinger.x;
         s_touch_y = event.tfinger.y;
         input->touch_flags &= ~CAFE_EGUI_TOUCH_HELD;
         input->touch_flags |= CAFE_EGUI_TOUCH_UP;
         input->touch_x = s_touch_x;
         input->touch_y = s_touch_y;
         break;
      case SDL_TEXTINPUT:
         append_keyboard_text(event.text.text);
         break;
      case SDL_SYSWMEVENT:
         if (event.syswm.msg == NULL || event.syswm.msg->subsystem != SDL_SYSWM_WIIU) {
            break;
         }
         switch (event.syswm.msg->msg.wiiu.event) {
         case SDL_WIIU_SYSWM_SWKBD_OK_START_EVENT:
            s_keyboard_collecting = true;
            s_keyboard_text_length = 0;
            s_keyboard_text[0] = '\0';
            break;
         case SDL_WIIU_SYSWM_SWKBD_OK_FINISH_EVENT:
            finish_keyboard_input(input, CAFE_EGUI_KEYBOARD_COMMIT);
            WHBLogPrint("Wii U software keyboard input committed");
            break;
         case SDL_WIIU_SYSWM_SWKBD_CANCEL_EVENT:
            finish_keyboard_input(input, CAFE_EGUI_KEYBOARD_CANCEL);
            WHBLogPrint("Wii U software keyboard input canceled");
            break;
         default:
            break;
         }
         break;
      default:
         break;
      }
   }

   if (s_gamepad != NULL) {
      input->device_flags |= CAFE_EGUI_DEVICE_GAMEPAD_CONNECTED;
   }
   if (s_visible) {
      input->device_flags |= CAFE_EGUI_DEVICE_APP_FOREGROUND;
   }
   return true;
}

bool
cafe_platform_render(const CafeEguiFrameOutput *frame)
{
   if (frame == NULL ||
       (frame->texture_update_count > 0 && frame->texture_updates == NULL) ||
       (frame->draw_count > 0 && frame->draws == NULL) ||
       (frame->texture_free_count > 0 && frame->texture_frees == NULL)) {
      set_error("invalid egui frame output");
      return false;
   }

   for (uint32_t i = 0; i < frame->texture_update_count; ++i) {
      if (!apply_texture_update(&frame->texture_updates[i])) {
         return false;
      }
   }

   if (s_visible) {
      uint8_t red = (uint8_t) (frame->clear_color_rgba >> 24);
      uint8_t green = (uint8_t) (frame->clear_color_rgba >> 16);
      uint8_t blue = (uint8_t) (frame->clear_color_rgba >> 8);
      uint8_t alpha = (uint8_t) frame->clear_color_rgba;
      if (SDL_SetRenderDrawColor(s_renderer, red, green, blue, alpha) != 0 ||
          SDL_RenderClear(s_renderer) != 0) {
         set_sdl_error("SDL_RenderClear");
         return false;
      }

      for (uint32_t i = 0; i < frame->draw_count; ++i) {
         const CafeEguiDraw *draw = &frame->draws[i];
         if (draw->vertices == NULL || draw->indices == NULL ||
             draw->vertex_count == 0 || draw->index_count == 0) {
            continue;
         }
         TextureEntry *texture = find_texture(draw->texture);
         if (texture == NULL) {
            set_error("egui draw references an unknown texture");
            return false;
         }

         int min_x = (int) floorf(draw->clip_rect[0]);
         int min_y = (int) floorf(draw->clip_rect[1]);
         int max_x = (int) ceilf(draw->clip_rect[2]);
         int max_y = (int) ceilf(draw->clip_rect[3]);
         if (min_x < 0) min_x = 0;
         if (min_y < 0) min_y = 0;
         if (max_x > SCREEN_WIDTH) max_x = SCREEN_WIDTH;
         if (max_y > SCREEN_HEIGHT) max_y = SCREEN_HEIGHT;
         if (max_x <= min_x || max_y <= min_y) {
            continue;
         }
         SDL_Rect clip = { min_x, min_y, max_x - min_x, max_y - min_y };
         if (SDL_RenderSetClipRect(s_renderer, &clip) != 0) {
            set_sdl_error("SDL_RenderSetClipRect");
            return false;
         }

         const uint8_t *vertex_bytes = (const uint8_t *) draw->vertices;
         if (SDL_RenderGeometryRaw(
                s_renderer,
                texture->texture,
                (const float *) (vertex_bytes + offsetof(CafeEguiVertex, pos)),
                sizeof(CafeEguiVertex),
                (const SDL_Color *) (vertex_bytes + offsetof(CafeEguiVertex, color)),
                sizeof(CafeEguiVertex),
                (const float *) (vertex_bytes + offsetof(CafeEguiVertex, uv)),
                sizeof(CafeEguiVertex),
                (int) draw->vertex_count,
                draw->indices,
                (int) draw->index_count,
                sizeof(uint32_t)) != 0) {
            WHBLogPrintf(
               "egui draw %lu failed (texture=%lu:%08lx%08lx vertices=%lu indices=%lu)",
               (unsigned long) i,
               (unsigned long) draw->texture.kind,
               (unsigned long) (draw->texture.value >> 32),
               (unsigned long) draw->texture.value,
               (unsigned long) draw->vertex_count,
               (unsigned long) draw->index_count);
            set_sdl_error("SDL_RenderGeometryRaw");
            return false;
         }
      }

      if (SDL_RenderSetClipRect(s_renderer, NULL) != 0) {
         set_sdl_error("SDL_RenderSetClipRect");
         return false;
      }
      /* The Wii U SDL renderer applies a queued clip change on a draw.
         End every frame with an unclipped, invisible draw so even the first
         keyboard fade-in frame starts with the full viewport. */
      if (SDL_SetRenderDrawBlendMode(s_renderer, SDL_BLENDMODE_BLEND) != 0 ||
          SDL_SetRenderDrawColor(s_renderer, 0, 0, 0, 0) != 0 ||
          SDL_RenderDrawPoint(s_renderer, 0, 0) != 0) {
         set_sdl_error("restore full viewport for presentation");
         return false;
      }
      SDL_RenderPresent(s_renderer);
   } else {
      SDL_Delay(16);
   }

   for (uint32_t i = 0; i < frame->texture_free_count; ++i) {
      remove_texture(frame->texture_frees[i]);
   }
   if (frame->skipped_callback_count > 0) {
      WHBLogPrintf(
         "SDL egui backend skipped %lu custom paint callback(s)",
         (unsigned long) frame->skipped_callback_count);
   }
   return true;
}

const char *
cafe_platform_last_error(void)
{
   return s_error;
}

void
cafe_platform_log_error(const char *context, const char *detail)
{
   const char *safe_context = context != NULL ? context : "unknown";
   const char *safe_detail = detail != NULL ? detail : "unknown error";
   WHBLogPrintf("error: %s: %s", safe_context, safe_detail);
}

_Noreturn void
cafe_platform_fatal(const char *message)
{
   const char *safe_message = message != NULL ? message : "unknown fatal error";
   WHBLogPrintf("fatal: %s", safe_message);
   OSFatal(safe_message);
   __builtin_unreachable();
}

_Noreturn void
platform_rust_panic(const uint8_t *message, size_t length)
{
   char buffer[192];
   size_t copy_length = length;
   if (copy_length >= sizeof(buffer)) {
      copy_length = sizeof(buffer) - 1;
   }
   if (message != NULL) {
      memcpy(buffer, message, copy_length);
   } else {
      copy_length = 0;
   }
   buffer[copy_length] = '\0';
   cafe_platform_fatal(buffer);
}
