// Extras for media-menu.yaml: waste reminder, birthday confetti, ambient screen saver, car charging and doorbell.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

#include <lvgl.h>

#include "style.h"

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"

#include "calendar.h"
#include "home.h"
#include "media_menu.h"

namespace extras {

inline int local_hour() {
  const time_t now = ::time(nullptr);
  std::tm local{};
  if (localtime_r(&now, &local) == nullptr || local.tm_year <= 120)
    return -1;
  return local.tm_hour;
}

// Nachtruhe (select night_mode: Aus, 22–6, 23–6, 0–6, 22–7 Uhr): the display dims after 15 seconds, turns off
// after a minute, and the key LEDs stay off while it is dimmed
constexpr int NIGHT_MODES = 5;
inline bool night_active(int mode) {
  static constexpr int FROM[NIGHT_MODES] = {-1, 22, 23, 0, 22};
  static constexpr int UNTIL[NIGHT_MODES] = {-1, 6, 6, 6, 7};
  const int hour = local_hour();
  if (mode <= 0 || mode >= NIGHT_MODES || hour < 0)
    return false;
  return FROM[mode] < UNTIL[mode] ? hour >= FROM[mode] && hour < UNTIL[mode]
                                  : hour >= FROM[mode] || hour < UNTIL[mode];
}
constexpr uint32_t NIGHT_DIM_MS = 15000, NIGHT_SLEEP_MS = 60000;

// Duration of a select option ("15 s", "5 min"); 0 for "Nie" or "Aus"
inline uint32_t option_ms(const std::string &option) {
  const int value = atoi(option.c_str());
  if (value <= 0)
    return 0;
  return option.find("min") != std::string::npos ? value * 60000U : value * 1000U;
}

// Long press (select hold_time: Kurz, Normal, Lang)
inline uint32_t hold_ms(int index) {
  static constexpr uint32_t MS[] = {400, 600, 900};
  return MS[index >= 0 && index < 3 ? index : 1];
}

inline std::string lower(std::string text) {
  for (auto &c : text)
    c = std::tolower(static_cast<unsigned char>(c));
  return text;
}

// ---- Waste reminder: the evening before a pickup (from WASTE_FROM_HOUR) until WASTE_UNTIL_HOUR on the day ----

constexpr const char *WASTE_GROUP = "Müll";
constexpr int WASTE_FROM_HOUR = 16, WASTE_UNTIL_HOUR = 10;

struct Bin {
  uint32_t rgb;  // display
  uint16_t hue;  // key LED
  uint8_t saturation;
};

// Bin colours as in Germany, by the title of the pickup
inline Bin bin_of(const std::string &summary) {
  const std::string text = lower(summary);
  auto has = [&](const char *word) { return text.find(word) != std::string::npos; };
  if (has("rest"))
    return {0x9AA3AD, 0, 0};
  if (has("bio") || has("lebensmittel"))
    return {0x9C6B3C, 25, 100};
  if (has("papier") || has("pappe"))
    return {0x2F7BEA, 220, 100};
  if (has("gelb") || has("wertstoff") || has("verpackung"))
    return {0xFDD835, 55, 100};
  if (has("glas"))
    return {0x2E9E44, 120, 100};
  return {0xC8A060, 35, 60};
}

struct Waste {
  std::string date;  // pickup day, empty: nothing to remind of
  bool tomorrow = false;
  std::vector<std::string> kinds;
};

// Pickup day confirmed with a press ("rausgestellt")
inline std::string &waste_confirmed() {
  static std::string date;
  return date;
}

inline Waste waste_due() {
  Waste result;
  const int hour = local_hour();
  if (hour < 0)
    return result;
  for (const auto &item : calendar::upcoming_of(WASTE_GROUP)) {
    const int days = calendar::days_from_today(item);
    const bool due = (days == 1 && hour >= WASTE_FROM_HOUR) || (days == 0 && hour < WASTE_UNTIL_HOUR);
    if (!due || item.date == waste_confirmed() || calendar::away(item))
      continue;
    if (!result.date.empty() && result.date != item.date)
      break;
    result.date = item.date;
    result.tomorrow = days == 1;
    // Without the flag: the reminder only shows the bins of the current site
    const std::string flag = calendar::FLAG_SWEDEN;
    result.kinds.push_back(item.summary.rfind(flag, 0) == 0 ? item.summary.substr(flag.size()) : item.summary);
  }
  return result;
}

inline void confirm_waste() { waste_confirmed() = waste_due().date; }

// Main menu H4: up to three bins in their colours, overlapping, and what goes out
inline void show_waste(lv_obj_t *tile, lv_obj_t *const bins[3], lv_obj_t *title, lv_obj_t *kinds) {
  const Waste waste = waste_due();
  lv_obj_set_hidden(tile, waste.date.empty());
  if (waste.date.empty())
    return;
  const int count = std::min<int>(waste.kinds.size(), 3);
  std::string names;
  for (int i = 0; i < 3; i++) {
    lv_obj_set_hidden(bins[i], i >= count);
    if (i >= count)
      continue;
    style::text_color(bins[i], lv_color_hex(bin_of(waste.kinds[i]).rgb), LV_PART_MAIN);
    lv_obj_align(bins[i], LV_ALIGN_TOP_MID, (2 * i - (count - 1)) * 18, 4);
  }
  for (size_t i = 0; i < waste.kinds.size(); i++)
    names += (i == 0 ? "" : ", ") + waste.kinds[i];
  const char *heading = waste.tomorrow ? "Morgen raus" : "Heute raus";
  if (strcmp(lv_label_get_text(title), heading) != 0)
    lv_label_set_text(title, heading);
  if (names != lv_label_get_text(kinds))
    lv_label_set_text(kinds, names.c_str());
}

// ---- Birthday confetti: once a day when the display is on and a birthday calendar has an entry today ----

constexpr int CONFETTI_TILES = 9;  // H1–H4, E1–E5
constexpr int CONFETTI_PIECES = 9;
constexpr uint32_t CONFETTI_MS = 9000;
constexpr uint32_t CONFETTI_COLORS[] = {0xFF5252, 0xFFD740, 0x69F0AE, 0x40C4FF, 0xE040FB, 0xFF9100, 0xFFFFFF};

inline std::string &celebrated() {
  static std::string date;
  return date;
}

inline std::string today_key() {
  const std::string now = calendar::now_key();
  return now.empty() ? "" : now.substr(0, 10);
}

inline lv_obj_t *plain(lv_obj_t *parent) {
  lv_obj_t *obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  return obj;
}

// The layer covers all displays; its first child is the birthday card on H1, then one container per display
inline void confetti(lv_obj_t *layer, const std::vector<std::string> &names, const lv_font_t *icon_font,
                     const lv_font_t *text_font) {
  lv_obj_clean(layer);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(layer);
  for (int tile = 0; tile < CONFETTI_TILES; tile++) {
    lv_obj_t *area = plain(layer);
    lv_obj_set_pos(area, 0, tile * 128);
    lv_obj_set_size(area, 128, 128);
    if (tile == 0) {
      // Card: cake and who has a birthday
      style::bg_color(area, lv_color_hex(0x2A0F2E), LV_PART_MAIN);
      style::bg_grad_color(area, lv_color_hex(0x5B1640), LV_PART_MAIN);
      lv_obj_set_style_bg_grad_dir(area, LV_GRAD_DIR_VER, LV_PART_MAIN);
      style::bg_opa(area, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_t *cake = lv_label_create(area);
      lv_obj_set_style_text_font(cake, icon_font, LV_PART_MAIN);
      style::text_color(cake, lv_color_hex(0xFF7FB0), LV_PART_MAIN);
      lv_label_set_text(cake, "\U000F00EB");
      lv_obj_align(cake, LV_ALIGN_TOP_MID, 0, 6);
      std::string text;
      for (size_t i = 0; i < names.size() && i < 2; i++)
        text += (i == 0 ? "" : "\n") + names[i];
      lv_obj_t *label = lv_label_create(area);
      lv_obj_set_width(label, 120);
      lv_obj_set_style_text_font(label, text_font, LV_PART_MAIN);
      style::text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
      lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
      lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_height(label, 64);
      lv_label_set_text(label, text.c_str());
      lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 60);
    }
    for (int i = 0; i < CONFETTI_PIECES; i++) {
      lv_obj_t *piece = plain(area);
      const bool round = esphome::random_uint32() % 3 == 0;
      lv_obj_set_size(piece, round ? 7 : 5, round ? 7 : 10);
      lv_obj_set_style_radius(piece, round ? LV_RADIUS_CIRCLE : 1, LV_PART_MAIN);
      style::bg_opa(piece, LV_OPA_COVER, LV_PART_MAIN);
      style::bg_color(
          piece, lv_color_hex(CONFETTI_COLORS[esphome::random_uint32() % (sizeof(CONFETTI_COLORS) / 4)]),
          LV_PART_MAIN);
      lv_obj_set_pos(piece, 4 + esphome::random_uint32() % 116, -12);
      lv_anim_t fall;
      lv_anim_init(&fall);
      lv_anim_set_var(&fall, piece);
      lv_anim_set_values(&fall, -12, 130);
      lv_anim_set_duration(&fall, 1600 + esphome::random_uint32() % 1400);
      lv_anim_set_delay(&fall, esphome::random_uint32() % 2000);
      lv_anim_set_repeat_count(&fall, LV_ANIM_REPEAT_INFINITE);
      lv_anim_set_exec_cb(&fall, [](void *obj, int32_t y) { lv_obj_set_y(static_cast<lv_obj_t *>(obj), y); });
      lv_anim_start(&fall);
      // Sideways sway
      lv_anim_t sway;
      lv_anim_init(&sway);
      lv_anim_set_var(&sway, piece);
      const int32_t x = lv_obj_get_x(piece);
      lv_anim_set_values(&sway, x - 6, x + 6);
      lv_anim_set_duration(&sway, 500 + esphome::random_uint32() % 500);
      lv_anim_set_playback_duration(&sway, 500 + esphome::random_uint32() % 500);
      lv_anim_set_repeat_count(&sway, LV_ANIM_REPEAT_INFINITE);
      lv_anim_set_exec_cb(&sway, [](void *obj, int32_t value) { lv_obj_set_x(static_cast<lv_obj_t *>(obj), value); });
      lv_anim_start(&sway);
    }
  }
}

// Deletes the pieces (and their animations) after the show
inline void stop_confetti(lv_obj_t *layer) {
  if (lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
    return;
  lv_obj_clean(layer);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
}

// Whether the confetti should start now: a birthday today, not celebrated yet today, from 7:00 on
inline bool birthday_due() {
  const std::string today = today_key();
  const int hour = local_hour();
  if (today.empty() || hour < 7 || celebrated() == today)
    return false;
  return !calendar::birthdays_today().empty();
}

// ---- Ambient screen saver: slow colour gradients by the time of day or the weather, breathing key LEDs ----

enum SaverMode : int { SAVER_OFF = 0, SAVER_FLASH = 1, SAVER_DAYTIME = 2, SAVER_WEATHER = 3 };
// The display turns off at night instead
constexpr int AMBIENT_FROM_HOUR = 6, AMBIENT_UNTIL_HOUR = 23;
constexpr int AMBIENT_TILES = 9;

inline bool ambient_allowed() {
  const int hour = local_hour();
  return hour >= AMBIENT_FROM_HOUR && hour < AMBIENT_UNTIL_HOUR;
}

struct Palette {
  uint32_t top, bottom;
};

// Morning red-orange, day sky blue, afternoon warm, evening violet, night deep blue
inline Palette daytime_palette() {
  const int hour = local_hour();
  if (hour >= 6 && hour < 9)
    return {0xFF8A65, 0x7E57C2};
  if (hour >= 9 && hour < 15)
    return {0x4FC3F7, 0x1E63E5};
  if (hour >= 15 && hour < 18)
    return {0xFFB74D, 0xE65100};
  if (hour >= 18 && hour < 21)
    return {0xBA68C8, 0x283593};
  return {0x1A237E, 0x000814};
}

inline Palette ambient_palette(int mode) {
  if (mode == SAVER_WEATHER) {
    const auto &weather = home::state().weather[home::state().site];
    if (!weather.condition.empty()) {
      const auto art = home::weather_art(weather.condition);
      return {art.top, art.bottom};
    }
  }
  return daytime_palette();
}

inline uint32_t scale(uint32_t rgb, float factor) {
  auto channel = [&](int shift) { return uint32_t(std::min(255.0f, ((rgb >> shift) & 0xFF) * factor)) << shift; };
  return channel(16) | channel(8) | channel(0);
}

inline uint32_t mix(uint32_t a, uint32_t b, float t) {
  auto channel = [&](int shift) {
    const float x = (a >> shift) & 0xFF, y = (b >> shift) & 0xFF;
    return uint32_t(x + (y - x) * t) << shift;
  };
  return channel(16) | channel(8) | channel(0);
}

inline uint16_t ambient_hue(int mode) { return calendar::hue(ambient_palette(mode).top); }

// A wave of brightness runs along the displays; top and bottom colours swap slowly
inline void ambient_frame(lv_obj_t *layer, int mode) {
  const Palette palette = ambient_palette(mode);
  const float t = esphome::millis() / 1000.0f;
  const float swap = 0.5f + 0.5f * sinf(t * 0.21f);
  for (int tile = 0; tile < AMBIENT_TILES && tile < int(lv_obj_get_child_count(layer)); tile++) {
    lv_obj_t *area = lv_obj_get_child(layer, tile);
    const float level = 0.45f + 0.4f * (0.5f + 0.5f * sinf(t * 0.6f - tile * 0.8f));
    const uint32_t top = scale(mix(palette.top, palette.bottom, swap * 0.6f), level);
    const uint32_t bottom = scale(mix(palette.bottom, palette.top, swap * 0.3f), level * 0.7f);
    style::bg_color(area, lv_color_hex(top), LV_PART_MAIN);
    style::bg_grad_color(area, lv_color_hex(bottom), LV_PART_MAIN);
  }
}

// One gradient per display; the clock on H1 (its label is the child of the first display)
inline void ambient_create(lv_obj_t *layer, const lv_font_t *clock_font) {
  for (int tile = 0; tile < AMBIENT_TILES; tile++) {
    lv_obj_t *area = plain(layer);
    lv_obj_set_pos(area, 0, tile * 128);
    lv_obj_set_size(area, 128, 128);
    style::bg_opa(area, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(area, LV_GRAD_DIR_VER, LV_PART_MAIN);
    if (tile == 0) {
      lv_obj_t *clock = lv_label_create(area);
      lv_obj_set_style_text_font(clock, clock_font, LV_PART_MAIN);
      style::text_color(clock, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
      style::text_opa(clock, LV_OPA_70, LV_PART_MAIN);
      lv_label_set_text(clock, "");
      lv_obj_align(clock, LV_ALIGN_CENTER, 0, 0);
    }
  }
}

inline void ambient_clock(lv_obj_t *layer, const std::string &text) {
  if (lv_obj_get_child_count(layer) == 0)
    return;
  lv_obj_t *clock = lv_obj_get_child(lv_obj_get_child(layer, 0), 0);
  if (clock != nullptr && text != lv_label_get_text(clock))
    lv_label_set_text(clock, text.c_str());
}

inline bool &ambient_on() {
  static bool on = false;
  return on;
}

// ---- Car (Zuhause): charge level, charging power, charging current set with the knob, PV ----

struct Car {
  float battery = NAN;       // %
  float range = NAN;         // km
  float power = NAN;         // kW
  float current_limit = NAN; // A, from Home Assistant
  int charging = -1;         // switch, -1 unknown
  std::string charge_state;  // e.g. "Charging"
  float pv = NAN;            // W
  float plug = NAN;          // W, measuring plug of the portable charger in Stenkulla
  float grid = NAN;          // W, positive: import
  int wanted_limit = -1;     // A, set with the knob, waits to be sent
  uint32_t wanted_at = 0;
  bool armed = false;        // H2: the first press asks, the second switches
  uint32_t armed_at = 0;
};

constexpr int CAR_MIN_A = 6, CAR_MAX_A = 32;
constexpr uint32_t CAR_COLOR = 0x4FD1C5;

inline Car &car() {
  static Car instance;
  return instance;
}

inline bool car_known() { return !std::isnan(car().battery); }

// Zuhause E5 at both sites, as long as the Home Assistant in Winden (via the tunnel) reports the car
inline bool car_shown() { return car_known(); }

// Stenkulla: the car charges from a portable charger on a measuring plug instead of the wallbox
inline bool car_at_plug() { return home::state().site == home::STENKULLA && !std::isnan(car().plug); }

// Charging power in kW: from the plug in Stenkulla, otherwise from the car
inline float car_power_kw() { return car_at_plug() ? car().plug / 1000.0f : car().power; }

inline int car_limit() {
  const auto &c = car();
  if (c.wanted_limit >= 0)
    return c.wanted_limit;
  return std::isnan(c.current_limit) ? -1 : int(std::lround(c.current_limit));
}

inline void change_car_limit(int delta) {
  auto &c = car();
  const int base = car_limit() < 0 ? 16 : car_limit();
  c.wanted_limit = std::max(CAR_MIN_A, std::min(CAR_MAX_A, base + delta));
  c.wanted_at = esphome::millis();
}

inline bool car_armed() { return car().armed && esphome::millis() - car().armed_at < 3000; }

inline std::string kw_text(float kw) {
  if (std::isnan(kw))
    return "–";
  char text[16];
  snprintf(text, sizeof(text), "%.1f kW", kw);
  std::string result = text;
  for (auto &c : result)
    if (c == '.')
      c = ',';
  return result;
}

inline bool car_charging() {
  const auto &c = car();
  if (car_at_plug() && c.plug > 100.0f)
    return true;
  return c.charge_state == "Charging" || (!std::isnan(c.power) && c.power > 0.05f);
}

inline const char *car_state_text() {
  const auto &c = car();
  if (car_charging())
    return "lädt";
  if (c.charge_state == "Completed" || c.charge_state == "Complete" || c.charge_state == "Full")
    return "voll";
  if (c.charging == 0)
    return "aus";
  if (c.charge_state.empty())
    return "?";
  return "bereit";
}

// ---- Doorbell: all LEDs blink, H2/H3 show the camera picture, H1 a bell, H4 how long ago ----

constexpr uint32_t DOORBELL_SHOW_MS = 30000;

struct Doorbell {
  uint32_t rang_at = 0;  // 0: not shown
};

inline Doorbell &doorbell() {
  static Doorbell instance;
  return instance;
}

inline bool doorbell_active() {
  return doorbell().rang_at != 0 && esphome::millis() - doorbell().rang_at < DOORBELL_SHOW_MS;
}

// ---- Banner: a text in large letters, one per display (text entity "Banner", e.g. COMPILING) ----

constexpr uint32_t BANNER_STEP_MS = 450;  // scrolling text longer than the displays

struct Banner {
  std::vector<std::string> letters;  // upper case, one UTF-8 character each
  uint32_t shown_at = 0;
  lv_obj_t *labels[9]{};
};

inline Banner &banner() {
  static Banner b;
  return b;
}

inline bool banner_active() { return !banner().letters.empty(); }

// Upper case (also ä ö ü), ß as SS
inline void set_banner(const std::string &text) {
  auto &b = banner();
  b.letters.clear();
  for (size_t i = 0; i < text.size();) {
    const uint8_t c = uint8_t(text[i]);
    const size_t length = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
    std::string letter = text.substr(i, length);
    i += length;
    if (letter.size() == 1)
      letter[0] = char(std::toupper(uint8_t(letter[0])));
    else if (letter == "ä")
      letter = "Ä";
    else if (letter == "ö")
      letter = "Ö";
    else if (letter == "ü")
      letter = "Ü";
    if (letter == "ß") {
      b.letters.push_back("S");
      letter = "S";
    }
    b.letters.push_back(letter);
  }
  while (!b.letters.empty() && b.letters.back() == " ")
    b.letters.pop_back();
  b.shown_at = esphome::millis();
}

// One letter per display (128×128 each, H1 on top, E5 at the bottom); a longer text runs through with a gap
inline void show_banner(lv_obj_t *layer, const lv_font_t *font, int displays) {
  auto &b = banner();
  if (b.labels[0] == nullptr) {
    for (int i = 0; i < 9; i++) {
      lv_obj_t *cell = lv_obj_create(layer);
      lv_obj_remove_style_all(cell);
      lv_obj_set_pos(cell, 0, i * 128);
      lv_obj_set_size(cell, 128, 128);
      lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_remove_flag(cell, LV_OBJ_FLAG_CLICKABLE);
      b.labels[i] = lv_label_create(cell);
      lv_obj_set_style_text_font(b.labels[i], font, LV_PART_MAIN);
      lv_obj_set_style_text_color(b.labels[i], lv_color_hex(0xFFFFFF), LV_PART_MAIN);
      lv_obj_center(b.labels[i]);
    }
  }
  const int count = int(b.letters.size());
  const bool scroll = count > displays;
  const int period = count + 2;  // two empty displays between the end and the start
  const int offset = scroll ? int((esphome::millis() - b.shown_at) / BANNER_STEP_MS) % period : 0;
  for (int i = 0; i < 9; i++) {
    const int index = (offset + i) % (scroll ? period : std::max(count, 1));
    const char *text = i < displays && (scroll || i < count) && index < count ? b.letters[index].c_str() : "";
    if (std::string(text) != lv_label_get_text(b.labels[i])) {
      lv_label_set_text(b.labels[i], text);
      lv_obj_center(b.labels[i]);
    }
  }
}

// Ambient, the doorbell or a banner take the next key press (it only ends them)
inline bool interrupting() { return ambient_on() || doorbell_active() || banner_active(); }

// The picture spans H2 and H3 (one image object per display, each showing its half), centred
inline void doorbell_layout(lv_obj_t *left, lv_obj_t *right, int width) {
  const int32_t x = (256 - width) / 2;
  lv_obj_set_x(left, x);
  lv_obj_set_x(right, x - 128);
}

}  // namespace extras
