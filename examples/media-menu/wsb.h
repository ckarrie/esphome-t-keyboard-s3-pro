// WSB (wannspieltbig.de, Medien → Seite 2 → H1 in media-menu.yaml): the map score of today's and upcoming matches.
// GET <api>/match_upcoming/?game=cs&limit=50 lists the matches (newest first, cached 10 s on the server);
// PATCH <api>/matchmap_update/<id>/ with {"rounds_won_team_a": .., "rounds_won_team_b": ..} sets the rounds of a map
// (staff user, Basic Auth). Only matches without an HLTV match: the WSB_Proxy sets the score of the others.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <strings.h>
#include <vector>

#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "esphome/components/json/json_util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace wsb {

constexpr uint32_t COLOR = 0xFFC233;  // WSB gold (icons, headers)
constexpr uint16_t HUE = 42;
constexpr size_t MAX_MATCHES = 10;
constexpr uint32_t FAILURES_UNREACHABLE = 3;
// A changed score wins over the server for this long: its page cache (10 s) still serves the old one
constexpr uint32_t OVERRIDE_MS = 20000;

struct Map {
  int id = 0;
  int nr = 0;
  std::string name;  // empty while not picked
  int a = 0, b = 0;
};

struct Match {
  int id = 0;
  std::string team_a, team_b;
  std::string logo_a, logo_b;  // empty: none
  std::string tournament;
  int bestof = 1;
  int64_t start = 0;  // first map, unix time
  bool editable = false;  // no HLTV match: the WSB_Proxy does not keep its score, the keyboard may set it
  bool ended = false;     // has_ended of the server
  std::vector<Map> maps;
};

struct Override {
  int map_id;
  int a, b;
  uint32_t until;
};

struct State {
  bool reachable = false;
  bool known = false;
  uint32_t failures = 0;
  std::vector<Match> matches;
  int cursor = 0;            // selected match (knob, H1)
  int match_id = 0;          // the selected one across refreshes
  int map_index = 0;         // selected map of it (H4)
  bool map_chosen = false;   // H4 picked one; otherwise the current map
  std::vector<Override> overrides;
  std::string error;         // last failed change, shown until the next one succeeds
  uint32_t changes = 0;
};

inline State &state() {
  static State s;
  return s;
}

// MatchMap.has_ended of the server (MR12 with overtime in MR3 halves)
inline bool map_ended(int a, int b) {
  const int high = std::max(a, b), diff = std::abs(a - b);
  if (a < 13 && b < 13)
    return false;
  if (a >= 12 && b >= 12)
    return a != b && (high - 12) % 3 == 1 && diff >= 2;
  return diff >= 2;
}

inline bool map_played(const Map &map) { return map_ended(map.a, map.b); }

// First map not ended yet; the last one once all have
inline int current_map(const Match &match) {
  for (size_t i = 0; i < match.maps.size(); i++)
    if (!map_played(match.maps[i]))
      return int(i);
  return match.maps.empty() ? 0 : int(match.maps.size()) - 1;
}

// Maps won by each team
inline std::pair<int, int> series(const Match &match) {
  int a = 0, b = 0;
  for (const auto &map : match.maps)
    if (map_played(map))
      (map.a > map.b ? a : b)++;
  return {a, b};
}

inline bool clock_valid() { return ::time(nullptr) > 1700000000; }

inline bool live(const Match &match) { return !match.ended && clock_valid() && match.start <= ::time(nullptr); }

// Local midnight of today (0 without a valid clock)
inline int64_t today_start() {
  if (!clock_valid())
    return 0;
  const time_t now = ::time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  local.tm_hour = local.tm_min = local.tm_sec = 0;
  return mktime(&local);
}

// "2027-01-02T11:00:00+01:00" → unix time
inline int64_t parse_time(const char *text) {
  int y, mo, d, h, mi, s = 0;
  char sign = 'Z';
  int oh = 0, om = 0;
  if (text == nullptr || sscanf(text, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) < 5)
    return 0;
  const char *zone = text + std::min<size_t>(strlen(text), 19);
  while (*zone == '.' || (*zone >= '0' && *zone <= '9'))
    zone++;
  if (*zone == '+' || *zone == '-') {
    sign = *zone;
    sscanf(zone + 1, "%d:%d", &oh, &om);
  }
  // Days since 1970-01-01 (civil calendar)
  y -= mo <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = int64_t(era) * 146097 + doe - 719468;
  int64_t t = days * 86400 + h * 3600 + mi * 60 + s;
  const int offset = (oh * 60 + om) * 60;
  return sign == '+' ? t - offset : sign == '-' ? t + offset : t;
}

