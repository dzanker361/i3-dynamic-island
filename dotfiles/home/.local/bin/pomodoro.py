#!/usr/bin/env python3
"""
Pomodoro daemon pro i3/polybar.

Sekvence (opakuje se donekonečna):
  1. Práce A    – 45 min
  2. Pauza A    – 15 min
  3. Práce B    – 25 min
  4. Pauza B    –  5 min
  5. Dlouhá pauza – 30 min
  → zpět na 1.

Vše běží automaticky bez zásahu.
Stav: ~/.local/share/pomodoro/state  (JSON)
FIFO: ~/.local/share/pomodoro/cmd    (toggle / skip / reset / reload)
Cfg:  ~/.config/pomodoro/config      (INI)
"""

import os
import sys
import time
import json
import signal
import subprocess
import threading
import configparser
import pathlib

# ── Cesty ──────────────────────────────────────────────────────────────────
STATE_DIR   = pathlib.Path.home() / ".local/share/pomodoro"
CONFIG_DIR  = pathlib.Path.home() / ".config/pomodoro"
STATE_FILE  = STATE_DIR / "state"
FIFO_PATH   = STATE_DIR / "cmd"
CONFIG_FILE = CONFIG_DIR / "config"
PID_FILE    = STATE_DIR / "pid"

# ── Výchozí konfigurace ────────────────────────────────────────────────────
DEFAULTS = {
    "work_a_min":     "45",
    "break_a_min":    "15",
    "work_b_min":     "25",
    "break_b_min":    "10",
    "work_c_min":     "45",
    "long_break_min": "30",
    "sound_file":     str(pathlib.Path.home() / ".config/pomodoro/bell.mpga"),
    "sound_cmd":      "mpv --no-terminal --volume=80 '{sound_file}'",
}

# ── Sekvence fází: (id, nerd-font ikona, popis, config_klíč) ───────────────
# Supercyklus: 45 → 15 → 25 → 10 → 45 → 30 → opakuj  (celkem 170 min)
SEQUENCE = [
    ("work_a",      "󰔟",  "Práce A",       "work_a_min"),
    ("break_a",     "󰒲",  "Pauza A",       "break_a_min"),
    ("work_b",      "󰔟",  "Práce B",       "work_b_min"),
    ("break_b",     "󰒲",  "Pauza B",       "break_b_min"),
    ("work_c",      "󰔟",  "Práce C",       "work_c_min"),
    ("long_break",  "󰒳",  "Dlouhá pauza", "long_break_min"),
]

# ───────────────────────────────────────────────────────────────────────────

def load_config():
    cfg = configparser.ConfigParser()
    cfg.read_dict({"pomodoro": DEFAULTS})
    if CONFIG_FILE.exists():
        cfg.read(CONFIG_FILE)
    return cfg["pomodoro"]

def ensure_dirs():
    STATE_DIR.mkdir(parents=True, exist_ok=True)
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)

def ensure_fifo():
    if FIFO_PATH.exists():
        import stat as _stat
        if not _stat.S_ISFIFO(os.stat(FIFO_PATH).st_mode):
            FIFO_PATH.unlink()
    if not FIFO_PATH.exists():
        os.mkfifo(FIFO_PATH)

def write_state(state: dict):
    tmp = STATE_FILE.with_suffix(".tmp")
    tmp.write_text(json.dumps(state))
    tmp.replace(STATE_FILE)

def notify(title: str, body: str = ""):
    subprocess.Popen(
        ["notify-send", "-u", "normal", "-t", "5000", title, body],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )

def play_sound(cfg):
    sound_file = os.path.expanduser(cfg["sound_file"])
    if not os.path.exists(sound_file):
        return
    # Sestavit příkaz – expandovat {sound_file} a oříznout přebytečné uvozovky
    cmd = cfg["sound_cmd"].replace("{sound_file}", sound_file)
    subprocess.Popen(
        cmd, shell=True,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )

def phase_duration(seq_index: int, cfg) -> int:
    _, _, _, cfg_key = SEQUENCE[seq_index]
    return int(cfg[cfg_key]) * 60

def format_time(seconds: int) -> str:
    m, s = divmod(max(0, seconds), 60)
    return f"{m:02d}:{s:02d}"

# ── Timer ──────────────────────────────────────────────────────────────────

