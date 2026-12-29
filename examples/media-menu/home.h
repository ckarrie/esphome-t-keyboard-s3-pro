// "Zuhause" and "Arbeit" areas of media-menu.yaml: Home Assistant scenes, lights and switches (added in on_boot
// with home::add, their states come from Home Assistant) and the work timer.
#pragma once

#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>
#include <string>
#include <vector>

#include "esphome/components/api/api_server.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace home {

enum Kind : uint8_t { SCENE, LIGHT, SWITCH };

// Each site has its own Home Assistant; Zuhause shows the entries of the current site only
enum Site : uint8_t { STENKULLA, WINDEN, SITE_COUNT };
// Option "Standort": automatic (by Wi-Fi name) or fixed
enum SiteMode : uint8_t { SITE_AUTO, SITE_STENKULLA, SITE_WINDEN, SITE_MODE_COUNT };

inline const char *site_name(int site) { return site == WINDEN ? "Winden" : "Stenkulla"; }

struct Entry {
  Site site;
  Kind kind;
  std::string entity;
  std::string name;
  bool favourite;   // shown on the extension module (E1–E5 in Zuhause, E1/E2 in the main menu)
  int on = -1;      // -1 unknown, 0 off, 1 on
  int level = -1;   // lights: brightness in percent, -1 unknown
  float power = NAN;  // switches with a power sensor: W
};

// List opened on one of the keys H1–H3 of the Zuhause view
enum List : uint8_t { LIST_NONE, LIST_SCENES, LIST_LIGHTS, LIST_SWITCHES };

// Weather of a site (H4): condition and attributes of a weather entity
struct Weather {
  std::string entity;
  std::string condition;  // Home Assistant condition, e.g. "partlycloudy"; empty while unknown
  float temperature = NAN;
  float humidity = NAN;
  float wind = NAN;       // km/h
  float pressure = NAN;   // hPa
};

struct State {
  std::vector<Entry> entries;
  Weather weather[SITE_COUNT];
  bool weather_details = false;  // H4 shows humidity, wind and pressure instead of the condition
  List list = LIST_NONE;
  int list_index = 0;
  int light = -1;       // entry shown on H2 (knob: its brightness)
  int socket = -1;      // entry shown on H3
  int last_scene = -1;  // shown on H1
  Site site = STENKULLA;
  bool site_known = false;  // false: no Wi-Fi name matched yet in automatic mode
  uint32_t changes = 0;
};

inline State &state() {
  static State s;
  return s;
}

inline void changed() { state().changes++; }

// Both Home Assistants may know the same entity id (e.g. a stale copy of a mirrored entity, always
// "unavailable"). Such a state must not overwrite a real one from the other Home Assistant.
inline bool is_unavailable(const std::string &value) { return value == "unavailable" || value == "unknown"; }

inline std::vector<int> of_kind(Kind kind) {
  std::vector<int> result;
  for (size_t i = 0; i < state().entries.size(); i++)
    if (state().entries[i].kind == kind && state().entries[i].site == state().site)
      result.push_back(i);
  return result;
}

inline std::vector<int> favourites() {
  std::vector<int> result;
  for (size_t i = 0; i < state().entries.size(); i++)
    if (state().entries[i].favourite && state().entries[i].site == state().site)
      result.push_back(i);
  return result;
}

// First favourite of the kind on the current site, otherwise the first entry, -1 if none
inline int first_of_kind(Kind kind) {
  const auto entries = of_kind(kind);
  for (int index : entries)
    if (state().entries[index].favourite)
      return index;
  return entries.empty() ? -1 : entries[0];
}

// Comma separated Wi-Fi names of the sites, set in on_boot
inline std::string &site_ssids(Site site) {
  static std::string ssids[SITE_COUNT];
  return ssids[site];
}

// Home Assistant of Stenkulla by its address (comma separated), every other client belongs to Winden
inline std::string &stenkulla_peers() {
  static std::string peers;
  return peers;
}

inline bool in_list(const std::string &list, const std::string &value) {
  size_t start = 0;
  while (start <= list.size()) {
    size_t end = list.find(',', start);
    if (end == std::string::npos)
      end = list.size();
    if (list.compare(start, end - start, value) == 0)
      return true;
    start = end + 1;
  }
  return false;
}

