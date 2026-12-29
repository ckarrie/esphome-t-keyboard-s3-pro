// Constants for media-menu.yaml.
#pragma once

#include <cstdint>

#include <lvgl.h>

namespace media_menu {

// Same order as the LVGL pages in media-menu.yaml; the value is the page index.
enum Screen : int {
  SCREEN_MAIN = 0,
  SCREEN_MEDIA = 1,
  SCREEN_VLC = 2,
  SCREEN_BT = 3,
  SCREEN_BT_DEVICES = 4,
  SCREEN_SONOS = 5,
  SCREEN_GAMES = 6,
  SCREEN_DRAW = 7,
  SCREEN_HOME = 8,
  SCREEN_WORK = 9,
  SCREEN_OPTIONS = 10,
};

// Area colours: icons in the main menu and key LEDs (hue for the LEDs, RGB for the displays)
constexpr uint16_t HUE_MEDIA = 215;
constexpr uint16_t HUE_HOME = 38;
constexpr uint16_t HUE_GAMES = 270;
constexpr uint16_t HUE_WORK = 140;
constexpr uint32_t COLOR_MEDIA = 0x5AA9FF;
constexpr uint32_t COLOR_HOME = 0xFFB020;
constexpr uint32_t COLOR_GAMES = 0xB57BFF;
constexpr uint32_t COLOR_WORK = 0x2ECC71;

// Entries of the options list
enum Option : int {
  OPTION_BRIGHTNESS = 0,
  OPTION_DIM,
  OPTION_SLEEP,
  OPTION_SAVER,
  OPTION_LEDS,
  OPTION_LED_TEST,
  OPTION_SITE,
  OPTION_SONOS,
  OPTION_INFO,
  OPTION_RESTART,
  OPTION_COUNT,
};

// Tests in the LED test of the options
enum LedTest : int {
  LED_TEST_KEYS = 0,   // A different colour per key
  LED_TEST_SINGLE,     // One of the 14 LEDs of the host module, bypassing the key mapping
  LED_TEST_HUE,        // All keys in one adjustable colour
  LED_TEST_LEVEL,      // All keys white with adjustable brightness
  LED_TEST_FACTORY_1,  // Built-in test patterns of the STM32 firmware
  LED_TEST_FACTORY_2,
  LED_TEST_OFF,
  LED_TEST_COUNT,
};

// HID Consumer page (0x0C) usages, sent by BT-Control
constexpr uint16_t KEY_NEXT = 0x00B5;
constexpr uint16_t KEY_PREVIOUS = 0x00B6;
constexpr uint16_t KEY_FAST_FORWARD = 0x00B3;
constexpr uint16_t KEY_REWIND = 0x00B4;
constexpr uint16_t KEY_STOP = 0x00B7;
constexpr uint16_t KEY_PLAY_PAUSE = 0x00CD;
constexpr uint16_t KEY_MUTE = 0x00E2;
constexpr uint16_t KEY_VOLUME_UP = 0x00E9;
constexpr uint16_t KEY_VOLUME_DOWN = 0x00EA;

// Keyboard shortcuts of the Arbeit area (HID keyboard page 0x07), sent over Bluetooth like the media keys
constexpr uint8_t MOD_CTRL = 0x01;
constexpr uint8_t MOD_SHIFT = 0x02;
constexpr uint8_t MOD_GUI = 0x08;  // Windows key
constexpr uint8_t HID_K = 0x0E;
constexpr uint8_t HID_L = 0x0F;
constexpr uint8_t HID_M = 0x10;
constexpr uint8_t HID_O = 0x12;

// Ticker speed in pixels per second (LVGL default: 40)
constexpr uint32_t SCROLL_SPEED = 25;

// List rows: the selected one scrolls a text that is too long, the others end in "...".
// Only changes the mode when needed, since setting it restarts the scrolling.
inline void set_row_scrolling(lv_obj_t *row, bool scroll) {
  const lv_label_long_mode_t mode = scroll ? LV_LABEL_LONG_MODE_SCROLL_CIRCULAR : LV_LABEL_LONG_MODE_DOTS;
  if (lv_label_get_long_mode(row) != mode) {
    // For scrolling labels LVGL reads the animation duration as a speed
    lv_obj_set_style_anim_duration(row, lv_anim_speed_clamped(SCROLL_SPEED, 300, 20000), LV_PART_MAIN);
    lv_label_set_long_mode(row, mode);
  }
}

inline void disable_scrolling(lv_obj_t *obj) {
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
  for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
    disable_scrolling(lv_obj_get_child(obj, i));
}

}  // namespace media_menu
