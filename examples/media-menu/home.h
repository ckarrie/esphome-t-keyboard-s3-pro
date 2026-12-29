// "Zuhause" and "Arbeit" areas of media-menu.yaml: Home Assistant scenes, lights and switches (added in on_boot
// with home::add, their states come from Home Assistant) and the work timer.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "esphome/components/api/api_server.h"
#include "esphome/core/hal.h"

namespace home {

enum Kind : uint8_t { SCENE, LIGHT, SWITCH };

struct Entry {
  Kind kind;
  std::string entity;
  std::string name;
  bool favourite;   // shown on the extension module (E1–E5 in Zuhause, E1/E2 in the main menu)
  int on = -1;      // -1 unknown, 0 off, 1 on
  int level = -1;   // lights: brightness in percent, -1 unknown
};

// List opened on one of the keys H1–H3 of the Zuhause view
enum List : uint8_t { LIST_NONE, LIST_SCENES, LIST_LIGHTS, LIST_SWITCHES };

struct State {
  std::vector<Entry> entries;
  List list = LIST_NONE;
  int list_index = 0;
  int light = -1;       // entry shown on H2 (knob: its brightness)
  int socket = -1;      // entry shown on H3
  int last_scene = -1;  // shown on H1
  uint32_t changes = 0;
};

inline State &state() {
  static State s;
  return s;
}

inline void changed() { state().changes++; }

inline std::vector<int> of_kind(Kind kind) {
  std::vector<int> result;
  for (size_t i = 0; i < state().entries.size(); i++)
    if (state().entries[i].kind == kind)
      result.push_back(i);
  return result;
}

inline std::vector<int> favourites() {
  std::vector<int> result;
  for (size_t i = 0; i < state().entries.size(); i++)
    if (state().entries[i].favourite)
      result.push_back(i);
  return result;
}

// Adds an entity; lights and switches follow their state in Home Assistant.
inline void add(Kind kind, const std::string &entity, const std::string &name, bool favourite = false) {
  auto &s = state();
  const int index = s.entries.size();
  s.entries.push_back({kind, entity, name, favourite});
  if (kind == LIGHT && s.light < 0)
    s.light = index;
  if (kind == SWITCH && s.socket < 0)
    s.socket = index;
  if (kind == SCENE)
    return;
  auto *api = esphome::api::global_api_server;
  if (api == nullptr)
    return;
  api->subscribe_home_assistant_state(entity, {}, [index](esphome::StringRef value) {
    auto &entry = state().entries[index];
    const std::string text = value.str();
    entry.on = text == "on" ? 1 : text == "off" ? 0 : -1;
    if (entry.on != 1 && entry.kind == LIGHT)
      entry.level = entry.on == 0 ? 0 : -1;
    changed();
  });
  if (kind == LIGHT) {
    api->subscribe_home_assistant_state(entity, std::string("brightness"), [index](esphome::StringRef value) {
      const std::string text = value.str();
      auto &entry = state().entries[index];
      // "None" while off
      if (!text.empty() && text[0] >= '0' && text[0] <= '9')
        entry.level = (atoi(text.c_str()) * 100 + 127) / 255;
      changed();
    });
  }
}

// What a press does: the entity is switched optimistically, Home Assistant reports the real state afterwards.
inline const char *action_for(int index) {
  auto &entry = state().entries[index];
  if (entry.kind == SCENE) {
    state().last_scene = index;
    changed();
    return "homeassistant.turn_on";  // also runs scripts
  }
  if (entry.on >= 0)
    entry.on = !entry.on;
  if (entry.kind == LIGHT)
    state().light = index;
  else
    state().socket = index;
  changed();
  return "homeassistant.toggle";
}

inline std::vector<int> list_entries() {
  switch (state().list) {
    case LIST_SCENES:
      return of_kind(SCENE);
    case LIST_LIGHTS:
      return of_kind(LIGHT);
    case LIST_SWITCHES:
      return of_kind(SWITCH);
    default:
      return {};
  }
}

// Opens the list at the entry currently shown on the key
inline void open_list(List list) {
  auto &s = state();
  s.list = list;
  s.list_index = 0;
  const int current = list == LIST_SCENES ? s.last_scene : list == LIST_LIGHTS ? s.light : s.socket;
  const auto entries = list_entries();
  for (size_t i = 0; i < entries.size(); i++)
    if (entries[i] == current)
      s.list_index = i;
  changed();
}

inline void close_list() {
  if (state().list == LIST_NONE)
    return;
  state().list = LIST_NONE;
  changed();
}

inline void move_list(int delta) {
  const int count = list_entries().size();
  if (count == 0)
    return;
  state().list_index = ((state().list_index + delta) % count + count) % count;
  changed();
}

// The selected entry of the open list, -1 if empty
inline int list_selection() {
  const auto entries = list_entries();
  if (entries.empty())
    return -1;
  return entries[std::min<int>(state().list_index, entries.size() - 1)];
}

// Brightness change of the light on H2; returns the new brightness or -1 if there is no light
inline int change_level(int delta) {
  auto &s = state();
  if (s.light < 0)
    return -1;
  auto &entry = s.entries[s.light];
  const int level = entry.level < 0 ? 50 : entry.level;
  entry.level = std::max(0, std::min(100, level + delta));
  entry.on = entry.level > 0;
  changed();
  return entry.level;
}

// --- Work timer (Arbeit H1, extension "Fokus 25" / "Pause 5") ---

struct Timer {
  int minutes = 25;          // duration while stopped
  uint32_t end = 0;          // millis() at the end while running, 0 otherwise
  uint32_t remaining = 0;    // ms left while paused, 0 = not started
  bool done = false;         // ran out, until the next press
  std::string label = "Timer";
};

inline Timer &timer() {
  static Timer t;
  return t;
}

inline bool running() { return timer().end != 0; }

inline uint32_t remaining_ms() {
  const auto &t = timer();
  if (t.end != 0)
    return int32_t(t.end - esphome::millis()) > 0 ? t.end - esphome::millis() : 0;
  if (t.remaining != 0)
    return t.remaining;
  return t.minutes * 60000u;
}

inline void start(int minutes, const char *label) {
  auto &t = timer();
  t.minutes = minutes;
  t.label = label;
  t.remaining = 0;
  t.done = false;
  t.end = esphome::millis() + minutes * 60000u;
}

// Start, pause or resume
inline void toggle_timer() {
  auto &t = timer();
  t.done = false;
  if (t.end != 0) {
    t.remaining = std::max<uint32_t>(remaining_ms(), 1);
    t.end = 0;
  } else {
    t.end = esphome::millis() + remaining_ms();
    t.remaining = 0;
  }
}

inline void reset_timer() {
  auto &t = timer();
  t.end = 0;
  t.remaining = 0;
  t.done = false;
}

// Knob: duration in 5 minute steps while stopped, the remaining time in 1 minute steps otherwise
inline void change_timer(int delta) {
  auto &t = timer();
  if (t.end != 0) {
    const int64_t left = int64_t(remaining_ms()) + delta * 60000;
    t.end = esphome::millis() + uint32_t(std::max<int64_t>(left, 1000));
  } else if (t.remaining != 0) {
    t.remaining = uint32_t(std::max<int64_t>(int64_t(t.remaining) + delta * 60000, 60000));
  } else {
    t.minutes = std::max(5, std::min(120, (t.minutes / 5 + delta) * 5));
  }
}

// Called every second; true once when the timer runs out
inline bool check_done() {
  auto &t = timer();
  if (t.end == 0 || remaining_ms() > 0)
    return false;
  t.end = 0;
  t.remaining = 0;
  t.done = true;
  return true;
}

inline std::string timer_text() {
  const uint32_t seconds = (remaining_ms() + 999) / 1000;
  char text[16];
  snprintf(text, sizeof(text), "%u:%02u", unsigned(seconds / 60), unsigned(seconds % 60));
  return text;
}

}  // namespace home
