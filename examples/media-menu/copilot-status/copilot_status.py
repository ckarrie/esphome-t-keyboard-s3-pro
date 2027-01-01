#!/usr/bin/env python3
"""Status of the open GitHub Copilot sessions (Agents window, Copilot CLI) for the T-Keyboard (Arbeit → H4 lang).

Reads ~/.copilot/session-state/<id>/ (workspace.yaml, events.jsonl, inuse.<pid>.lock) and serves only metadata,
no chat content:

  GET /api/sessions →
  {"now": 1798720000, "sessions": [{"id": "cc1e74e9", "name": "...", "repo": "...", "state": "waiting",
                                     "since": 1798719000}, ...]}

state: "waiting" (a question to you is open), "working" or "done"; since: start of that state (Unix seconds).
Sorted: waiting, working, done; within each the most recent first.
"""

import argparse
import json
import os
import re
import socket
import threading
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

STATE_DIR = Path.home() / ".copilot" / "session-state"
TAIL_BYTES = 512 * 1024
MAX_SESSIONS = 8
ORDER = {"waiting": 0, "working": 1, "done": 2}

_cache = {}  # session dir → (events.jsonl mtime, size, entry)


def _epoch(timestamp):
    try:
        return int(datetime.fromisoformat(timestamp.replace("Z", "+00:00")).timestamp())
    except (AttributeError, ValueError):
        return 0


def _open(session):
    """True while a client holds the session (inuse.<pid>.lock of a running process)."""
    for lock in session.glob("inuse.*.lock"):
        match = re.match(r"inuse\.(\d+)\.lock$", lock.name)
        if match and Path(f"/proc/{match.group(1)}").exists():
            return True
    return False


def _workspace(session):
    info = {}
    try:
        for line in (session / "workspace.yaml").read_text(encoding="utf-8").splitlines():
            key, sep, value = line.partition(":")
            if sep and key in ("name", "summary", "repository", "cwd"):
                value = value.strip()
                if len(value) >= 2 and value[0] == value[-1] and value[0] in "'\"":
                    value = value[1:-1].replace("''", "'")
                info[key] = value
    except OSError:
        pass
    return info


def _events(path):
    """The last events of events.jsonl (only its tail is read, the file grows to many megabytes)."""
    with path.open("rb") as file:
        size = file.seek(0, os.SEEK_END)
        file.seek(max(0, size - TAIL_BYTES))
        data = file.read()
    lines = data.split(b"\n")
    if size > TAIL_BYTES:
        lines = lines[1:]  # starts in the middle of a line
    events = []
    for line in lines:
        try:
            events.append(json.loads(line))
        except ValueError:
            continue
    return events


def _state(events):
    """(state, since) from the event sequence."""
    open_questions = {}
    turn_start = turn_end = request = None
    tool_requests = False
    for event in events:
        kind = event.get("type")
        data = event.get("data") or {}
        stamp = event.get("timestamp")
        if kind == "tool.execution_start" and data.get("toolName") == "ask_user":
            open_questions[data.get("toolCallId")] = stamp
        elif kind == "tool.execution_complete":
            open_questions.pop(data.get("toolCallId"), None)
        elif kind == "assistant.turn_start":
            turn_start = stamp
        elif kind == "assistant.turn_end":
            turn_end = stamp
        elif kind == "assistant.message":
            # A last message with tool calls: the next turn follows
            tool_requests = bool(data.get("toolRequests"))
        elif kind in ("user.message", "system.notification"):
            request = stamp
        elif kind == "session.shutdown":
            open_questions.clear()
            turn_start = turn_end = request = None
            tool_requests = False
    if open_questions:
        return "waiting", _epoch(min(open_questions.values()))
    end = _epoch(turn_end)
    if (turn_start and _epoch(turn_start) > end) or (request and _epoch(request) > end) or \
            (turn_start and tool_requests):
        return "working", _epoch(request) or _epoch(turn_start)
    return "done", end


def sessions():
    result = []
    if not STATE_DIR.is_dir():
        return result
    for session in STATE_DIR.iterdir():
        events_path = session / "events.jsonl"
        if not events_path.is_file() or not _open(session):
            continue
        stat = events_path.stat()
        cached = _cache.get(session)
        if cached and cached[0] == stat.st_mtime_ns and cached[1] == stat.st_size:
            entry = cached[2]
        else:
            info = _workspace(session)
            try:
                state, since = _state(_events(events_path))
            except OSError:
                continue
            repo = info.get("repository", "").rsplit("/", 1)[-1] or Path(info.get("cwd", "")).name
            entry = {
                "id": session.name[:8],
                "name": info.get("name") or info.get("summary") or repo or session.name[:8],
                "repo": repo,
                "state": state,
                "since": since,
                "updated": int(stat.st_mtime),
            }
            _cache[session] = (stat.st_mtime_ns, stat.st_size, entry)
        result.append(entry)
    result.sort(key=lambda s: (ORDER[s["state"]], -s["updated"]))
    return [{k: v for k, v in s.items() if k != "updated"} for s in result[:MAX_SESSIONS]]


class Allowed:
    """Client addresses; host names (e.g. t-keyboard-media.local) are resolved again every minute,
    so a new DHCP address of the keyboard is accepted."""

    def __init__(self, entries):
        self.entries = entries
        self.addresses = set()
        self.resolved = 0.0
        self.lock = threading.Lock()

    def __bool__(self):
        return bool(self.entries)

    def __contains__(self, address):
        with self.lock:
            if time.monotonic() - self.resolved > 60 or (address not in self.addresses and
                                                         time.monotonic() - self.resolved > 5):
                self.resolve()
            return address in self.addresses

    def resolve(self):
        addresses = set()
        for entry in self.entries:
            try:
                addresses.update(info[4][0] for info in socket.getaddrinfo(entry, None, socket.AF_INET))
            except OSError:
                pass
        self.addresses = addresses
        self.resolved = time.monotonic()


class Handler(BaseHTTPRequestHandler):
    allowed = Allowed(set())

    def do_GET(self):
        if self.allowed and self.client_address[0] not in self.allowed:
            self.send_error(403)
            return
        if self.path.split("?")[0] != "/api/sessions":
            self.send_error(404)
            return
        body = json.dumps({"now": int(time.time()), "sessions": sessions()}, ensure_ascii=False,
                          separators=(",", ":")).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8766)
    parser.add_argument("--allow", default="", help="comma-separated client addresses or host names, e.g. t-keyboard-media.local")
    args = parser.parse_args()
    Handler.allowed = Allowed({a.strip() for a in args.allow.split(",") if a.strip()})
    if not Handler.allowed:
        print("Hinweis: ohne --allow kann jedes Gerät im LAN die Sessionnamen abrufen.", flush=True)
    ThreadingHTTPServer((args.bind, args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
