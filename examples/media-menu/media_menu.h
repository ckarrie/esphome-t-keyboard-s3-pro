// Constants for media-menu.yaml.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lvgl.h>

#include "esphome/core/hal.h"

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

// Gauge along the screen edge: up the left side, over the rounded top, down the right side; open at the bottom
// for the press marks. The container (128×128) gets a grey track and the coloured indicator as children.
// The press marks continue the same rounded frame along the bottom, EDGE_GAP below the end of the sides.
constexpr int32_t EDGE_RADIUS = 18, EDGE_WIDTH = 6, EDGE_GAP = 4, EDGE_SIZE = 128;
constexpr int32_t EDGE_BOTTOM = EDGE_SIZE - EDGE_RADIUS - EDGE_GAP;

inline void edge_parts(lv_obj_t *parent, uint32_t rgb) {
  for (int i = 0; i < 5; i++) {
    lv_obj_t *part;
    if (i % 2 == 1) {
      part = lv_arc_create(parent);
      lv_obj_set_size(part, 2 * EDGE_RADIUS, 2 * EDGE_RADIUS);
      lv_obj_set_pos(part, i == 1 ? 0 : EDGE_SIZE - 2 * EDGE_RADIUS, 0);
      lv_arc_set_bg_angles(part, 0, 0);
      lv_obj_set_style_arc_opa(part, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_arc_width(part, EDGE_WIDTH, LV_PART_INDICATOR);
      lv_obj_set_style_arc_rounded(part, false, LV_PART_INDICATOR);
      lv_obj_set_style_arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
      lv_obj_set_style_bg_opa(part, LV_OPA_TRANSP, LV_PART_KNOB);
      lv_obj_set_style_pad_all(part, 0, LV_PART_KNOB);
      lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
      lv_arc_set_angles(part, i == 1 ? 180 : 270, i == 1 ? 270 : 360);
    } else {
      part = lv_obj_create(parent);
      lv_obj_set_style_border_width(part, 0, LV_PART_MAIN);
      lv_obj_set_style_radius(part, 0, LV_PART_MAIN);
      lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
      lv_obj_set_style_bg_opa(part, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_style_bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
      if (i == 2) {
        lv_obj_set_pos(part, EDGE_RADIUS, 0);
        lv_obj_set_size(part, EDGE_SIZE - 2 * EDGE_RADIUS, EDGE_WIDTH);
      } else {
        lv_obj_set_pos(part, i == 0 ? 0 : EDGE_SIZE - EDGE_WIDTH, EDGE_RADIUS);
        lv_obj_set_size(part, EDGE_WIDTH, EDGE_BOTTOM - EDGE_RADIUS);
      }
    }
    lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
  }
}

// permille: 0–1000 of the length, negative hides the gauge
inline void set_edge(lv_obj_t *container, int permille, uint32_t rgb) {
  if (lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN) != (permille < 0))
    lv_obj_set_flag(container, LV_OBJ_FLAG_HIDDEN, permille < 0);
  if (permille < 0)
    return;
  if (lv_obj_get_child_count(container) == 0) {
    edge_parts(container, 0x2C323D);
    edge_parts(container, rgb);
  }
  constexpr float SIDE = EDGE_BOTTOM - EDGE_RADIUS, TOP = EDGE_SIZE - 2 * EDGE_RADIUS,
                  CORNER = 1.5708f * (EDGE_RADIUS - EDGE_WIDTH / 2.0f);
  const float lengths[5] = {SIDE, CORNER, TOP, CORNER, SIDE};
  float left = (SIDE * 2 + TOP + CORNER * 2) * std::max(0, std::min(1000, permille)) / 1000.0f;
  for (int i = 0; i < 5; i++) {
    lv_obj_t *part = lv_obj_get_child(container, 5 + i);
    const float share = std::max(0.0f, std::min(1.0f, left / lengths[i]));
    left -= lengths[i];
    lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, share <= 0.0f);
    if (i % 2 == 1) {
      const int32_t start = i == 1 ? 180 : 270;
      lv_arc_set_angles(part, start, start + int32_t(std::lround(90 * share)));
      lv_obj_set_style_arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
      continue;
    }
    const int32_t length = std::lround(lengths[i] * share);
    if (i == 0) {
      lv_obj_set_pos(part, 0, EDGE_BOTTOM - length);
      lv_obj_set_height(part, length);
    } else if (i == 2) {
      lv_obj_set_width(part, length);
    } else {
      lv_obj_set_height(part, length);
    }
    lv_obj_set_style_bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
  }
}

