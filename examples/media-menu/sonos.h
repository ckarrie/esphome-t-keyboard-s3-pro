// Sonos control for media-menu.yaml over the local UPnP API of the speakers (SOAP over HTTP, port 1400).
//
// SSDP finds one speaker; its zone group state lists all rooms with their group coordinator. Playback commands
// go to the coordinator of the selected room's group, the volume is the group volume. The requests wait in a
// queue here; the YAML script sonos_send sends the first one with http_request and passes the answer to
// handle_response(). This file keeps the state; the YAML draws it.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include <fcntl.h>
#include <lwip/inet.h>
#include <lwip/sockets.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace sonos {

constexpr const char *TAG = "sonos";

enum Purpose : uint8_t {
  TOPOLOGY,
  TRANSPORT_INFO,
  POSITION_INFO,
  MEDIA_INFO,
  TRANSPORT_SETTINGS,
  MUTE,
  FAVOURITES,
  VOLUME,
  COMMAND,
};

enum ListMode : uint8_t { LIST_NONE, LIST_ROOMS, LIST_FAVOURITES };

struct Request {
  Purpose purpose;
  std::string url;
  std::string action;  // SOAPACTION header
  std::string body;
  uint32_t timeout_ms;
  bool started;
  int volume_adjustment;  // VOLUME only; grows while the request waits
};

struct Room {
  std::string name;
  std::string ip;
  std::string coordinator_ip;
  std::string coordinator_uuid;
  int group_size;
};

struct Favourite {
  std::string title;
  std::string uri;
  std::string metadata;
  std::string logo;  // station logo or cover (absolute URL); empty when unknown
  bool container;
};

// Selected room, kept in flash. The address is refreshed by a new search when the room stops answering.
struct Saved {
  char name[40];
  char ip[16];
};

struct State {
  Saved saved{};
  std::string coordinator_ip;
  std::string coordinator_uuid;
  int group_size = 1;

  std::string transport;  // PLAYING, PAUSED_PLAYBACK, STOPPED, TRANSITIONING, ...
  std::string title;   // shown: song, track or station name
  std::string artist;  // shown: artist or station name
  // Raw values of the last polls; compose() turns them into title and artist
  std::string track_title;
  std::string track_artist;
  std::string track_stream;
  std::string track_uri;
  std::string media_uri;
  std::string media_title;
  bool media_broadcast = false;
  std::string track_art;  // cover or station logo Sonos reports (absolute URL)
  std::string media_art;
  bool radio = false;
  // Last source started from the keyboard; its name and logo replace stream addresses
  std::string started_uri;
  std::string started_name;
  std::string started_logo;
  // Extension module only: play mode, group mute and the playing position for seeking
  std::string play_mode;  // NORMAL, REPEAT_ALL, REPEAT_ONE, SHUFFLE_NOREPEAT, SHUFFLE, SHUFFLE_REPEAT_ONE
  int muted = -1;         // -1 = unknown
  int position_s = -1;
  int duration_s = 0;     // 0: not seekable (radio)
  uint32_t position_at = 0;
  int volume = -1;
  uint32_t volume_shown_at = 0;
  int failures = 0;
  bool reachable = true;

  ListMode list = LIST_NONE;
  bool list_loaded = false;
  int list_index = 0;
  bool list_moved = false;  // the user scrolled; a late list update keeps the cursor
  std::string list_message;
  std::vector<Room> rooms;
  std::vector<Favourite> favourites;

  std::deque<Request> queue;
  bool topology_pending = false;

  // SSDP search; it finds the room list (rooms) or refreshes the address of the selected room (refresh)
  int ssdp_socket = -1;
  uint32_t ssdp_until = 0;
  bool search_for_list = false;

  uint32_t changes = 0;  // bumped whenever something visible changed
};

inline State &state() {
  static State instance;
  return instance;
}

inline void changed() { state().changes++; }

// --- Saved room ---

inline esphome::ESPPreferenceObject &saved_preference() {
  static esphome::ESPPreferenceObject preference =
      esphome::global_preferences->make_preference<Saved>(0x534F4E4F, true);
  return preference;
}

inline void load_saved() {
  static bool loaded = false;
  if (loaded)
    return;
  loaded = true;
  Saved saved{};
  if (saved_preference().load(&saved)) {
    saved.name[sizeof(saved.name) - 1] = '\0';
    saved.ip[sizeof(saved.ip) - 1] = '\0';
    state().saved = saved;
  }
}

inline bool has_room() {
  load_saved();
  return state().saved.ip[0] != '\0';
}

inline void copy_text(char *out, size_t size, const std::string &text) {
  size_t length = std::min(text.size(), size - 1);
  // Do not cut a UTF-8 sequence
  if (length < text.size())
    while (length > 0 && (text[length] & 0xC0) == 0x80)
      length--;
  memcpy(out, text.data(), length);
  out[length] = '\0';
}

// --- XML ---

