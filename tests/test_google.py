#!/usr/bin/env python3
"""Offline-only tests; no Google account or network needed."""
import contextlib
import datetime as dt
import importlib.util
import io
import os
import tempfile
from pathlib import Path
import unittest
import urllib.error
from unittest.mock import patch

SCRIPT = Path(__file__).resolve().parents[1] / "google-calendar.py"
spec = importlib.util.spec_from_file_location("calendar", SCRIPT)
gcal = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gcal)


class CalendarTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.client_file = gcal.CLIENT
        self.select_file = gcal.SELECTED
        self.token_file = gcal.TOKEN
        gcal.SELECTED = Path(self.tmp.name) / "google-selected.json"
        gcal.TOKEN = Path(self.tmp.name) / "google-token.json"
        self.addCleanup(lambda: setattr(gcal, 'SELECTED', self.select_file))
        self.addCleanup(lambda: setattr(gcal, 'TOKEN', self.token_file))
        # These tests cover aggregation; the meeting filter is tested separately.
        self.filter_file = gcal.FILTER_CONF
        gcal.FILTER_CONF = Path(self.tmp.name) / "kalendar.conf"
        gcal.FILTER_CONF.write_text("jen_schuzky = ne\nukoly = ne\n")
        self.addCleanup(lambda: setattr(gcal, 'FILTER_CONF', self.filter_file))
        self.cals = [
            {"id":"one@group.calendar.google.com", "primary":True,
             "summary":"Pracovní", "backgroundColor":"#83a598"},
            {"id":"two@group.calendar.google.com", "summary":"Osobní",
             "backgroundColor":"#b8bb26"}]

    def test_defaults_primary_and_save(self):
        self.assertEqual(gcal.chosen_ids(self.cals), {self.cals[0]['id']})
        with patch.object(gcal, 'calendar_list', return_value=self.cals):
            with contextlib.redirect_stdout(io.StringIO()):
                gcal.do_save(2)
        self.assertEqual(gcal.chosen_ids(self.cals), {self.cals[1]['id']})
        self.assertEqual(gcal.SELECTED.stat().st_mode & 0o777, 0o600)
        self.assertEqual(gcal.SELECTED.parent.stat().st_mode & 0o777, 0o700)

    def test_event_aggregation_and_recurrence_instance(self):
        data = [
            {"summary":"Schůzka|klient", "location":"Praha|kancelář",
             "start":{"dateTime":"2026-10-21T09:00:00+02:00"},
             "end":{"dateTime":"2026-10-21T10:00:00+02:00"}},
            {"summary":"Odmítnuto", "attendees":[{"self":True,"responseStatus":"declined"}],
             "start":{"dateTime":"2026-10-21T10:00:00+02:00"},
             "end":{"dateTime":"2026-10-21T10:30:00+02:00"}},
            {"summary":"Celodenní", "start":{"date":"2026-10-21"},
             "end":{"date":"2026-10-22"}},
            {"summary":"Každou středu", "recurringEventId":"series",
             "start":{"dateTime":"2026-10-21T15:00:00+02:00"},
             "end":{"dateTime":"2026-10-21T16:00:00+02:00"}}
        ]
        def fake_api(path, args=None):
            self.assertTrue(args['singleEvents'] == 'true')
            self.assertEqual(args['timeZone'],'Europe/Prague')
            return {'items':data}
        with patch.object(gcal, 'api_json', side_effect=fake_api):
            rows = gcal.events_for_day(self.cals, dt.date(2026,10,21))
        self.assertEqual(len(rows), 3)
        self.assertEqual(rows[0][5], 'Celodenní')
        self.assertEqual(rows[1][2], '09:00')
        self.assertEqual(rows[2][5], 'Každou středu')
        self.assertEqual(gcal.safe_field(rows[1][5]), 'Schůzka%7Cklient')
        self.assertEqual(gcal.safe_field(rows[1][6]), 'Praha%7Ckancelář')

    def test_dst_and_multiday(self):
        with patch.object(gcal, 'api_json', return_value={'items':[
                {'summary':'Přes půlnoc',
                 'start':{'dateTime':'2026-10-20T23:30:00+02:00'},
                 'end':{'dateTime':'2026-10-21T01:00:00+02:00'}}]}):
            rows = gcal.events_for_day(self.cals,dt.date(2026,10,21))
        self.assertEqual(rows[0][2], '00:00')
        self.assertEqual(rows[0][3], '01:00')

    def test_month_ignores_daily_blocks_and_marks_only_one_off_events(self):
        items = [
            {"summary":"Pracovní blok", "recurringEventId":"daily-series",
             "start":{"dateTime":"2026-10-21T08:00:00+02:00"},
             "end":{"dateTime":"2026-10-21T12:00:00+02:00"}},
            {"summary":"Přesunutý pracovní blok", "recurringEventId":"daily-series",
             "originalStartTime":{"dateTime":"2026-10-22T08:00:00+02:00"},
             "start":{"dateTime":"2026-10-22T13:00:00+02:00"},
             "end":{"dateTime":"2026-10-22T15:00:00+02:00"}},
            {"summary":"Schůzka", "start":{"dateTime":"2026-10-21T15:00:00+02:00"},
             "end":{"dateTime":"2026-10-21T16:00:00+02:00"}},
            {"summary":"Telefonát", "start":{"dateTime":"2026-10-23T13:00:00+02:00"},
             "end":{"dateTime":"2026-10-23T13:30:00+02:00"}},
            {"summary":"Odmítnutý hovor", "attendees":[{"self":True,"responseStatus":"declined"}],
             "start":{"dateTime":"2026-10-20T08:00:00+02:00"},
             "end":{"dateTime":"2026-10-20T09:00:00+02:00"}},
            {"summary":"Zrušená schůzka", "status":"cancelled",
             "start":{"dateTime":"2026-10-24T08:00:00+02:00"},
             "end":{"dateTime":"2026-10-24T09:00:00+02:00"}},
        ]
        with patch.object(gcal, 'api_json', return_value={"items": items}):
            bits = gcal.markers_for_month(self.cals,"2026-10")
        self.assertEqual(bits, (1 << 20) | (1 << 22))

    def test_month_overlapping_midnight_and_all_day_exclusive_end(self):
        items = [
            {"summary":"Noční schůzka", "start":{"dateTime":"2026-09-30T23:30:00+02:00"},
             "end":{"dateTime":"2026-10-01T01:00:00+02:00"}},
            {"summary":"Končí o půlnoci", "start":{"dateTime":"2026-10-11T23:00:00+02:00"},
             "end":{"dateTime":"2026-10-12T00:00:00+02:00"}},
            {"summary":"Dvoudenní", "start":{"date":"2026-10-30"},
             "end":{"date":"2026-11-01"}},
        ]
        with patch.object(gcal, 'api_json', return_value={"items": items}):
            bits = gcal.markers_for_month(self.cals,"2026-10")
        self.assertEqual(bits, (1 << 0) | (1 << 10) | (1 << 29) | (1 << 30))

    def test_month_uses_selected_calendars_and_page_tokens(self):
        with patch.object(gcal, 'calendar_list', return_value=self.cals):
            with contextlib.redirect_stdout(io.StringIO()):
                gcal.do_save(2)
        calls = []
        def fake_api(path, args=None):
            calls.append((path, args))
            self.assertIn('two%40group.calendar.google.com',path)
            if 'pageToken' not in args:
                return {"items": [{"summary":"Telefonát", "start":{"date":"2026-10-01"},
                                    "end":{"date":"2026-10-02"}}],
                        "nextPageToken":"page2"}
            return {"items": [{"summary":"Jednání", "start":{"date":"2026-10-10"},
                                "end":{"date":"2026-10-11"}}]}
        with patch.object(gcal, 'api_json', side_effect=fake_api):
            output=io.StringIO()
            with patch.object(gcal, 'calendar_list',return_value=self.cals):
                with contextlib.redirect_stdout(output):gcal.do_month('2026-10')
        self.assertEqual(len(calls),2)
        self.assertIn('G|MONTH|2026-10|00000201',output.getvalue())

    def test_month_unconfigured_account_no_network(self):
        out = io.StringIO()
        with patch.object(gcal, 'calendar_list', side_effect=AssertionError('network attempted')):
            with patch.object(gcal, 'load_json', return_value={}):
                with patch('sys.argv', ['calendar', 'month', '2026-10']):
                    with contextlib.redirect_stdout(out):
                        self.assertEqual(gcal.main(),0)
        self.assertEqual(out.getvalue().strip(),'G|MONTHAUTH|2026-10')

    def test_unconfigured_account_no_network(self):
        out=io.StringIO()
        with patch.object(gcal, 'calendar_list', side_effect=AssertionError('network attempted')):
            with patch.object(gcal, 'load_json', return_value={}):
                with patch('sys.argv', ['calendar','day','2026-10-21']):
                    with contextlib.redirect_stdout(out):
                        self.assertEqual(gcal.main(),0)
        self.assertEqual(out.getvalue().strip(),'G|AUTH|0')


