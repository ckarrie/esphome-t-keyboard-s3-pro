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
#include <mutex>
#include <string>
#include <vector>

#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "esphome/components/http_request/http_request.h"
#include "esphome/components/json/json_util.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include "media_menu.h"
#include "pngle.h"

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

inline bool parse_channels(const uint8_t *data, size_t len) {
  JsonDocument doc = esphome::json::parse_json(data, len);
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

// Reads the channel list straight into PSRAM and parses it there: as a std::string the body (tens of kB) would
// need one block of internal RAM that is often not free any more, and the allocation aborts
inline bool load_channels(esphome::http_request::HttpContainer *container, size_t max_size = 96 * 1024) {
  esphome::RAMAllocator<uint8_t> allocator;
  uint8_t *buffer = allocator.allocate(max_size);
  if (buffer == nullptr)
    return false;
  size_t used = 0;
  bool ok = true;
  uint32_t last_data = esphome::millis();
  while (used < max_size) {
    const int read = container->read(buffer + used, std::min<size_t>(1024, max_size - used));
    const auto result = esphome::http_request::http_read_loop_result(read, last_data, 5000,
                                                                    container->is_read_complete());
    if (result == esphome::http_request::HttpReadLoopResult::COMPLETE)
      break;
    if (result == esphome::http_request::HttpReadLoopResult::RETRY)
      continue;
    if (result != esphome::http_request::HttpReadLoopResult::DATA) {
      ok = false;
      break;
    }
    used += read;
    esphome::App.feed_wdt();
  }
  ok = ok && used > 0 && parse_channels(buffer, used);
  ESP_LOGD("iptv", "Channel list: %u bytes", (unsigned) used);
  allocator.deallocate(buffer, max_size);
  return ok;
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

// Index of the playing channel in the list, -1 if not there
inline int current_index() {
  const auto &items = channels().items;
  for (size_t i = 0; i < items.size(); i++)
    if (items[i].number == state().number)
      return int(i);
  return -1;
}

// Name of the channel before (-1) or after (1) the playing one in the list, wrapping around; empty if unknown
inline std::string neighbour_name(int delta) {
  const auto &items = channels().items;
  const int index = current_index();
  if (index < 0 || items.size() < 2)
    return "";
  const int n = int(items.size());
  return clean_name(items[((index + delta) % n + n) % n].name);
}

// Channel number on E1–E5: channels 1–5, while the list is open its current page of five, while paging (holding
// H2/H3) the page shown
inline int ext_channel(int slot) {
  const auto &c = channels();
  const auto &pager = media_menu::pager();
  if (!list().open && pager.screen != media_menu::SCREEN_IPTV)
    return slot < int(c.items.size()) ? c.items[slot].number : slot + 1;
  const int index = (list().open ? list().index / 5 * 5 : pager.first) + slot;
  return index < int(c.items.size()) ? c.items[index].number : 0;
}

// Requests start only with some internal RAM left (the TLS buffers are in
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

// EPG of all channels of the list, kept in the PSRAM: one player_api.php?action=get_short_epg&stream_id=…&limit=6
// per channel: {"epg_listings": [{"title": base64, "start_timestamp": "1798722000", "stop_timestamp": "…"}, …]}.
// The channels on E1–E5 come first, the others load in the background. The requests run in a task of their own on
// the second core (worker_task), over one kept-alive HTTPS connection, and parse only title and times; the main
// loop just takes over the finished list (collect).
constexpr int EPG_LIMIT = 6;

// malloc and std::string only use internal RAM (CONFIG_SPIRAM_USE_CAPS_ALLOC), so the store has its own allocator
template<class T> struct PsramAllocator {
  using value_type = T;
  PsramAllocator() = default;
  template<class U> PsramAllocator(const PsramAllocator<U> &) {}
  T *allocate(size_t n) {
    void *p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == nullptr)
      p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_8BIT);
    return static_cast<T *>(p);
  }
  void deallocate(T *p, size_t) { heap_caps_free(p); }
  template<class U> bool operator==(const PsramAllocator<U> &) const { return true; }
  template<class U> bool operator!=(const PsramAllocator<U> &) const { return false; }
};
using PsramString = std::basic_string<char, std::char_traits<char>, PsramAllocator<char>>;