inline void append_utf8(std::string &out, uint32_t code) {
  if (code < 0x80) {
    out += char(code);
  } else if (code < 0x800) {
    out += char(0xC0 | (code >> 6));
    out += char(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    out += char(0xE0 | (code >> 12));
    out += char(0x80 | ((code >> 6) & 0x3F));
    out += char(0x80 | (code & 0x3F));
  } else {
    out += char(0xF0 | (code >> 18));
    out += char(0x80 | ((code >> 12) & 0x3F));
    out += char(0x80 | ((code >> 6) & 0x3F));
    out += char(0x80 | (code & 0x3F));
  }
}

inline std::string unescape(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] != '&') {
      out += text[i];
      continue;
    }
    const size_t end = text.find(';', i);
    if (end == std::string::npos || end - i > 10) {
      out += text[i];
      continue;
    }
    const std::string entity = text.substr(i + 1, end - i - 1);
    if (entity == "lt")
      out += '<';
    else if (entity == "gt")
      out += '>';
    else if (entity == "amp")
      out += '&';
    else if (entity == "quot")
      out += '"';
    else if (entity == "apos")
      out += '\'';
    else if (entity.size() > 1 && entity[0] == '#')
      append_utf8(out, entity[1] == 'x' ? strtoul(entity.c_str() + 2, nullptr, 16) : strtoul(entity.c_str() + 1, nullptr, 10));
    else
      out += text.substr(i, end - i + 1);
    i = end;
  }
  return out;
}

inline std::string escape(const std::string &text) {
  std::string out;
  out.reserve(text.size() + text.size() / 4);
  for (char c : text) {
    switch (c) {
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '&':
        out += "&amp;";
        break;
      case '"':
        out += "&quot;";
        break;
      default:
        out += c;
    }
  }
  return out;
}

// Text of the first <tag ...>text</tag> at or after from, still escaped; empty when missing
inline std::string element(const std::string &xml, const char *tag, size_t from = 0, size_t *end = nullptr) {
  const std::string open = std::string("<") + tag;
  const std::string close = std::string("</") + tag + ">";
  size_t start = from;
  while ((start = xml.find(open, start)) != std::string::npos) {
    const char next = start + open.size() < xml.size() ? xml[start + open.size()] : '\0';
    if (next == '>' || next == ' ' || next == '/')
      break;
    start += open.size();
  }
  if (start == std::string::npos)
    return "";
  const size_t content = xml.find('>', start);
  if (content == std::string::npos)
    return "";
  if (xml[content - 1] == '/') {
    if (end != nullptr)
      *end = content + 1;
    return "";
  }
  const size_t stop = xml.find(close, content);
  if (stop == std::string::npos)
    return "";
  if (end != nullptr)
    *end = stop + close.size();
  return xml.substr(content + 1, stop - content - 1);
}

// Value of name="..." in the start tag beginning at tag_start, still escaped
inline std::string attribute(const std::string &xml, size_t tag_start, const char *name) {
  const size_t tag_end = xml.find('>', tag_start);
  const std::string key = std::string(" ") + name + "=\"";
  const size_t found = xml.find(key, tag_start);
  if (found == std::string::npos || found > tag_end)
    return "";
  const size_t value = found + key.size();
  const size_t quote = xml.find('"', value);
  if (quote == std::string::npos)
    return "";
  return xml.substr(value, quote - value);
}

// Cover addresses from Sonos are often relative to the speaker ("/getaa?s=1&u=...")
inline std::string art_url(const std::string &uri) {
  if (uri.empty())
    return "";
  if (uri[0] == '/')
    return std::string("http://") + state().saved.ip + ":1400" + uri;
  return uri.rfind("http", 0) == 0 ? uri : "";
}

// --- Requests ---

struct Service {
  const char *name;
  const char *path;
};
constexpr Service AV_TRANSPORT{"AVTransport", "/MediaRenderer/AVTransport/Control"};
constexpr Service GROUP_RENDERING{"GroupRenderingControl", "/MediaRenderer/GroupRenderingControl/Control"};
constexpr Service CONTENT_DIRECTORY{"ContentDirectory", "/MediaServer/ContentDirectory/Control"};
constexpr Service ZONE_GROUP_TOPOLOGY{"ZoneGroupTopology", "/ZoneGroupTopology/Control"};

