// Copilot sessions (Arbeit → H4 lang in media-menu.yaml): the state of the open GitHub Copilot chats on the PC,
// from copilot-status/copilot_status.py (GET /api/sessions):
// {"now": 1798720000, "sessions": [{"id": "cc1e74e9", "name": "...", "repo": "...", "branch": "main",
//                                   "state": "waiting", "since": 1798719000, "model": "...", "tools": 12,
//                                   "text": "..."}, ...]}
#pragma once

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include "esphome/components/json/json_util.h"
#include "esphome/core/hal.h"

namespace copilot {

enum Status : uint8_t { WAITING, WORKING, DONE };

struct Session {
  std::string id;
  std::string name;
  std::string repo;
  std::string branch;
  Status status = DONE;
  int64_t since = 0;
  std::string model;
  int tools = 0;     // tool calls since the last message of the user
  std::string text;  // open question, current activity or the beginning of the last answer
};

struct State {
  bool reachable = false;
  bool known = false;
  std::vector<Session> all;       // as served by the PC
  std::vector<Session> sessions;  // shown: without done chats older than hide_done_after
  int64_t hide_done_after = 3600; // seconds, 0 = never
  int64_t server_now = 0;  // the PC's clock at parsed_at, so ages do not depend on the keyboard's clock
  uint32_t parsed_at = 0;
  uint32_t failures = 0;
  uint32_t changes = 0;
  int64_t acknowledged = -1;  // newest "done" already seen; -1: not yet (the first status sets it)
  int offset = 0;             // first session on H2 (knob); the extension module shows its details
};

inline State &state() {
  static State s;
  return s;
}

// Single failures (Wi-Fi latency) keep the last status; only the third in a row counts as unreachable
constexpr uint32_t FAILURES_UNREACHABLE = 3;

inline void unreachable() {
  auto &s = state();
  s.failures++;
  if (s.failures >= FAILURES_UNREACHABLE && (s.reachable || s.known)) {
    s.reachable = false;
    s.known = false;
    s.all.clear();
    s.sessions.clear();
    s.changes++;
  }
}

inline int64_t now() {
  const auto &s = state();
  return s.server_now > 0 ? s.server_now + (esphome::millis() - s.parsed_at) / 1000 : 0;
}

// Shown sessions from all: done chats disappear hide_done_after seconds after their last answer
inline void filter(bool changed = false) {
  auto &s = state();
  std::vector<Session> shown;
  const int64_t current = now();
  for (const auto &session : s.all)
    if (session.status != DONE || s.hide_done_after <= 0 || current <= 0 ||
        current - session.since < s.hide_done_after)
      shown.push_back(session);
  changed = changed || shown.size() != s.sessions.size();
  for (size_t i = 0; !changed && i < shown.size(); i++) {
    const auto &a = shown[i], &b = s.sessions[i];
    changed = a.id != b.id || a.name != b.name || a.status != b.status || a.since != b.since ||
              a.branch != b.branch || a.model != b.model || a.tools != b.tools || a.text != b.text;
  }
  s.sessions = std::move(shown);
  s.offset = std::min(s.offset, std::max(0, int(s.sessions.size()) - 1));
  if (changed)
    s.changes++;
}

// Option "Fertige Chats": index of the select (Nie, 5 min ... 1 Tag)
inline void set_hide_done(int index) {
  static constexpr int64_t SECONDS[] = {0, 300, 900, 1800, 3600, 7200, 14400, 28800, 86400};
  state().hide_done_after = SECONDS[index >= 0 && index < 9 ? index : 4];
  if (state().known)
    filter();
}

inline void parse(const std::string &body) {
  auto &s = state();
  std::vector<Session> sessions;
  int64_t now = 0;
  const bool ok = esphome::json::parse_json(body, [&](JsonObject root) {
    now = root["now"] | int64_t(0);
    for (JsonObject entry : root["sessions"].as<JsonArray>()) {
      Session session;
      session.id = entry["id"] | "";
      session.name = entry["name"] | "";
      session.repo = entry["repo"] | "";
      const std::string status = entry["state"] | "";
      session.status = status == "waiting" ? WAITING : status == "working" ? WORKING : DONE;
      session.since = entry["since"] | int64_t(0);
      session.branch = entry["branch"] | "";
      session.model = entry["model"] | "";
      session.tools = entry["tools"] | 0;
      session.text = entry["text"] | "";
      sessions.push_back(std::move(session));
    }
    return true;
  });
  if (!ok) {
    unreachable();
    return;
  }
  const bool was_known = s.known && s.reachable;
  s.all = std::move(sessions);
  s.server_now = now;
  s.parsed_at = esphome::millis();
  s.reachable = s.known = true;
  s.failures = 0;
  filter(!was_known);
  if (s.acknowledged < 0) {
    // Chats finished before the keyboard started do not count as new
    s.acknowledged = 0;
    for (const auto &session : s.sessions)
      if (session.status == DONE)
        s.acknowledged = std::max(s.acknowledged, session.since);
  }
}

inline int count(Status status) {
  int n = 0;
  for (const auto &session : state().sessions)
    n += session.status == status;
  return n;
}

// Chats finished since the Copilot view was last open
inline int unseen_done() {
  int n = 0;
  for (const auto &session : state().sessions)
    n += session.status == DONE && session.since > state().acknowledged;
  return n;
}

inline void acknowledge() {
  auto &s = state();
  for (const auto &session : s.sessions)
    if (session.status == DONE)
      s.acknowledged = std::max(s.acknowledged, session.since);
}

// Badge on the Zeiterfassung key: waiting (orange) before newly done (green) before working (blue); 0: none
struct Badge {
  int count = 0;
  uint32_t color = 0;
};

inline Badge badge() {
  if (const int n = count(WAITING))
    return {n, 0xFF8800};
  if (const int n = unseen_done())
    return {n, 0x66E096};
  if (const int n = count(WORKING))
    return {n, 0x68D9FF};
  return {};
}

inline const char *label(Status status) {
  return status == WAITING ? "wartet" : status == WORKING ? "arbeitet" : "fertig";
}

inline uint32_t color(Status status) { return status == WAITING ? 0xFF8800 : status == WORKING ? 0x68D9FF : 0x66E096; }

// "jetzt", "5 min", "2 h", "3 T" since the session entered its state
inline std::string age(const Session &session) {
  const auto &s = state();
  if (session.since <= 0 || s.server_now <= 0)
    return "";
  const int64_t now = s.server_now + (esphome::millis() - s.parsed_at) / 1000;
  const int64_t seconds = std::max<int64_t>(0, now - session.since);
  if (seconds < 60)
    return "jetzt";
  if (seconds < 3600)
    return std::to_string(seconds / 60) + " min";
  if (seconds < 86400)
    return std::to_string(seconds / 3600) + " h";
  return std::to_string(seconds / 86400) + " T";
}

}  // namespace copilot
