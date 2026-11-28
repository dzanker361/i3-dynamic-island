#!/bin/bash
# mpd-watchdog.sh — restartuje MPD pokud nereaguje

LOG="$HOME/.config/mpd/watchdog.log"
MAX_FAILS=3
FAIL_COUNT=0

log() {
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $1" | tee -a "$LOG"
}

restart_mpd() {
    log "MPD nereaguje — restartuji..."
    systemctl --user stop mpd
    rm -f "$HOME/.config/mpd/pid"
    sleep 2
    systemctl --user start mpd
    sleep 2

    if mpc status &>/dev/null; then
        log "MPD úspěšně restartováno."
        # volitelná dunst notifikace pokud ji máš
        command -v dunstify &>/dev/null && \
            dunstify -i audio-x-generic "MPD watchdog" "Přehrávač byl restartován."
    else
        log "CHYBA: MPD se nepodařilo restartovat!"
        command -v dunstify &>/dev/null && \
            dunstify -u critical "MPD watchdog" "Restart selhal, zkontroluj log."
    fi
}

log "Watchdog spuštěn (PID $$)"

while true; do
    if ! mpc status &>/dev/null; then
        FAIL_COUNT=$((FAIL_COUNT + 1))
        log "MPD nereaguje ($FAIL_COUNT/$MAX_FAILS)..."

        if [ "$FAIL_COUNT" -ge "$MAX_FAILS" ]; then
            restart_mpd
            FAIL_COUNT=0
        fi
    else
        FAIL_COUNT=0
    fi

    sleep 10
done
