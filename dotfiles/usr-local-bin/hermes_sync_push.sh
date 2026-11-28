#!/usr/bin/env bash
#
# hermes_sync_push.sh — bezpečně zazálohuje stav Hermes Agenta na Google
# Drive. Volá se automaticky při vypínání/restartu počítače (viz
# hermes-sync-shutdown.service), ale dá se spustit i ručně.
#
# Nesynchronizuje .env, auth.json, config.yaml (tajemství a nastavení
# vázané na konkrétní stroj) ani logs/cron (zbytečný balast).
#
# DŮLEŽITÉ: uprav proměnnou REMOTE podle stroje, na kterém skript běží:
#   - kancelář: "OVB Aktualne backup"
#   - doma:     "ovb_gdrive"

set -u

RUN_AS_USER="dl"
HERMES_DIR="/home/${RUN_AS_USER}/.hermes"
REMOTE="ovb_gdrive"   # <-- uprav na "ovb_gdrive" na druhém stroji
REMOTE_DIR="${REMOTE}:_Hermes_sync"
SNAPSHOT="/tmp/hermes_state_snapshot.db"
LOG="/home/${RUN_AS_USER}/.local/state/hermes-sync/push.log"

mkdir -p "$(dirname "$LOG")"
run_as_dl() {
    runuser -u "$RUN_AS_USER" -- "$@"
}
run_as_dl mkdir -p "$(dirname "$LOG")"
chown "$RUN_AS_USER:$RUN_AS_USER" "$(dirname "$LOG")" 2>/dev/null || true
log() { run_as_dl bash -c "echo \"[\$(date '+%Y-%m-%d %H:%M:%S')] \$1\" >> \"$LOG\"" _ "$1"; }

log "Spouštím push (shutdown hook)."

# Bezpečný snapshot state.db i za běhu Hermese (funguje i při zápisu)
if ! run_as_dl sqlite3 "$HERMES_DIR/state.db" ".backup '$SNAPSHOT'" 2>>"$LOG"; then
    log "CHYBA: sqlite3 .backup selhal."
    exit 1
fi

if ! run_as_dl rclone copy "$HERMES_DIR/SOUL.md" "$REMOTE_DIR/" >> "$LOG" 2>&1; then
    log "CHYBA: nahrání SOUL.md selhalo."
fi

if ! run_as_dl rclone copy "$HERMES_DIR/memories" "$REMOTE_DIR/memories" >> "$LOG" 2>&1; then
    log "CHYBA: nahrání memories/ selhalo."
fi

if ! run_as_dl rclone copy "$HERMES_DIR/sessions" "$REMOTE_DIR/sessions" >> "$LOG" 2>&1; then
    log "CHYBA: nahrání sessions/ selhalo."
fi

if ! run_as_dl rclone copy "$SNAPSHOT" "$REMOTE_DIR/" >> "$LOG" 2>&1; then
    log "CHYBA: nahrání state.db snapshotu selhalo."
    exit 1
fi

rm -f "$SNAPSHOT"
log "Push dokončen v pořádku."
exit 0
