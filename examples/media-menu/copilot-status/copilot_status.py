#!/usr/bin/env python3
"""Status of the open GitHub Copilot sessions (Agents window, Copilot CLI) for the T-Keyboard (Arbeit → H4 lang).

Reads ~/.copilot/session-state/<id>/ (workspace.yaml, events.jsonl, inuse.<pid>.lock):

  GET /api/sessions →
  {"now": 1798720000, "sessions": [{"id": "cc1e74e9", "name": "...", "repo": "...", "branch": "main",
                                     "state": "waiting", "since": 1798719000, "model": "Claude Opus 5.5",
                                     "tools": 12, "text": "..."}, ...]}

state: "waiting" (a question to you is open), "working" or "done"; since: start of that state (Unix seconds).
tools: tool calls since your last message. text (shortened, plain text for the keyboard's extension module):
the open question while waiting, the current activity and the latest progress message while working, the
beginning of the last answer when done. --no-content leaves the text out (metadata only).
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
TEXT_CHARS = 400
# Characters the keyboard's fonts (Google Fonts Latin Core) lack
REPLACE = {"→": "->", "←": "<-", "↔": "<->", "✓": "ok", "✅": "ok", "❌": "x", "⚠": "!", "…": "...", "•": "-",
           "\u00a0": " ", "\u202f": " "}
INCLUDE_TEXT = True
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
            if sep and key in ("name", "summary", "repository", "cwd", "branch"):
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


def _plain(text):
    """Markdown to one line of plain text in the keyboard's glyphs, shortened to TEXT_CHARS."""
    text = re.sub(r"```.*?(```|$)", " ", text or "", flags=re.S)
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"^\s*(#+|[-*+]|\d+\.)\s+", "", text, flags=re.M)
    text = re.sub(r"(\*\*|__|`|\*)", "", text)
    for old, new in REPLACE.items():
        text = text.replace(old, new)
    text = "".join(c for c in text if ord(c) < 0x2500 or c in "„“”‚‘’–—")
    text = " ".join(text.split())
    if len(text) > TEXT_CHARS:
        text = text[:TEXT_CHARS].rsplit(" ", 1)[0] + " ..."
    return text


def _details(events, state):
    """Model, tool calls since the last message of the user and the text for the state."""
    model = ""
    tools = 0
    question = answer = activity = ""
    questions = {}
    for event in events:
        kind = event.get("type")
        data = event.get("data") or {}
        if kind == "user.message":
            tools = 0
            answer = activity = ""
        elif kind == "session.usage_record":
            usage = data.get("usage") or {}
            model = usage.get("modelDisplayName") or usage.get("model") or model
        elif kind == "assistant.message":
            model = model or data.get("model") or ""
            if data.get("content"):
                answer = data["content"]
            for request in data.get("toolRequests") or []:
                activity = request.get("intentionSummary") or request.get("toolTitle") or activity
        elif kind == "tool.execution_start":
            tools += 1
            if data.get("toolName") == "ask_user":
                arguments = data.get("arguments") or {}
                questions[data.get("toolCallId")] = arguments.get("message") or arguments.get("question") or ""
        elif kind == "tool.execution_complete":
            questions.pop(data.get("toolCallId"), None)
    if questions:
        question = list(questions.values())[-1]
    if not INCLUDE_TEXT:
        text = ""
    elif state == "waiting":
        text = _plain(question)
    elif state == "working":
        # The activity on its own line, then the latest progress message
        text = "\n".join(t for t in (_plain(activity), _plain(answer)) if t)
    else:
        text = _plain(answer)
    return {"model": model, "tools": tools, "text": text}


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
                events = _events(events_path)
            except OSError:
                continue
            state, since = _state(events)
            repo = info.get("repository", "").rsplit("/", 1)[-1] or Path(info.get("cwd", "")).name
            entry = {
                "id": session.name[:8],
                "name": info.get("name") or info.get("summary") or repo or session.name[:8],
                "repo": repo,
                "branch": info.get("branch", ""),
                "state": state,
                "since": since,
                **_details(events, state),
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
    parser.add_argument("--no-content", action="store_true", help="no chat text (question, answer), metadata only")
    parser.add_argument("--allow", default="", help="comma-separated client addresses or host names, e.g. t-keyboard-media.local")
    args = parser.parse_args()
    global INCLUDE_TEXT
    INCLUDE_TEXT = not args.no_content
    Handler.allowed = Allowed({a.strip() for a in args.allow.split(",") if a.strip()})
    if not Handler.allowed:
        print("Hinweis: ohne --allow kann jedes Gerät im LAN die Sessionnamen abrufen.", flush=True)
    ThreadingHTTPServer((args.bind, args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
