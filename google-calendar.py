#!/usr/bin/env python3
"""Small on-demand, read-only Google Calendar client for i3-island.

No third-party Python packages; no background synchronization.  All outputs
are line-delimited IPC messages; never print OAuth tokens or event details to
stdout/stderr outside the island IPC.  Offline tests mock HTTP.
"""
import argparse
import base64
import datetime as dt
import hashlib
import http.server
import json
import os
from pathlib import Path
import re
import secrets
import socketserver
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
from zoneinfo import ZoneInfo

SCOPE_CALENDAR = "https://www.googleapis.com/auth/calendar.readonly"
SCOPE_TASKS = "https://www.googleapis.com/auth/tasks.readonly"
SCOPES = SCOPE_CALENDAR + " " + SCOPE_TASKS  # everything this client can ever use
TIMEZONE = ZoneInfo("Europe/Prague")
URL_CALENDAR = "https://www.googleapis.com/calendar/v3"
URL_TOKEN = "https://oauth2.googleapis.com/token"
URL_TASKS = "https://tasks.googleapis.com/tasks/v1"
TASK_COLOR = "#fabd2f"
MAX_TASKLISTS = 20
MAX_CALENDARS = 40
MAX_EVENTS = 60


def home_path(env_var, suffix):
    base = os.environ.get(env_var)
    if base:
        return Path(base) / "i3-island" / suffix
    parent = ".config" if env_var == "XDG_CONFIG_HOME" else ".local/state"
    return Path.home() / parent / "i3-island" / suffix

CLIENT = home_path("XDG_CONFIG_HOME", "google-oauth-client.json")
SELECTED = home_path("XDG_CONFIG_HOME", "google-selected.json")
TOKEN = home_path("XDG_STATE_HOME", "google-token.json")
FILTER_CONF = home_path("XDG_CONFIG_HOME", "kalendar.conf")

# Only client meetings are shown: the title starts with a meeting code
# (TA, ST, PR by default) followed by the client's name, e.g. "TA Jan Novák",
# "ST - Novák Jan", "PR: Jana Dvořáková". Codes are case-sensitive, so
# "Pracovní blok" or "Stáž" never match. Configured in kalendar.conf.
DEFAULT_CODES = ("TA", "ST", "PR")
_SEPARATORS = r"[\s:.,;/|\-\u2013\u2014]"


def meeting_filter():
    """Compiled title regex, or None when every event should be shown."""
    return read_filter_conf()[0]


def tasks_enabled():
    return read_filter_conf()[1]


def read_filter_conf():
    """(title regex or None, show Google Tasks) from kalendar.conf."""
    only_meetings, codes, tasks = True, list(DEFAULT_CODES), False
    try:
        lines = FILTER_CONF.read_text(encoding="utf-8").splitlines()
    except OSError:
        lines = []
    for raw in lines:
        line = raw.split("#", 1)[0].strip()
        if "=" not in line:
            continue
        key, value = (part.strip() for part in line.split("=", 1))
        if key == "jen_schuzky":
            if value.lower() in ("ne", "0"):
                only_meetings = False
            elif value.lower() in ("ano", "1"):
                only_meetings = True
        elif key == "ukoly":
            if value.lower() in ("ne", "0"):
                tasks = False
            elif value.lower() in ("ano", "1"):
                tasks = True
        elif key == "zkratky":
            found = [c for c in re.split(r"[\s,;]+", value) if re.fullmatch(r"[^\s|]{1,10}", c)]
            if found:
                codes = found
    if not only_meetings:
        return None, tasks
    alternatives = "|".join(re.escape(c) for c in sorted(codes, key=len, reverse=True))
    # code, then a separator, then at least one character of the client's name
    return re.compile(r"^\s*(?:" + alternatives + r")" + _SEPARATORS + r"+\S"), tasks


def is_meeting(item, pattern):
    title = item.get("summary") if "summary" in item else item.get("title")
    return pattern is None or bool(pattern.match(title or ""))


