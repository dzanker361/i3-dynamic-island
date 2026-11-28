#!/usr/bin/env bash
#
# hermes_sync_pull.sh — automaticky stáhne poslední stav Hermes Agenta
# z Google Drive při startu/přihlášení, PŘED tím, než začneš pracovat.
#
# Bezpečnostní pojistka: před přepsáním si zazálohuje aktuální lokální
# stav do ~/.local/state/hermes-sync/backups/<timestamp>/ (drží posledních
# 5 záloh), pro případ že by autopull stáhl něco nechtěného (např. po
# pádu systému bez proběhlého push).
#
# DŮLEŽITÉ: uprav REMOTE podle stroje:
#   - kancelář: "OVB Aktualne backup"
#   - doma:     "ovb_gdrive"
#
# Spouští se přes uživatelskou systemd službu hermes-sync-pull.service
# (WantedBy=default.target), tedy jednou při každém přihlášení.

set -u

: "${HOME:=$(getent passwd "$(id -u)" | cut -d: -f6)}"

HERMES_DIR="$HOME/.hermes"
HERMES_BIN="$HOME/.local/bin/hermes"
REMOTE="ovb_gdrive"   # <-- uprav na "ovb_gdrive" na druhém stroji
REMOTE_DIR="${REMOTE}:_Hermes_sync"
BACKUP_ROOT="$HOME/.local/state/hermes-sync/backups"
LOG="$HOME/.local/state/hermes-sync/pull.log"
MAX_BACKUPS=5

mkdir -p "$BACKUP_ROOT"
mkdir -p "$(dirname "$LOG")"
log() { echo "[$(date '+%Y-%m-%d %H:%M:%S')] $1" >> "$LOG"; }

log "Spouštím automatický pull (login hook)."

# --- Bezpečnostní záloha aktuálního lokálního stavu ---
BACKUP_DIR="$BACKUP_ROOT/$(date '+%Y%m%d_%H%M%S')"
mkdir -p "$BACKUP_DIR"
for item in state.db SOUL.md memories sessions; do
    if [[ -e "$HERMES_DIR/$item" ]]; then
        cp -a "$HERMES_DIR/$item" "$BACKUP_DIR/" 2>>"$LOG"
    fi
done
log "Lokální záloha před pullem uložena do $BACKUP_DIR"

# Prořezání starých záloh (nech posledních $MAX_BACKUPS)
# shellcheck disable=SC2012
ls -1dt "$BACKUP_ROOT"/*/ 2>/dev/null \
    | tail -n +"$((MAX_BACKUPS + 1))" \
    | while IFS= read -r old_backup; do
        rm -rf -- "$old_backup"
        log "Smazána stará záloha: $old_backup"
      done

# --- Zastav gateway, ať nedrží state.db otevřenou během přepisu ---
"$HERMES_BIN" gateway stop >>"$LOG" 2>&1 || log "Gateway nebyla spuštěná (v pořádku)."

# --- Stažení aktuálního stavu z Drive ---
if ! rclone copy "$REMOTE_DIR" "$HERMES_DIR" \
    --exclude ".env" --exclude "auth.json" --exclude "config.yaml" \
    --exclude "gateway.sock" --exclude "*.pid" \
    >>"$LOG" 2>&1; then
    log "CHYBA: rclone copy selhal — lokální stav zůstal beze změny (viz záloha $BACKUP_DIR)."
    exit 1
fi
log "Pull dokončen v pořádku."

# --- Znovu nastartuj gateway ---
if "$HERMES_BIN" gateway start >>"$LOG" 2>&1; then
    log "Gateway znovu spuštěna."
else
    log "VAROVÁNÍ: gateway se nepodařilo spustit automaticky, spusť ručně."
fi

exit 0
