# AGENTS.md

Standalone X11 status bar ("i3 Dynamic Island") replacing Polybar, plus helper
daemon, work timers, Google Calendar, Caffeine sidecar, and a native notes
editor. User-facing text, logs, and docs are Czech; keep new strings Czech.
Release notes are append-only `README-v*.md` files — add a new one per release.
The root `README.md` is only a pointer; `README-CAFFEINE.md` covers the current
1.0.18 build and its timer/Caffeine changes.

## Install (1.0.22+)

- `bash install-v<VERSION>.sh [--zkouska]` (2.1.0+: named after its version,
  e.g. `install-v2.1.0.sh`; `install.sh` before) is the entry point: git project in
  `~/.config/i3-dynamic-island`, 3-way merge of user edits (`base/`), then `install-arch.sh`.
  Configs: `~/.config/i3-island/timer.conf`, `kalendar.conf`.

## Build and test

- `make` (or `make -B -j2 all`) builds `i3-island`, `i3-helper`, `quick-notes-x11`.
  Requires `pkg-config`, X11, json-c. Xft/fontconfig enable real fonts via
  `HAVE_XFT`; without them `make` still succeeds but `install-local.sh` rejects
  the binary because it does not link `libXft`.
- `make test` builds everything, then runs `python3 -m unittest discover -s tests -v`.
- Single test: `python3 -m unittest tests.test_worktimer -v`, or
  `python3 -m unittest discover -s tests -p 'test_weather.py' -v`.
- Tests are offline (HTTP and `curl` are mocked); no display is needed. Several
  tests compile snippets extracted from `i3-island.c` with `cc -Werror` and
  assert exact source substrings, so renaming/moving functions or reformatting
  can break tests even when behavior is unchanged. Run `make test` after edits.

## Architecture

- `i3-island.c` — X11 UI: dock windows, popups, clicks/keys, i3 IPC listener.
  Never put network calls or external commands in its event loop.
- `i3-helper.c` — sidecar: weather/update/network/battery polling, timer state,
  Google subprocesses, Caffeine sidecar. Talks to the UI over a Unix socket with
  newline-delimited `X|...` lines (`T|` timer, `W|` weather, `G|` Google,
  `F|` caffeine, `B|` battery, `N|`/`E|` notices, `S|` sound, `A|` launcher
  results); UI sends `C|...` (`C|L|...` = launcher). Prefixes must never
  overlap. The helper main loop sleeps in `poll()` until the next deadline;
  do not reintroduce a fixed sleep.
- Launcher (1.0.26, Alt+Space): `island-launcher.h` (shared with dwm Island
  3.6) holds the index, fuzzy search, ranking/history, calculator and
  launching; it runs in the helper only. The UI (popup 12) draws the rows,
  handles keys, focuses windows over i3 IPC and runs island actions.
  1.0.27: one-letter prefixes (`il_service`): `y` YouTube (yt-dlp child of the
  helper, results through a pipe, history shared with youtube-rofi.sh),
  `t` Twitch and `m` mrkaj.me (browser), `k` client folders. Default key is
  Super+F (`[launcher] key`).
- `i3-island-session` — supervisor used by i3: per-user flock, starts helper,
  kills it on exit. `restart-live.sh` restarts only Island; never `i3-msg restart`.
- Header-only, X11-free logic compiled directly by tests: `island-worktimer.h`,
  `island-ui-model.h`, `i3-notes-target.h`, `island-czech-date.h`,
  `island-launcher.h`. Keep them libc-only.
- `quick-notes-x11.c` notes editor; `google-calendar.py` on-demand read-only OAuth
  client; `caffeine-session.py` idle/sleep/dunst/xidlehook guard;
  `island-autostart.py` i3 config editor.

## Runtime and state

- Installed layout: `~/.local/bin/i3-island`, `~/.local/bin/i3-island-session`,
  `~/.local/libexec/i3-island/{i3-helper,quick-notes-x11,google-calendar.py,island-weather.sh,caffeine-session.py}`.
- State in `${XDG_STATE_HOME:-~/.local/state}/i3-island/` (`timer-v3.state`,
  legacy `timer.state`, `timer-report.csv`, `timer.state.sound`, `island-live.log`,
  `backups/`); notes in `.../quick-notes/notes.json`; weather cache in
  `${XDG_CACHE_HOME:-~/.cache}/i3-island-weather.txt`.
- Recommended Arch entrypoint: `bash install-arch.sh` (dependency check,
  build/test, install into `~/.local`, i3 autostart, optional start). It supports
  `--no-autostart` and `--no-start` and sets `I3_ISLAND_ARCH_WRAPPER=1` when
  calling the lower-level `install-local.sh`.
- Lower-level install as a normal user (no sudo): `bash install-local.sh` then
  `bash restart-live.sh`, or `bash install-caffeine.sh` for both. Installers
  deliberately rebuild on the target; do not trust the checked-in binaries.
  Do not create a systemd unit for the panel: it needs live X11/i3 IPC, so i3
  `exec_always` autostart is the reliable path.
- `island-autostart.py` is the only sanctioned way to change i3 autostart; it
  backs up and fails closed. Do not hand-edit `~/.config/i3/config`.
  `apply-glass.sh` also fails closed on an unknown picom config hash and
  restarts picom.
- `run-test.sh` is an interactive preview requiring a live i3 + polybar; it
  kills polybar temporarily and restores it on exit. Not for headless runs.
- Test/debug overrides: `I3_ISLAND_SOCKET`, `I3_ISLAND_PREVIEW`,
  `I3_ISLAND_RESERVE`, `I3_ISLAND_DEBUG`, `I3_ISLAND_TIMER_SOUND`,
  `I3_ISLAND_CAFFEINE_SCRIPT`, `I3_ISLAND_GOOGLE_SCRIPT`,
  `I3_ISLAND_WEATHER_{LAT,LON,CITY}`.

## Conventions

- C is deliberately compact: 1-space indent, dense one-line functions, no space
  after `if(` or commas. Preserve this style; do not run a formatter.
- `|` is the IPC delimiter. Google payloads escape it as `%7C` and `%` as
  `%25`; the UI `decode()` reverses both. Czech diacritics are UTF-8 and must
  not be split mid-character.
- Timer durations/accounting are milliseconds. Day bucketing uses local time
  (midnight/DST are tested). Timers must never advance after restart or suspend;
  `wt_load` intentionally forces `running=0`.