inline const Match *selected() {
  const auto &s = state();
  return s.cursor >= 0 && s.cursor < int(s.matches.size()) ? &s.matches[s.cursor] : nullptr;
}

inline bool editable() {
  const Match *match = selected();
  return match != nullptr && match->editable && !match->maps.empty();
}

inline const Map *selected_map() {
  const Match *match = selected();
  if (match == nullptr || match->maps.empty())
    return nullptr;
  return &match->maps[std::min<int>(state().map_index, match->maps.size() - 1)];
}

inline void select(int cursor) {
  auto &s = state();
  if (s.matches.empty())
    return;
  s.cursor = std::clamp(cursor, 0, int(s.matches.size()) - 1);
  s.match_id = s.matches[s.cursor].id;
  s.map_index = current_map(s.matches[s.cursor]);
  s.map_chosen = false;
  s.changes++;
}

inline void next_map() {
  auto &s = state();
  const Match *match = selected();
  if (match == nullptr || match->maps.empty())
    return;
  s.map_index = (s.map_index + 1) % int(match->maps.size());
  s.map_chosen = true;
  s.changes++;
}

inline void unreachable() {
  auto &s = state();
  s.failures++;
  if (s.failures >= FAILURES_UNREACHABLE && s.reachable) {
    s.reachable = false;
    s.changes++;
  }
}

inline void apply_overrides(std::vector<Match> &matches) {
  auto &s = state();
  const uint32_t now = esphome::millis();
  s.overrides.erase(std::remove_if(s.overrides.begin(), s.overrides.end(),
                                   [now](const Override &o) { return int32_t(now - o.until) >= 0; }),
                    s.overrides.end());
  for (auto &match : matches)
    for (auto &map : match.maps)
      for (const auto &o : s.overrides)
        if (o.map_id == map.id) {
          map.a = o.a;
          map.b = o.b;
        }
}

// JSON of match_upcoming; false when it does not parse
inline bool parse(const std::string &body) {
  static iptv::PsramJsonAllocator allocator;
  JsonDocument filter(&allocator);
  JsonObject entry = filter["results"].add<JsonObject>();
  for (const char *key : {"id", "game", "has_ended", "cancelled", "bestof", "first_map_at", "hltv_match_id"})
    entry[key] = true;
  entry["tournament"]["name"] = true;
  for (const char *lineup : {"lineup_a", "lineup_b"}) {
    entry[lineup]["team"]["name"] = true;
    entry[lineup]["team_logo_url"] = true;
  }
  JsonObject map = entry["matchmaps"].add<JsonObject>();
  for (const char *key : {"id", "map_nr", "rounds_won_team_a", "rounds_won_team_b"})
    map[key] = true;
  map["played_map"]["name"] = true;
  JsonDocument doc(&allocator);
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter)) || !doc["results"].is<JsonArray>()) {
    unreachable();
    return false;
  }
  // Counter-Strike only; today's (also ended ones) and upcoming, without cancelled ones
  const int64_t today = today_start();
  std::vector<Match> matches;
  for (JsonObject item : doc["results"].as<JsonArray>()) {
    if (strcasecmp(item["game"] | "", "cs") != 0 || (item["cancelled"] | 0) != 0)
      continue;
    const bool ended = item["has_ended"] | false;
    const int64_t start = parse_time(item["first_map_at"] | "");
    if (ended && (today == 0 || start < today))
      continue;
    Match match;
    match.ended = ended;
    match.id = item["id"] | 0;
    match.team_a = item["lineup_a"]["team"]["name"] | "?";
    match.team_b = item["lineup_b"]["team"]["name"] | "?";
    match.logo_a = item["lineup_a"]["team_logo_url"] | "";
    match.logo_b = item["lineup_b"]["team_logo_url"] | "";
    match.tournament = item["tournament"]["name"] | "";
    match.bestof = item["bestof"] | 1;
    match.start = start;
    JsonVariant hltv = item["hltv_match_id"];
    match.editable = hltv.isNull() || (hltv.is<const char *>() && *(hltv.as<const char *>()) == 0);
    for (JsonObject m : item["matchmaps"].as<JsonArray>()) {
      Map map;
      map.id = m["id"] | 0;
      map.nr = m["map_nr"] | 0;
      map.name = m["played_map"]["name"] | "";
      map.a = m["rounds_won_team_a"] | 0;
      map.b = m["rounds_won_team_b"] | 0;
      match.maps.push_back(std::move(map));
    }
    std::sort(match.maps.begin(), match.maps.end(), [](const Map &x, const Map &y) { return x.nr < y.nr; });
    matches.push_back(std::move(match));
  }
  std::stable_sort(matches.begin(), matches.end(), [](const Match &x, const Match &y) { return x.start < y.start; });
  if (matches.size() > MAX_MATCHES)
    matches.resize(MAX_MATCHES);
  apply_overrides(matches);

  auto &s = state();
  s.matches = std::move(matches);
  s.reachable = s.known = true;
  s.failures = 0;
  // Keep the selected match (and the picked map); the first live one otherwise
  int cursor = -1;
  for (size_t i = 0; i < s.matches.size(); i++)
    if (s.matches[i].id == s.match_id)
      cursor = int(i);
  if (cursor < 0) {
    // The first live match, otherwise the next one not ended, otherwise the first of today
    s.cursor = 0;
    int next = -1;
    for (size_t i = 0; i < s.matches.size(); i++) {
      if (live(s.matches[i])) {
        next = int(i);
        break;
      }
      if (next < 0 && !s.matches[i].ended)
        next = int(i);
    }
    if (next >= 0)
      s.cursor = next;
    s.match_id = s.matches.empty() ? 0 : s.matches[s.cursor].id;
    s.map_chosen = false;
  } else {
    s.cursor = cursor;
  }
  if (const Match *match = selected()) {
    if (!s.map_chosen)
      s.map_index = current_map(*match);
    s.map_index = std::min<int>(s.map_index, std::max<int>(0, int(match->maps.size()) - 1));
  }
  s.changes++;
  return true;
}

