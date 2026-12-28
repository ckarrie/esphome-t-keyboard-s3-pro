// Games for media-menu.yaml: random letters (ABC), numbers and colours with an animated reveal.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <lvgl.h>

#include "esphome/core/helpers.h"

namespace games {

enum Game : int { GAME_ABC = 0, GAME_NUMBERS = 1, GAME_COLORS = 2 };

// Frames of the reveal animation; the delay grows so the scrambling slows down before the value locks in.
constexpr int REVEAL_FRAMES = 18;
// Numbers and colours repeat, so their history is capped.
constexpr size_t MAX_HISTORY = 60;

struct Color {
  const char *name;
  uint32_t rgb;
  uint16_t hue;  // key LED
  bool dark_text;
};
constexpr std::array<Color, 6> COLORS{{
    {"Rot", 0xE53935, 0, false},
    {"Gelb", 0xFDD835, 55, true},
    {"Grün", 0x2E9E44, 120, false},
    {"Blau", 0x1E63E5, 225, false},
    {"Orange", 0xFB8C00, 25, true},
    {"Lila", 0x8E24AA, 285, false},
}};
constexpr std::array<int, 3> NUMBER_RANGES{6, 10, 100};

struct GameState {
  std::vector<int> drawn;  // ABC: letter index, numbers: value, colours: COLORS index
  int mode = 0;            // ABC: 1 = without Q, X, Y; numbers: NUMBER_RANGES index
};

struct State {
  Game game = GAME_ABC;
  std::array<GameState, 3> games;
  int scramble = -1;  // value shown in the current scramble frame
  int frame = 0;
  bool revealing = false;
};

inline State &state() {
  static State instance;
  return instance;
}

inline GameState &current() { return state().games[state().game]; }

inline void select(Game game) {
  state().game = game;
  state().revealing = false;
}

// All values the current game can draw
inline std::vector<int> domain() {
  std::vector<int> values;
  switch (state().game) {
    case GAME_ABC:
      for (int letter = 0; letter < 26; letter++) {
        const char c = 'A' + letter;
        if (current().mode == 0 || (c != 'Q' && c != 'X' && c != 'Y'))
          values.push_back(letter);
      }
      break;
    case GAME_NUMBERS:
      for (int number = 1; number <= NUMBER_RANGES[current().mode]; number++)
        values.push_back(number);
      break;
    case GAME_COLORS:
      for (int color = 0; color < int(COLORS.size()); color++)
        values.push_back(color);
      break;
  }
  return values;
}

inline int pick(const std::vector<int> &values) { return values[esphome::random_uint32() % values.size()]; }

inline void new_round() {
  current().drawn.clear();
  state().revealing = false;
}

inline void toggle_mode() {
  GameState &game = current();
  if (state().game == GAME_ABC)
    game.mode = 1 - game.mode;
  else if (state().game == GAME_NUMBERS)
    game.mode = (game.mode + 1) % NUMBER_RANGES.size();
  new_round();
}

// The value that is (or will be) revealed, -1 before the first draw
inline int target() { return current().drawn.empty() ? -1 : current().drawn.back(); }

// ABC draws without repetition and starts a new round when all letters are drawn. Numbers repeat like a die;
// colours never repeat directly, since the reveal would otherwise show no change.
inline void start_draw() {
  GameState &game = current();
  std::vector<int> candidates;
  for (int value : domain()) {
    bool allowed = true;
    if (state().game == GAME_ABC)
      for (int drawn : game.drawn)
        allowed = allowed && drawn != value;
    else if (state().game == GAME_COLORS)
      allowed = value != target();
    if (allowed)
      candidates.push_back(value);
  }
  if (candidates.empty()) {
    game.drawn.clear();
    candidates = domain();
  }
  game.drawn.push_back(pick(candidates));
  if (game.drawn.size() > MAX_HISTORY)
    game.drawn.erase(game.drawn.begin());
  state().scramble = -1;
  state().frame = 0;
  state().revealing = true;
}

// Next scramble frame: a random value other than the target and the previous frame
inline void next_frame() {
  std::vector<int> candidates;
  for (int value : domain())
    if (value != target() && value != state().scramble)
      candidates.push_back(value);
  if (!candidates.empty())
    state().scramble = pick(candidates);
  state().frame++;
}

inline uint32_t frame_delay_ms(int frame) { return 30 + frame * frame / 2; }

inline std::string text(int value) {
  if (value < 0)
    return "?";
  switch (state().game) {
    case GAME_ABC:
      return std::string(1, char('A' + value));
    case GAME_NUMBERS:
      return std::to_string(value);
    default:
      return COLORS[value].name;
  }
}

// Drawn values for H2; the one still being revealed stays hidden. Numbers and colours show the newest first.
inline std::string history() {
  std::vector<int> drawn = current().drawn;
  if (state().revealing && !drawn.empty())
    drawn.pop_back();
  if (state().game != GAME_ABC)
    std::reverse(drawn.begin(), drawn.end());
  const char *separator = state().game == GAME_COLORS ? ", " : " ";
  std::string result;
  for (int value : drawn) {
    if (!result.empty())
      result += separator;
    result += text(value);
  }
  return result.empty() ? "-" : result;
}

// Extension module: the n-th most recent revealed value (0 = newest), -1 if there is none.
// number: the position of that draw in the round (ABC) or in the kept history.
inline int recent(int n, int *number = nullptr) {
  const auto &drawn = current().drawn;
  const int index = int(drawn.size()) - 1 - (state().revealing ? 1 : 0) - n;
  if (index < 0)
    return -1;
  if (number != nullptr)
    *number = index + 1;
  return drawn[index];
}

inline std::string count_text() {
  const int shown = current().drawn.size() - (state().revealing ? 1 : 0);
  char buffer[24];
  if (state().game == GAME_ABC)
    snprintf(buffer, sizeof(buffer), "%d / %d", shown, int(domain().size()));
  else if (state().game == GAME_NUMBERS)
    snprintf(buffer, sizeof(buffer), "Wurf %d", shown);
  else
    snprintf(buffer, sizeof(buffer), "%d gezogen", shown);
  return buffer;
}

inline std::string mode_text() {
  if (state().game == GAME_ABC)
    return current().mode == 0 ? "Alle 26" : "ohne QXY";
  if (state().game == GAME_NUMBERS)
    return "1–" + std::to_string(NUMBER_RANGES[current().mode]);
  return "";
}

// H1 LED: rainbow while scrambling letters and numbers, the shown colour in the colour game
inline uint16_t led_hue() {
  const int value = state().revealing ? state().scramble : target();
  if (state().game == GAME_COLORS && value >= 0)
    return COLORS[value].hue;
  return state().revealing ? state().frame * 40 % 360 : 44;
}

// Draws a value on H1 and returns the label that shows it. One label per font: letters and single digits
// use the large font, two and three digits smaller ones so they fit the 128 px display.
inline lv_obj_t *show(lv_obj_t *tile, lv_obj_t *large, lv_obj_t *medium, lv_obj_t *small, lv_obj_t *name, int value,
                      bool final) {
  for (lv_obj_t *label : {large, medium, small, name}) {
    lv_anim_delete(label, nullptr);
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  }
  const bool color = state().game == GAME_COLORS && value >= 0;
  lv_obj_set_style_bg_opa(tile, color ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_t *label;
  if (color) {
    lv_obj_set_style_bg_color(tile, lv_color_hex(COLORS[value].rgb), LV_PART_MAIN);
    label = name;
    lv_obj_set_style_text_color(label, lv_color_hex(COLORS[value].dark_text ? 0x000000 : 0xFFFFFF), LV_PART_MAIN);
  } else {
    const std::string value_text = text(value);
    label = value_text.size() >= 3 ? small : value_text.size() == 2 ? medium : large;
    const uint32_t rgb = value < 0 ? 0xFFC845 : final ? 0xFFFFFF : 0x7A8A94;
    lv_obj_set_style_text_color(label, lv_color_hex(rgb), LV_PART_MAIN);
  }
  lv_label_set_text(label, text(value).c_str());
  lv_obj_set_style_transform_scale(label, LV_SCALE_NONE, LV_PART_MAIN);
  lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  return label;
}

// Lock-in: the label pops from 150 % to its size
inline void pop(lv_obj_t *label) {
  lv_obj_set_style_transform_pivot_x(label, lv_pct(50), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(label, lv_pct(50), LV_PART_MAIN);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, label);
  lv_anim_set_values(&anim, LV_SCALE_NONE * 3 / 2, LV_SCALE_NONE);
  lv_anim_set_duration(&anim, 250);
  lv_anim_set_path_cb(&anim, lv_anim_path_overshoot);
  lv_anim_set_exec_cb(&anim, [](void *obj, int32_t scale) {
    lv_obj_set_style_transform_scale(static_cast<lv_obj_t *>(obj), scale, LV_PART_MAIN);
  });
  lv_anim_start(&anim);
}

}  // namespace games