inline Request make_request(Purpose purpose, const std::string &ip, const Service &service, const char *action,
                            const std::string &arguments, uint32_t timeout_ms = 2000) {
  Request request{};
  request.purpose = purpose;
  request.url = "http://" + ip + ":1400" + service.path;
  request.action = std::string("\"urn:schemas-upnp-org:service:") + service.name + ":1#" + action + "\"";
  request.body = std::string(
                     "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
                     "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                     "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:") +
                 action + " xmlns:u=\"urn:schemas-upnp-org:service:" + service.name + ":1\">" + arguments + "</u:" +
                 action + "></s:Body></s:Envelope>";
  request.timeout_ms = timeout_ms;
  return request;
}

inline void enqueue(Request &&request) {
  // A queue that does not drain (speaker gone) must not grow without bounds
  if (state().queue.size() >= 12) {
    ESP_LOGW(TAG, "Request queue full, dropping a request");
    return;
  }
  state().queue.push_back(std::move(request));
}

inline std::string command_ip() {
  return state().coordinator_ip.empty() ? std::string(state().saved.ip) : state().coordinator_ip;
}

inline bool pending(Purpose purpose) {
  for (const auto &request : state().queue)
    if (request.purpose == purpose)
      return true;
  return false;
}

inline void request_topology(const std::string &ip) {
  if (state().topology_pending)
    return;
  state().topology_pending = true;
  enqueue(make_request(TOPOLOGY, ip, ZONE_GROUP_TOPOLOGY, "GetZoneGroupState", "", 3000));
}

// Playback state and title; skipped while the last poll still waits in the queue.
// modes: also play mode and mute, which only the extension module shows.
inline void request_status(bool modes = false) {
  if (!has_room() || pending(TRANSPORT_INFO) || pending(POSITION_INFO) || pending(MEDIA_INFO))
    return;
  const std::string ip = command_ip();
  enqueue(make_request(TRANSPORT_INFO, ip, AV_TRANSPORT, "GetTransportInfo", "<InstanceID>0</InstanceID>"));
  enqueue(make_request(MEDIA_INFO, ip, AV_TRANSPORT, "GetMediaInfo", "<InstanceID>0</InstanceID>"));
  enqueue(make_request(POSITION_INFO, ip, AV_TRANSPORT, "GetPositionInfo", "<InstanceID>0</InstanceID>"));
  if (modes && !pending(TRANSPORT_SETTINGS) && !pending(MUTE)) {
    enqueue(make_request(TRANSPORT_SETTINGS, ip, AV_TRANSPORT, "GetTransportSettings", "<InstanceID>0</InstanceID>"));
    enqueue(make_request(MUTE, ip, GROUP_RENDERING, "GetGroupMute", "<InstanceID>0</InstanceID>"));
  }
}

inline void command(const char *action, const std::string &arguments = "") {
  if (!has_room())
    return;
  enqueue(make_request(COMMAND, command_ip(), AV_TRANSPORT, action, "<InstanceID>0</InstanceID>" + arguments));
}

inline void play() { command("Play", "<Speed>1</Speed>"); }
inline void pause() { command("Pause"); }
inline void next() { command("Next"); }
inline void previous() { command("Previous"); }
inline bool playing() { return state().transport == "PLAYING" || state().transport == "TRANSITIONING"; }

inline void toggle_play() {
  if (playing()) {
    pause();
    state().transport = "PAUSED_PLAYBACK";
  } else {
    play();
    state().transport = "PLAYING";
  }
  changed();
}

// --- Extension module: play mode, mute, seeking ---

inline bool shuffle() { return state().play_mode.rfind("SHUFFLE", 0) == 0; }

// 0 = off, 1 = all, 2 = one track
inline int repeat() {
  const std::string &mode = state().play_mode;
  if (mode == "REPEAT_ALL" || mode == "SHUFFLE")
    return 1;
  if (mode == "REPEAT_ONE" || mode == "SHUFFLE_REPEAT_ONE")
    return 2;
  return 0;
}

inline void set_play_mode(bool shuffle, int repeat) {
  static const char *const MODES[2][3] = {{"NORMAL", "REPEAT_ALL", "REPEAT_ONE"},
                                          {"SHUFFLE_NOREPEAT", "SHUFFLE", "SHUFFLE_REPEAT_ONE"}};
  const char *mode = MODES[shuffle][repeat];
  command("SetPlayMode", std::string("<NewPlayMode>") + mode + "</NewPlayMode>");
  state().play_mode = mode;
  changed();
}

inline void toggle_shuffle() { set_play_mode(!shuffle(), repeat()); }
inline void cycle_repeat() { set_play_mode(shuffle(), (repeat() + 1) % 3); }

inline void toggle_mute() {
  if (!has_room())
    return;
  const bool mute = state().muted != 1;
  enqueue(make_request(COMMAND, command_ip(), GROUP_RENDERING, "SetGroupMute",
                       std::string("<InstanceID>0</InstanceID><DesiredMute>") + (mute ? "1" : "0") +
                           "</DesiredMute>"));
  state().muted = mute;
  state().volume_shown_at = esphome::millis();
  changed();
}

inline bool seekable() { return state().duration_s > 0 && state().position_s >= 0; }

// Sonos only seeks to an absolute position, so the step starts from the position of the last poll
inline void seek(int seconds) {
  auto &s = state();
  if (!seekable())
    return;
  int position = s.position_s;
  if (playing())
    position += (esphome::millis() - s.position_at) / 1000;
  position = std::max(0, std::min(position + seconds, s.duration_s - 1));
  char target[16];
  snprintf(target, sizeof(target), "%d:%02d:%02d", position / 3600, position / 60 % 60, position % 60);
  command("Seek", std::string("<Unit>REL_TIME</Unit><Target>") + target + "</Target>");
  s.position_s = position;
  s.position_at = esphome::millis();
}

inline int parse_time(const std::string &text) {
  int hours = 0, minutes = 0, seconds = 0;
  if (sscanf(text.c_str(), "%d:%d:%d", &hours, &minutes, &seconds) != 3)
    return -1;
  return hours * 3600 + minutes * 60 + seconds;
}

inline std::string volume_arguments(int adjustment) {
  return "<InstanceID>0</InstanceID><Adjustment>" + std::to_string(adjustment) + "</Adjustment>";
}

// Knob steps add up in the waiting request, so fast turning sends few requests
inline void change_volume(int adjustment) {
  if (!has_room())
    return;
  for (auto &request : state().queue) {
    if (request.purpose == VOLUME && !request.started) {
      request.volume_adjustment += adjustment;
      request.body = make_request(VOLUME, command_ip(), GROUP_RENDERING, "SetRelativeGroupVolume",
                                  volume_arguments(request.volume_adjustment))
                         .body;
      return;
    }
  }
  Request request = make_request(VOLUME, command_ip(), GROUP_RENDERING, "SetRelativeGroupVolume",
                                 volume_arguments(adjustment));
  request.volume_adjustment = adjustment;
  enqueue(std::move(request));
}

inline bool volume_visible() {
  return state().volume >= 0 && esphome::millis() - state().volume_shown_at < 2000;
}

// --- Lists ---

inline void close_list() {
  if (state().list == LIST_NONE)
    return;
  state().list = LIST_NONE;
  state().list_loaded = false;
  state().list_message.clear();
  changed();
}

inline int list_size() {
  if (!state().list_loaded)
    return 0;
  return state().list == LIST_ROOMS ? state().rooms.size() : state().favourites.size();
}

inline void move_list(int delta) {
  const int count = list_size();
  if (count == 0)
    return;
  state().list_index = ((state().list_index + delta) % count + count) % count;
  state().list_moved = true;
  changed();
}

// Internet radio streams from the YAML (add_station), listed before the Sonos favourites
inline std::vector<Favourite> &stations() {
  static std::vector<Favourite> list;
  return list;
}

// url: plain MP3/AAC stream (http:// works best). Sonos plays it as a radio station without the app.
// logo: optional PNG/JPEG address (http:// is fastest), shown behind the title while selected or playing.
inline void add_station(const std::string &title, const std::string &url, const std::string &logo = "") {
  const size_t scheme = url.find("://");
  Favourite station;
  station.title = title;
  station.logo = logo;
  station.uri = "x-rincon-mp3radio://" + (scheme == std::string::npos ? url : url.substr(scheme + 3));
  station.metadata = "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
                     "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" "
                     "xmlns:r=\"urn:schemas-rinconnetworks-com:metadata-1-0/\" "
                     "xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\">"
                     "<item id=\"R:0/0/0\" parentID=\"R:0/0\" restricted=\"true\"><dc:title>" +
                     escape(title) +
                     "</dc:title><upnp:class>object.item.audioItem.audioBroadcast</upnp:class>"
                     "<desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">"
                     "SA_RINCON65031_</desc></item></DIDL-Lite>";
  station.container = false;
  stations().push_back(std::move(station));
}

int current_source_index();

// Sources: the stations right away, the playable Sonos favourites follow once loaded
inline void open_favourites() {
  if (!has_room())
    return;
  auto &s = state();
  s.list = LIST_FAVOURITES;
  s.favourites = stations();
  s.list_loaded = !s.favourites.empty();
  s.list_message = s.list_loaded ? "" : "Lade Quellen ...";
  s.list_moved = false;
  s.list_index = std::max(0, current_source_index());
  enqueue(make_request(FAVOURITES, s.saved.ip, CONTENT_DIRECTORY, "Browse",
                       "<ObjectID>FV:2</ObjectID><BrowseFlag>BrowseDirectChildren</BrowseFlag>"
                       "<Filter>dc:title,res,upnp:class,r:resMD,upnp:albumArtURI</Filter><StartingIndex>0</StartingIndex>"
                       "<RequestedCount>40</RequestedCount><SortCriteria></SortCriteria>",
                       5000));
  changed();
}

// --- SSDP search ---

inline void stop_search() {
  if (state().ssdp_socket >= 0) {
    lwip_close(state().ssdp_socket);
    state().ssdp_socket = -1;
  }
}

inline bool start_search(bool for_list) {
  auto &s = state();
  s.search_for_list = s.search_for_list || for_list;
  if (s.ssdp_socket >= 0)
    return true;
  const int fd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) {
    ESP_LOGW(TAG, "Cannot create the SSDP socket");
    return false;
  }
  lwip_fcntl(fd, F_SETFL, lwip_fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  const uint8_t ttl = 2;
  lwip_setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
  static const char SEARCH[] =
      "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\n"
      "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n\r\n";
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(1900);
  to.sin_addr.s_addr = inet_addr("239.255.255.250");
  // UDP may get lost; a second message costs nothing
  for (int i = 0; i < 2; i++)
    lwip_sendto(fd, SEARCH, sizeof(SEARCH) - 1, 0, reinterpret_cast<sockaddr *>(&to), sizeof(to));
  s.ssdp_socket = fd;
  s.ssdp_until = esphome::millis() + 3000;
  ESP_LOGD(TAG, "Searching speakers");
  return true;
}

// Ends the search at the first answer: every speaker knows all rooms
inline void poll_search() {
  auto &s = state();
  if (s.ssdp_socket < 0)
    return;
  char buffer[512];
  sockaddr_in from{};
  socklen_t length = sizeof(from);
  const int received =
      lwip_recvfrom(s.ssdp_socket, buffer, sizeof(buffer) - 1, 0, reinterpret_cast<sockaddr *>(&from), &length);
  if (received > 0) {
    buffer[received] = '\0';
    if (strstr(buffer, "ZonePlayer") != nullptr || strstr(buffer, "Sonos") != nullptr) {
      char ip[16];
      inet_ntoa_r(from.sin_addr, ip, sizeof(ip));
      ESP_LOGD(TAG, "Speaker found at %s", ip);
      stop_search();
      request_topology(ip);
      return;
    }
  }
  if (int32_t(esphome::millis() - s.ssdp_until) >= 0) {
    stop_search();
    ESP_LOGW(TAG, "No speaker answered the search");
    if (s.search_for_list && s.list == LIST_ROOMS) {
      s.list_message = "Kein Sonos gefunden";
      changed();
    }
    s.search_for_list = false;
  }
}

inline void open_rooms() {
  auto &s = state();
  s.list = LIST_ROOMS;
  s.list_loaded = false;
  s.list_message = "Suche Sonos ...";
  s.rooms.clear();
  start_search(true);
  changed();
}

// --- Selecting ---

// Forgets the saved room; the Sonos view then searches the speakers again.
inline void forget_room() {
  load_saved();
  auto &s = state();
  s.saved = Saved{};
  saved_preference().save(&s.saved);
  s.coordinator_ip.clear();
  s.coordinator_uuid.clear();
  s.group_size = 0;
  s.transport.clear();
  s.title.clear();
  s.artist.clear();
  changed();
}

inline void select_room(const Room &room) {
  auto &s = state();
  copy_text(s.saved.name, sizeof(s.saved.name), room.name);
  copy_text(s.saved.ip, sizeof(s.saved.ip), room.ip);
  saved_preference().save(&s.saved);
  s.coordinator_ip = room.coordinator_ip;
  s.coordinator_uuid = room.coordinator_uuid;
  s.group_size = room.group_size;
  s.transport.clear();
  s.title.clear();
  s.artist.clear();
  s.failures = 0;
  s.reachable = true;
  ESP_LOGI(TAG, "Room %s (%s), coordinator %s", room.name.c_str(), room.ip.c_str(), room.coordinator_ip.c_str());
  changed();
}

// Plays the favourite; returns false with a message for entries the local API cannot play
inline bool play_favourite(const Favourite &favourite) {
  auto &s = state();
  if (favourite.uri.empty()) {
    s.list_message = "Nur in der Sonos-App";
    changed();
    return false;
  }
  const std::string ip = command_ip();
  const std::string metadata = escape(favourite.metadata);
  if (favourite.container) {
    // Playlists and albums go through the queue of the group coordinator
    enqueue(make_request(COMMAND, ip, AV_TRANSPORT, "RemoveAllTracksFromQueue", "<InstanceID>0</InstanceID>"));
    enqueue(make_request(COMMAND, ip, AV_TRANSPORT, "AddURIToQueue",
                         "<InstanceID>0</InstanceID><EnqueuedURI>" + escape(favourite.uri) +
                             "</EnqueuedURI><EnqueuedURIMetaData>" + metadata +
                             "</EnqueuedURIMetaData><DesiredFirstTrackNumberEnqueued>0"
                             "</DesiredFirstTrackNumberEnqueued><EnqueueAsNext>0</EnqueueAsNext>",
                         5000));
    enqueue(make_request(COMMAND, ip, AV_TRANSPORT, "SetAVTransportURI",
                         "<InstanceID>0</InstanceID><CurrentURI>x-rincon-queue:" + s.coordinator_uuid +
                             "#0</CurrentURI><CurrentURIMetaData></CurrentURIMetaData>"));
  } else {
    enqueue(make_request(COMMAND, ip, AV_TRANSPORT, "SetAVTransportURI",
                         "<InstanceID>0</InstanceID><CurrentURI>" + escape(favourite.uri) +
                             "</CurrentURI><CurrentURIMetaData>" + metadata + "</CurrentURIMetaData>"));
  }
  play();
  s.started_uri = favourite.container ? "" : favourite.uri;
  s.started_name = favourite.title;
  s.started_logo = favourite.logo;
  ESP_LOGI(TAG, "Playing favourite %s", favourite.title.c_str());
  return true;
}

// Applies the entry under the cursor; returns true when the list is done
inline bool choose() {
  auto &s = state();
  if (!s.list_loaded || list_size() == 0)
    return true;
  if (s.list == LIST_ROOMS) {
    select_room(s.rooms[s.list_index]);
    request_status();
    return true;
  }
  return play_favourite(s.favourites[s.list_index]);
}

// --- Responses ---

inline void parse_topology(const std::string &body) {
  auto &s = state();
  const std::string xml = unescape(element(body, "ZoneGroupState"));
  std::vector<Room> rooms;
  size_t position = 0;
  while ((position = xml.find("<ZoneGroup ", position)) != std::string::npos) {
    size_t group_end = xml.find("</ZoneGroup>", position);
    if (group_end == std::string::npos)
      group_end = xml.size();
    const std::string coordinator_uuid = attribute(xml, position, "Coordinator");
    std::vector<Room> members;
    std::string coordinator_ip;
    size_t member = position;
    while ((member = xml.find("<ZoneGroupMember ", member)) != std::string::npos && member < group_end) {
      const std::string location = attribute(xml, member, "Location");
      const size_t host = location.find("://");
      const size_t port = location.find(':', host + 3);
      const std::string ip = host == std::string::npos || port == std::string::npos
                                 ? ""
                                 : location.substr(host + 3, port - host - 3);
      if (attribute(xml, member, "UUID") == coordinator_uuid)
        coordinator_ip = ip;
      // Surrounds, subs and bridges are invisible
      if (attribute(xml, member, "Invisible") != "1" && !ip.empty())
        members.push_back({unescape(attribute(xml, member, "ZoneName")), ip, "", coordinator_uuid, 0});
      member += 17;
    }
    for (auto &room : members) {
      room.coordinator_ip = coordinator_ip.empty() ? room.ip : coordinator_ip;
      room.group_size = members.size();
      rooms.push_back(room);
    }
    position = group_end;
  }
  std::sort(rooms.begin(), rooms.end(), [](const Room &a, const Room &b) { return a.name < b.name; });
  ESP_LOGD(TAG, "Topology: %u rooms", (unsigned) rooms.size());

  // The selected room: new group coordinator or new address
  bool found = false;
  for (const auto &room : rooms) {
    if (room.name != s.saved.name)
      continue;
    found = true;
    if (room.ip != s.saved.ip) {
      copy_text(s.saved.ip, sizeof(s.saved.ip), room.ip);
      saved_preference().save(&s.saved);
      ESP_LOGI(TAG, "Room %s moved to %s", room.name.c_str(), room.ip.c_str());
    }
    s.coordinator_ip = room.coordinator_ip;
    s.coordinator_uuid = room.coordinator_uuid;
    s.group_size = room.group_size;
    s.failures = 0;
    s.reachable = true;
  }
  if (!found && s.saved.name[0] != '\0' && !rooms.empty())
    ESP_LOGW(TAG, "Room %s not found", s.saved.name);

  if (s.list == LIST_ROOMS) {
    s.rooms = std::move(rooms);
    s.list_loaded = !s.rooms.empty();
    s.list_message = s.rooms.empty() ? "Keine Räume" : "";
    s.list_index = 0;
    for (size_t i = 0; i < s.rooms.size(); i++)
      if (s.rooms[i].name == s.saved.name)
        s.list_index = i;
  }
  s.search_for_list = false;
  changed();
}

inline void parse_favourites(const std::string &body) {
  auto &s = state();
  if (s.list != LIST_FAVOURITES)
    return;
  const std::string didl = unescape(element(body, "Result"));
  size_t position = 0;
  size_t end = 0;
  std::string item;
  while (!(item = element(didl, "item", position, &end)).empty()) {
    Favourite favourite;
    favourite.title = unescape(element(item, "dc:title"));
    favourite.uri = unescape(element(item, "res"));
    favourite.metadata = unescape(element(item, "r:resMD"));
    favourite.logo = art_url(unescape(element(item, "upnp:albumArtURI")));
    if (favourite.logo.empty())
      favourite.logo = art_url(unescape(element(favourite.metadata, "upnp:albumArtURI")));
    favourite.container = favourite.uri.rfind("x-rincon-cpcontainer:", 0) == 0 ||
                          favourite.uri.rfind("file:", 0) == 0 ||
                          element(favourite.metadata, "upnp:class").rfind("object.container", 0) == 0;
    position = end;
    // Shortcuts (e.g. Sonos Radio categories) have no address; only the Sonos app can open them
    if (favourite.uri.empty()) {
      ESP_LOGD(TAG, "Skipping favourite %s: only the Sonos app can play it", favourite.title.c_str());
      continue;
    }
    s.favourites.push_back(std::move(favourite));
  }
  ESP_LOGI(TAG, "Sources: %u", (unsigned) s.favourites.size());
  s.list_loaded = !s.favourites.empty();
  s.list_message = s.favourites.empty() ? "Keine Quellen" : "";
  if (!s.list_moved)
    s.list_index = std::max(0, current_source_index());
  changed();
}

// --- Display texts ---

inline bool starts_with(const std::string &text, const char *prefix) { return text.rfind(prefix, 0) == 0; }

inline bool ends_with_ci(const std::string &text, const char *suffix) {
  const size_t length = strlen(suffix);
  if (text.size() < length)
    return false;
  for (size_t i = 0; i < length; i++)
    if (tolower((unsigned char) text[text.size() - length + i]) != suffix[i])
      return false;
  return true;
}

inline bool radio_uri(const std::string &uri) {
  static const char *const schemes[] = {"x-rincon-mp3radio:", "x-sonosapi-stream:", "x-sonosapi-radio:",
                                        "x-sonosapi-hls:", "hls-radio:", "aac:", "x-rincon-stream:"};
  for (const char *scheme : schemes)
    if (starts_with(uri, scheme))
      return true;
  return false;
}

// Address without scheme, query and fragment; sources compare equal across http/https and Sonos prefixes
inline std::string bare_address(const std::string &uri) {
  std::string out = uri;
  size_t scheme;
  while ((scheme = out.find("://")) != std::string::npos && scheme < 24)
    out = out.substr(scheme + 3);
  const size_t query = out.find_first_of("?#");
  return query == std::string::npos ? out : out.substr(0, query);
}

// Texts Sonos sends instead of a name: addresses, stream file names and internal codes
inline bool useless_text(const std::string &text) {
  if (text.empty() || starts_with(text, "ZPSTR_") || starts_with(text, "x-") || text.find("://") != std::string::npos)
    return true;
  static const char *const files[] = {".mp3", ".aac", ".m3u", ".m3u8", ".pls", ".ogg", ".flac", ".m4a", ".mp4", ".asx", ".wav"};
  if (text.find(' ') == std::string::npos) {
    for (const char *file : files)
      if (ends_with_ci(text, file))
        return true;
    if (text.find('/') != std::string::npos || text.find('?') != std::string::npos)
      return true;
  }
  return false;
}

// Known name for a stream address: the last source started here, then the YAML stations
inline std::string known_name(const std::string &uri) {
  if (uri.empty())
    return "";
  const std::string address = bare_address(uri);
  const auto &s = state();
  if (!s.started_uri.empty() && bare_address(s.started_uri) == address)
    return s.started_name;
  for (const auto &station : stations())
    if (bare_address(station.uri) == address)
      return station.title;
  return "";
}

inline std::string url_decode(const std::string &text) {
  std::string out;
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == '%' && i + 2 < text.size() && isxdigit((unsigned char) text[i + 1]) &&
        isxdigit((unsigned char) text[i + 2])) {
      out += char(strtoul(text.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += text[i] == '_' || text[i] == '+' ? ' ' : text[i];
    }
  }
  return out;
}

// "Some_Song%20Name.mp3" from a file address becomes "Some Song Name"
inline std::string name_from_file(const std::string &uri) {
  std::string name = bare_address(uri);
  const size_t slash = name.rfind('/');
  if (slash != std::string::npos)
    name = name.substr(slash + 1);
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0 && name.size() - dot <= 5)
    name = name.substr(0, dot);
  name = url_decode(name);
  return useless_text(name) ? "" : name;
}