struct Change {
  int map_id = 0;
  int a = 0, b = 0;
};

// Rounds of team (0 = A, 1 = B) on the selected map by delta; shown at once, sent by the caller
inline bool change(int team, int delta, Change &out) {
  auto &s = state();
  if (s.cursor < 0 || s.cursor >= int(s.matches.size()))
    return false;
  auto &match = s.matches[s.cursor];
  if (!match.editable || match.maps.empty())
    return false;
  auto &map = match.maps[std::min<int>(s.map_index, match.maps.size() - 1)];
  int &rounds = team == 0 ? map.a : map.b;
  if (rounds + delta < 0 || rounds + delta > 99)
    return false;
  rounds += delta;
  // Stay on this map even when it just ended
  s.map_chosen = true;
  out = {map.id, map.a, map.b};
  const uint32_t until = esphome::millis() + OVERRIDE_MS;
  bool found = false;
  for (auto &o : s.overrides)
    if (o.map_id == map.id) {
      o = {map.id, map.a, map.b, until};
      found = true;
    }
  if (!found)
    s.overrides.push_back({map.id, map.a, map.b, until});
  s.changes++;
  return true;
}

inline std::string body(const Change &c) {
  return "{\"rounds_won_team_a\":" + std::to_string(c.a) + ",\"rounds_won_team_b\":" + std::to_string(c.b) + "}";
}

inline void sent(bool ok, int status, int map_id) {
  auto &s = state();
  if (ok) {
    s.error.clear();
  } else {
    s.error = status > 0 ? "Fehler HTTP " + std::to_string(status) : "nicht gesendet";
    // The server's score comes back with the next status
    s.overrides.erase(std::remove_if(s.overrides.begin(), s.overrides.end(),
                                     [map_id](const Override &o) { return o.map_id == map_id; }),
                      s.overrides.end());
  }
  s.changes++;
}

inline std::string score_text(int a, int b) { return std::to_string(a) + "–" + std::to_string(b); }

inline std::string map_title(const Match &match, int index) {
  const auto &map = match.maps[index];
  return "Map " + std::to_string(map.nr) + "/" + std::to_string(match.maps.size());
}

inline std::string map_name(const Map &map) { return map.name.empty() ? "offen" : map.name; }