// Site of the Wi-Fi the keyboard is connected to; false if it matches none
inline bool site_of_wifi(Site &site) {
  auto *wifi = esphome::wifi::global_wifi_component;
  if (wifi == nullptr || !wifi->is_connected())
    return false;
  char buffer[esphome::wifi::SSID_BUFFER_SIZE];
  const std::string ssid = wifi->wifi_ssid_to(std::span<char, esphome::wifi::SSID_BUFFER_SIZE>(buffer));
  for (int i = 0; i < SITE_COUNT; i++)
    if (in_list(site_ssids(Site(i)), ssid)) {
      site = Site(i);
      return true;
    }
  return false;
}

// Applies the option "Standort"; in automatic mode an unknown Wi-Fi keeps the last site. True if it changed.
inline bool update_site(int mode) {
  auto &s = state();
  Site site = s.site;
  bool known = true;
  if (mode == SITE_STENKULLA)
    site = STENKULLA;
  else if (mode == SITE_WINDEN)
    site = WINDEN;
  else
    known = site_of_wifi(site) || s.site_known;
  if (site == s.site && known == s.site_known)
    return false;
  const bool moved = site != s.site;
  s.site = site;
  s.site_known = known;
  if (moved) {
    s.list = LIST_NONE;
    s.weather_details = false;
    s.last_scene = -1;
    s.light = first_of_kind(LIGHT);
    s.socket = first_of_kind(SWITCH);
  }
  changed();
  return moved;
}

