// "Zuhause" and "Arbeit" areas of media-menu.yaml: Home Assistant scenes, lights and switches (added in on_boot
// with home::add, their states come from Home Assistant) and the work timer.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <span>
#include <utility>
#include <string>
#include <vector>

#include "esphome/components/api/api_server.h"
#include "esphome/components/api/homeassistant_service.h"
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
  const char *on_icon = nullptr;   // MDI glyph instead of the default of the kind (see set_icons)
  const char *off_icon = nullptr;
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
  std::string indoor_entity;
  float indoor = NAN;     // °C
  // Daily forecast from tomorrow on (weather.get_forecasts), fetched when the details open
  struct Day {
    std::string date;       // YYYY-MM-DD
    std::string condition;
    float high = NAN, low = NAN;
    float precipitation = NAN;  // mm
  };
  Day today;               // high and low of today
  std::vector<Day> days;
  uint32_t fetched = 0;    // millis() of the last forecast, 0: none yet
  uint32_t requested = 0;  // millis() of the last request, 0: none yet
};

// H4 views, one per press: now, details, then one per forecast day
constexpr int WEATHER_NOW = 0, WEATHER_DETAILS = 1, WEATHER_DAYS = 2, FORECAST_DAYS = 5;

struct State {
  std::vector<Entry> entries;
  Weather weather[SITE_COUNT];
  int weather_view = WEATHER_NOW;  // see WEATHER_NOW
  List list = LIST_NONE;
  int list_index = 0;
  int light = -1;       // entry shown on H2 (knob: its brightness)
  int socket = -1;      // entry shown on H3
  int armed = -1;       // socket waiting for the confirming second press (see confirmed)
  uint32_t armed_at = 0;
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
    s.weather_view = WEATHER_NOW;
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

// Own icons for an entry, e.g. for an input_boolean that isn't a socket; the glyphs must be in mdi_52 and mdi_64
inline void set_icons(const std::string &entity, const char *on_icon, const char *off_icon) {
  for (auto &entry : state().entries)
    if (entry.entity == entity) {
      entry.on_icon = on_icon;
      entry.off_icon = off_icon;
    }
}

// Icon of a light or switch entry for its state
inline const char *icon_of(const Entry &entry, bool on) {
  if (entry.on_icon != nullptr)
    return on ? entry.on_icon : entry.off_icon;
  if (entry.kind == LIGHT)
    return on ? "\U000F06E8" : "\U000F0336";  // lightbulb-on, lightbulb-outline
  return on ? "\U000F06A5" : "\U000F06A6";    // power-plug, power-plug-off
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

// German text of a Home Assistant weather condition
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

// Indoor temperature of a site (numbers only, a stale copy sends none)
inline void set_indoor(Site site, const std::string &entity) {
  state().weather[site].indoor_entity = entity;
  auto *api = esphome::api::global_api_server;
  if (api == nullptr || entity.empty())
    return;
  api->subscribe_home_assistant_state(entity, {}, [site](esphome::StringRef value) {
    const std::string text = value.str();
    char *end = nullptr;
    const float number = strtof(text.c_str(), &end);
    if (text.empty() || end == text.c_str())
      return;
    state().weather[site].indoor = number;
    changed();
  });
}

inline const Weather::Day *weather_day(int view) {
  const auto &s = state();
  const auto &days = s.weather[s.site].days;
  const int index = view - WEATHER_DAYS;
  return index >= 0 && index < int(days.size()) ? &days[index] : nullptr;
}

// "Mi 30.12." from "2026-12-30"
inline std::string day_text(const std::string &date) {
  static const char *const NAMES[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
  int year = 0, month = 0, day = 0;
  if (sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day) != 3)
    return date;
  std::tm tm{};
  tm.tm_year = year - 1900;
  tm.tm_mon = month - 1;
  tm.tm_mday = day;
  tm.tm_hour = 12;
  mktime(&tm);
  char text[16];
  snprintf(text, sizeof(text), "%s %02d.%02d.", NAMES[tm.tm_wday % 7], day, month);
  return text;
}

inline void request_forecast(Site site);

// H4 press: now -> details -> forecast days -> now
inline void next_weather_view() {
  auto &s = state();
  auto &weather = s.weather[s.site];
  s.weather_view++;
  if (s.weather_view == WEATHER_DETAILS) {
    if (weather.fetched == 0)
      request_forecast(s.site);
  } else if (s.weather_view >= WEATHER_DAYS + int(weather.days.size())) {
    s.weather_view = WEATHER_NOW;
  }
  changed();
}

// Every minute: forecast of the current site every 30 minutes, after a failure again after 2 minutes
inline void refresh_forecast() {
  const auto &s = state();
  const auto &weather = s.weather[s.site];
  const uint32_t age = esphome::millis() - weather.requested;
  if (weather.requested == 0 || age > (weather.fetched != 0 ? 30u : 2u) * 60 * 1000)
    request_forecast(s.site);
}

// Weather icon from up to four MDI glyphs on top of each other and the background gradient of the tile
struct WeatherLayer {
  const char *glyph;  // nullptr: unused
  bool small;         // mdi_24 instead of mdi_52
  uint32_t color;
  int8_t dx, dy;      // from the centre of the icon area
};
struct WeatherArt {
  uint32_t top, bottom;
  WeatherLayer layers[4];
};

inline WeatherArt weather_art(const std::string &c) {
  constexpr const char *SUN = "\U000F0599", *CLOUD = "\U000F015F", *MOON = "\U000F0594", *DROP = "\U000F058C",
                       *FLAKE = "\U000F0717", *FLASH = "\U000F0241", *STAR = "\U000F04CE";
  constexpr uint32_t YELLOW = 0xFFC531, WHITE = 0xFFFFFF, LIGHT = 0xC9D6E3, BLUE = 0x7FD3FF, ICE = 0xE3F4FF;
  if (c == "sunny")
    return {0x1FC8F3, 0x0B8FD8, {{SUN, false, YELLOW, 0, 0}}};
  if (c == "clear-night")
    return {0x4A3A8F, 0x1E1650, {{MOON, false, 0xFFD54F, -6, 4}, {STAR, true, 0xFFE082, 26, -16}}};
  if (c == "partlycloudy")
    return {0xFFA53A, 0xF2741D, {{SUN, false, YELLOW, 14, -8}, {CLOUD, false, WHITE, -8, 8}}};
  if (c == "cloudy")
    return {0x7D97B5, 0x405A7A, {{CLOUD, false, LIGHT, 14, -8}, {CLOUD, false, WHITE, -8, 6}}};
  if (c == "rainy")
    return {0x2D4F86, 0x122A52, {{CLOUD, false, WHITE, 0, -8}, {DROP, true, BLUE, -14, 20}, {DROP, true, BLUE, 14, 20}}};
  if (c == "pouring")
    return {0x2D4F86, 0x0E1F3F,
            {{CLOUD, false, LIGHT, 0, -8}, {DROP, true, BLUE, -20, 20}, {DROP, true, BLUE, 0, 22}, {DROP, true, BLUE, 20, 20}}};
  if (c == "snowy")
    return {0x8EC5E8, 0x4E8CBF, {{CLOUD, false, WHITE, 0, -8}, {FLAKE, true, ICE, -14, 20}, {FLAKE, true, ICE, 14, 20}}};
  if (c == "snowy-rainy" || c == "hail")
    return {0x7FA7CF, 0x3F6A99, {{CLOUD, false, WHITE, 0, -8}, {FLAKE, true, ICE, -14, 20}, {DROP, true, BLUE, 14, 20}}};
  if (c == "lightning")
    return {0x50557A, 0x24263A, {{CLOUD, false, LIGHT, 0, -8}, {FLASH, true, YELLOW, 0, 20}}};
  if (c == "lightning-rainy")
    return {0x50557A, 0x24263A, {{CLOUD, false, LIGHT, 0, -8}, {FLASH, true, YELLOW, -12, 20}, {DROP, true, BLUE, 14, 20}}};
  if (c == "fog")
    return {0x28C48A, 0x138A63, {{"\U000F0591", false, WHITE, 0, 0}}};
  if (c == "windy" || c == "windy-variant")
    return {0x4FB3A6, 0x23756D, {{"\U000F059D", false, WHITE, 0, 0}}};
  if (c == "exceptional")
    return {0xE0574F, 0x9B2C2C, {{"\U000F05D6", false, WHITE, 0, 0}}};
  return {0x333A44, 0x1B1F27, {{"\U000F0625", false, 0x7A8A96, 0, 0}}};
}

// Indoor view
constexpr uint32_t INDOOR_TOP = 0xFF9A2E, INDOOR_BOTTOM = 0xE5561B;

inline void close_weather() {
  if (state().weather_view == WEATHER_NOW)
    return;
  state().weather_view = WEATHER_NOW;
  changed();
}

// Site of a connected Home Assistant: Stenkulla by its address, every other one is Winden
template<typename Client> inline Site site_of_client(Client &client) {
  char buffer[esphome::socket::SOCKADDR_STR_LEN];
  const std::string peer = client->get_peername_to(std::span<char, esphome::socket::SOCKADDR_STR_LEN>(buffer));
  return in_list(stenkulla_peers(), peer) ? STENKULLA : WINDEN;
}

// Sends a Home Assistant action only to the Home Assistant of the site (both may be connected via the tunnel)
inline bool send(Site site, const esphome::api::HomeassistantActionRequest &request) {
  auto *api = esphome::api::global_api_server;
  bool sent = false;
  if (api == nullptr)
    return false;
  for (auto &client : api->active_clients()) {
    if (!client->is_authenticated())
      continue;
    if (site_of_client(client) != site)
      continue;
    sent |= client->send_homeassistant_action(request);
  }
  if (!sent)
    ESP_LOGW("home", "%.*s: Home Assistant %s not connected", int(request.service.size()), request.service.c_str(),
             site_name(site));
  return sent;
}

// data: key/value pairs, entity_id first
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
  return send(site, request);
}

// Daily forecast of the site's weather entity; the response arrives asynchronously
inline void request_forecast(Site site) {
  using namespace esphome::api;
  auto *api = global_api_server;
  const std::string entity = state().weather[site].entity;
  if (api == nullptr || entity.empty())
    return;
  static const char ACTION[] = "weather.get_forecasts";
  HomeassistantActionRequest request;
  request.service = esphome::ProgmemStringRef(ACTION, sizeof(ACTION) - 1);
  request.data.init(2);
  auto &target = request.data.emplace_back();
  target.key = esphome::ProgmemStringRef("entity_id", 9);
  target.value = esphome::ProgmemStringRef(entity.c_str(), entity.size());
  auto &type = request.data.emplace_back();
  type.key = esphome::ProgmemStringRef("type", 4);
  type.value = esphome::ProgmemStringRef("daily", 5);
  request.call_id = api->next_action_response_call_id();
  request.wants_response = true;
  state().weather[site].requested = std::max<uint32_t>(esphome::millis(), 1);
  const bool sent = send(site, request);
  ESP_LOGD("home", "Forecast %s requested (call %u)", entity.c_str(), unsigned(request.call_id));
  api->register_action_response_callback(request.call_id, sent, [site, entity](const ActionResponse &response) {
    if (!response.is_success()) {
      ESP_LOGW("home", "Forecast %s: %.*s", entity.c_str(), int(response.get_error_message().size()),
               response.get_error_message().c_str());
      return;
    }
    // {"response": {"weather.x": {"forecast": [{"datetime": "2026-12-30T11:00:00+00:00", "condition": ..., "temperature": ...,
    // "templow": ..., "precipitation": ...}, ...]}}}
    char today[11] = "";
    const time_t now = ::time(nullptr);
    std::tm local{};
    if (localtime_r(&now, &local) != nullptr && local.tm_year > 120)
      strftime(today, sizeof(today), "%Y-%m-%d", &local);
    std::vector<Weather::Day> days;
    for (JsonObjectConst item : response.get_json()["response"][entity]["forecast"].as<JsonArrayConst>()) {
      Weather::Day day;
      day.date = std::string(item["datetime"] | "").substr(0, 10);
      if (day.date.size() != 10 || day.date < std::string(today))
        continue;
      day.condition = item["condition"] | "";
      day.high = item["temperature"] | NAN;
      day.low = item["templow"] | NAN;
      day.precipitation = item["precipitation"] | NAN;
      if (day.date == today)
        state().weather[site].today = day;
      else
        days.push_back(day);
      if (days.size() == FORECAST_DAYS)
        break;
    }
    ESP_LOGI("home", "Forecast %s: %u days", entity.c_str(), unsigned(days.size()));
    auto &weather = state().weather[site];
    weather.days = std::move(days);
    weather.fetched = esphome::millis();
    changed();
  });
}

inline bool call(int index, const char *action) {
  const auto &entry = state().entries[index];
  return call(entry.site, action, {{"entity_id", entry.entity}});
}

// "820 W" below 1 kW, otherwise "1,6 kW"
inline std::string power_text(float watts) {
  char text[16];
  if (watts < 999.5f)
    snprintf(text, sizeof(text), "%.0f W", watts);
  else
    snprintf(text, sizeof(text), "%.1f kW", watts / 1000);
  std::string result = text;
  for (auto &c : result)
    if (c == '.')
      c = ',';
  return result;
}

// What a press does: the entity is switched optimistically, Home Assistant reports the real state afterwards.
// Sockets (switch.*) switch only on a second press within CONFIRM_MS; the first one arms them
constexpr uint32_t CONFIRM_MS = 3000;

inline bool needs_confirm(int index) {
  const auto &entry = state().entries[index];
  return entry.kind == SWITCH && entry.entity.rfind("switch.", 0) == 0;
}

inline bool is_armed(int index) {
  const auto &s = state();
  return s.armed == index && esphome::millis() - s.armed_at < CONFIRM_MS;
}

// true: switch now; false: armed, press again
inline bool confirmed(int index) {
  auto &s = state();
  if (!needs_confirm(index) || is_armed(index)) {
    if (s.armed >= 0) {
      s.armed = -1;
      changed();
    }
    return true;
  }
  s.armed = index;
  s.armed_at = esphome::millis();
  changed();
  return false;
}

// Every second: disarm after CONFIRM_MS
inline void expire_armed() {
  auto &s = state();
  if (s.armed >= 0 && !is_armed(s.armed)) {
    s.armed = -1;
    changed();
  }
}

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

// --- Washing machine (Twättstuga Stenkulla) ---
// Home Assistant detects the run from the power of its socket (automations "Waschmaschine Start" and
// "Waschmaschine fertig") and keeps it in helpers: running, done (until confirmed), start time and the learned
// duration. Zuhause shows it on H3 (its socket entry), the main menu as a badge on Zuhause.

struct Washer {
  int entry = -1;     // the socket entry of the machine
  std::string done_entity;
  int running = -1;   // -1 unknown, 0 no, 1 yes
  int done = -1;
  time_t start = 0;   // start of the run (epoch)
  int minutes = 0;    // learned duration
  uint32_t confirmed_at = 0;  // millis() of the last confirmation, 0 = none
};

inline Washer &washer() {
  static Washer w;
  return w;
}

// After confirming, H3 stays on the washer for this long and ignores presses,
// so a second press doesn't switch the machine's socket
constexpr uint32_t WASHER_QUIET_MS = 3000;

inline bool washer_quiet() {
  const auto &w = washer();
  return w.confirmed_at != 0 && esphome::millis() - w.confirmed_at < WASHER_QUIET_MS;
}

// Entities of the helpers; the socket must have been added with home::add before
inline void set_washer(const std::string &socket, const std::string &running, const std::string &done,
                       const std::string &start, const std::string &duration) {
  auto &s = state();
  auto &w = washer();
  for (int i = 0; i < int(s.entries.size()); i++)
    if (s.entries[i].entity == socket)
      w.entry = i;
  w.done_entity = done;
  auto *api = esphome::api::global_api_server;
  if (api == nullptr || w.entry < 0)
    return;
  // A run or a finished laundry shows up on H3
  auto show = []() {
    auto &s = state();
    if (s.entries[washer().entry].site == s.site && s.list == LIST_NONE)
      s.socket = washer().entry;
  };
  auto flag = [api, show](const std::string &entity, int Washer::*field) {
    api->subscribe_home_assistant_state(entity, {}, [field, show](esphome::StringRef value) {
      const std::string text = value.str();
      auto &w = washer();
      if (is_unavailable(text) && w.*field >= 0)
        return;
      const int now = text == "on" ? 1 : text == "off" ? 0 : -1;
      if (now == 1 && w.*field != 1)
        show();
      w.*field = now;
      changed();
    });
  };
  flag(running, &Washer::running);
  flag(done, &Washer::done);
  api->subscribe_home_assistant_state(start, std::string("timestamp"), [](esphome::StringRef value) {
    const double timestamp = strtod(value.str().c_str(), nullptr);
    if (timestamp > 0) {
      washer().start = time_t(timestamp);
      changed();
    }
  });
  api->subscribe_home_assistant_state(duration, {}, [](esphome::StringRef value) {
    const double minutes = strtod(value.str().c_str(), nullptr);
    if (minutes > 0) {
      washer().minutes = int(minutes + 0.5);
      changed();
    }
  });
}

enum WasherState : uint8_t { WASHER_IDLE, WASHER_RUNNING, WASHER_DONE };
constexpr uint32_t WASHER_RUNNING_RGB = 0x4FC3F7, WASHER_DONE_RGB = 0x4CD964;

// Only for the Home Assistant of the current site
inline WasherState washer_state() {
  const auto &w = washer();
  if (w.entry < 0 || state().entries[w.entry].site != state().site)
    return WASHER_IDLE;
  if (w.running == 1)
    return WASHER_RUNNING;
  return w.done == 1 || washer_quiet() ? WASHER_DONE : WASHER_IDLE;
}

// Seconds left of the learned duration, 0 when overdue; -1 unknown (no time yet)
inline int32_t washer_left() {
  const auto &w = washer();
  const time_t now = ::time(nullptr);
  if (w.start == 0 || w.minutes == 0 || now < 1700000000)
    return -1;
  return int32_t(std::max<int64_t>(0, int64_t(w.start) + w.minutes * 60 - now));
}

// Progress of the run in permille
inline int washer_permille() {
  const int32_t left = washer_left();
  if (washer_state() == WASHER_DONE)
    return 1000;
  if (left < 0)
    return 0;
  return std::clamp(1000 - int(int64_t(left) * 1000 / (washer().minutes * 60)), 0, 1000);
}

// "1:25" (hours:minutes, rounded up), "gleich" when overdue, "fertig"
inline std::string washer_text() {
  if (washer_quiet())
    return "ausgeräumt";
  if (washer_state() == WASHER_DONE)
    return "fertig";
  const int32_t left = washer_left();
  if (left < 0)
    return "läuft";
  if (left < 60)
    return "gleich";
  const int minutes = (left + 59) / 60;
  char text[12];
  snprintf(text, sizeof(text), "%d:%02d", minutes / 60, minutes % 60);
  return text;
}

// The laundry was taken out
inline void confirm_washer() {
  auto &w = washer();
  if (w.entry < 0)
    return;
  w.done = 0;
  w.confirmed_at = std::max<uint32_t>(1, esphome::millis());
  call(state().entries[w.entry].site, "input_boolean.turn_off", {{"entity_id", w.done_entity}});
  changed();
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
