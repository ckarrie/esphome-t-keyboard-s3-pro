// More games for media-menu.yaml (Spiele → Mehr): reaction test, Simon Says and a quiz for children.
// The four host keys show one Tile each (page_play); the YAML script arcade_render draws them, refresh_leds
// lights the keys from led(). With the extension module, reaction and Simon use all nine keys (E1–E5 are keys
// 5–9) and the quiz shows its last five answers there (ext_tiles()).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <lvgl.h>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"

#include "extension.h"
#include "games.h"

namespace arcade {

enum Game : int { REACTION = 0, SIMON = 1, QUIZ = 2 };
enum Font : uint8_t { FONT_TIME, FONT_LETTER, FONT_TEXT, FONT_ICON };

constexpr int HOST_KEYS = 4, MAX_KEYS = 9, EXT_KEYS = MAX_KEYS - HOST_KEYS;

struct Tile {
  uint32_t fill = 0;  // background, 0 = black
  std::string header;
  uint32_t header_color = 0xABC4D2;
  std::string big;
  Font font = FONT_TIME;
  uint32_t color = 0xFFFFFF;
  std::string note;

  bool operator==(const Tile &o) const {
    return fill == o.fill && header == o.header && header_color == o.header_color && big == o.big &&
           font == o.font && color == o.color && note == o.note;
  }
};

struct Led {
  bool on = false;
  uint16_t hue = 0;
  uint8_t saturation = 100;
  uint8_t brightness = 12;
};

inline uint32_t now() { return esphome::millis(); }
inline int random_int(int min, int max) { return min + int(esphome::random_uint32() % uint32_t(max - min + 1)); }

inline uint32_t dim(uint32_t rgb, float factor) {
  auto channel = [&](int shift) { return uint32_t(((rgb >> shift) & 0xFF) * factor) << shift; };
  return channel(16) | channel(8) | channel(0);
}

// ---- Words for the sound and letter quiz: MDI picture, first letter as heard (no Sch/St/Sp/Pf/Au/Ei) ----

struct Word {
  const char *icon;
  char letter;
  uint32_t color;
};

constexpr Word WORDS[] = {
    {"\U000F0035", 'A', 0xE53935},  // Apfel
    {"\U000F0031", 'A', 0x90A4AE},  // Anker
    {"\U000F1046", 'A', 0xFDD835},  // Ananas
    {"\U000F0A43", 'H', 0xC8A060},  // Hund
    {"\U000F02DC", 'H', 0xFFB020},  // Haus
    {"\U000F0907", 'H', 0xD7CCC8},  // Hase
    {"\U000F02D1", 'H', 0xFF5252},  // Herz
    {"\U000F0BA4", 'H', 0x8D6E63},  // Hut
    {"\U000F08EA", 'H', 0x90A4AE},  // Hammer
    {"\U000F011B", 'K', 0xFFB74D},  // Katze
    {"\U000F019A", 'K', 0xFFFFFF},  // Kuh
    {"\U000F00E9", 'K', 0xF48FB1},  // Kuchen
    {"\U000F010F", 'K', 0xFB8C00},  // Karotte
    {"\U000F05E2", 'K', 0xFFE082},  // Kerze
    {"\U000F01A5", 'K', 0xFDD835},  // Krone
    {"\U000F0198", 'K', 0xBCAAA4},  // Keks
    {"\U000F12B9", 'K', 0xFFD54F},  // Käse
    {"\U000F1042", 'K', 0xE53935},  // Kirschen
    {"\U000F067D", 'K', 0xFFFFFF},  // Klavier
    {"\U000F023A", 'F', 0x4FC3F7},  // Fisch
    {"\U000F109C", 'F', 0x66E096},  // Fahrrad
    {"\U000F001D", 'F', 0xB0BEC5},  // Flugzeug
    {"\U000F06D3", 'F', 0xFFFFFF},  // Feder
    {"\U000F08AB", 'F', 0xE53935},  // Feuerwehr
    {"\U000F0502", 'F', 0x90A4AE},  // Fernseher
    {"\U000F0B5F", 'F', 0x9575CD},  // Fledermaus
    {"\U000F00E7", 'B', 0xFDD835},  // Bus
    {"\U000F0531", 'B', 0x2E9E44},  // Baum
    {"\U000F024A", 'B', 0xF06292},  // Blume
    {"\U000F0FA1", 'B', 0xFDD835},  // Biene
    {"\U000F02AA", 'B', 0x90CAF9},  // Brille
    {"\U000F0EC8", 'B', 0x4FC3F7},  // Boot
    {"\U000F00BA", 'B', 0xA1887F},  // Buch
    {"\U000F0A26", 'B', 0xE53935},  // Ballon
    {"\U000F0CEE", 'B', 0xD7A86E},  // Brot
    {"\U000F032A", 'B', 0x66BB6A},  // Blatt
    {"\U000F1A0E", 'B', 0xC0CA33},  // Birne
    {"\U000F011A", 'B', 0xB0BEC5},  // Burg
    {"\U000F02E3", 'B', 0x7986CB},  // Bett
    {"\U000F01E5", 'E', 0xFDD835},  // Ente
    {"\U000F07C6", 'E', 0xB0BEC5},  // Elefant
    {"\U000F0463", 'R', 0xFF7043},  // Rakete
    {"\U000F06A9", 'R', 0x90A4AE},  // Roboter
    {"\U000F052C", 'Z', 0xE53935},  // Zug
    {"\U000F08C3", 'Z', 0xFFFFFF},  // Zahn
    {"\U000F0508", 'Z', 0x66BB6A},  // Zelt
    {"\U000F0771", 'G', 0xBC8A5F},  // Gitarre
    {"\U000F009A", 'G', 0xFDD835},  // Glocke
    {"\U000F02A0", 'G', 0xFFFFFF},  // Gespenst
    {"\U000F060F", 'G', 0xA1887F},  // Geige
    {"\U000F0954", 'U', 0x4FC3F7},  // Uhr
    {"\U000F07C5", 'O', 0xFFCC80},  // Ohr
    {"\U000F0892", 'T', 0x66BB6A},  // Traktor
    {"\U000F01AA", 'T', 0x4FC3F7},  // Tasse
    {"\U000F18FB", 'T', 0xC8A060},  // Teddy
    {"\U000F081A", 'T', 0xA1887F},  // Tür
    {"\U000F05BC", 'T', 0xBCAAA4},  // Tisch
    {"\U000F03F2", 'T', 0x90A4AE},  // Telefon
    {"\U000F1096", 'T', 0xFDD835},  // Trompete
    {"\U000F1985", 'D', 0xF06292},  // Drachen
    {"\U000F18B4", 'D', 0x4FC3F7},  // Delfin
    {"\U000F06B5", 'L', 0xFFE082},  // Lampe
    {"\U000F082D", 'M', 0xE53935},  // Marienkäfer
    {"\U000F0409", 'P', 0xFFB74D},  // Pizza
    {"\U000F0EC0", 'P', 0xFFFFFF},  // Pinguin
    {"\U000F07DF", 'P', 0xD7A86E},  // Pilz
    {"\U000F03DA", 'P', 0xFFFFFF},  // Panda
    {"\U000F04B9", 'S', 0x7986CB},  // Sofa
};
constexpr int WORD_COUNT = sizeof(WORDS) / sizeof(WORDS[0]);

// ---- Quiz ----

enum Category : int { MATH_10, MATH_20, MATH_100, SOUND, LETTER, COLOR, CLOCK, CATEGORY_COUNT };
constexpr const char *CATEGORY_NAMES[] = {"Rechnen bis 10", "Rechnen bis 20", "Rechnen bis 100", "Anlaut",
                                          "Buchstabe", "Farben", "Uhrzeit"};

struct Question {
  Tile prompt;
  std::array<Tile, 3> answers;
  int correct = 0;
  int hour = 0, minute = 0;  // CLOCK: drawn on H1
  int word = -1;              // SOUND, LETTER: the asked word
};

// A given quiz answer, shown on the extension module
struct Answer {
  std::string text;  // "7+3=10", the letter, colour name or time
  int word = -1;     // picture instead of the text
  bool right = false;
};

// ---- State ----

enum Phase : int {
  IDLE,     // waiting for the first press
  WAITING,  // reaction: random delay; quiz: question shown
  GO,       // reaction: the target key is lit
  RESULT,   // reaction: time shown; quiz: answer shown
  EARLY,    // reaction: pressed too early or the wrong key
  SHOWING,  // simon: plays the sequence
  INPUT,    // simon: the player repeats it
  PAUSE,    // simon: short pause before the next round
  OVER,     // simon: wrong key
};

struct SimonColor {
  uint32_t rgb;
  uint16_t hue;
  uint8_t saturation = 100;
};
// H1–H4, then E1–E5
constexpr SimonColor SIMON_COLORS[MAX_KEYS] = {{0xE53935, 0},   {0xFDD835, 55},  {0x2E9E44, 120},
                                               {0x1E63E5, 225}, {0xFF8C1A, 28},  {0x9C27B0, 285},
                                               {0x00BCD4, 187}, {0xFF4FA0, 330}, {0xFFFFFF, 0, 0}};

struct State {
  Game game = REACTION;
  int keys = HOST_KEYS;  // MAX_KEYS with the extension module
  Phase phase = IDLE;
  uint32_t phase_at = 0;
  uint32_t changes = 0;
  // Reaction
  uint32_t delay_ms = 0;
  int target = -1;  // key 0–3
  uint32_t last_ms = 0, best_ms = 0;
  bool new_best = false;
  int pressed = -1;
  // Simon
  std::vector<uint8_t> sequence;
  size_t step = 0;
  int lit = -1;
  uint32_t lit_until = 0;
  int record = 0;
  // Quiz
  int category = MATH_10;
  Question question;
  int chosen = -1;
  int right = 0, asked = 0;
  std::vector<Answer> answers;  // newest first, at most EXT_KEYS
};

inline State &state() {
  static State instance;
  return instance;
}

inline void changed() { state().changes++; }

inline void set_phase(Phase phase) {
  state().phase = phase;
  state().phase_at = now();
  changed();
}

// Three different numbers around the result, in random order; returns the index of the right one
template<typename T> inline int shuffle_in(std::array<T, 3> &values, T right) {
  const int index = random_int(0, 2);
  std::swap(values[0], values[index]);
  (void) right;
  return index;
}

inline Tile answer_tile(const std::string &big, Font font, uint32_t color = 0xFFFFFF) {
  Tile tile;
  tile.big = big;
  tile.font = font;
  tile.color = color;
  return tile;
}

inline Question math_question(int max) {
  Question q;
  int a, b, result;
  const bool plus = random_int(0, 1) == 0;
  if (plus) {
    result = random_int(1, max);
    a = random_int(0, result);
    b = result - a;
  } else {
    a = random_int(1, max);
    b = random_int(0, a);
    result = a - b;
  }
  q.prompt.header = CATEGORY_NAMES[max == 10 ? MATH_10 : max == 20 ? MATH_20 : MATH_100];
  q.prompt.big = std::to_string(a) + (plus ? "+" : "-") + std::to_string(b);
  q.prompt.note = "= ?";
  const int spread = max >= 100 ? 10 : 3;
  std::array<int, 3> values{result, -1, -1};
  for (int i = 1; i < 3; i++) {
    int value;
    do {
      value = result + random_int(-spread, spread);
    } while (value < 0 || value > max || value == values[0] || value == values[1]);
    values[i] = value;
  }
  q.correct = shuffle_in(values, result);
  for (int i = 0; i < 3; i++)
    q.answers[i] = answer_tile(std::to_string(values[i]), FONT_TIME);
  return q;
}

// Three words with different first letters, the first one is asked
inline std::array<int, 3> three_words() {
  std::array<int, 3> words{random_int(0, WORD_COUNT - 1), -1, -1};
  for (int i = 1; i < 3; i++) {
    int word;
    bool ok;
    do {
      word = random_int(0, WORD_COUNT - 1);
      ok = true;
      for (int j = 0; j < i; j++)
        ok &= WORDS[word].letter != WORDS[words[j]].letter;
    } while (!ok);
    words[i] = word;
  }
  return words;
}

inline Question sound_question() {
  Question q;
  auto words = three_words();
  const Word &word = WORDS[words[0]];
  q.prompt.header = "Anlaut?";
  q.prompt.big = word.icon;
  q.prompt.font = FONT_ICON;
  q.prompt.color = word.color;
  q.word = words[0];
  q.correct = shuffle_in(words, words[0]);
  for (int i = 0; i < 3; i++)
    q.answers[i] = answer_tile(std::string(1, WORDS[words[i]].letter), FONT_LETTER);
  return q;
}

inline Question letter_question() {
  Question q;
  auto words = three_words();
  q.prompt.header = "Was beginnt mit";
  q.prompt.big = std::string(1, WORDS[words[0]].letter);
  q.prompt.font = FONT_LETTER;
  q.word = words[0];
  q.correct = shuffle_in(words, words[0]);
  for (int i = 0; i < 3; i++)
    q.answers[i] = answer_tile(WORDS[words[i]].icon, FONT_ICON, WORDS[words[i]].color);
  return q;
}

inline Question color_question() {
  Question q;
  const int count = int(games::COLORS.size());
  std::array<int, 3> colors{random_int(0, count - 1), -1, -1};
  for (int i = 1; i < 3; i++) {
    int color;
    do {
      color = random_int(0, count - 1);
    } while (color == colors[0] || color == colors[1]);
    colors[i] = color;
  }
  const auto &shown = games::COLORS[colors[0]];
  q.prompt.header = "Welche Farbe?";
  q.prompt.header_color = shown.dark_text ? 0x000000 : 0xFFFFFF;
  q.prompt.fill = shown.rgb;
  q.correct = shuffle_in(colors, colors[0]);
  for (int i = 0; i < 3; i++)
    q.answers[i] = answer_tile(games::COLORS[colors[i]].name, FONT_TEXT);
  return q;
}

inline std::string clock_text(int hour, int minute) {
  char text[16];
  snprintf(text, sizeof(text), "%d:%02d", hour, minute);
  return text;
}

// Full and half hours
inline Question clock_question() {
  Question q;
  q.hour = random_int(1, 12);
  q.minute = random_int(0, 1) * 30;
  q.prompt.header = "Wie spät?";
  std::array<int, 3> times{q.hour * 60 + q.minute, -1, -1};
  for (int i = 1; i < 3; i++) {
    int time;
    do {
      time = random_int(1, 12) * 60 + random_int(0, 1) * 30;
    } while (time == times[0] || time == times[1]);
    times[i] = time;
  }
  q.correct = shuffle_in(times, times[0]);
  for (int i = 0; i < 3; i++)
    q.answers[i] = answer_tile(clock_text(times[i] / 60, times[i] % 60), FONT_TIME);
  return q;
}

inline void next_question() {
  auto &s = state();
  switch (s.category) {
    case MATH_10:
      s.question = math_question(10);
      break;
    case MATH_20:
      s.question = math_question(20);
      break;
    case MATH_100:
      s.question = math_question(100);
      break;
    case SOUND:
      s.question = sound_question();
      break;
    case LETTER:
      s.question = letter_question();
      break;
    case COLOR:
      s.question = color_question();
      break;
    default:
      s.question = clock_question();
      break;
  }
  s.chosen = -1;
  set_phase(WAITING);
}

// ---- Game flow ----

inline void start_reaction_round() {
  auto &s = state();
  s.delay_ms = random_int(1500, 4000);
  s.target = -1;
  s.pressed = -1;
  set_phase(WAITING);
}

inline void start(Game game) {
  auto &s = state();
  s.game = game;
  s.lit = -1;
  s.pressed = -1;
  if (game == QUIZ) {
    s.right = s.asked = 0;
    s.answers.clear();
    next_question();
  } else {
    set_phase(IDLE);
  }
}

inline void simon_next_round() {
  auto &s = state();
  s.sequence.push_back(uint8_t(random_int(0, s.keys - 1)));
  s.step = 0;
  s.lit = -1;
  set_phase(SHOWING);
}

inline uint32_t simon_on_ms() { return std::max<int>(260, 560 - 20 * int(state().sequence.size())); }
constexpr uint32_t SIMON_OFF_MS = 220;

inline void light(int key, uint32_t ms) {
  auto &s = state();
  s.lit = key;
  s.lit_until = now() + ms;
  changed();
}

inline void record_answer() {
  auto &s = state();
  const auto &q = s.question;
  Answer answer;
  answer.right = s.chosen == q.correct;
  answer.word = q.word;
  const std::string &solution = q.answers[q.correct].big;
  if (s.category <= MATH_100)
    answer.text = q.prompt.big + "=" + solution;
  else if (s.category == SOUND)
    answer.text = solution;
  else if (s.category == LETTER)
    answer.text = q.prompt.big;
  else
    answer.text = solution;
  s.answers.insert(s.answers.begin(), answer);
  if (s.answers.size() > size_t(EXT_KEYS))
    s.answers.pop_back();
}

// Key 1–4 (H1–H4), 5–9 with the extension module (E1–E5)
inline void press(int key) {
  auto &s = state();
  const int index = key - 1;
  if (index < 0 || index >= s.keys)
    return;
  const uint32_t since = now() - s.phase_at;
  switch (s.game) {
    case REACTION:
      if (s.phase == IDLE || ((s.phase == RESULT || s.phase == EARLY) && since > 400)) {
        start_reaction_round();
      } else if (s.phase == WAITING) {
        s.pressed = index;
        set_phase(EARLY);
      } else if (s.phase == GO) {
        if (index != s.target) {
          s.pressed = index;
          set_phase(EARLY);
          break;
        }
        s.last_ms = now() - s.phase_at;
        s.new_best = s.best_ms == 0 || s.last_ms < s.best_ms;
        if (s.new_best)
          s.best_ms = s.last_ms;
        set_phase(RESULT);
      }
      break;
    case SIMON:
      if (s.phase == IDLE || (s.phase == OVER && since > 600)) {
        s.sequence.clear();
        simon_next_round();
      } else if (s.phase == INPUT) {
        light(index, 250);
        if (index != s.sequence[s.step]) {
          s.record = std::max(s.record, int(s.sequence.size()) - 1);
          s.pressed = index;
          set_phase(OVER);
        } else if (++s.step == s.sequence.size()) {
          s.record = std::max(s.record, int(s.sequence.size()));
          set_phase(PAUSE);
        }
      }
      break;
    case QUIZ:
      if (key == 1) {
        next_question();
      } else if (s.phase == WAITING && index < HOST_KEYS) {
        s.chosen = index - 1;
        s.asked++;
        if (s.chosen == s.question.correct)
          s.right++;
        record_answer();
        set_phase(RESULT);
      }
      break;
  }
}

// Extension module plugged in or removed: reaction and Simon start over with the new number of keys
inline void set_keys(int keys) {
  auto &s = state();
  if (keys == s.keys)
    return;
  s.keys = keys;
  if (s.game != QUIZ)
    start(s.game);
  changed();
}

// Knob: the quiz category
inline void knob(int delta) {
  auto &s = state();
  if (s.game != QUIZ)
    return;
  s.category = (s.category + delta + CATEGORY_COUNT) % CATEGORY_COUNT;
  s.right = s.asked = 0;
  next_question();
}

// Every 50 ms while page_play is shown
inline void tick() {
  auto &s = state();
  const uint32_t since = now() - s.phase_at;
  if (s.lit >= 0 && int32_t(now() - s.lit_until) >= 0 && s.phase != SHOWING) {
    s.lit = -1;
    changed();
  }
  switch (s.game) {
    case REACTION:
      if (s.phase == WAITING && since >= s.delay_ms) {
        s.target = random_int(0, s.keys - 1);
        set_phase(GO);
      }
      break;
    case SIMON:
      if (s.phase == SHOWING) {
        // Each step: lit for simon_on_ms, then dark for SIMON_OFF_MS; a short pause first
        const uint32_t slot = simon_on_ms() + SIMON_OFF_MS;
        if (since < 500)
          break;
        const uint32_t t = since - 500;
        const size_t step = t / slot;
        if (step >= s.sequence.size()) {
          s.step = 0;
          s.lit = -1;
          set_phase(INPUT);
          break;
        }
        const int lit = t % slot < simon_on_ms() ? s.sequence[step] : -1;
        if (lit != s.lit) {
          s.lit = lit;
          changed();
        }
      } else if (s.phase == PAUSE && since >= 700) {
        simon_next_round();
      }
      break;
    case QUIZ:
      if (s.phase == RESULT && since >= 1400)
        next_question();
      break;
  }
}

// ---- Drawing ----

inline std::array<Tile, MAX_KEYS> tiles() {
  const auto &s = state();
  std::array<Tile, MAX_KEYS> t{};
  switch (s.game) {
    case REACTION: {
      const std::string best = s.best_ms ? "Rekord " + std::to_string(s.best_ms) + " ms" : "";
      if (s.phase == IDLE) {
        t[0].header = "Reaktion";
        t[0].big = "Start";
        t[0].font = FONT_TEXT;
        t[0].note = best.empty() ? "Taste drücken" : best;
      } else if (s.phase == WAITING) {
        t[0].header = "Warten …";
      } else if (s.phase == GO) {
        t[s.target].fill = 0x2E9E44;
        t[s.target].big = "Jetzt!";
        t[s.target].font = FONT_TEXT;
      } else if (s.phase == RESULT) {
        Tile &tile = t[s.target];
        tile.fill = 0x123D1F;
        tile.header = s.new_best ? "Neuer Rekord!" : "Reaktion";
        tile.header_color = s.new_best ? 0xFFD740 : 0xABC4D2;
        tile.big = std::to_string(s.last_ms);
        tile.note = s.new_best ? "ms" : "ms · " + best;
      } else if (s.phase == EARLY) {
        Tile &tile = t[std::max(0, s.pressed)];
        tile.fill = 0x9B2C2C;
        tile.big = s.target < 0 ? "Zu früh!" : "Falsch!";
        tile.font = FONT_TEXT;
        tile.note = "Nochmal: Taste";
        tile.header_color = 0xFFFFFF;
      }
      break;
    }
    case SIMON: {
      for (int i = 0; i < s.keys; i++) {
        const bool lit = s.lit == i;
        t[i].fill = s.phase == OVER ? dim(SIMON_COLORS[i].rgb, i == s.pressed ? 0.6f : 0.12f)
                                    : dim(SIMON_COLORS[i].rgb, lit ? 1.0f : 0.22f);
      }
      const int round = int(s.sequence.size());
      t[0].header_color = 0xFFFFFF;
      if (s.phase == IDLE) {
        t[0].header = "Simon";
        t[0].big = "Start";
        t[0].font = FONT_TEXT;
        t[0].note = s.record ? "Rekord " + std::to_string(s.record) : "Taste drücken";
      } else if (s.phase == OVER) {
        t[0].header = "Vorbei";
        t[0].big = std::to_string(round - 1);
        t[0].note = "Rekord " + std::to_string(s.record);
        t[3].big = "Nochmal";
        t[3].font = FONT_TEXT;
      } else {
        t[0].header = "Runde " + std::to_string(round);
        t[1].header = s.phase == INPUT ? "Nachmachen" : s.phase == SHOWING ? "Zuschauen" : "Gut!";
        t[1].header_color = 0xFFFFFF;
      }
      break;
    }
    case QUIZ: {
      const auto &q = s.question;
      t[0] = q.prompt;
      if (s.asked > 0)
        t[0].header += " " + std::to_string(s.right) + "/" + std::to_string(s.asked);
      for (int i = 0; i < 3; i++) {
        t[i + 1] = q.answers[i];
        if (s.phase == RESULT) {
          if (i == q.correct)
            t[i + 1].fill = 0x1E7A34;
          else if (i == s.chosen)
            t[i + 1].fill = 0x9B2C2C;
        }
      }
      break;
    }
  }
  return t;
}

inline std::array<Led, MAX_KEYS> leds() {
  const auto &s = state();
  std::array<Led, MAX_KEYS> l{};
  switch (s.game) {
    case REACTION:
      if (s.phase == GO)
        l[s.target] = {true, 120, 100, 80};
      else if (s.phase == EARLY && s.pressed >= 0)
        l[s.pressed] = {true, 0, 100, 40};
      else if (s.phase == RESULT)
        l[s.target] = {true, 120, 100, 20};
      else if (s.phase == IDLE)
        for (int i = 0; i < s.keys; i++)
          l[i] = {true, 120, 60, 10};
      break;
    case SIMON:
      for (int i = 0; i < s.keys; i++)
        l[i] = {true, SIMON_COLORS[i].hue, SIMON_COLORS[i].saturation,
                uint8_t(s.lit == i ? 90 : s.phase == OVER ? 2 : 8)};
      if (s.phase == OVER && s.pressed >= 0)
        l[s.pressed] = {true, 0, 100, 40};
      break;
    case QUIZ:
      l[0] = {true, 270, 60, 10};
      for (int i = 0; i < 3; i++) {
        if (s.phase == RESULT && (i == s.question.correct || i == s.chosen))
          l[i + 1] = {true, uint16_t(i == s.question.correct ? 120 : 0), 100, 50};
        else
          l[i + 1] = {true, 0, 0, 12};
      }
      for (size_t i = 0; i < s.answers.size(); i++)
        l[HOST_KEYS + i] = {true, uint16_t(s.answers[i].right ? 120 : 0), 100, 12};
      break;
  }
  return l;
}

// E1–E5: the keys 5–9 of reaction and Simon, the last quiz answers (newest on E1)
inline std::array<extension::Tile, EXT_KEYS> ext_tiles() {
  const auto &s = state();
  std::array<extension::Tile, EXT_KEYS> result{};
  if (s.game == QUIZ) {
    for (size_t i = 0; i < s.answers.size(); i++) {
      const Answer &answer = s.answers[i];
      const uint32_t color = answer.right ? 0x66E096 : 0xFF806D;
      if (answer.word >= 0) {
        result[i] = extension::icon(WORDS[answer.word].icon, color, answer.text);
        continue;
      }
      extension::Tile &tile = result[i];
      tile.kind = extension::KIND_VALUE;
      tile.fill = answer.right ? 0x1E7A34 : 0x9B2C2C;
      tile.header = answer.right ? "Richtig" : "Falsch";
      tile.text = answer.text;
    }
    return result;
  }
  const auto t = tiles();
  for (int i = 0; i < EXT_KEYS; i++) {
    const Tile &from = t[HOST_KEYS + i];
    if (from.fill == 0 && from.big.empty() && from.header.empty())
      continue;
    extension::Tile &tile = result[i];
    tile.kind = extension::KIND_VALUE;
    tile.fill = from.fill;
    tile.header = from.header;
    tile.color = from.fill ? 0xFFFFFF : from.color;
    // Filled tiles show their text in one line: the reaction time with its unit
    tile.text = from.big + (from.note.rfind("ms", 0) == 0 ? " ms" : "");
  }
  return result;
}

// Analog clock on H1 for the time quiz: dial, 12 marks and two hands
struct ClockParts {
  lv_obj_t *dial = nullptr;
  lv_obj_t *hour = nullptr, *minute = nullptr;
  lv_point_precise_t hour_points[2], minute_points[2];
};

constexpr int32_t CLOCK_SIZE = 92, CLOCK_Y = 24;

inline void draw_clock(lv_obj_t *tile, bool visible, int hour, int minute) {
  static ClockParts parts;
  if (parts.dial == nullptr) {
    if (!visible)
      return;
    parts.dial = lv_obj_create(tile);
    lv_obj_remove_style_all(parts.dial);
    lv_obj_set_size(parts.dial, CLOCK_SIZE, CLOCK_SIZE);
    lv_obj_set_pos(parts.dial, (128 - CLOCK_SIZE) / 2, CLOCK_Y);
    lv_obj_set_style_radius(parts.dial, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(parts.dial, 3, LV_PART_MAIN);
    lv_obj_set_style_border_color(parts.dial, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_border_opa(parts.dial, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(parts.dial, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(parts.dial, LV_OBJ_FLAG_CLICKABLE);
    const float center = CLOCK_SIZE / 2.0f;
    for (int i = 0; i < 12; i++) {
      lv_obj_t *mark = lv_obj_create(parts.dial);
      lv_obj_remove_style_all(mark);
      const int32_t size = i % 3 == 0 ? 7 : 4;
      lv_obj_set_size(mark, size, size);
      lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, LV_PART_MAIN);
      lv_obj_set_style_bg_color(mark, lv_color_hex(i % 3 == 0 ? 0xFFD740 : 0xB0BEC5), LV_PART_MAIN);
      lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, LV_PART_MAIN);
      const float angle = i * 0.5236f;
      lv_obj_set_pos(mark, int32_t(center + sinf(angle) * (center - 10) - size / 2.0f),
                     int32_t(center - cosf(angle) * (center - 10) - size / 2.0f));
    }
    auto hand = [&](uint32_t rgb, int32_t width) {
      lv_obj_t *line = lv_line_create(parts.dial);
      lv_obj_set_style_line_width(line, width, LV_PART_MAIN);
      lv_obj_set_style_line_color(line, lv_color_hex(rgb), LV_PART_MAIN);
      lv_obj_set_style_line_rounded(line, true, LV_PART_MAIN);
      lv_obj_set_pos(line, 0, 0);
      return line;
    };
    parts.hour = hand(0xFFD740, 6);
    parts.minute = hand(0xFFFFFF, 4);
  }
  lv_obj_set_hidden(parts.dial, !visible);
  if (!visible)
    return;
  const float center = CLOCK_SIZE / 2.0f;
  auto set = [&](lv_obj_t *line, lv_point_precise_t *points, float angle, float length) {
    points[0] = {lv_value_precise_t(center), lv_value_precise_t(center)};
    points[1] = {lv_value_precise_t(center + sinf(angle) * length), lv_value_precise_t(center - cosf(angle) * length)};
    lv_line_set_points(line, points, 2);
  };
  set(parts.hour, parts.hour_points, ((hour % 12) + minute / 60.0f) * 0.5236f, center * 0.5f);
  set(parts.minute, parts.minute_points, minute * 0.10472f, center * 0.78f);
}

// fonts: time_36, draw_80, text_22, mdi_64
inline void render(lv_obj_t *const tiles_[4], lv_obj_t *const headers[4], lv_obj_t *const bigs[4],
                   lv_obj_t *const notes[4], const lv_font_t *const fonts[4]) {
  static uint32_t rendered = UINT32_MAX;
  static Tile shown[4];
  static bool initialised = false;
  const auto &s = state();
  if (s.changes == rendered)
    return;
  rendered = s.changes;
  const auto t = tiles();
  auto text = [](lv_obj_t *label, const std::string &value) {
    if (value != lv_label_get_text(label))
      lv_label_set_text(label, value.c_str());
    lv_obj_set_hidden(label, value.empty());
  };
  for (int i = 0; i < 4; i++) {
    if (initialised && shown[i] == t[i])
      continue;
    shown[i] = t[i];
    lv_obj_set_style_bg_opa(tiles_[i], t[i].fill ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_color(tiles_[i], lv_color_hex(t[i].fill), LV_PART_MAIN);
    text(headers[i], t[i].header);
    lv_obj_set_style_text_color(headers[i], lv_color_hex(t[i].header_color), LV_PART_MAIN);
    lv_obj_set_style_text_font(bigs[i], fonts[t[i].font], LV_PART_MAIN);
    lv_obj_set_style_text_color(bigs[i], lv_color_hex(t[i].color), LV_PART_MAIN);
    text(bigs[i], t[i].big);
    lv_obj_align(bigs[i], LV_ALIGN_CENTER, 0, t[i].font == FONT_LETTER ? 10 : 4);
    text(notes[i], t[i].note);
    lv_obj_set_style_text_color(notes[i], lv_color_hex(t[i].fill && t[i].header_color == 0x000000 ? 0x000000 : 0xB0B8C0),
                                LV_PART_MAIN);
  }
  initialised = true;
  const bool clock = s.game == QUIZ && s.category == CLOCK;
  draw_clock(tiles_[0], clock, s.question.hour, s.question.minute);
}

}  // namespace arcade