// Radio without a known name: "mp3.ffh.de/..." becomes "ffh"
inline std::string name_from_host(const std::string &uri) {
  std::string host = bare_address(uri);
  host = host.substr(0, host.find_first_of("/:"));
  std::vector<std::string> parts;
  size_t start = 0;
  while (start <= host.size()) {
    const size_t dot = host.find('.', start);
    parts.push_back(host.substr(start, dot == std::string::npos ? std::string::npos : dot - start));
    if (dot == std::string::npos)
      break;
    start = dot + 1;
  }
  if (parts.size() >= 2)
    return parts[parts.size() - 2];
  return "";
}

// Sonos Radio and some services send "TYPE=SNG|TITLE x|ARTIST y|ALBUM z"
inline std::string song_from_stream(const std::string &stream) {
  if (useless_text(stream))
    return "";
  if (!starts_with(stream, "TYPE="))
    return stream;
  std::string title, artist;
  size_t start = 0;
  while (start < stream.size()) {
    size_t bar = stream.find('|', start);
    if (bar == std::string::npos)
      bar = stream.size();
    const std::string field = stream.substr(start, bar - start);
    if (starts_with(field, "TITLE "))
      title = field.substr(6);
    else if (starts_with(field, "ARTIST "))
      artist = field.substr(7);
    start = bar + 1;
  }
  if (!starts_with(stream, "TYPE=SNG") || title.empty())
    return "";
  return artist.empty() ? title : artist + " - " + title;
}