class PomodoroTimer:
    def __init__(self):
        self.cfg             = load_config()
        self.seq_idx         = 0
        self.supercycle      = 1
        self.remaining       = phase_duration(0, self.cfg)
        self.running         = False
        self.paused_by_user  = False
        self._lock           = threading.Lock()
        self._stop           = False

    def get_state(self) -> dict:
        phase_id, label, name, _ = SEQUENCE[self.seq_idx]
        return {
            "phase":      phase_id,
            "seq_idx":    self.seq_idx,
            "supercycle": self.supercycle,
            "remaining":  self.remaining,
            "running":    self.running,
            "label":      label,
            "phase_name": name,
            "display":    format_time(self.remaining),
            "total":      phase_duration(self.seq_idx, self.cfg),
        }

    # ── příkazy ────────────────────────────────────────────────────────────

    def cmd_toggle(self):
        with self._lock:
            self.running = not self.running
            self.paused_by_user = not self.running

    def cmd_skip(self):
        with self._lock:
            self._advance(forced=True)

    def cmd_reset(self):
        with self._lock:
            self.seq_idx        = 0
            self.supercycle     = 1
            self.remaining      = phase_duration(0, self.cfg)
            self.running        = False
            self.paused_by_user = False
            notify("🔄 Pomodoro resetováno", "")

    def cmd_reload(self):
        with self._lock:
            self.cfg       = load_config()
            self.remaining = phase_duration(self.seq_idx, self.cfg)
            notify("⚙️ Konfigurace načtena", "")

    # ── přechod na další fázi ──────────────────────────────────────────────

    def _advance(self, forced: bool = False):
        """Přejde na další fázi. Volat pod self._lock."""
        play_sound(self.cfg)

        # Pokud dokončujeme long_break (index 4 = poslední), zvýšíme supercyklus
        if self.seq_idx == len(SEQUENCE) - 1:
            self.supercycle += 1

        self.seq_idx   = (self.seq_idx + 1) % len(SEQUENCE)
        self.remaining = phase_duration(self.seq_idx, self.cfg)

        phase_id, label, name, _ = SEQUENCE[self.seq_idx]
        notify(f"{label}  {name}", f"Supercyklus #{self.supercycle}")

        # Automaticky pokračovat, pokud uživatel ručně nepozastavil
        self.running = not self.paused_by_user

    # ── tik ────────────────────────────────────────────────────────────────

    def tick(self):
        with self._lock:
            if not self.running:
                return
            self.remaining -= 1
            if self.remaining <= 0:
                self._advance()

    def stop(self):
        self._stop = True

# ── FIFO reader vlákno ─────────────────────────────────────────────────────

def fifo_reader(timer: PomodoroTimer):
    while not timer._stop:
        try:
            with open(FIFO_PATH, "r") as fifo:
                for line in fifo:
                    cmd = line.strip().lower()
                    if cmd == "toggle":
                        timer.cmd_toggle()
                    elif cmd == "skip":
                        timer.cmd_skip()
                    elif cmd == "reset":
                        timer.cmd_reset()
                    elif cmd == "reload":
                        timer.cmd_reload()
        except Exception:
            time.sleep(0.1)

# ── Daemon hlavní smyčka ───────────────────────────────────────────────────

def run_daemon():
    ensure_dirs()
    ensure_fifo()
    PID_FILE.write_text(str(os.getpid()))

    timer = PomodoroTimer()
    write_state(timer.get_state())
    play_sound(timer.cfg)

    t = threading.Thread(target=fifo_reader, args=(timer,), daemon=True)
    t.start()

    def handle_signal(sig, frame):
        timer.stop()
        PID_FILE.unlink(missing_ok=True)
        sys.exit(0)

    signal.signal(signal.SIGTERM, handle_signal)
    signal.signal(signal.SIGINT, handle_signal)

    last = time.monotonic()
    while not timer._stop:
        now = time.monotonic()
        if now - last >= 1.0:
            timer.tick()
            last = now
            write_state(timer.get_state())
        time.sleep(0.05)

# ── CLI helper ─────────────────────────────────────────────────────────────

def send_cmd(cmd: str):
    if not FIFO_PATH.exists():
        print(f"Chyba: daemon neběží ({FIFO_PATH})", file=sys.stderr)
        sys.exit(1)
    with open(FIFO_PATH, "w") as f:
        f.write(cmd + "\n")

# ── Polybar výstup ─────────────────────────────────────────────────────────

def polybar_output():
    if not STATE_FILE.exists():
        print("󰔟 --:--")
        return
    try:
        state   = json.loads(STATE_FILE.read_text())
        label   = state.get("label", "󰔟")
        display = state.get("display", "--:--")
        running = state.get("running", False)
        cycle   = state.get("supercycle", 1)
        pause   = "" if running else " ⏸"
        print(f"{label} {display}{pause}  #{cycle}")
    except Exception:
        print("󰔟 --:--")

# ── Entry point ────────────────────────────────────────────────────────────

if __name__ == "__main__":
    if len(sys.argv) < 2:
        run_daemon()
    else:
        cmd = sys.argv[1]
        if cmd == "daemon":
            run_daemon()
        elif cmd in ("toggle", "skip", "reset", "reload"):
            send_cmd(cmd)
        elif cmd == "status":
            polybar_output()
        else:
            print(f"Neznámý příkaz: {cmd}")
            print("Použití: pomodoro.py [daemon|toggle|skip|reset|reload|status]")
            sys.exit(1)
