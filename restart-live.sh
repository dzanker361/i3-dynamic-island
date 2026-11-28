#!/usr/bin/env bash
# Restart a permanent Island installation without touching i3/Polybar autostart.
set -euo pipefail
BIN="$HOME/.local/bin/i3-island"
SESSION="$HOME/.local/bin/i3-island-session"
LOGDIR="$HOME/.local/state/i3-island"
[[ -n "${DISPLAY:-}" && -x "$BIN" && -x "$SESSION" ]] || {
    echo "Island není nainstalován nebo nejsi v grafické relaci X11." >&2
    exit 1
}
mkdir -p "$LOGDIR"
# End the managed program, allowing the supervising session to clean up its
# helper and release its flock. Do NOT restart i3 (and its other exec_always).
pkill -x i3-island 2>/dev/null || true
for _ in {1..40}; do
    pgrep -x i3-island >/dev/null || break
    sleep 0.1
done
if pgrep -x i3-island >/dev/null; then
    echo "Starý Island dosud běží; žádný další nespouštím." >&2
    exit 1
fi
sleep 1
nohup "$SESSION" >"$LOGDIR/island-live.log" 2>&1 </dev/null &
sleep 2
if ! pgrep -x i3-island >/dev/null; then
    echo "Island se nespustil. Zkontroluj $LOGDIR/island-live.log" >&2
    exit 1
fi
echo "Island běží natrvalo; konfigurace i3 nebyla změněna."