// Adds an entity of a site; lights and switches follow their state in Home Assistant.
inline void add(Site site, Kind kind, const std::string &entity, const std::string &name, bool favourite = false,
                const std::string &power_sensor = "") {
  auto &s = state();
  const int index = s.entries.size();
  s.entries.push_back({site, kind, entity, name, favourite});
  if (site == s.site) {
    s.light = first_of_kind(LIGHT);
    s.socket = first_of_kind(SWITCH);
  }
  if (kind == SCENE)
    return;
  auto *api = esphome::api::global_api_server;
  if (api == nullptr)
    return;
  api->subscribe_home_assistant_state(entity, {}, [index](esphome::StringRef value) {
    auto &entry = state().entries[index];
    const std::string text = value.str();
    if (is_unavailable(text) && entry.on >= 0)
      return;
    entry.on = text == "on" ? 1 : text == "off" ? 0 : -1;
    if (entry.on != 1 && entry.kind == LIGHT)
      entry.level = entry.on == 0 ? 0 : -1;
    changed();
  });
  if (!power_sensor.empty()) {
    api->subscribe_home_assistant_state(power_sensor, {}, [index](esphome::StringRef value) {
      const std::string text = value.str();
      char *end = nullptr;
      const float watts = strtof(text.c_str(), &end);
      auto &entry = state().entries[index];
      if (text.empty() || end == text.c_str()) {
        // Unavailable: keep a value from the other Home Assistant (see is_unavailable)
        if (!is_unavailable(text) || std::isnan(entry.power))
          entry.power = NAN;
      } else {
        entry.power = watts;
      }
      changed();
    });
  }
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

// Weather entity of a site; its state and attributes follow Home Assistant
inline void set_weather(Site site, const std::string &entity) {
  state().weather[site].entity = entity;
  auto *api = esphome::api::global_api_server;
  if (api == nullptr)
    return;
  api->subscribe_home_assistant_state(entity, {}, [site](esphome::StringRef value) {
    const std::string text = value.str();
    auto &weather = state().weather[site];
    if (is_unavailable(text) && !weather.condition.empty())
      return;
    weather.condition = is_unavailable(text) ? "" : text;
    changed();
  });
  // Numbers only, a stale copy sends none
  auto number = [api, site, &entity](const char *attribute, float Weather::*field) {
    api->subscribe_home_assistant_state(entity, std::string(attribute), [site, field](esphome::StringRef value) {
      const std::string text = value.str();
      char *end = nullptr;
      const float number = strtof(text.c_str(), &end);
      if (text.empty() || end == text.c_str())
        return;
      state().weather[site].*field = number;
      changed();
    });
  };
  number("temperature", &Weather::temperature);
  number("humidity", &Weather::humidity);
  number("wind_speed", &Weather::wind);
  number("pressure", &Weather::pressure);
}

// MDI icon and German text of a Home Assistant weather condition
inline const char *weather_icon(const std::string &condition) {
  static const struct {
    const char *condition, *icon;
  } ICONS[] = {
      {"clear-night", "\U000F0594"}, {"cloudy", "\U000F0590"},        {"exceptional", "\U000F05D6"},
      {"fog", "\U000F0591"},         {"hail", "\U000F0592"},          {"lightning", "\U000F0593"},
      {"lightning-rainy", "\U000F067E"}, {"partlycloudy", "\U000F0595"}, {"pouring", "\U000F0596"},
      {"rainy", "\U000F0597"},       {"snowy", "\U000F0598"},         {"snowy-rainy", "\U000F067F"},
      {"sunny", "\U000F0599"},       {"windy", "\U000F059D"},         {"windy-variant", "\U000F059E"},
  };
  for (const auto &item : ICONS)
    if (condition == item.condition)
      return item.icon;
  return "\U000F0625";  // help-circle-outline
}

inline const char *weather_text(const std::string &condition) {
  static const struct {
    const char *condition, *text;
  } TEXTS[] = {
      {"clear-night", "Klar"},        {"cloudy", "Bewölkt"},        {"exceptional", "Unwetter"},
      {"fog", "Nebel"},               {"hail", "Hagel"},            {"lightning", "Gewitter"},
      {"lightning-rainy", "Gewitter"}, {"partlycloudy", "Wolkig"}, {"pouring", "Starkregen"},
      {"rainy", "Regen"},             {"snowy", "Schnee"},          {"snowy-rainy", "Schneeregen"},
      {"sunny", "Sonnig"},            {"windy", "Windig"},          {"windy-variant", "Windig"},
  };
  for (const auto &item : TEXTS)
    if (condition == item.condition)
      return item.text;
  return condition.empty() ? "Wetter" : "Unbekannt";
}

inline void toggle_weather_details() {
  state().weather_details = !state().weather_details;
  changed();
}

// Sends a Home Assistant action only to the Home Assistant of the site (both may be connected via the tunnel).
// data: key/value pairs, entity_id first.
inline bool call(Site site, const char *action, const std::vector<std::pair<std::string, std::string>> &data) {
  using namespace esphome::api;
  auto *api = global_api_server;
  if (api == nullptr)
    return false;
  HomeassistantActionRequest request;
  request.service = esphome::ProgmemStringRef(action, strlen(action));
  request.data.init(data.size());
  for (const auto &item : data) {
    auto &kv = request.data.emplace_back();
    kv.key = esphome::ProgmemStringRef(item.first.c_str(), item.first.size());
    kv.value = esphome::ProgmemStringRef(item.second.c_str(), item.second.size());
  }
  bool sent = false;
  for (auto &client : api->active_clients()) {
    if (!client->is_authenticated())
      continue;
    char buffer[esphome::socket::SOCKADDR_STR_LEN];
    const std::string peer = client->get_peername_to(std::span<char, esphome::socket::SOCKADDR_STR_LEN>(buffer));
    if (in_list(stenkulla_peers(), peer) != (site == STENKULLA))
      continue;
    sent |= client->send_homeassistant_action(request);
  }
  if (!sent)
    ESP_LOGW("home", "%s: Home Assistant %s not connected", action, site_name(site));
  return sent;
}

inline bool call(int index, const char *action) {
  const auto &entry = state().entries[index];
  return call(entry.site, action, {{"entity_id", entry.entity}});
}

// "820 W" below 1 kW, otherwise "1,63 kW"
inline std::string power_text(float watts) {
  char text[16];
  if (watts < 999.5f)
    snprintf(text, sizeof(text), "%.0f W", watts);
  else
    snprintf(text, sizeof(text), "%.2f kW", watts / 1000);
  std::string result = text;
  for (auto &c : result)
    if (c == '.')
      c = ',';
  return result;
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
