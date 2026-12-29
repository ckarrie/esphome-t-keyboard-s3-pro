// "Arbeit" H2 of media-menu.yaml: the next appointments of the work calendar (calendar.get_events), stepped through
// with H2 like the weather forecast. Relative days: "heute 14:30", "morgen", "übermorg.", "in 3 T".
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

namespace calendar {

constexpr size_t MAX_APPOINTMENTS = 10;
constexpr int LOOKAHEAD_DAYS = 60;

struct Appointment {
  std::string summary;
  std::string date;   // YYYY-MM-DD of the start
  std::string start;  // YYYY-MM-DDTHH:MM, all-day: THH:MM = T00:00
  std::string end;    // like start; exclusive
  bool all_day = false;  // date-only start or a start at midnight
};

struct State {
  std::string entity;
  std::vector<Appointment> appointments;  // sorted, at most MAX_APPOINTMENTS
  uint32_t requested = 0;  // millis of the last request, 0: never
  uint32_t fetched = 0;    // millis of the last answer with the entity, 0: never
  uint32_t round = 0;      // request round, answers of older rounds are dropped
  uint32_t fetched_round = 0;
  int view = 0;            // H2: 0 clock with the next appointment, 1..n appointment n
  uint32_t changes = 0;
};

inline State &state() {
  static State s;
  return s;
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

// Appointments not over yet
inline std::vector<Appointment> upcoming() {
  const std::string now = now_key();
  std::vector<Appointment> result;
  for (const auto &item : state().appointments)
    if (now.empty() || item.end.empty() || item.end > now)
      result.push_back(item);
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

// "heute", "morgen", "übermorg.", "in 3 T"
inline std::string relative_day(const Appointment &item) {
  const int days = days_from_today(item);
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

inline void changed() { state().changes++; }

inline int count() { return int(std::min(upcoming().size(), MAX_APPOINTMENTS)); }

// H2 press: clock -> appointment 1 .. n -> clock
inline void next_view() {
  auto &s = state();
  s.view = s.view >= count() ? 0 : s.view + 1;
  changed();
}

inline void close() {
  if (state().view == 0)
    return;
  state().view = 0;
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
  items.erase(std::remove_if(items.begin(), items.end(),
                             [&now](const Appointment &item) { return !now.empty() && item.end <= now; }),
              items.end());
  if (items.size() > MAX_APPOINTMENTS + 2)
    items.resize(MAX_APPOINTMENTS + 2);  // some spare ones for those ending before the next refresh
  // Both Home Assistants may answer; a stale copy of the entity must not replace real appointments
  if (s.fetched_round == round && items.size() < s.appointments.size())
    return;
  s.fetched_round = round;
  ESP_LOGI("calendar", "%s: %u appointments", s.entity.c_str(), unsigned(items.size()));
  s.appointments = std::move(items);
  s.fetched = std::max<uint32_t>(esphome::millis(), 1);
  if (s.view > count())
    s.view = 0;
  changed();
}

// Sends calendar.get_events to every connected Home Assistant (only one of them knows the calendar). The response
// template keeps start, end and summary only: Teams invitations have long descriptions.
inline void request() {
  using namespace esphome::api;
  auto *api = global_api_server;
  auto &s = state();
  if (api == nullptr || s.entity.empty())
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
  const std::string templ = "[{% for e in response['" + s.entity + "'].events[:" +
                            std::to_string(MAX_APPOINTMENTS + 8) +
                            "] %}{\"s\": {{ e.start | string | tojson }}, \"e\": {{ e.end | string | tojson }}, "
                            "\"t\": {{ (e.summary or '') | tojson }}}{% if not loop.last %}, {% endif %}{% endfor %}]";
  static const char ACTION[] = "calendar.get_events";
  s.requested = std::max<uint32_t>(esphome::millis(), 1);
  const uint32_t round = ++s.round;
  int sent_count = 0;
  for (auto &client : api->active_clients()) {
    if (!client->is_authenticated())
      continue;
    HomeassistantActionRequest request;
    request.service = esphome::ProgmemStringRef(ACTION, sizeof(ACTION) - 1);
    request.data.init(2);
    auto &target = request.data.emplace_back();
    target.key = esphome::ProgmemStringRef("entity_id", 9);
    target.value = esphome::ProgmemStringRef(s.entity.c_str(), s.entity.size());
    auto &until_item = request.data.emplace_back();
    until_item.key = esphome::ProgmemStringRef("end_date_time", 13);
    until_item.value = esphome::ProgmemStringRef(end, strlen(end));
    request.call_id = api->next_action_response_call_id();
    request.wants_response = true;
    request.response_template = esphome::StringRef(templ.c_str(), templ.size());
    const bool sent = client->send_homeassistant_action(request);
    sent_count += sent;
    const std::string entity = s.entity;
    api->register_action_response_callback(request.call_id, sent, [round, entity](const ActionResponse &response) {
      if (!response.is_success()) {
        // Expected from the Home Assistant without the calendar
        ESP_LOGD("calendar", "%s: %.*s", entity.c_str(), int(response.get_error_message().size()),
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
        ESP_LOGW("calendar", "%s: unexpected response", entity.c_str());
        return;
      }
      parse(round, doc.as<JsonArrayConst>());
    });
  }
  ESP_LOGD("calendar", "%s requested from %d Home Assistant(s), until %s", s.entity.c_str(), sent_count, end);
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