// Right column of the list: series while live or ended, otherwise the start ("18:00", "Sa 18:00")
inline std::string when_text(const Match &match) {
  if (live(match) || match.ended) {
    const auto s = series(match);
    return std::to_string(s.first) + ":" + std::to_string(s.second);
  }
  if (match.start <= 0)
    return "";
  const time_t start = time_t(match.start), now = ::time(nullptr);
  struct tm local, today;
  localtime_r(&start, &local);
  localtime_r(&now, &today);
  char text[16];
  static const char *DAYS[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
  if (local.tm_yday == today.tm_yday && local.tm_year == today.tm_year)
    snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
  else
    snprintf(text, sizeof(text), "%s %02d:%02d", DAYS[local.tm_wday], local.tm_hour, local.tm_min);
  return text;
}

// Up to three letters of a team without a logo ("BIG", "G2", "1113" → "111")
inline std::string initials(const std::string &team) {
  std::string out;
  for (char c : team) {
    if (out.size() >= 3)
      break;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
      out += c;
    else if (c >= 'a' && c <= 'z')
      out += char(c - 'a' + 'A');
  }
  return out.empty() ? "?" : out;
}

// Only PNG and JPEG decode (some teams have SVG logos)
inline bool logo_supported(const std::string &url) {
  if (url.empty())
    return false;
  std::string lower;
  for (char c : url.substr(0, url.find('?')))
    lower += char(tolower(c));
  auto ends = [&lower](const char *suffix) {
    const size_t n = strlen(suffix);
    return lower.size() >= n && lower.compare(lower.size() - n, n, suffix) == 0;
  };
  return !ends(".svg") && !ends(".webp") && !ends(".gif");
}

// Team logos (0 = A, 1 = B): the address the selected match wants, the one downloading and the one shown.
// One download per image at a time; the next starts once it is done.
struct Logo {
  std::string wanted, requested, loaded;
  bool busy = false;
};

inline Logo &logo(int side) {
  static Logo logos[2];
  return logos[side & 1];
}

// The address to download now, empty when the wanted logo is there, failed, downloading or not supported
inline std::string logo_next(int side) {
  const Match *match = selected();
  Logo &l = logo(side);
  const std::string url = match == nullptr ? "" : side == 0 ? match->logo_a : match->logo_b;
  l.wanted = logo_supported(url) ? url : "";
  if (l.busy || l.wanted.empty() || l.wanted == l.requested)
    return "";
  l.requested = l.wanted;
  l.busy = true;
  return l.wanted;
}

inline void logo_done(int side, bool ok) {
  Logo &l = logo(side);
  l.busy = false;
  l.loaded = ok ? l.requested : "";
  state().changes++;
}

inline bool logo_ready(int side) {
  const Logo &l = logo(side);
  return !l.loaded.empty() && l.loaded == l.wanted;
}

// Requests run in a task of their own on the second core (like the IPTV worker): a TLS handshake with
// wannspieltbig.de takes about a second, which would stall keys, knob and displays in the main loop. The
// connection stays open between requests and closes after 20 s without one. Score changes go first, in order.
struct Worker {
  std::mutex mutex;
  TaskHandle_t task = nullptr;
  std::string api, authorization;
  bool fetch_wanted = false;
  std::vector<Change> changes;
  // Results for the main loop
  bool fetched = false;
  int fetch_status = 0;
  std::string fetch_body;
  struct Sent {
    int map_id, status;
  };
  std::vector<Sent> sent;
  bool busy = false;
};

inline Worker &worker() {
  static Worker w;
  return w;
}

constexpr size_t BODY_MAX = 192 * 1024;

inline esp_err_t on_http_event(esp_http_client_event_t *event) {
  if (event->event_id != HTTP_EVENT_ON_DATA || event->user_data == nullptr)
    return ESP_OK;
  auto *body = static_cast<std::string *>(event->user_data);
  const size_t n = std::min<size_t>(event->data_len, BODY_MAX - std::min(body->size(), BODY_MAX));
  body->append(static_cast<const char *>(event->data), n);
  return ESP_OK;
}

inline void worker_task(void *) {
  auto &w = worker();
  esp_http_client_handle_t client = nullptr;
  std::string body;
  // Status code, -1 without an answer; a connection the server closed meanwhile fails once, the second attempt
  // opens a new one
  auto perform = [&](const std::string &url, esp_http_client_method_t method, const std::string &payload,
                     const std::string &authorization) {
    int status = -1;
    for (int attempt = 0; attempt < 2 && status < 0; attempt++) {
      body.clear();
      if (client == nullptr) {
        esp_http_client_config_t config = {};
        config.url = url.c_str();
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.timeout_ms = 8000;
        config.event_handler = on_http_event;
        config.user_data = &body;
        config.disable_auto_redirect = true;
        client = esp_http_client_init(&config);
        if (client == nullptr)
          return status;
      } else {
        esp_http_client_set_url(client, url.c_str());
      }
      esp_http_client_set_method(client, method);
      if (method == HTTP_METHOD_GET) {
        esp_http_client_delete_header(client, "Authorization");
        esp_http_client_delete_header(client, "Content-Type");
        esp_http_client_set_post_field(client, nullptr, 0);
      } else {
        esp_http_client_set_header(client, "Authorization", authorization.c_str());
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, payload.c_str(), int(payload.size()));
      }
      if (esp_http_client_perform(client) == ESP_OK) {
        status = esp_http_client_get_status_code(client);
      } else {
        esp_http_client_cleanup(client);
        client = nullptr;
      }
    }
    return status;
  };
  for (;;) {
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20000)) == 0) {
      if (client != nullptr) {
        esp_http_client_cleanup(client);
        client = nullptr;
      }
      continue;
    }
    for (;;) {
      std::string api, authorization;
      Change change;
      bool have_change = false, fetch = false;
      {
        std::lock_guard<std::mutex> lock(w.mutex);
        api = w.api;
        authorization = w.authorization;
        if (!w.changes.empty()) {
          change = w.changes.front();
          w.changes.erase(w.changes.begin());
          have_change = true;
        } else if (w.fetch_wanted) {
          w.fetch_wanted = false;
          fetch = true;
        } else {
          w.busy = false;
          break;
        }
      }
      if (have_change) {
        const int status = perform(api + "/matchmap_update/" + std::to_string(change.map_id) + "/",
                                   HTTP_METHOD_PATCH, wsb::body(change), authorization);
        std::lock_guard<std::mutex> lock(w.mutex);
        w.sent.push_back({change.map_id, status});
      } else if (fetch) {
        const int status = perform(api + "/match_upcoming/?game=cs&limit=50", HTTP_METHOD_GET, "", "");
        std::lock_guard<std::mutex> lock(w.mutex);
        w.fetched = true;
        w.fetch_status = status;
        w.fetch_body = status == 200 ? std::move(body) : std::string();
        body = std::string();
      }
    }
  }
}

