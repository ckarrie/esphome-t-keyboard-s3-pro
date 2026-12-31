// IPTVnator (Medien → IPTV in media-menu.yaml): its remote control on the PC (Einstellungen → Remote, port 8765).
// Commands are POSTs with a JSON body to /api/remote-control/..., the state comes from GET /api/remote-control/status:
// {"portal": "xtream", "isLiveView": true, "channelName": "...", "channelNumber": 3, "epgTitle": "...",
//  "epgStart": "2026-07-25T09:30:00.000Z", "epgEnd": "...", "supportsVolume": true, "volume": 0.8, "muted": false}
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include <esp_heap_caps.h>
#include <lvgl.h>

#include "esphome/components/json/json_util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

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
  int stream_id = 0;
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
    channel.stream_id = entry["stream_id"] | 0;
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

// Logos and EPG requests run one after the other, and only with some internal RAM left (the TLS buffers are in
// the PSRAM, see CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC)
inline bool tls_room() {
  const size_t free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  if (free >= 24 * 1024)
    return true;
  static uint32_t logged = 0;
  if (esphome::millis() - logged > 10000) {
    logged = esphome::millis();
    ESP_LOGW("iptv", "Waiting for internal RAM (%u kB free)", unsigned(free / 1024));
  }
  return false;
}

// Logos, loaded one after the other: slot 0 is H1, slots 1–5 are E1–E5
constexpr int LOGO_SLOTS = 6;

struct Logos {
  std::string wanted[LOGO_SLOTS];
  std::string requested[LOGO_SLOTS];
  std::string loaded[LOGO_SLOTS];
  std::string failed[LOGO_SLOTS];
  bool opaque[LOGO_SLOTS]{};  // no transparent background (e.g. a white box); not usable as a watermark
  int busy = -1;
  uint32_t busy_since = 0;
};

inline Logos &logos() {
  static Logos l;
  return l;
}

inline bool logo_shown(int slot) {
  const auto &l = logos();
  return !l.wanted[slot].empty() && l.loaded[slot] == l.wanted[slot] && !(slot > 0 && l.opaque[slot]);
}

// Opaque if all four corners are (RGB565A8: the alpha plane follows the colours)
inline bool opaque_image(const lv_image_dsc_t *dsc) {
  if (dsc == nullptr || dsc->data == nullptr || dsc->header.cf != LV_COLOR_FORMAT_RGB565A8)
    return dsc != nullptr && dsc->header.cf == LV_COLOR_FORMAT_RGB565;
  const uint32_t w = dsc->header.w, h = dsc->header.h;
  if (w == 0 || h == 0)
    return false;
  const uint8_t *alpha = dsc->data + w * h * 2;
  const uint32_t corners[4] = {0, w - 1, (h - 1) * w, h * w - 1};
  for (uint32_t at : corners)
    if (alpha[at] < 200)
      return false;
  return true;
}

// Next slot to download, -1 if none (or one is still downloading)
inline int next_logo() {
  auto &l = logos();
  if (l.busy >= 0 && esphome::millis() - l.busy_since < 10000)
    return -1;
  l.busy = -1;
  if (!tls_room())
    return -1;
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

inline void logo_done(int slot, bool ok, const lv_image_dsc_t *dsc = nullptr) {
  auto &l = logos();
  l.opaque[slot] = ok && opaque_image(dsc);
  if (ok)
    l.loaded[slot] = l.requested[slot];
  else
    l.failed[slot] = l.requested[slot];
  if (l.busy == slot)
    l.busy = -1;
}

// EPG of the channels on E1–E5 (now and next), one player_api.php?action=get_short_epg&stream_id=…&limit=2
// per channel: {"epg_listings": [{"title": base64, "start_timestamp": "1798722000", "stop_timestamp": "…"}, …]}
struct Programme {
  std::string title;
  time_t start = 0, end = 0;
};

struct Epg {
  Programme now, next;
  uint32_t fetched_at = 0;
  bool failed = false;
};

inline std::map<int, Epg> &epg() {
  static std::map<int, Epg> e;
  return e;
}

// Channel number of the request in flight
inline int &epg_pending() {
  static int number = 0;
  return number;
}

inline std::string base64_decode(const std::string &in) {
  std::string out;
  uint32_t buffer = 0;
  int bits = 0;
  for (char c : in) {
    int value;
    if (c >= 'A' && c <= 'Z')
      value = c - 'A';
    else if (c >= 'a' && c <= 'z')
      value = c - 'a' + 26;
    else if (c >= '0' && c <= '9')
      value = c - '0' + 52;
    else if (c == '+' || c == '-')
      value = 62;
    else if (c == '/' || c == '_')
      value = 63;
    else
      continue;
    buffer = (buffer << 6) | value;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += char((buffer >> bits) & 0xFF);
    }
  }
  return out;
}