// Press marks along the bottom of a key: left corner, bottom line, right corner, measured along that path.
// A mark is a transparent container (128 wide, BOTTOM_HEIGHT high, at y = BOTTOM_Y of the key) whose children
// draw the part from..to; several parts can share a container (first: index of the first of their 3 children).
constexpr int32_t BOTTOM_HEIGHT = 2 * EDGE_RADIUS, BOTTOM_Y = EDGE_SIZE - BOTTOM_HEIGHT;
constexpr float BOTTOM_CORNER = 1.5708f * (EDGE_RADIUS - EDGE_WIDTH / 2.0f), BOTTOM_LINE = EDGE_SIZE - 2 * EDGE_RADIUS,
                BOTTOM_LENGTH = 2 * BOTTOM_CORNER + BOTTOM_LINE;
// Short press: left corner and a piece of the line; long press: after a gap the rest up to the right corner
constexpr float BOTTOM_SHORT = BOTTOM_CORNER + 16, BOTTOM_LONG = BOTTOM_SHORT + 6;
constexpr uint32_t MARK_GREY = 0x4A5A64;

inline void set_bottom(lv_obj_t *container, float from, float to, uint32_t rgb, uint32_t first = 0) {
  while (lv_obj_get_child_count(container) < first + 3) {
    const uint32_t i = lv_obj_get_child_count(container) - first;
    lv_obj_t *part;
    if (i != 1) {
      part = lv_arc_create(container);
      lv_obj_set_size(part, 2 * EDGE_RADIUS, 2 * EDGE_RADIUS);
      lv_obj_set_pos(part, i == 0 ? 0 : EDGE_SIZE - 2 * EDGE_RADIUS, 0);
      lv_arc_set_bg_angles(part, 0, 0);
      lv_obj_set_style_arc_opa(part, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_arc_width(part, EDGE_WIDTH, LV_PART_INDICATOR);
      lv_obj_set_style_arc_rounded(part, false, LV_PART_INDICATOR);
      lv_obj_set_style_bg_opa(part, LV_OPA_TRANSP, LV_PART_KNOB);
      lv_obj_set_style_pad_all(part, 0, LV_PART_KNOB);
      lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
    } else {
      part = lv_obj_create(container);
      lv_obj_set_style_border_width(part, 0, LV_PART_MAIN);
      lv_obj_set_style_radius(part, 0, LV_PART_MAIN);
      lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
      lv_obj_set_style_bg_opa(part, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_y(part, BOTTOM_HEIGHT - EDGE_WIDTH);
      lv_obj_set_height(part, EDGE_WIDTH);
    }
    lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
  }
  const float starts[3] = {0, BOTTOM_CORNER, BOTTOM_CORNER + BOTTOM_LINE};
  const float lengths[3] = {BOTTOM_CORNER, BOTTOM_LINE, BOTTOM_CORNER};
  for (int i = 0; i < 3; i++) {
    lv_obj_t *part = lv_obj_get_child(container, first + i);
    const float a = std::max(0.0f, std::min(lengths[i], from - starts[i]));
    const float b = std::max(0.0f, std::min(lengths[i], to - starts[i]));
    if (i == 1) {
      const int32_t x = EDGE_RADIUS + std::lround(a), width = std::lround(b) - std::lround(a);
      lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, width <= 0);
      lv_obj_set_x(part, x);
      lv_obj_set_width(part, std::max<int32_t>(width, 1));
      lv_obj_set_style_bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
      continue;
    }
    // Left corner from the side (180°) down to the bottom (90°), right corner from the bottom (90°) up to 0°
    const int32_t base = i == 0 ? 180 : 90;
    const int32_t start = base - std::lround(90 * b / BOTTOM_CORNER), end = base - std::lround(90 * a / BOTTOM_CORNER);
    lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, end <= start);
    lv_arc_set_angles(part, start, end);
    lv_obj_set_style_arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
  }
}