inline void worker_wake(const std::string &api, const std::string &authorization) {
  auto &w = worker();
  {
    std::lock_guard<std::mutex> lock(w.mutex);
    w.api = api;
    w.authorization = authorization;
    w.busy = true;
  }
  // Core 0 at low priority like the IPTV worker: the TLS handshake must not stall the main loop on core 1
  if (w.task == nullptr &&
      xTaskCreatePinnedToCoreWithCaps(worker_task, "wsb_worker", 8 * 1024, nullptr, 1, &w.task, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    w.task = nullptr;
    ESP_LOGW("wsb", "Worker task not started");
    std::lock_guard<std::mutex> lock(w.mutex);
    w.busy = false;
    w.changes.clear();
    w.fetch_wanted = false;
    return;
  }
  xTaskNotifyGive(w.task);
}

// Main loop: the matches again (skipped while a fetch is still on its way)
inline void request_fetch(const std::string &api, const std::string &authorization) {
  auto &w = worker();
  {
    std::lock_guard<std::mutex> lock(w.mutex);
    if (w.fetch_wanted)
      return;
    w.fetch_wanted = true;
  }
  worker_wake(api, authorization);
}

// Main loop: sends a score change (absolute, so queued ones arrive in order)
inline void request_change(const Change &change, const std::string &api, const std::string &authorization) {
  auto &w = worker();
  {
    std::lock_guard<std::mutex> lock(w.mutex);
    w.changes.push_back(change);
  }
  worker_wake(api, authorization);
}

// Main loop: takes over finished requests; true when the state changed
inline bool collect() {
  auto &w = worker();
  if (w.task == nullptr)
    return false;
  bool fetched;
  int status;
  std::string body;
  std::vector<Worker::Sent> sent_list;
  {
    std::lock_guard<std::mutex> lock(w.mutex);
    fetched = w.fetched;
    status = w.fetch_status;
    if (fetched)
      body = std::move(w.fetch_body);
    w.fetched = false;
    sent_list.swap(w.sent);
  }
  for (const auto &s : sent_list) {
    if (s.status != 200)
      ESP_LOGW("wsb", "Map %d returned HTTP %d", s.map_id, s.status);
    sent(s.status == 200, s.status, s.map_id);
  }
  if (fetched) {
    if (status != 200) {
      ESP_LOGW("wsb", "Matches returned HTTP %d", status);
      unreachable();
      state().changes++;
    } else if (body.size() >= BODY_MAX || !parse(body)) {
      ESP_LOGW("wsb", "Matches did not parse (%u bytes)", (unsigned) body.size());
    }
  }
  return fetched || !sent_list.empty();
}

}  // namespace wsb