// The channel list URL with the action replaced: …&action=get_short_epg&stream_id=…&limit=2
inline std::string epg_url(const std::string &list_url, int number) {
  const Channel *channel = find(number);
  const size_t action = list_url.find("action=");
  if (channel == nullptr || channel->stream_id <= 0 || action == std::string::npos)
    return "";
  return list_url.substr(0, action) + "action=get_short_epg&stream_id=" + std::to_string(channel->stream_id) +
         "&limit=2";
}

inline void epg_failed(int number) {
  auto &e = epg()[number];
  e.failed = true;
  e.fetched_at = esphome::millis();
}

inline bool parse_epg(int number, const std::string &body) {
  JsonDocument doc = esphome::json::parse_json(body);
  JsonArray listings = doc["epg_listings"].as<JsonArray>();
  if (listings.isNull()) {
    epg_failed(number);
    return false;
  }
  std::vector<Programme> programmes;
  for (JsonObject entry : listings) {
    Programme programme;
    programme.title = base64_decode(entry["title"] | "");
    programme.start = atol(entry["start_timestamp"] | "0");
    programme.end = atol(entry["stop_timestamp"] | "0");
    if (programme.end > programme.start)
      programmes.push_back(std::move(programme));
  }
  const time_t now = ::time(nullptr);
  size_t first = 0;
  while (first + 1 < programmes.size() && programmes[first].end <= now)
    first++;
  Epg e;
  if (first < programmes.size())
    e.now = programmes[first];
  if (first + 1 < programmes.size())
    e.next = programmes[first + 1];
  // Channels without EPG: ask again like after a failure
  e.failed = programmes.empty();
  e.fetched_at = esphome::millis();
  ESP_LOGD("iptv", "EPG %d: %s / %s", number, e.now.title.c_str(), e.next.title.c_str());
  epg()[number] = std::move(e);
  return true;
}

// Now and next of a channel at this moment; the next one moves up once the current one has ended
inline Epg current_epg(int number) {
  const auto found = epg().find(number);
  if (found == epg().end())
    return {};
  Epg e = found->second;
  const time_t now = ::time(nullptr);
  if (e.now.end != 0 && e.now.end <= now) {
    e.now = e.next;
    e.next = {};
  }
  if (e.now.end != 0 && e.now.end <= now)
    e.now = {};
  return e;
}

// A request is due without EPG, after the current programme ended, after 30 minutes or 2 minutes after a failure
inline bool epg_due(int number) {
  const auto found = epg().find(number);
  if (found == epg().end())
    return true;
  const Epg &e = found->second;
  const uint32_t age = esphome::millis() - e.fetched_at;
  if (e.failed)
    return age > 2 * 60000UL;
  const time_t now = ::time(nullptr);
  const bool ended = now > 1700000000 && (e.now.end == 0 || e.now.end <= now || e.next.end == 0);
  return age > 30 * 60000UL || (ended && age > 60000UL);
}

// Next channel on E1–E5 whose EPG is due, 0 if none
inline int next_epg() {
  if (!channels().loaded || !tls_room())
    return 0;
  // Logos first; never next to a download in progress
  const auto &l = logos();
  if (l.busy >= 0 && esphome::millis() - l.busy_since < 10000)
    return 0;
  for (int slot = 0; slot < LOGO_SLOTS; slot++)
    if (!l.wanted[slot].empty() && l.wanted[slot] != l.loaded[slot] && l.wanted[slot] != l.failed[slot])
      return 0;
  for (int slot = 0; slot < 5; slot++) {
    const int number = ext_channel(slot);
    if (number > 0 && find(number) != nullptr && epg_due(number))
      return number;
  }
  return 0;
}

inline int programme_permille(const Programme &programme) {
  const time_t now = ::time(nullptr);
  if (programme.end <= programme.start || now < 1700000000)
    return -1;
  return int(std::max<time_t>(0, std::min<time_t>(1000, (now - programme.start) * 1000 /
                                                              (programme.end - programme.start))));
}

inline std::string clock_of(time_t at) {
  std::tm local{};
  localtime_r(&at, &local);
  char text[8];
  snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
  return text;
}

}  // namespace iptv
