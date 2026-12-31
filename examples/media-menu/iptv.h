// IPTVnator (Medien → IPTV in media-menu.yaml): its remote control on the PC (Einstellungen → Remote, port 8765).
// Commands are POSTs with a JSON body to /api/remote-control/..., the state comes from GET /api/remote-control/status:
// {"portal": "xtream", "isLiveView": true, "channelName": "...", "channelNumber": 3, "epgTitle": "...",
//  "epgStart": "2026-07-25T09:30:00.000Z", "epgEnd": "...", "supportsVolume": true, "volume": 0.8, "muted": false}
#pragma once

#include <cstdint>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "esphome/components/json/json_util.h"
#include "esphome/core/hal.h"

namespace iptv {

struct State {
  bool reachable = false;
  bool known = false;  // a status arrived
  bool live = false;   // a live channel list is open (channel keys work)
  std::string channel;
  int number = 0;
  std::string epg;
  time_t epg_start = 0, epg_end = 0;
  bool supports_volume = false;
  int volume = -1;  // percent, -1: unknown
  bool muted = false;
  uint32_t changes = 0;
};

inline State &state() {
  static State s;
  return s;
}

// "2026-07-25T09:30:00.000Z" (UTC) to a time_t, 0 if it does not parse
inline time_t parse_utc(const char *text) {
  if (text == nullptr)
    return 0;
  std::tm tm{};
  if (sscanf(text, "%4d-%2d-%2dT%2d:%2d:%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min,
             &tm.tm_sec) != 6)
    return 0;
  // Days since 1970 without timegm (civil from days, Howard Hinnant)
  int y = tm.tm_year, m = tm.tm_mon;
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = unsigned(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + tm.tm_mday - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long days = long(era) * 146097 + long(doe) - 719468;
  return time_t(days) * 86400 + tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
}

inline void unreachable() {
  auto &s = state();
  if (s.reachable || s.known) {
    s.reachable = false;
    s.known = false;
    s.changes++;
  }
}

inline void parse(const std::string &body) {
  auto &s = state();
  esphome::json::parse_json(body, [&s](JsonObject root) {
    State next;
    next.reachable = true;
    next.known = true;
    next.live = root["isLiveView"] | false;
    next.channel = root["channelName"] | "";
    next.number = root["channelNumber"] | 0;
    next.epg = root["epgTitle"] | "";
    next.epg_start = parse_utc(root["epgStart"] | (const char *) nullptr);
    next.epg_end = parse_utc(root["epgEnd"] | (const char *) nullptr);
    next.supports_volume = root["supportsVolume"] | false;
    if (next.supports_volume && root["volume"].is<float>())
      next.volume = int(root["volume"].as<float>() * 100 + 0.5f);
    next.muted = root["muted"] | false;
    const bool changed = next.live != s.live || next.channel != s.channel || next.number != s.number ||
                         next.epg != s.epg || next.epg_start != s.epg_start || next.epg_end != s.epg_end ||
                         next.supports_volume != s.supports_volume || next.volume != s.volume ||
                         next.muted != s.muted || !s.known || !s.reachable;
    next.changes = s.changes + (changed ? 1 : 0);
    s = next;
    return true;
  });
}

// Share of the current programme that has run, in permille; -1 without EPG times
inline int epg_permille() {
  const auto &s = state();
  const time_t now = ::time(nullptr);
  if (s.epg_start == 0 || s.epg_end <= s.epg_start || now < 1700000000)
    return -1;
  if (now <= s.epg_start)
    return 0;
  if (now >= s.epg_end)
    return 1000;
  return int((now - s.epg_start) * 1000 / (s.epg_end - s.epg_start));
}

// "09:30–10:15" of the current programme in local time, empty without EPG times
inline std::string epg_times() {
  const auto &s = state();
  if (s.epg_start == 0 || s.epg_end == 0)
    return "";
  char text[16];
  std::tm start{}, end{};
  localtime_r(&s.epg_start, &start);
  localtime_r(&s.epg_end, &end);
  snprintf(text, sizeof(text), "%02d:%02d–%02d:%02d", start.tm_hour, start.tm_min, end.tm_hour, end.tm_min);
  return text;
}

// Channel list with logos straight from the Xtream provider behind IPTVnator (player_api.php, action
// get_live_streams of one category, secret iptv_xtream_url). Its "num" is IPTVnator's channel number.
struct Channel {
  int number = 0;
  std::string name;
  std::string logo;
};

struct Channels {
  std::vector<Channel> items;
  bool loaded = false;
  uint32_t fetched_at = 0;
  uint32_t changes = 0;
};

inline Channels &channels() {
  static Channels c;
  return c;
}

// "↺ZDF INFO FHD" → "ZDF INFO": drops markers the fonts lack and technical suffixes
inline std::string clean_name(std::string name) {
  for (const char *marker : {"\u21BA"}) {
    for (size_t at; (at = name.find(marker)) != std::string::npos;)
      name.erase(at, strlen(marker));
  }
  std::string out;
  for (char c : name)
    if (!(c == ' ' && (out.empty() || out.back() == ' ')))
      out += c;
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  for (const char *suffix : {" HEVC", " FHD", " UHD"}) {
    const size_t n = strlen(suffix);
    if (out.size() > n && out.compare(out.size() - n, n, suffix) == 0)
      out.erase(out.size() - n);
  }
  return out;
}

inline bool parse_channels(const std::string &body) {
  JsonDocument doc = esphome::json::parse_json(body);
  JsonArray array = doc.as<JsonArray>();
  if (array.isNull())
    return false;
  std::vector<Channel> items;
  items.reserve(array.size());
  for (JsonObject entry : array) {
    Channel channel;
    channel.number = entry["num"] | 0;
    channel.name = clean_name(entry["name"] | "");
    channel.logo = entry["stream_icon"] | "";
    if (channel.number > 0)
      items.push_back(std::move(channel));
  }
  auto &c = channels();
  c.items = std::move(items);
  c.loaded = true;
  c.fetched_at = esphome::millis();
  c.changes++;
  return true;
}

inline const Channel *find(int number) {
  for (const auto &channel : channels().items)
    if (channel.number == number)
      return &channel;
  return nullptr;
}

inline std::string name_of(int number) {
  const Channel *channel = find(number);
  return channel != nullptr ? channel->name : "Kanal " + std::to_string(number);
}

// Senderliste over H1 (long press): knob moves, H1 switches, H2/H3 page
struct List {
  bool open = false;
  int index = 0;
};

inline List &list() {
  static List l;
  return l;
}

inline void open_list() {
  auto &c = channels();
  if (!c.loaded || c.items.empty())
    return;
  auto &l = list();
  l.open = true;
  l.index = 0;
  for (size_t i = 0; i < c.items.size(); i++)
    if (c.items[i].number == state().number)
      l.index = int(i);
}

inline void move_list(int delta) {
  const int count = int(channels().items.size());
  if (count == 0)
    return;
  auto &l = list();
  l.index = ((l.index + delta) % count + count) % count;
}

// Channel number on E1–E5: channels 1–5, while the list is open its current page of five
inline int ext_channel(int slot) {
  const auto &c = channels();
  if (!list().open)
    return slot < int(c.items.size()) ? c.items[slot].number : slot + 1;
  const int index = list().index / 5 * 5 + slot;
  return index < int(c.items.size()) ? c.items[index].number : 0;
}

// Logos, loaded one after the other: slot 0 is H1, slots 1–5 are E1–E5
constexpr int LOGO_SLOTS = 6;

struct Logos {
  std::string wanted[LOGO_SLOTS];
  std::string requested[LOGO_SLOTS];
  std::string loaded[LOGO_SLOTS];
  std::string failed[LOGO_SLOTS];
  int busy = -1;
  uint32_t busy_since = 0;
};

inline Logos &logos() {
  static Logos l;
  return l;
}

inline bool logo_shown(int slot) {
  const auto &l = logos();
  return !l.wanted[slot].empty() && l.loaded[slot] == l.wanted[slot];
}

// Next slot to download, -1 if none (or one is still downloading)
inline int next_logo() {
  auto &l = logos();
  if (l.busy >= 0 && esphome::millis() - l.busy_since < 10000)
    return -1;
  l.busy = -1;
  for (int slot = 0; slot < LOGO_SLOTS; slot++)
    if (!l.wanted[slot].empty() && l.wanted[slot] != l.loaded[slot] && l.wanted[slot] != l.failed[slot]) {
      l.busy = slot;
      l.busy_since = esphome::millis();
      l.requested[slot] = l.wanted[slot];
      // The image buffer is replaced now
      l.loaded[slot].clear();
      return slot;
    }
  return -1;
}

inline void logo_done(int slot, bool ok) {
  auto &l = logos();
  if (ok)
    l.loaded[slot] = l.requested[slot];
  else
    l.failed[slot] = l.requested[slot];
  if (l.busy == slot)
    l.busy = -1;
}

}  // namespace iptv
