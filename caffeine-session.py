#!/usr/bin/env python3
"""i3 Island Caffeine guard. Starts in helper child; restores settings on exit.

No GUI event loop work or fake keyboard/mouse input. A parent watchdog restores
settings if island-helper is restarted, even when the UI disappears.
"""
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import time

RUN = True

def stop(_signal, _frame):
    global RUN
    RUN = False


def run(*argv, required=True):
    try:
        result = subprocess.run(argv, capture_output=True, text=True, timeout=4, check=False)
    except (OSError, subprocess.TimeoutExpired) as exc:
        if required:
            raise RuntimeError(f"{argv[0]}: {exc}") from exc
        return None
    if result.returncode and required:
        raise RuntimeError(f"{argv[0]}: {(result.stderr or result.stdout).strip()[:160]}")
    return result if result.returncode == 0 else None


def capture_x11():
    result = run("xset", "q")
    timer = re.search(r"timeout:\s*(\d+)\s+cycle:\s*(\d+)", result.stdout)
    if not timer:
        raise RuntimeError("Nelze zjistit původní nastavení spořiče X11")
    blank = re.search(r"prefer blanking:\s*(yes|no)", result.stdout, re.I)
    dpms = re.search(r"Standby:\s*(\d+)\s+Suspend:\s*(\d+)\s+Off:\s*(\d+)", result.stdout)
    enabled = re.search(r"DPMS is (Enabled|Disabled)", result.stdout, re.I)
    return dict(timeout=timer.group(1), cycle=timer.group(2),
                blank=(blank.group(1).lower() == "yes") if blank else None,
                dpms=dpms.groups() if dpms else None,
                enabled=(enabled.group(1).lower() == "enabled") if enabled else None)


def restore_x11(settings):
    # Restore all captured values, including an originally disabled DPMS.
    run("xset", "s", settings["timeout"], settings["cycle"], required=False)
    if settings["blank"] is not None:
        run("xset", "s", "blank" if settings["blank"] else "noblank", required=False)
    if settings["dpms"] is not None:
        run("xset", "dpms", *settings["dpms"], required=False)
    if settings["enabled"] is not None:
        run("xset", "+dpms" if settings["enabled"] else "-dpms", required=False)



def pause_xidlehook():
    """Suspend only the user's running xidlehook processes and remember them.

    An i3 setup can call an external locker from xidlehook independently of
    X11 DPMS. Pausing the already running daemon avoids rewriting i3 config.
    """
    paused = []
    for entry in Path('/proc').iterdir():
        if not entry.name.isdecimal():
            continue
        pid = int(entry.name)
        try:
            proc = entry
            if proc.stat().st_uid != os.getuid():
                continue
            if (proc / 'comm').read_text().strip() != 'xidlehook':
                continue
            status = (proc / 'status').read_text()
            state = re.search(r'^State:\s*(\S+)', status, re.M)
            if state and state.group(1) in ('T','t'):
                continue  # user had already stopped this process
            os.kill(pid, signal.SIGSTOP)
            paused.append(pid)
        except (OSError, ProcessLookupError):
            continue
    return paused


def resume_xidlehook(paused):
    for pid in paused:
        try:
            if Path(f'/proc/{pid}/comm').read_text().strip() == 'xidlehook':
                os.kill(pid, signal.SIGCONT)
        except (OSError, ProcessLookupError):
            continue

def main():
    global RUN
    for utility in ("xset", "dunstctl", "systemd-inhibit"):
        if not shutil.which(utility):
            print("ERROR|Chybí " + utility, flush=True)
            return 1
    parent = os.getppid()
    saved = None
    dunst_paused = None
    inhibited = None
    changed_xset = False
    changed_dunst = False
    stopped_xidlehook = []
    try:
        saved = capture_x11()
        result = run("dunstctl", "is-paused")
        value = result.stdout.strip().lower()
        if value not in ("true", "false"):
            raise RuntimeError("Neznámý stav dunstctl is-paused")
        dunst_paused = value == "true"
        # Start the inhibitor *before* disabling X11 idle. A short startup probe
        # avoids showing a false green state when logind denies the inhibitor.
        inhibited = subprocess.Popen(
            ["systemd-inhibit", "--mode=block", "--what=idle:sleep", "--who=i3 Island",
             "--why=Caffeine focus mode", "sleep", "infinity"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
            start_new_session=True,
        )
        time.sleep(0.3)
        if inhibited.poll() is not None:
            err = (inhibited.stderr.read().decode("utf-8", "replace") if inhibited.stderr else "").strip()
            raise RuntimeError("Systémový inhibitor nelze aktivovat" + (": " + err[:100] if err else ""))
        run("xset", "s", "off")
        changed_xset = True
        if saved["enabled"] is not None:
            run("xset", "-dpms")
        stopped_xidlehook = pause_xidlehook()
        if not dunst_paused:
            run("dunstctl", "set-paused", "true")
            changed_dunst = True
        print("READY", flush=True)
        # Nonintrusive reset of X11 screen saver while focusing. Do not send
        # synthetic input, press keys or move the cursor.
        next_reset = time.monotonic() + 20
        while RUN and os.getppid() == parent:
            if inhibited.poll() is not None:
                print("ERROR|Systémový inhibitor se ukončil", flush=True)
                break
            if time.monotonic() >= next_reset:
                run("xset", "s", "reset", required=False)
                next_reset = time.monotonic() + 20
            time.sleep(0.25)
    except Exception as exc:
        msg = str(exc).replace("|", "/").replace("\n", " ")[:160]
        print("ERROR|" + msg, flush=True)
        return 1
    finally:
        # No changes to timer sound, systemd services or screen lockers.
        resume_xidlehook(stopped_xidlehook)
        if changed_dunst and dunst_paused is False:
            run("dunstctl", "set-paused", "false", required=False)
        if changed_xset and saved is not None:
            restore_x11(saved)
        if inhibited is not None and inhibited.poll() is None:
            try:
                os.killpg(inhibited.pid, signal.SIGTERM)
                inhibited.wait(timeout=2)
            except (ProcessLookupError, subprocess.TimeoutExpired):
                try:
                    os.killpg(inhibited.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
        if inhibited is not None and inhibited.stderr:
            inhibited.stderr.close()
    return 0


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    sys.exit(main())