// Known logo for a stream address: the last source started here, then the YAML stations
inline std::string known_logo(const std::string &uri) {
  if (uri.empty())
    return "";
  const std::string address = bare_address(uri);
  const auto &s = state();
  if (!s.started_uri.empty() && bare_address(s.started_uri) == address)
    return s.started_logo;
  for (const auto &station : stations())
    if (bare_address(station.uri) == address)
      return station.logo;
  return "";
}

inline void compose() {
  auto &s = state();
  std::string title, artist;
  const bool radio = s.media_broadcast || radio_uri(s.track_uri) || radio_uri(s.media_uri);
  s.radio = radio;
  if (radio) {
    std::string station = known_name(s.media_uri);
    if (station.empty())
      station = known_name(s.track_uri);
    if (station.empty() && !useless_text(s.media_title))
      station = s.media_title;
    if (station.empty() && !useless_text(s.track_title))
      station = s.track_title;
    if (station.empty())
      station = name_from_host(s.media_uri.empty() ? s.track_uri : s.media_uri);
    if (station.empty())
      station = "Radio";
    const std::string song = song_from_stream(s.track_stream);
    // Song as title, station below; without song info the station alone
    title = song.empty() || song == station ? station : song;
    artist = song.empty() || song == station ? "Radio" : station;
  } else {
    title = s.track_title;
    if (useless_text(title)) {
      title = known_name(s.track_uri);
      if (title.empty())
        title = name_from_file(s.track_uri);
    }
    artist = useless_text(s.track_artist) ? "" : s.track_artist;
  }
  if (title != s.title || artist != s.artist) {
    s.title = title;
    s.artist = artist;
    changed();
  }
}