def private_json_write(path, obj):
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    # An existing directory could have permissive ownership bits.
    os.chmod(path.parent, 0o700)
    fd, temp = tempfile.mkstemp(prefix=".gcal-", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            os.fchmod(f.fileno(), 0o600)
            json.dump(obj, f, ensure_ascii=False)
            f.flush()
            os.fsync(f.fileno())
        os.replace(temp, path)
    finally:
        if os.path.exists(temp):
            os.unlink(temp)


def load_json(path, fallback):
    try:
        with path.open(encoding="utf-8") as f:
            return json.load(f)
    except (FileNotFoundError, ValueError):
        return fallback


def emit(*fields):
    print("|".join(str(v) for v in fields), flush=True)


def safe_field(text, maxlen=145):
    if text is None:
        return ""
    clean = "".join(" " if ord(c) < 32 or c == "\x7f" else c for c in str(text))
    # Truncate on a UTF-8 boundary so Xft never receives a partial multibyte glyph.
    clean = clean.encode("utf-8")[:maxlen].decode("utf-8", "ignore")
    return (clean or "~").replace("%", "%25").replace("|", "%7C")


def client_info():
    doc = load_json(CLIENT, {})
    d = doc.get("installed") or doc.get("desktop") or {}
    if not d.get("client_id"):
        raise ValueError("Chybí soubor google-oauth-client.json – viz návod")
    return d


def post_token(args):
    body = urllib.parse.urlencode(args).encode("ascii")
    req = urllib.request.Request(URL_TOKEN, data=body,
                                 headers={"Content-Type": "application/x-www-form-urlencoded"})
    with urllib.request.urlopen(req, timeout=15) as result:
        return json.load(result)


def access_token():
    token = load_json(TOKEN, {})
    if not token.get("refresh_token"):
        raise PermissionError("Google účet není připojen")
    if token.get("access_token") and token.get("expires_at", 0) > time.time() + 60:
        return token["access_token"]
    client = client_info()
    args = {"client_id": client["client_id"], "refresh_token": token["refresh_token"],
            "grant_type": "refresh_token"}
    if client.get("client_secret"):
        args["client_secret"] = client["client_secret"]
    res = post_token(args)
    token["access_token"] = res["access_token"]
    if res.get("scope"):
        token["scope"] = res["scope"]
    token["expires_at"] = time.time() + int(res.get("expires_in", 3600))
    private_json_write(TOKEN, token)
    return token["access_token"]


def api_json(path, args=None):
    url = URL_CALENDAR + path
    if args:
        url += "?" + urllib.parse.urlencode(args)
    req = urllib.request.Request(url, headers={"Authorization": "Bearer " + access_token(),
                                               "Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=12) as f:
        return json.load(f)


def calendar_list():
    calendars, page = [], None
    while len(calendars) < MAX_CALENDARS:
        params = {"maxResults": "100"}
        if page:
            params["pageToken"] = page
        data = api_json("/users/me/calendarList", params)
        calendars.extend(data.get("items", []))
        page = data.get("nextPageToken")
        if not page:
            break
    return calendars[:MAX_CALENDARS]


def chosen_ids(calendars):
    # First-run default: the primary calendar only.
    doc = load_json(SELECTED, None)
    if isinstance(doc, dict) and isinstance(doc.get("ids"), list):
        return set(doc["ids"])
    return {x["id"] for x in calendars if x.get("primary")}


def calendars_output(calendars):
    chosen = chosen_ids(calendars)
    emit("G", "BEGIN", "LIST")
    for i, cal in enumerate(calendars):
        emit("G", "CAL", i, int(cal["id"] in chosen),
             safe_field(cal.get("backgroundColor") or "#83a598", 9),
             safe_field(cal.get("summary") or "Kalendář", 110))
    emit("G", "END", "LIST", len(calendars))


def do_save(mask):
    calendars = calendar_list()
    if mask < 0 or mask >= (1 << MAX_CALENDARS):
        raise ValueError("Neplatný výběr kalendářů")
    selected = [c["id"] for i, c in enumerate(calendars) if mask & (1 << i)]
    private_json_write(SELECTED, {"ids": selected})
    calendars_output(calendars)


def do_toggle(index):
    calendars = calendar_list()
    if not (0 <= index < len(calendars)):
        raise ValueError("Neplatný výběr kalendáře")
    chosen = chosen_ids(calendars)
    key = calendars[index]["id"]
    if key in chosen:
        chosen.remove(key)
    else:
        chosen.add(key)
    private_json_write(SELECTED, {"ids": sorted(chosen)})
    calendars_output(calendars)


def local_start(item, key):
    entry = item.get(key, {})
    if entry.get("date"):
        return dt.datetime.combine(dt.date.fromisoformat(entry["date"]), dt.time.min,
                                   tzinfo=TIMEZONE), True
    date_time = entry.get("dateTime")
    if not date_time:
        raise ValueError("Chybí čas události")
    return dt.datetime.fromisoformat(date_time.replace("Z", "+00:00")).astimezone(TIMEZONE), False


def events_for_day(calendars, day):
    start = dt.datetime.combine(day, dt.time.min, tzinfo=TIMEZONE)
    end = dt.datetime.combine(day + dt.timedelta(days=1), dt.time.min, tzinfo=TIMEZONE)
    chosen = chosen_ids(calendars)
    pattern = meeting_filter()
    rows = []
    for cal in calendars:
        if cal["id"] not in chosen:
            continue
        page = None
        for _ in range(12):
            p = {"timeMin": start.isoformat(), "timeMax": end.isoformat(),
                 "singleEvents": "true", "orderBy": "startTime", "maxResults": 250,
                 "timeZone": "Europe/Prague"}
            if page:
                p["pageToken"] = page
            data = api_json("/calendars/" + urllib.parse.quote(cal["id"], safe="") + "/events", p)
            for item in data.get("items", []):
                if item.get("status") == "cancelled" or item.get("attendees") and any(
                   a.get("self") and a.get("responseStatus") == "declined" for a in item["attendees"]):
                    continue
                if not is_meeting(item, pattern):
                    continue
                try:
                    s, whole = local_start(item, "start")
                    e, _ = local_start(item, "end")
                except (KeyError, ValueError, TypeError):
                    continue
                if e <= start or s >= end:
                    continue
                display_s = max(s, start)
                display_e = min(e, end)
                rows.append((0 if whole else 2, s,
                             "Celý den" if whole else display_s.strftime("%H:%M"),
                             "" if whole else display_e.strftime("%H:%M"),
                             cal.get("backgroundColor") or "#83a598",
                             item.get("summary") or "(Bez názvu)", item.get("location") or ""))
            page = data.get("nextPageToken")
            if not page:
                break
    rows.sort(key=lambda x: (x[0], x[1], x[5]))
    return rows[:MAX_EVENTS]



def auth_scopes():
    """Ask Google only for what is switched on: tasks only with ukoly = ano."""
    return SCOPE_CALENDAR + (" " + SCOPE_TASKS if tasks_enabled() else "")


def tasks_api_json(path, args=None):
    url = URL_TASKS + path
    if args:
        url += "?" + urllib.parse.urlencode(args)
    req = urllib.request.Request(url, headers={"Authorization": "Bearer " + access_token(),
                                               "Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=12) as f:
        return json.load(f)


class TasksUnavailable(Exception):
    """Tasks can't be read; the calendar itself still works."""


TASKS_REAUTH = "Úkoly: zapni Google Tasks API a přihlas se znovu (google-calendar.py auth)"


def tasks_due(first, last):
    """Open Google Tasks due between dates first..last (inclusive), all lists.

    Google stores only the due DATE (time is always 00:00 UTC), so the date
    part is the day. Returns [(date, title, list title)]."""
    token = load_json(TOKEN, {})
    if token.get("scope") and SCOPE_TASKS not in token["scope"].split():
        raise TasksUnavailable(TASKS_REAUTH)
    # A day of margin on both sides; the exact date is compared locally.
    due_min = (first - dt.timedelta(days=1)).isoformat() + "T00:00:00Z"
    due_max = (last + dt.timedelta(days=2)).isoformat() + "T00:00:00Z"
    found = []
    try:
        lists = tasks_api_json("/users/@me/lists", {"maxResults": 100}).get("items", [])
        for tasklist in lists[:MAX_TASKLISTS]:
            page = None
            for _ in range(12):
                params = {"dueMin": due_min, "dueMax": due_max, "showCompleted": "false",
                          "showHidden": "false", "showDeleted": "false", "maxResults": 100}
                if page:
                    params["pageToken"] = page
                data = tasks_api_json("/lists/" + urllib.parse.quote(tasklist["id"], safe="") +
                                      "/tasks", params)
                for task in data.get("items", []):
                    if task.get("status") == "completed" or task.get("deleted") or task.get("hidden"):
                        continue
                    try:
                        due = dt.date.fromisoformat((task.get("due") or "")[:10])
                    except ValueError:
                        continue
                    if first <= due <= last:
                        found.append((due, task.get("title") or "(Bez názvu)",
                                      tasklist.get("title") or "Úkoly"))
                page = data.get("nextPageToken")
                if not page:
                    break
    except urllib.error.HTTPError as err:
        if err.code in (401, 403):
            raise TasksUnavailable(TASKS_REAUTH) from err
        raise TasksUnavailable("Úkoly teď nejsou dostupné") from err
    except (urllib.error.URLError, TimeoutError, KeyError, ValueError) as err:
        raise TasksUnavailable("Úkoly teď nejsou dostupné") from err
    return found


def task_rows_for_day(day):
    """Agenda rows for the day's tasks, plus a notice row if tasks failed."""
    pattern, enabled = read_filter_conf()
    if not enabled:
        return []
    start = dt.datetime.combine(day, dt.time.min, tzinfo=TIMEZONE)
    try:
        tasks = tasks_due(day, day)
    except TasksUnavailable as err:
        return [(1, start, "Úkoly", "", "#fb4934", str(err), "")]
    rows = []
    for _, title, list_title in tasks:
        if is_meeting({"title": title}, pattern):
            rows.append((1, start, "Úkol", "", TASK_COLOR, title, list_title))
    return rows


def task_bits_for_month(first, next_date):
    pattern, enabled = read_filter_conf()
    if not enabled:
        return 0
    try:
        tasks = tasks_due(first, next_date - dt.timedelta(days=1))
    except TasksUnavailable:
        return 0  # the month view keeps the event dots
    bits = 0
    for due, title, _ in tasks:
        if is_meeting({"title": title}, pattern):
            bits |= 1 << (due.day - 1)
    return bits


def markers_for_month(calendars, month):
    """Bit N marks day N+1 if it overlaps a non-recurring accepted event.

    Google expands recurring series with singleEvents=true. Such instances
    carry recurringEventId, including rescheduled exceptions.
    """
    first = dt.date.fromisoformat(month + "-01")
    if first.strftime("%Y-%m") != month:
        raise ValueError("Neplatný měsíc")
    next_date = (first.replace(day=28) + dt.timedelta(days=4)).replace(day=1)
    start = dt.datetime.combine(first, dt.time.min, tzinfo=TIMEZONE)
    end = dt.datetime.combine(next_date, dt.time.min, tzinfo=TIMEZONE)
    chosen = chosen_ids(calendars)
    pattern = meeting_filter()
    bits = 0
    for cal in calendars:
        if cal["id"] not in chosen:
            continue
        page = None
        for _ in range(12):
            params = {"timeMin": start.isoformat(), "timeMax": end.isoformat(),
                      "singleEvents": "true", "maxResults": 250,
                      "timeZone": "Europe/Prague"}
            if page:
                params["pageToken"] = page
            data = api_json("/calendars/" + urllib.parse.quote(cal["id"], safe="") +
                            "/events", params)
            for item in data.get("items", []):
                if item.get("recurringEventId") or item.get("status") == "cancelled":
                    continue
                if not is_meeting(item, pattern):
                    continue
                if any(a.get("self") and a.get("responseStatus") == "declined"
                       for a in item.get("attendees", [])):
                    continue
                try:
                    s, _ = local_start(item, "start")
                    e, _ = local_start(item, "end")
                except (KeyError, ValueError, TypeError):
                    continue
                if e <= s or e <= start or s >= end:
                    continue
                # Both timed events and all-day events have an exclusive end.
                first_day = max(s.date(), first)
                last_day = min((e - dt.timedelta(microseconds=1)).date(),
                               next_date - dt.timedelta(days=1))
                for d in range((last_day - first_day).days + 1):
                    bits |= 1 << (first_day.day + d - 1)
            page = data.get("nextPageToken")
            if not page:
                break
        else:
            # Never show a partial month as if it were complete.
            raise ValueError("Příliš mnoho událostí pro měsíční přehled")
    return bits


def do_month(iso):
    if not re.fullmatch(r"\d{4}-\d{2}", iso):
        raise ValueError("Neplatný měsíc")
    bits = markers_for_month(calendar_list(), iso)
    first = dt.date.fromisoformat(iso + "-01")
    next_date = (first.replace(day=28) + dt.timedelta(days=4)).replace(day=1)
    bits |= task_bits_for_month(first, next_date)
    emit("G", "MONTH", iso, f"{bits:08x}")


def do_day(iso):
    day = dt.date.fromisoformat(iso)
    if day.isoformat() != iso:
        raise ValueError("Neplatné datum")
    rows = events_for_day(calendar_list(), day) + task_rows_for_day(day)
    rows.sort(key=lambda x: (x[0], x[1], x[5]))
    rows = rows[:MAX_EVENTS]
    emit("G", "BEGIN", "DAY", iso)
    for _, _, begin, finish, color, title, location in rows:
        emit("G", "EV", safe_field(begin, 12), safe_field(finish, 12),
             safe_field(color, 9), safe_field(title), safe_field(location, 110))
    emit("G", "END", "DAY", len(rows))


def do_auth():
    client = client_info()
    verifier = secrets.token_urlsafe(64)
    challenge = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
    state = secrets.token_urlsafe(24)
    result = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass
        def do_GET(self):
            query = urllib.parse.urlsplit(self.path)
            if query.path != "/callback":
                self.send_error(404)
                return
            q = urllib.parse.parse_qs(query.query)
            if q.get("state", [""])[0] != state:
                self.send_error(403)
                return
            result["code"] = q.get("code", [""])[0]
            result["error"] = q.get("error", [""])[0]
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            self.wfile.write("<h3>Přihlášení zpracováno. Můžete zavřít okno.</h3>".encode())

    with http.server.HTTPServer(("127.0.0.1", 0), Handler) as server:
        server.timeout = 150
        redirect = f"http://127.0.0.1:{server.server_port}/callback"
        params = {"client_id": client["client_id"], "redirect_uri": redirect,
                  "response_type": "code", "scope": auth_scopes(), "access_type": "offline",
                  "prompt": "consent", "state": state,
                  "code_challenge": challenge, "code_challenge_method": "S256"}
        url = "https://accounts.google.com/o/oauth2/v2/auth?" + urllib.parse.urlencode(params)
        # Only initiated at explicit request from the desktop UI or CLI.
        if not webbrowser.open(url, new=1):
            print("Otevřete autorizační adresu v prohlížeči: " + url, file=sys.stderr)
        server.handle_request()
        if result.get("error") or not result.get("code"):
            raise ValueError("Autorizace nebyla dokončena")
        data = {"code": result["code"], "client_id": client["client_id"],
                "redirect_uri": redirect, "grant_type": "authorization_code",
                "code_verifier": verifier}
        if client.get("client_secret"):
            data["client_secret"] = client["client_secret"]
        tokens = post_token(data)
        if not tokens.get("refresh_token"):
            raise ValueError("Google nevrátil obnovovací token")
        private_json_write(TOKEN, {
            "access_token": tokens["access_token"],
            "refresh_token": tokens["refresh_token"],
            "expires_at": time.time() + int(tokens.get("expires_in", 3600)),
            "scope": tokens.get("scope", auth_scopes())})
        emit("G", "AUTH", 1)


def main():
    parser = argparse.ArgumentParser(description="Google Calendar pouze pro čtení – i3-island")
    parser.add_argument("action", choices=("auth", "list", "toggle", "save", "day", "month", "status"))
    parser.add_argument("value", nargs="?")
    args = parser.parse_args()
    try:
        if args.action == "auth":
            do_auth()
        elif args.action == "status":
            emit("G", "AUTH", int(bool(load_json(TOKEN, {}).get("refresh_token"))))
        else:
            if not load_json(TOKEN, {}).get("refresh_token"):
                if args.action == "month":
                    emit("G", "MONTHAUTH", args.value or "")
                else:
                    emit("G", "AUTH", 0)
                return 0
            if args.action == "list":
                calendars_output(calendar_list())
            elif args.action == "toggle":
                if args.value is None or not re.fullmatch(r"\d{1,2}", args.value):
                    raise ValueError("Neplatný výběr")
                do_toggle(int(args.value))
            elif args.action == "save":
                if args.value is None or not re.fullmatch(r"[0-9a-fA-F]{1,10}", args.value):
                    raise ValueError("Neplatný výběr kalendářů")
                do_save(int(args.value, 16))
            elif args.action == "day":
                if not args.value or not re.fullmatch(r"\d{4}-\d{2}-\d{2}", args.value):
                    raise ValueError("Neplatné datum")
                do_day(args.value)
            elif args.action == "month":
                do_month(args.value or "")
        return 0
    except PermissionError:
        if args.action == "month":
            emit("G", "MONTHAUTH", args.value or "")
        else:
            emit("G", "AUTH", 0)
    except (urllib.error.HTTPError, urllib.error.URLError, TimeoutError) as err:
        code = err.code if isinstance(err, urllib.error.HTTPError) else 0
        message = "Google API není dostupné" if code != 401 else "Google vyžaduje nové přihlášení"
        if args.action == "month":
            emit("G", "MONTHERR", args.value or "", message)
        else:
            emit("G", "ERR", message)
        return 1
    except (ValueError, OSError, KeyError) as err:
        if args.action == "month":
            emit("G", "MONTHERR", args.value or "", safe_field(str(err), 110))
        else:
            emit("G", "ERR", safe_field(str(err), 110))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
