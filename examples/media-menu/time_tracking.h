// Zeiterfassung (Arbeit → H4): activities, start time and booked hours from Home Assistant Winden.
// Home Assistant books (automation "Zeiterfassung"): switching on stores the start, switching off or changing the
// activity adds the time since then to the activity. The keyboard only shows it and adds the running time.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace time_tracking {

// Same order and spelling as the options of the input_select in Home Assistant
constexpr int COUNT = 4;
constexpr const char *NAMES[COUNT] = {"Boels", "Griep", "B+L", "Büro"};

struct State {
  int selected = -1;  // activity in Home Assistant, -1 unknown
  int cursor = 0;     // H1 list, the knob moves it; H2 starts (or switches to) it
  bool cursor_moved = false;
  int running = -1;   // -1 unknown, 0 off, 1 on
  double start = 0;   // Unix time of the start
  float today[COUNT] = {NAN, NAN, NAN, NAN};  // booked today (utility meters)
  float day = NAN, week = NAN;
  // After a key press: what Home Assistant should report, until when the keyboard waits for it (millis)
  int expect_running = -1, expect_selected = -1;
  uint32_t wait_until = 0;
};

inline State &state() {
  static State s;
  return s;
}

inline int index_of(const std::string &name) {
  for (int i = 0; i < COUNT; i++)
    if (name == NAMES[i])
      return i;
  return -1;
}

inline void set_selected(const std::string &name) {
  auto &s = state();
  s.selected = index_of(name);
  if (s.selected >= 0 && !s.cursor_moved)
    s.cursor = s.selected;
}

// Waits (up to 5 s) until Home Assistant reports the state a key press asked for
inline void expect(int running, int selected, uint32_t now_ms) {
  auto &s = state();
  s.expect_running = running;
  s.expect_selected = selected;
  s.wait_until = now_ms + 5000;
}

inline bool waiting(uint32_t now_ms) {
  const auto &s = state();
  return int32_t(s.wait_until - now_ms) > 0 && (s.running != s.expect_running || s.selected != s.expect_selected);
}

inline void move_cursor(int delta) {
  auto &s = state();
  s.cursor = ((s.cursor + delta) % COUNT + COUNT) % COUNT;
  s.cursor_moved = true;
}

inline void set_start(const std::string &timestamp) { state().start = std::strtod(timestamp.c_str(), nullptr); }

inline bool running() { return state().running == 1; }

// Seconds since the start while running (not yet booked)
inline double elapsed(double now) {
  const auto &s = state();
  if (!running() || s.start <= 0 || now <= s.start)
    return 0;
  return now - s.start;
}

inline float value(float hours) { return std::isnan(hours) ? 0.0f : hours; }

// Today's hours of an activity including the running time
inline double today(int activity, double now) {
  const auto &s = state();
  double hours = value(s.today[activity]);
  if (activity == s.selected)
    hours += elapsed(now) / 3600;
  return hours;
}

inline double day(double now) { return value(state().day) + elapsed(now) / 3600; }
inline double week(double now) { return value(state().week) + elapsed(now) / 3600; }

// "1,5 h", "0 h"; one decimal
inline std::string hours_text(double hours) {
  char buffer[16];
  const long tenths = std::lround(std::max(0.0, hours) * 10);
  if (tenths % 10 == 0)
    std::snprintf(buffer, sizeof(buffer), "%ld h", tenths / 10);
  else
    std::snprintf(buffer, sizeof(buffer), "%ld,%ld h", tenths / 10, tenths % 10);
  return buffer;
}

// Running time "1:23" (hours:minutes)
inline std::string runtime_text(double now) {
  const long minutes = long(elapsed(now) / 60);
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%ld:%02ld", minutes / 60, minutes % 60);
  return buffer;
}

// "01:30:00" (hours:minutes:seconds)
inline std::string clock_text(double hours) {
  const long seconds = std::lround(std::max(0.0, hours) * 3600);
  char buffer[24];
  std::snprintf(buffer, sizeof(buffer), "%02ld:%02ld:%02ld", seconds / 3600, seconds / 60 % 60, seconds % 60);
  return buffer;
}

inline const char *selected_name() {
  const int selected = state().selected;
  return selected >= 0 ? NAMES[selected] : "?";
}

}  // namespace time_tracking