inline void parse_media_info(const std::string &body) {
  auto &s = state();
  s.media_uri = unescape(element(body, "CurrentURI"));
  const std::string metadata = unescape(element(body, "CurrentURIMetaData"));
  s.media_title = unescape(element(metadata, "dc:title"));
  s.media_broadcast = element(metadata, "upnp:class").find("audioBroadcast") != std::string::npos;
  s.media_art = art_url(unescape(element(metadata, "upnp:albumArtURI")));
  compose();
}

inline void parse_position(const std::string &body) {
  auto &s = state();
  const std::string metadata = unescape(element(body, "TrackMetaData"));
  s.track_title = unescape(element(metadata, "dc:title"));
  s.track_artist = unescape(element(metadata, "dc:creator"));
  s.track_stream = unescape(element(metadata, "r:streamContent"));
  s.track_uri = unescape(element(body, "TrackURI"));
  s.track_art = art_url(unescape(element(metadata, "upnp:albumArtURI")));
  s.position_s = parse_time(element(body, "RelTime"));
  s.duration_s = std::max(0, parse_time(element(body, "TrackDuration")));
  s.position_at = esphome::millis();
  compose();
}

// Entry of the open source list that plays right now; -1 when none matches
inline int current_source_index() {
  const auto &s = state();
  const std::string media = bare_address(s.media_uri);
  const bool queue = starts_with(s.media_uri, "x-rincon-queue:");
  for (size_t i = 0; i < s.favourites.size(); i++) {
    const auto &entry = s.favourites[i];
    if (!media.empty() && !entry.container && bare_address(entry.uri) == media)
      return i;
    // Playlists and albums play from the queue; only the name started here identifies them
    if (queue && entry.container && entry.title == s.started_name)
      return i;
  }
  return -1;
}