// Keys whose short presses step through a fixed number of views: one segment per view along the bottom of the
// key instead of the short dash, the current one coloured. mark: the short dash of the key (top layer);
// count < 2 shows the dash again.
constexpr int32_t STEP_MAX = 12;
constexpr float STEP_GAP = 4;

inline void set_steps(lv_obj_t *mark, int count, int current, uint32_t rgb) {
  static lv_obj_t *rows[4] = {};
  const int key = lv_obj_get_y(mark) / 128;
  if (key < 0 || key >= 4)
    return;
  lv_obj_t *&row = rows[key];
  count = std::min<int>(count, STEP_MAX);
  if (row == nullptr) {
    if (count < 2)
      return;
    row = lv_obj_create(lv_obj_get_parent(mark));
    lv_obj_remove_style_all(row);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(row, 0, lv_obj_get_y(mark));
    lv_obj_set_size(row, 128, lv_obj_get_height(mark));
    // Right after the dash, so later top layer widgets (e.g. the screen saver) still cover it
    lv_obj_move_to_index(row, lv_obj_get_index(mark) + 1);
  }
  const bool steps = count >= 2 && !lv_obj_has_flag(mark, LV_OBJ_FLAG_HIDDEN);
  // Only redraw on changes (called every 200 ms)
  static uint64_t shown[4] = {};
  const uint64_t signature = steps ? (uint64_t(rgb) << 24 | uint64_t(count) << 8 | uint64_t(current & 0xFF)) + 1 : 0;
  if (shown[key] == signature)
    return;
  shown[key] = signature;
  lv_obj_set_flag(row, LV_OBJ_FLAG_HIDDEN, !steps);
  // The dash stays responsible for "pressable"; while steps show it is only transparent
  lv_obj_set_style_opa(mark, steps ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_MAIN);
  if (!steps)
    return;
  // One part of the bottom path per view (3 children each, created when first needed), the rest hidden
  const float width = (BOTTOM_LENGTH - STEP_GAP * (count - 1)) / count;
  for (int i = 0; i < count; i++) {
    const float from = i * (width + STEP_GAP);
    set_bottom(row, from, from + width, i == current ? rgb : MARK_GREY, 3 * i);
  }
  for (uint32_t i = 3 * count; i < lv_obj_get_child_count(row); i++)
    lv_obj_add_flag(lv_obj_get_child(row, i), LV_OBJ_FLAG_HIDDEN);
}

// CPU load per core in percent since the previous sample (at least a second apart, otherwise the previous values),
// from the run time of the idle tasks (needs CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS), -1 before the second sample
struct CpuLoad {
  int core[2] = {-1, -1};
  int total = -1;
};

inline CpuLoad cpu_load() {
  static CpuLoad load;
  static uint32_t sampled_at = 0;
  static configRUN_TIME_COUNTER_TYPE last_idle[2] = {}, last_total = 0;
  if (sampled_at != 0 && esphome::millis() - sampled_at < 1000)
    return load;
  std::vector<TaskStatus_t> tasks(uxTaskGetNumberOfTasks() + 4);
  configRUN_TIME_COUNTER_TYPE total = 0;
  tasks.resize(uxTaskGetSystemState(tasks.data(), tasks.size(), &total));
  configRUN_TIME_COUNTER_TYPE idle[2] = {};
  for (const auto &task : tasks)
    for (int core = 0; core < 2; core++)
      if (task.xHandle == xTaskGetIdleTaskHandleForCore(core))
        idle[core] = task.ulRunTimeCounter;
  if (sampled_at != 0 && total > last_total) {
    const double elapsed = double(total - last_total);
    for (int core = 0; core < 2; core++)
      load.core[core] = std::clamp(int(std::lround(100 - (idle[core] - last_idle[core]) * 100 / elapsed)), 0, 100);
    load.total = (load.core[0] + load.core[1]) / 2;
  }
  sampled_at = std::max<uint32_t>(esphome::millis(), 1);
  last_total = total;
  last_idle[0] = idle[0];
  last_idle[1] = idle[1];
  return load;
}

}  // namespace media_menu
