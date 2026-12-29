// "Arbeit" H2 of media-menu.yaml: the next appointments of several calendars (calendar.get_events, added with
// calendar::add in on_boot), stepped through with H2 like the weather forecast. Relative days: "heute 14:30", "morgen", "übermorg.", "in 3 T".
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include "esphome/components/api/api_server.h"
#include "esphome/components/api/homeassistant_service.h"
#include "esphome/components/json/json_util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include "home.h"

namespace calendar {

constexpr size_t MAX_APPOINTMENTS = 10;
constexpr size_t MAX_STORED = 48;
constexpr int LOOKAHEAD_DAYS = 60;

// LISTED: shown in Arbeit (H2 and the extension module); BIRTHDAYS: only for the birthday confetti
enum Role : uint8_t { LISTED, BIRTHDAYS };

// A calendar with its short name and colour (shown above the title). site: the Home Assistant that knows it (only
// that one is asked, an unknown entity fails the whole request); local: only shown and reminded of at that site
// (e.g. the waste calendar of each house); shown_away: a local calendar still listed at the other site (no
// reminder there). Titles of local calendars in Stenkulla start with a small Swedish flag (FLAG_SWEDEN).
struct Source {
  std::string entity;
  std::string name;
  uint32_t color;
  Role role = LISTED;
  home::Site site = home::WINDEN;
  bool local = false;
  bool shown_away = false;
};

struct Appointment {
  int source = -1;  // index into State::sources
  std::string summary;
  std::string date;   // YYYY-MM-DD of the start
  std::string start;  // YYYY-MM-DDTHH:MM, all-day: THH:MM = T00:00
  std::string end;    // like start; exclusive
  bool all_day = false;  // date-only start or a start at midnight
};

struct State {
  std::vector<Source> sources;
  std::string entities;  // comma separated, all sites
  std::string site_entities[home::SITE_COUNT];
  std::vector<Appointment> appointments;  // sorted, at most MAX_APPOINTMENTS
  uint32_t requested = 0;  // millis of the last request, 0: never
  uint32_t fetched = 0;    // millis of the last answer with the entity, 0: never
  uint32_t round = 0;      // request round, answers of older rounds are dropped
  uint32_t fetched_round = 0;
  int view = 0;            // H2: 0 clock with the next appointment, 1..n appointment n
  int group_view[4] = {};  // extension module E1–E4: shown appointment of each calendar group
  uint32_t changes = 0;
};

inline State &state() {
  static State s;
  return s;
}

inline void add(const std::string &entity, const std::string &name, uint32_t color, Role role = LISTED,
                home::Site site = home::WINDEN, bool local = false, bool shown_away = false) {
  auto &s = state();
  s.sources.push_back({entity, name, color, role, site, local, shown_away});
  s.entities += (s.entities.empty() ? "" : ",") + entity;
  auto &list = s.site_entities[site];
  list += (list.empty() ? "" : ",") + entity;
}

inline const Source *source_of(const Appointment &item) {
  const auto &sources = state().sources;
  return item.source >= 0 && item.source < int(sources.size()) ? &sources[item.source] : nullptr;
}

// "YYYY-MM-DDTHH:MM" of the local time, empty while the clock is not set
inline std::string now_key() {
  const time_t now = ::time(nullptr);
  std::tm local{};
  if (localtime_r(&now, &local) == nullptr || local.tm_year <= 120)
    return "";
  char text[17];
  strftime(text, sizeof(text), "%Y-%m-%dT%H:%M", &local);
  return text;
}

inline bool listed(const Appointment &item) {
  const Source *source = source_of(item);
  return source == nullptr ||
         (source->role == LISTED && (!source->local || source->shown_away || source->site == home::state().site));
}

// Private-use character drawn as a Swedish flag (media_menu::install_flag_glyph adds it to the text fonts)
constexpr const char *FLAG_SWEDEN = "\uE000";

// A local calendar of the other site (listed there with shown_away)
inline bool away(const Appointment &item) {
  const Source *source = source_of(item);
  return source != nullptr && source->local && source->site != home::state().site;
}

// Listed appointments not over yet
inline std::vector<Appointment> upcoming() {
  const std::string now = now_key();
  std::vector<Appointment> result;
  for (const auto &item : state().appointments)
    if (listed(item) && (now.empty() || item.end.empty() || item.end > now)) {
      // The flag goes before this appointment's own title, before views_of() joins titles of the same day
      Appointment shown = item;
      const Source *source = source_of(item);
      if (source != nullptr && source->local && source->site == home::STENKULLA)
        shown.summary = FLAG_SWEDEN + item.summary;
      result.push_back(shown);
    }
  return result;
}

inline bool running(const Appointment &item) {
  const std::string now = now_key();
  return !item.all_day && !now.empty() && item.start <= now && now < item.end;
}

inline std::string time_of(const Appointment &item) { return item.start.size() >= 16 ? item.start.substr(11, 5) : ""; }

// Days from today to the start (negative: started earlier, e.g. a running multi-day appointment)
inline int days_from_today(const Appointment &item) {
  const std::string now = now_key();
  int year = 0, month = 0, day = 0, today_year = 0, today_month = 0, today_day = 0;
  if (now.empty() || sscanf(item.date.c_str(), "%d-%d-%d", &year, &month, &day) != 3 ||
      sscanf(now.c_str(), "%d-%d-%d", &today_year, &today_month, &today_day) != 3)
    return 0;
  auto noon = [](int y, int m, int d) {
    std::tm tm{};
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_hour = 12;
    tm.tm_isdst = -1;
    return mktime(&tm);
  };
  const double seconds = difftime(noon(year, month, day), noon(today_year, today_month, today_day));
  return int(seconds / 86400 + (seconds < 0 ? -0.5 : 0.5));
}

// "YYYY-MM-DD" of the last day of an all-day appointment (its end is exclusive)
inline std::string last_day(const Appointment &item) {
  int year = 0, month = 0, day = 0;
  if (sscanf(item.end.c_str(), "%d-%d-%d", &year, &month, &day) != 3)
    return item.date;
  std::tm tm{};
  tm.tm_year = year - 1900;
  tm.tm_mon = month - 1;
  tm.tm_mday = day - 1;
  tm.tm_hour = 12;
  tm.tm_isdst = -1;
  mktime(&tm);
  char text[11];
  strftime(text, sizeof(text), "%Y-%m-%d", &tm);
  return std::max(std::string(text), item.date);
}

// "heute", "morgen", "übermorg.", "in 3 T"; "läuft" for an all-day appointment that began earlier (holidays)
inline std::string relative_day(const Appointment &item) {
  const int days = days_from_today(item);
  if (days < 0 && item.all_day)
    return "läuft";
  if (days <= 0)
    return "heute";
  if (days == 1)
    return "morgen";
  if (days == 2)
    return "übermorg.";
  return "in " + std::to_string(days) + " T";
}

// Short label: "jetzt", "14:30" today, otherwise the relative day
inline std::string label(const Appointment &item) {
  if (running(item))
    return "jetzt";
  if (!item.all_day && days_from_today(item) <= 0)
    return time_of(item);
  return relative_day(item);
}

// "jetzt", "heute 14:30", "morgen 9:00", "in 3 T" (all-day without time)
inline std::string when_text(const Appointment &item) {
  if (running(item))
    return "jetzt";
  if (item.all_day)
    return relative_day(item);
  return relative_day(item) + " " + time_of(item);
}

// Calendars with the same name form a group (e.g. the waste calendars); one extension display each
struct Group {
  std::string name;
  uint32_t color;
};

inline std::vector<Group> groups() {
  std::vector<Group> result;
  for (const auto &source : state().sources) {
    if (source.role != LISTED)
      continue;
    bool known = false;
    for (const auto &group : result)
      known |= group.name == source.name;
    if (!known)
      result.push_back({source.name, source.color});
  }
  return result;
}

// Hue 0–359 of an RGB colour, for the key LEDs
inline uint16_t hue(uint32_t rgb) {
  const int r = rgb >> 16 & 0xFF, g = rgb >> 8 & 0xFF, b = rgb & 0xFF;
  const int max = std::max({r, g, b}), min = std::min({r, g, b});
  if (max == min)
    return 0;
  const float d = max - min;
  float h = max == r ? (g - b) / d : max == g ? 2 + (b - r) / d : 4 + (r - g) / d;
  h *= 60;
  return uint16_t(h < 0 ? h + 360 : h);
}

// Upcoming appointments of a group (all fetched ones, not only the first 10 of all calendars)
inline std::vector<Appointment> upcoming_of(const std::string &group) {
  std::vector<Appointment> result;
  for (const auto &item : upcoming()) {
    const Source *source = source_of(item);
    if (source != nullptr && source->name == group)
      result.push_back(item);
  }
  return result;
}

// Appointments of a group as shown on the extension module: those with the same start and end (e.g. several
// waste collections on one day) become one entry with one title per line
inline std::vector<Appointment> views_of(const std::string &group) {
  std::vector<Appointment> result;
  for (const auto &item : upcoming_of(group)) {
    if (!result.empty() && result.back().start == item.start && result.back().end == item.end)
      result.back().summary += "\n" + item.summary;
    else
      result.push_back(item);
  }
  return result;
}

inline void changed() { state().changes++; }

// E1–E4 long press: the first appointment of that group again
inline void reset_group_view(int slot) {
  if (slot >= 0 && slot < 4) {
    state().group_view[slot] = 0;
    changed();
  }
}

// Whether E1–E4 shows a later appointment, so a long press has something to reset
inline bool group_view_moved(int slot) { return slot >= 0 && slot < 4 && state().group_view[slot] != 0; }

// E1–E4 press: the next appointment of that group, after the last one back to the first
inline void next_group_view(int slot) {
  const auto list = groups();
  if (slot < 0 || slot >= 4 || slot >= int(list.size()))
    return;
  const int count = int(views_of(list[slot].name).size());
  auto &view = state().group_view[slot];
  view = count == 0 ? 0 : (view + 1) % count;
  changed();
}

// "14:30 Title" / "morgen Title"; empty without fetched appointments
inline std::string next_text() {
  const auto &s = state();
  if (s.fetched == 0)
    return "";
  const auto items = upcoming();
  if (items.empty())
    return "Keine Termine";
  return label(items.front()) + " " + items.front().summary;
}


inline int count() { return int(std::min(upcoming().size(), MAX_APPOINTMENTS)); }

// Titles of today's appointments in the birthday calendars
inline std::vector<std::string> birthdays_today() {
  std::vector<std::string> names;
  for (const auto &item : state().appointments) {
    const Source *source = source_of(item);
    if (source != nullptr && source->role == BIRTHDAYS && days_from_today(item) == 0)
      names.push_back(item.summary);
  }
  return names;
}

// H2 press: clock -> appointment 1 .. n -> clock
inline void next_view() {
  auto &s = state();
  s.view = s.view >= count() ? 0 : s.view + 1;
  changed();
}

inline void close() {
  auto &s = state();
  for (int &view : s.group_view)
    view = 0;
  s.view = 0;
  changed();
}

// "2026-12-30T10:00:00+01:00" or "2026-12-30" -> "2026-12-30T10:00" / "2026-12-30T00:00"
inline std::string key_of(const std::string &value) {
  if (value.size() >= 16 && value[10] == 'T')
    return value.substr(0, 16);
  if (value.size() >= 16 && value[10] == ' ')
    return value.substr(0, 10) + "T" + value.substr(11, 5);
  if (value.size() >= 10)
    return value.substr(0, 10) + "T00:00";
  return "";
}

inline void parse(uint32_t round, JsonArrayConst events) {
  auto &s = state();
  if (round != s.round)
    return;
  std::vector<Appointment> items;
  for (JsonObjectConst event : events) {
    Appointment item;
    const std::string entity = event["c"] | "";
    for (size_t i = 0; i < s.sources.size(); i++)
      if (s.sources[i].entity == entity)
        item.source = int(i);
    item.summary = event["t"] | "";
    item.start = key_of(event["s"] | "");
    item.end = key_of(event["e"] | "");
    if (item.start.empty())
      continue;
    item.date = item.start.substr(0, 10);
    item.all_day = item.start.substr(11, 5) == "00:00";
    if (item.summary.empty())
      item.summary = "(ohne Titel)";
    items.push_back(item);
  }
  std::stable_sort(items.begin(), items.end(),
                   [](const Appointment &a, const Appointment &b) { return a.start < b.start; });
  const std::string now = now_key();
  // Birthdays only matter on the day itself
  items.erase(std::remove_if(items.begin(), items.end(),
                             [&now](const Appointment &item) {
                               if (!now.empty() && item.end <= now)
                                 return true;
                               const Source *source = source_of(item);
                               return source != nullptr && source->role != LISTED && days_from_today(item) != 0;
                             }),
              items.end());
  // Each Home Assistant answers for its own calendars: the answers of one round add up
  if (s.fetched_round == round) {
    for (const auto &old : s.appointments) {
      bool known = false;
      for (const auto &item : items)
        known |= item.source == old.source && item.start == old.start && item.summary == old.summary;
      if (!known)
        items.push_back(old);
    }
    std::stable_sort(items.begin(), items.end(),
                     [](const Appointment &a, const Appointment &b) { return a.start < b.start; });
  }
  // H2 shows the first 10 of all, the extension module the next ones of each calendar group
  if (items.size() > MAX_STORED)
    items.resize(MAX_STORED);
  s.fetched_round = round;
  ESP_LOGI("calendar", "%u appointments from %u calendars", unsigned(items.size()), unsigned(s.sources.size()));
  s.appointments = std::move(items);
  s.fetched = std::max<uint32_t>(esphome::millis(), 1);
  if (s.view > count())
    s.view = 0;
  changed();
}

// Sends calendar.get_events to every connected Home Assistant, each with the calendars of its site (Source::site).
// The response template keeps calendar, start, end and summary only: Teams invitations have long descriptions.
inline void request() {
  using namespace esphome::api;
  auto *api = global_api_server;
  auto &s = state();
  if (api == nullptr || s.entities.empty())
    return;
  const time_t now = ::time(nullptr);
  std::tm local{};
  if (localtime_r(&now, &local) == nullptr || local.tm_year <= 120)
    return;
  const time_t until_time = now + time_t(LOOKAHEAD_DAYS) * 86400;
  std::tm until{};
  localtime_r(&until_time, &until);
  char end[20];
  strftime(end, sizeof(end), "%Y-%m-%d %H:%M:%S", &until);
  const std::string templ =
      "{% set ns = namespace(items=[]) %}{% for id, r in response.items() %}{% for e in r.events[:" +
      std::to_string(MAX_APPOINTMENTS + 2) +
      "] %}{% set ns.items = ns.items + [{'c': id, 's': e.start | string, 'e': e.end | string, "
      "'t': e.summary or ''}] %}{% endfor %}{% endfor %}{{ ns.items | tojson }}";
  static const char ACTION[] = "calendar.get_events";
  s.requested = std::max<uint32_t>(esphome::millis(), 1);
  const uint32_t round = ++s.round;
  int sent_count = 0;
  for (auto &client : api->active_clients()) {
    if (!client->is_authenticated())
      continue;
    const std::string &entities = s.site_entities[home::site_of_client(client)];
    if (entities.empty())
      continue;
    HomeassistantActionRequest request;
    request.service = esphome::ProgmemStringRef(ACTION, sizeof(ACTION) - 1);
    request.data.init(2);
    auto &target = request.data.emplace_back();
    target.key = esphome::ProgmemStringRef("entity_id", 9);
    target.value = esphome::ProgmemStringRef(entities.c_str(), entities.size());
    auto &until_item = request.data.emplace_back();
    until_item.key = esphome::ProgmemStringRef("end_date_time", 13);
    until_item.value = esphome::ProgmemStringRef(end, strlen(end));
    request.call_id = api->next_action_response_call_id();
    request.wants_response = true;
    request.response_template = esphome::StringRef(templ.c_str(), templ.size());
    const bool sent = client->send_homeassistant_action(request);
    sent_count += sent;
    api->register_action_response_callback(request.call_id, sent, [round](const ActionResponse &response) {
      if (!response.is_success()) {
        // e.g. a calendar unknown to this Home Assistant
        ESP_LOGD("calendar", "%.*s", int(response.get_error_message().size()),
                 response.get_error_message().c_str());
        return;
      }
      JsonVariantConst result = response.get_json()["response"];
      if (result.is<JsonArrayConst>()) {
        parse(round, result.as<JsonArrayConst>());
        return;
      }
      // Home Assistant could not turn the rendered template into a list: parse the text
      JsonDocument doc;
      const char *text = result | "";
      if (deserializeJson(doc, text) || !doc.is<JsonArrayConst>()) {
        ESP_LOGW("calendar", "Unexpected response");
        return;
      }
      parse(round, doc.as<JsonArrayConst>());
    });
  }
  ESP_LOGD("calendar", "%s requested from %d Home Assistant(s), until %s", s.entities.c_str(), sent_count, end);
}

// Every minute: every 15 minutes, while nothing arrived every 2 minutes
inline void refresh() {
  const auto &s = state();
  const uint32_t age = esphome::millis() - s.requested;
  if (s.requested == 0 || age > (s.fetched != 0 ? 15u : 2u) * 60 * 1000)
    request();
}

// The next appointment in Home Assistant changed: fetch again, at most every 10 seconds
inline void refresh_soon() {
  const auto &s = state();
  if (s.requested == 0 || esphome::millis() - s.requested > 10000)
    request();
}

}  // namespace calendar