// Picture behind the title: the logo of the selected source while the list is open, otherwise the logo of the
// playing station or the cover of the playing track; empty when there is none
inline std::string logo_url() {
  const auto &s = state();
  if (!has_room() || !s.reachable)
    return "";
  if (s.list == LIST_FAVOURITES) {
    if (!s.list_loaded || s.list_index >= (int) s.favourites.size())
      return "";
    return s.favourites[s.list_index].logo;
  }
  if (s.list != LIST_NONE || s.transport.empty() || s.transport == "NO_MEDIA_PRESENT")
    return "";
  std::string logo = known_logo(s.media_uri);
  if (logo.empty())
    logo = known_logo(s.track_uri);
  if (logo.empty() && s.radio)
    logo = s.media_art.empty() ? s.track_art : s.media_art;
  if (logo.empty())
    logo = s.track_art.empty() ? s.media_art : s.track_art;
  return logo;
}

inline void handle_failure(const Request &request, int status) {
  auto &s = state();
  ESP_LOGW(TAG, "%s failed: %s", request.action.c_str(), status == 0 ? "no answer" : ("HTTP " + std::to_string(status)).c_str());
  if (request.purpose == TOPOLOGY)
    s.topology_pending = false;
  if (request.purpose == FAVOURITES && s.list == LIST_FAVOURITES && !s.list_loaded) {
    s.list_message = "Sonos nicht erreichbar";
    changed();
  }
  if (request.purpose == TOPOLOGY && s.list == LIST_ROOMS) {
    s.list_message = "Sonos nicht erreichbar";
    changed();
  }
  // HTTP errors come from a speaker that answers; only missing answers hint at a new address
  if (status == 0 && request.purpose != TOPOLOGY && ++s.failures >= 2) {
    if (s.reachable) {
      s.reachable = false;
      changed();
    }
    // The speaker may have a new address, or the group a new coordinator
    s.coordinator_ip.clear();
    start_search(false);
    // Waiting commands would only time out as well
    s.queue.erase(std::remove_if(s.queue.begin(), s.queue.end(),
                                 [](const Request &r) { return r.purpose != TOPOLOGY; }),
                  s.queue.end());
  }
}