struct StoredProgramme {
  PsramString title;
  time_t start = 0, end = 0;
};

struct Epg {
  std::vector<StoredProgramme, PsramAllocator<StoredProgramme>> programmes;
  uint32_t fetched_at = 0;
  bool failed = false;
};

using EpgStore = std::map<int, Epg, std::less<int>, PsramAllocator<std::pair<const int, Epg>>>;

inline EpgStore &epg() {
  static EpgStore e;
  return e;
}

// Last key press or knob turn (display_activity); background requests wait for a quiet keyboard
inline uint32_t &input_at() {
  static uint32_t at = 0;
  return at;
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

// The channel list URL with the action replaced: …&action=get_short_epg&stream_id=…&limit=6
inline std::string epg_url(const std::string &list_url, int number) {
  const Channel *channel = find(number);
  const size_t action = list_url.find("action=");
  if (channel == nullptr || channel->stream_id <= 0 || action == std::string::npos)
    return "";
  return list_url.substr(0, action) + "action=get_short_epg&stream_id=" + std::to_string(channel->stream_id) +
         "&limit=" + std::to_string(EPG_LIMIT);
}

inline void epg_failed(int number) {
  auto &e = epg()[number];
  e.failed = true;
  e.fetched_at = esphome::millis();
}

// Channel logos (stream_icon, PNG, same host as the EPG), all of them decoded once by the worker into the PSRAM at
// the size of H1 (fitted into 100x48, RGB565A8 like online_image), so a channel switch shows its logo at once
constexpr int LOGO_W = 100, LOGO_H = 48;

struct Logo {
  PsramString url;
  uint8_t *data = nullptr;
  lv_image_dsc_t dsc{};
  uint32_t fetched_at = 0;
  int status = 0;  // HTTP status of the last attempt; 200 decoded
  bool opaque = false;  // no transparent background (e.g. a white box); not usable as a watermark
};

using LogoStore = std::map<int, Logo, std::less<int>, PsramAllocator<std::pair<const int, Logo>>>;

inline LogoStore &logo_store() {
  static LogoStore l;
  return l;
}

// Counts replaced logo images, so the widget takes over the new size
inline uint32_t &logo_changes() {
  static uint32_t changes = 0;
  return changes;
}

inline const lv_image_dsc_t *logo_image(int number) {
  const auto found = logo_store().find(number);
  return found == logo_store().end() || found->second.data == nullptr ? nullptr : &found->second.dsc;
}

// Missing, another URL, or failed: missing on the server (404) after 6 hours, otherwise after a minute for the
// channel on H1 and 30 minutes for the others
inline bool logo_due(const Channel &channel, bool current) {
  if (channel.logo.empty())
    return false;
  const auto found = logo_store().find(channel.number);
  if (found == logo_store().end())
    return true;
  const Logo &logo = found->second;
  if (logo.url.size() != channel.logo.size() || memcmp(logo.url.data(), channel.logo.data(), logo.url.size()) != 0)
    return true;
  if (logo.status == 200)
    return false;
  const uint32_t age = esphome::millis() - logo.fetched_at;
  return age > (logo.status == 404 ? 6 * 3600000UL : current ? 60000UL : 30 * 60000UL);
}

// ArduinoJson documents of the worker in the PSRAM
struct PsramJsonAllocator : ArduinoJson::Allocator {
  void *allocate(size_t size) override { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void *ptr) override { heap_caps_free(ptr); }
  void *reallocate(void *ptr, size_t size) override {
    return heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
};

using Programmes = std::vector<StoredProgramme, PsramAllocator<StoredProgramme>>;

enum Job { JOB_NONE, JOB_EPG, JOB_LOGO };

// Handover between the main loop and the worker task
struct Worker {
  std::mutex mutex;
  TaskHandle_t task = nullptr;
  Job job = JOB_NONE;  // requested, JOB_NONE when idle
  int job_number = 0;
  std::string url;
  bool done = false;  // a result is waiting for collect()
  Job kind = JOB_NONE;
  int number = 0;
  int status = 0;  // HTTP status; -1 no connection, -2 not parsed
  Programmes programmes;
  uint8_t *pixels = nullptr;  // logo, PSRAM, owned by the receiver
  int width = 0, height = 0;
};

inline Worker &worker() {
  static Worker w;
  return w;
}

struct Body {
  char *data = nullptr;
  size_t size = 0;
  bool overflow = false;
};
constexpr size_t BODY_SIZE = 48 * 1024;

inline esp_err_t on_http_event(esp_http_client_event_t *event) {
  if (event->event_id != HTTP_EVENT_ON_DATA || event->user_data == nullptr)
    return ESP_OK;
  auto *body = static_cast<Body *>(event->user_data);
  const size_t n = std::min<size_t>(event->data_len, BODY_SIZE - body->size);
  memcpy(body->data + body->size, event->data, n);
  body->size += n;
  body->overflow |= n < size_t(event->data_len);
  return ESP_OK;
}

inline bool epg_parse(const Body &body, Programmes &programmes) {
  static PsramJsonAllocator allocator;
  JsonDocument filter(&allocator);
  JsonObject entry = filter["epg_listings"].add<JsonObject>();
  entry["title"] = true;
  entry["start_timestamp"] = true;
  entry["stop_timestamp"] = true;
  JsonDocument doc(&allocator);
  if (deserializeJson(doc, body.data, body.size, DeserializationOption::Filter(filter)))
    return false;
  JsonArray listings = doc["epg_listings"].as<JsonArray>();
  if (listings.isNull())
    return false;
  const time_t now = ::time(nullptr);
  for (JsonObject listing : listings) {
    StoredProgramme programme;
    programme.start = atol(listing["start_timestamp"] | "0");
    programme.end = atol(listing["stop_timestamp"] | "0");
    if (programme.end <= programme.start || (now > 1700000000 && programme.end <= now))
      continue;
    const std::string title = base64_decode(listing["title"] | "");
    programme.title.assign(title.data(), title.size());
    programmes.push_back(std::move(programme));
  }
  return true;
}

// PNG to LOGO_W x LOGO_H at most (aspect kept): every source pixel adds to the target pixels it covers, alpha
// weighted, so scaling down averages instead of dropping pixels
struct LogoDecoder {
  uint32_t *sums = nullptr;  // r·a, g·a, b·a, a, count per target pixel
  int src_w = 0, src_h = 0, w = 0, h = 0;
};

inline void logo_init(pngle_t *pngle, uint32_t w, uint32_t h) {
  auto *d = static_cast<LogoDecoder *>(pngle_get_user_data(pngle));
  d->src_w = w;
  d->src_h = h;
  const float scale = std::min(float(LOGO_W) / w, float(LOGO_H) / h);
  d->w = std::max(1, std::min(LOGO_W, int(w * scale)));
  d->h = std::max(1, std::min(LOGO_H, int(h * scale)));
  memset(d->sums, 0, LOGO_W * LOGO_H * 5 * sizeof(uint32_t));
}

inline void logo_draw(pngle_t *pngle, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t rgba[4]) {
  auto *d = static_cast<LogoDecoder *>(pngle_get_user_data(pngle));
  if (d->w == 0)
    return;
  const uint32_t a = rgba[3];
  const int x0 = x * d->w / d->src_w, x1 = std::max<int>(x0 + 1, (x + w) * d->w / d->src_w);
  const int y0 = y * d->h / d->src_h, y1 = std::max<int>(y0 + 1, (y + h) * d->h / d->src_h);
  for (int ty = y0; ty < y1 && ty < d->h; ty++)
    for (int tx = x0; tx < x1 && tx < d->w; tx++) {
      uint32_t *s = d->sums + (ty * d->w + tx) * 5;
      s[0] += rgba[0] * a;
      s[1] += rgba[1] * a;
      s[2] += rgba[2] * a;
      s[3] += a;
      s[4]++;
    }
}

// RGB565 (little endian, as LVGL draws it) followed by the alpha plane; nullptr if not decodable
inline uint8_t *logo_decode(pngle_t *pngle, LogoDecoder &d, const Body &body, int &w, int &h) {
  pngle_reset(pngle);
  pngle_set_user_data(pngle, &d);
  pngle_set_init_callback(pngle, logo_init);
  pngle_set_draw_callback(pngle, logo_draw);
  d.w = d.h = 0;
  size_t fed = 0;
  while (fed < body.size) {
    const int n = pngle_feed(pngle, body.data + fed, body.size - fed);
    if (n <= 0)
      break;
    fed += n;
  }
  pngle_reset(pngle);
  if (fed < body.size || d.w == 0)
    return nullptr;
  w = d.w;
  h = d.h;
  auto *out = static_cast<uint8_t *>(heap_caps_malloc(w * h * 3, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (out == nullptr)
    return nullptr;
  for (int i = 0; i < w * h; i++) {
    const uint32_t *s = d.sums + i * 5;
    uint8_t r = 0, g = 0, b = 0;
    if (s[3] > 0) {
      r = s[0] / s[3];
      g = s[1] / s[3];
      b = s[2] / s[3];
    }
    const uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    out[i * 2] = c & 0xFF;
    out[i * 2 + 1] = c >> 8;
    out[w * h * 2 + i] = s[4] > 0 ? s[3] / s[4] : 0;
  }
  return out;
}

// Second core: one request at a time over a connection that stays open (the server keeps it alive) and is closed
// after 20 s without requests
inline void worker_task(void *) {
  auto &w = worker();
  Body body;
  body.data = static_cast<char *>(heap_caps_malloc(BODY_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  LogoDecoder decoder;
  decoder.sums = static_cast<uint32_t *>(
      heap_caps_malloc(LOGO_W * LOGO_H * 5 * sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  // pngle_t holds a 32 kB inflate window; online_image puts it into the PSRAM the same way
  auto *pngle = static_cast<pngle_t *>(heap_caps_calloc(1, PNGLE_T_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (pngle != nullptr)
    pngle_reset(pngle);
  esp_http_client_handle_t client = nullptr;
  for (;;) {
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20000)) == 0) {
      if (client != nullptr) {
        esp_http_client_cleanup(client);
        client = nullptr;
      }
      continue;
    }
    std::string url;
    int number;
    Job job;
    {
      std::lock_guard<std::mutex> lock(w.mutex);
      url = w.url;
      number = w.job_number;
      job = w.job;
    }
    int status = -1;
    // A connection the server closed meanwhile fails once; the second attempt opens a new one
    for (int attempt = 0; attempt < 2 && status < 0 && body.data != nullptr; attempt++) {
      body.size = 0;
      body.overflow = false;
      if (client == nullptr) {
        esp_http_client_config_t config = {};
        config.url = url.c_str();
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.timeout_ms = 8000;
        config.event_handler = on_http_event;
        config.user_data = &body;
        config.disable_auto_redirect = true;
        client = esp_http_client_init(&config);
      } else {
        esp_http_client_set_url(client, url.c_str());
      }
      if (client != nullptr && esp_http_client_perform(client) == ESP_OK) {
        status = esp_http_client_get_status_code(client);
      } else if (client != nullptr) {
        esp_http_client_cleanup(client);
        client = nullptr;
      }
    }
    Programmes programmes;
    uint8_t *pixels = nullptr;
    int width = 0, height = 0;
    if (status == 200 && job == JOB_EPG && (body.overflow || !epg_parse(body, programmes)))
      status = -2;
    if (status == 200 && job == JOB_LOGO &&
        (body.overflow || pngle == nullptr || decoder.sums == nullptr ||
         (pixels = logo_decode(pngle, decoder, body, width, height)) == nullptr))
      status = -2;
    std::lock_guard<std::mutex> lock(w.mutex);
    w.kind = job;
    w.number = number;
    w.status = status;
    w.programmes = std::move(programmes);
    w.pixels = pixels;
    w.width = width;
    w.height = height;
    w.done = true;
    w.job = JOB_NONE;
  }
}

// Main loop: whether a request is in flight or its result waiting
inline bool worker_busy() {
  auto &w = worker();
  std::lock_guard<std::mutex> lock(w.mutex);
  return w.job != JOB_NONE || w.done;
}

inline bool worker_start(Job job, int number, const std::string &url) {
  auto &w = worker();
  // Core 0 at low priority: a TLS handshake takes the CPU for seconds and must not stall the main loop (and the
  // display flush) on core 1
  if (w.task == nullptr &&
      xTaskCreatePinnedToCoreWithCaps(worker_task, "iptv_worker", 12 * 1024, nullptr, 1, &w.task, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    w.task = nullptr;
    ESP_LOGW("iptv", "Worker task not started");
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(w.mutex);
    w.job = job;
    w.job_number = number;
    w.url = url;
  }
  xTaskNotifyGive(w.task);
  return true;
}

struct Collected {
  Job kind = JOB_NONE;
  int number = 0;
};

// Main loop: takes over a finished request
inline Collected collect() {
  auto &w = worker();
  Collected done;
  int status, width, height;
  Programmes programmes;
  uint8_t *pixels;
  std::string url;
  {
    std::lock_guard<std::mutex> lock(w.mutex);
    if (!w.done)
      return done;
    w.done = false;
    done.kind = w.kind;
    done.number = w.number;
    status = w.status;
    programmes = std::move(w.programmes);
    pixels = w.pixels;
    w.pixels = nullptr;
    width = w.width;
    height = w.height;
    url = w.url;
  }
  if (done.kind == JOB_LOGO) {
    Logo &logo = logo_store()[done.number];
    logo.url.assign(url.data(), url.size());
    logo.status = status;
    logo.fetched_at = esphome::millis();
    if (status != 200) {
      ESP_LOGW("iptv", "Logo of %d failed (%d)", done.number, status);
      return done;
    }
    // The widget points at dsc; the old pixels go only after dsc has the new ones
    uint8_t *old = logo.data;
    logo.dsc = {};
    logo.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    logo.dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
    logo.dsc.header.w = width;
    logo.dsc.header.h = height;
    logo.dsc.header.stride = width * 2;
    logo.dsc.data_size = width * height * 3;
    logo.dsc.data = pixels;
    logo.data = pixels;
    // Opaque if all four corners are (the alpha plane follows the colours)
    const uint8_t *alpha = pixels + width * height * 2;
    logo.opaque = alpha[0] >= 200 && alpha[width - 1] >= 200 && alpha[(height - 1) * width] >= 200 &&
                  alpha[width * height - 1] >= 200;
    heap_caps_free(old);
    logo_changes()++;
    ESP_LOGD("iptv", "Logo %d: %dx%d", done.number, width, height);
    return done;
  }
  if (status != 200) {
    ESP_LOGW("iptv", "EPG of %d failed (%d)", done.number, status);
    epg_failed(done.number);
    return done;
  }
  Epg e;
  e.programmes = std::move(programmes);
  // Channels without EPG: ask again like after a failure
  e.failed = e.programmes.empty();
  e.fetched_at = esphome::millis();
  ESP_LOGD("iptv", "EPG %d: %u programmes, %s", done.number, unsigned(e.programmes.size()),
           e.programmes.empty() ? "" : e.programmes.front().title.c_str());
  epg()[done.number] = std::move(e);
  return done;
}

// A programme as shown (internal RAM, short-lived)
struct Programme {
  std::string title;
  time_t start = 0, end = 0;
};

struct Current {
  Programme now, next;
};

// Now and next of a channel at this moment
inline Current current_epg(int number) {
  const auto found = epg().find(number);
  if (found == epg().end())
    return {};
  const auto &programmes = found->second.programmes;
  const time_t now = ::time(nullptr);
  size_t first = 0;
  while (first < programmes.size() && programmes[first].end <= now)
    first++;
  Current current;
  auto copy = [](const StoredProgramme &from, Programme &to) {
    to.title.assign(from.title.data(), from.title.size());
    to.start = from.start;
    to.end = from.end;
  };
  if (first < programmes.size() && programmes[first].start <= now + 60)
    copy(programmes[first], current.now);
  if (first + 1 < programmes.size())
    copy(programmes[first + 1], current.next);
  return current;
}

// A request is due without EPG, once no next programme is known, after 2 hours, or after a failure (2 minutes
// for a channel on E1–E5, otherwise 30 minutes)
inline bool epg_due(int number, bool shown) {
  const auto found = epg().find(number);
  if (found == epg().end())
    return true;
  const Epg &e = found->second;
  const uint32_t age = esphome::millis() - e.fetched_at;
  if (e.failed)
    return age > (shown ? 2 : 30) * 60000UL;
  if (age > 2 * 3600000UL)
    return true;
  const time_t now = ::time(nullptr);
  if (now < 1700000000)
    return false;
  size_t left = 0;
  for (const auto &programme : e.programmes)
    if (programme.end > now)
      left++;
  return left < 2 && age > 60000UL;
}

inline bool start_epg(int number, const std::string &list_url) {
  const std::string url = epg_url(list_url, number);
  if (!url.empty())
    return worker_start(JOB_EPG, number, url);
  epg_failed(number);
  return false;
}

// Hands the worker its next request, most visible first: logo and EPG of the channel on H1, the EPG on E1–E5
// (shown), then the EPG and logos of all other channels in the background, one per second
inline void start_next(bool shown, const std::string &list_url) {
  if (worker_busy() || !channels().loaded || !tls_room())
    return;
  const auto &tv = state();
  const Channel *current = tv.live ? find(tv.number) : nullptr;
  if (current != nullptr && logo_due(*current, true)) {
    worker_start(JOB_LOGO, current->number, current->logo);
    return;
  }
  if (current != nullptr && tv.epg.empty() && epg_due(current->number, true)) {
    start_epg(current->number, list_url);
    return;
  }
  if (shown)
    for (int slot = 0; slot < 5; slot++) {
      const int number = ext_channel(slot);
      if (number > 0 && find(number) != nullptr && epg_due(number, true)) {
        start_epg(number, list_url);
        return;
      }
    }
  static uint32_t background_at = 0;
  const uint32_t now = esphome::millis();
  if (now - background_at < 1000)
    return;
  for (const auto &channel : channels().items)
    if (epg_due(channel.number, false)) {
      background_at = now;
      start_epg(channel.number, list_url);
      return;
    }
  for (const auto &channel : channels().items)
    if (logo_due(channel, false)) {
      background_at = now;
      worker_start(JOB_LOGO, channel.number, channel.logo);
      return;
    }
}

// Dimmed logo behind the programme of an extension tile (E1–E5); number 0 hides it
inline void set_watermark(int slot, lv_obj_t *tile, int number) {
  static lv_obj_t *images[5] = {};
  static const lv_image_dsc_t *shown[5] = {};
  static uint32_t shown_changes[5] = {};
  if (slot < 0 || slot >= 5)
    return;
  const auto found = logo_store().find(number);
  const lv_image_dsc_t *src =
      number > 0 && found != logo_store().end() && found->second.data != nullptr && !found->second.opaque
          ? &found->second.dsc
          : nullptr;
  lv_obj_t *&image = images[slot];
  if (image == nullptr) {
    if (src == nullptr)
      return;
    image = lv_image_create(tile);
    lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(image, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_image_opa(image, 70, LV_PART_MAIN);
    // Behind the labels
    lv_obj_move_to_index(image, 0);
  }
  if (src != nullptr && (src != shown[slot] || shown_changes[slot] != logo_changes())) {
    lv_image_set_src(image, src);
    shown[slot] = src;
    shown_changes[slot] = logo_changes();
  }
  if (lv_obj_has_flag(image, LV_OBJ_FLAG_HIDDEN) == (src != nullptr))
    lv_obj_set_flag(image, LV_OBJ_FLAG_HIDDEN, src == nullptr);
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