class MeetingFilterTests(unittest.TestCase):
    """Only client meetings: TA / ST / PR followed by the client's name."""
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        saved = (gcal.SELECTED, gcal.FILTER_CONF)
        gcal.SELECTED = Path(self.tmp.name) / "google-selected.json"
        gcal.FILTER_CONF = Path(self.tmp.name) / "kalendar.conf"  # missing = defaults
        self.addCleanup(lambda: (setattr(gcal, 'SELECTED', saved[0]),
                                 setattr(gcal, 'FILTER_CONF', saved[1])))
        self.cals = [{"id": "one@group.calendar.google.com", "primary": True,
                      "summary": "Pracovní", "backgroundColor": "#83a598"}]

    @staticmethod
    def event(title, day, hour=9):
        return {"summary": title,
                "start": {"dateTime": f"2026-11-{day:02d}T{hour:02d}:00:00+01:00"},
                "end": {"dateTime": f"2026-11-{day:02d}T{hour + 1:02d}:00:00+01:00"}}

    def titles_for(self, items, day=12):
        with patch.object(gcal, 'api_json', return_value={"items": items}):
            return [row[5] for row in gcal.events_for_day(self.cals, dt.date(2026, 11, day))]

    def test_default_codes_and_formats(self):
        p = gcal.meeting_filter()
        for title in ("TA Jan Novák", "ST - Novák Jan", "PR: Jana Dvořáková",
                      "  TA–Petr Svoboda", "PR/Karel Malý"):
            self.assertTrue(p.match(title), title)
        for title in ("TA", "TAJan Novák", "ta jan novák", "Pracovní blok", "Stáž",
                      "Školení ST", "Pevná akce", "PRO klient", "Porada týmu", ""):
            self.assertFalse(p.match(title), title)

    def setup_tasks(self, tasks, scope=None):
        token = {"refresh_token": "r", "access_token": "a", "expires_at": 4e9}
        if scope:
            token["scope"] = scope
        saved = gcal.TOKEN
        gcal.TOKEN = Path(self.tmp.name) / "google-token.json"
        gcal.private_json_write(gcal.TOKEN, token)
        self.addCleanup(lambda: setattr(gcal, 'TOKEN', saved))
        calls = []
        def fake_tasks(path, args=None):
            calls.append((path, args))
            if path == "/users/@me/lists":
                return {"items": [{"id": "list1", "title": "Moje úkoly"}]}
            self.assertEqual(args["showCompleted"], "false")
            return {"items": tasks}
        gcal.FILTER_CONF.write_text("ukoly = ano\n")
        patcher = patch.object(gcal, 'tasks_api_json', side_effect=fake_tasks)
        patcher.start(); self.addCleanup(patcher.stop)
        return calls

    def test_tasks_in_day_program(self):
        self.setup_tasks([
            {"title": "ST Petr Malý", "due": "2026-11-12T00:00:00.000Z"},
            {"title": "Zavolat do banky", "due": "2026-11-12T00:00:00.000Z"},
            {"title": "PR Eva Nová", "due": "2026-11-12T00:00:00.000Z", "status": "completed"},
            {"title": "TA Jan Novák", "due": "2026-11-13T00:00:00.000Z"},   # another day
            {"title": "TA bez termínu"}])
        events = [MeetingFilterTests.event("TA Jan Novák", 12, 9),
                  MeetingFilterTests.event("Školení", 12, 13),
                  {"summary": "PR Karel Dvořák", "start": {"date": "2026-11-12"},
                   "end": {"date": "2026-11-13"}}]
        out = io.StringIO()
        with patch.object(gcal, 'calendar_list', return_value=self.cals), \
             patch.object(gcal, 'api_json', return_value={"items": events}), \
             contextlib.redirect_stdout(out):
            gcal.do_day("2026-11-12")
        lines = [l for l in out.getvalue().splitlines() if l.startswith("G|EV|")]
        # all-day event, then the task, then timed meetings
        self.assertEqual(lines, ["G|EV|Celý den|~|#83a598|PR Karel Dvořák|~",
                                 "G|EV|Úkol|~|#fabd2f|ST Petr Malý|Moje úkoly",
                                 "G|EV|09:00|10:00|#83a598|TA Jan Novák|~"])

    def test_tasks_in_month_dots(self):
        calls = self.setup_tasks([
            {"title": "TA Jan Novák", "due": "2026-11-03T00:00:00.000Z"},
            {"title": "Úklid", "due": "2026-11-04T00:00:00.000Z"},
            {"title": "PR Eva Nová", "due": "2026-12-01T00:00:00.000Z"}])  # next month
        out = io.StringIO()
        with patch.object(gcal, 'calendar_list', return_value=self.cals), \
             patch.object(gcal, 'api_json', return_value={"items": [
                 MeetingFilterTests.event("ST Petra Malá", 10)]}), \
             contextlib.redirect_stdout(out):
            gcal.do_month("2026-11")
        self.assertIn(f"G|MONTH|2026-11|{(1 << 2) | (1 << 9):08x}", out.getvalue())
        self.assertEqual(calls[1][1]["dueMin"], "2026-10-31T00:00:00Z")

    def test_tasks_without_permission_show_hint_and_keep_events(self):
        calls = self.setup_tasks([], scope=gcal.SCOPE_CALENDAR)  # old login
        rows = gcal.task_rows_for_day(dt.date(2026, 11, 12))
        self.assertEqual(len(calls), 0, "no API call without the Tasks permission")
        self.assertEqual(rows[0][2], "Úkoly")
        self.assertIn("google-calendar.py auth", rows[0][5])
        self.assertEqual(gcal.task_bits_for_month(dt.date(2026, 11, 1), dt.date(2026, 12, 1)), 0)

    def test_tasks_403_from_google_shows_hint(self):
        self.setup_tasks([])
        err = urllib.error.HTTPError("u", 403, "Forbidden", {}, None)
        with patch.object(gcal, 'tasks_api_json', side_effect=err):
            rows = gcal.task_rows_for_day(dt.date(2026, 11, 12))
        self.assertIn("Tasks API", rows[0][5])

    def test_tasks_switched_off(self):
        calls = self.setup_tasks([{"title": "TA Jan Novák", "due": "2026-11-12T00:00:00.000Z"}])
        gcal.FILTER_CONF.write_text("ukoly = ne\n")
        self.assertEqual(gcal.task_rows_for_day(dt.date(2026, 11, 12)), [])
        self.assertEqual(calls, [])

    def test_tasks_off_by_default(self):
        self.assertFalse(gcal.tasks_enabled())
        with patch.object(gcal, 'tasks_api_json', side_effect=AssertionError("network")):
            self.assertEqual(gcal.task_rows_for_day(dt.date(2026, 11, 12)), [])
            self.assertEqual(gcal.task_bits_for_month(dt.date(2026, 11, 1), dt.date(2026, 12, 1)), 0)

    def test_login_asks_tasks_permission_only_when_enabled(self):
        self.assertEqual(gcal.auth_scopes(), gcal.SCOPE_CALENDAR)
        gcal.FILTER_CONF.write_text("ukoly = ano\n")
        self.assertIn("tasks.readonly", gcal.auth_scopes())
        self.assertIn("calendar.readonly", gcal.auth_scopes())

    def test_day_program_shows_only_meetings(self):
        items = [self.event("TA Jan Novák", 12, 9), self.event("Školení produktů", 12, 10),
                 self.event("ST Petra Malá", 12, 13), self.event("Pevná akce – porada", 12, 14),
                 {"summary": "Celý den: dovolená", "start": {"date": "2026-11-12"},
                  "end": {"date": "2026-11-13"}},
                 self.event("PR Karel Dvořák", 12, 16), {"start": {"date": "2026-11-12"},
                                                          "end": {"date": "2026-11-13"}}]
        self.assertEqual(self.titles_for(items),
                         ["TA Jan Novák", "ST Petra Malá", "PR Karel Dvořák"])

    def test_month_dots_only_for_meetings(self):
        items = [self.event("Školení", 3), self.event("TA Jan Novák", 5),
                 self.event("Pevná akce", 7), self.event("PR Eva Nová", 9)]
        with patch.object(gcal, 'api_json', return_value={"items": items}):
            bits = gcal.markers_for_month(self.cals, "2026-11")
        self.assertEqual(bits, (1 << 4) | (1 << 8))

    def test_config_codes_and_switch_off(self):
        gcal.FILTER_CONF.write_text("# vlastní zkratky\nzkratky = TA, SV\n")
        items = [self.event("TA Jan Novák", 12, 9), self.event("SV Petr Malý", 12, 10),
                 self.event("ST Eva Nová", 12, 11)]
        self.assertEqual(self.titles_for(items), ["TA Jan Novák", "SV Petr Malý"])
        gcal.FILTER_CONF.write_text("jen_schuzky = ne\n")
        self.assertIsNone(gcal.meeting_filter())
        self.assertEqual(len(self.titles_for(items)), 3)
        gcal.FILTER_CONF.write_text("zkratky =\n")  # empty list keeps the defaults
        self.assertTrue(gcal.meeting_filter().match("PR Karel Malý"))

    def test_example_config_matches_defaults(self):
        text = (SCRIPT.parent / "kalendar.conf.example").read_text()
        values = dict(line.split("#", 1)[0].strip().split(" = ", 1)
                      for line in text.splitlines() if line.split("#", 1)[0].strip())
        self.assertEqual(values, {"jen_schuzky": "ano", "ukoly": "ne", "zkratky": "TA ST PR"})

if __name__ == '__main__': unittest.main()