inline void handle_response(int status, const std::string &body) {
  auto &s = state();
  if (s.queue.empty())
    return;
  const Request request = std::move(s.queue.front());
  s.queue.pop_front();
  if (status != 200) {
    handle_failure(request, status);
    return;
  }
  s.failures = 0;
  if (!s.reachable) {
    s.reachable = true;
    changed();
  }
  switch (request.purpose) {
    case TOPOLOGY:
      s.topology_pending = false;
      parse_topology(body);
      break;
    case TRANSPORT_INFO: {
      const std::string transport = element(body, "CurrentTransportState");
      if (transport != s.transport) {
        s.transport = transport;
        changed();
      }
      break;
    }
    case POSITION_INFO:
      parse_position(body);
      break;
    case MEDIA_INFO:
      parse_media_info(body);
      break;
    case TRANSPORT_SETTINGS: {
      const std::string mode = element(body, "PlayMode");
      if (!mode.empty() && mode != s.play_mode) {
        s.play_mode = mode;
        changed();
      }
      break;
    }
    case MUTE: {
      const std::string mute = element(body, "CurrentMute");
      if (!mute.empty() && atoi(mute.c_str()) != s.muted) {
        s.muted = atoi(mute.c_str());
        changed();
      }
      break;
    }
    case FAVOURITES:
      parse_favourites(body);
      break;
    case VOLUME: {
      const std::string volume = element(body, "NewVolume");
      if (!volume.empty()) {
        s.volume = atoi(volume.c_str());
        s.volume_shown_at = esphome::millis();
        changed();
      }
      break;
    }
    case COMMAND:
      break;
  }
}

inline void handle_error() { handle_response(0, ""); }

// The request sonos_send sends next; marks it, so a waiting volume request no longer grows
inline Request *next_request() {
  if (state().queue.empty())
    return nullptr;
  state().queue.front().started = true;
  return &state().queue.front();
}

inline const Request &current() { return state().queue.front(); }

}  // namespace sonos
