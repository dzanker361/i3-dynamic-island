#!/usr/bin/env bash
# Stáhne novější soubory z Google Disku do ~/Dokumenty/_OVB/__Aktuálně (jednosměrně Disk -> lokál).
# Opačný směr (lokál -> Disk) dělá ovb_zaloha_gdrive.sh. Oba používají --update, takže vždy vyhraje novější soubor.
# Nic nemaže. Starší lokální verze, které by se přepsaly, se uloží do ~/.local/state/ovb-slozka-pull/overwritten/.
# Použití: ovb-slozka-pull.sh [--dry-run]   (--dry-run jen vypíše, co by se stáhlo)
set -Eeuo pipefail
umask 077

LOCAL="$HOME/Dokumenty/_OVB/__Aktuálně"
REMOTE="OVB Aktualne backup:_OVB/__Aktuálně"
LOG="$HOME/.local/share/ovb_slozka_pull.log"
STATE="$HOME/.local/state/ovb-slozka-pull"
BACKUPS="$STATE/overwritten"
ZALOHA_LOCK="$HOME/.local/state/ovb-zaloha/backup.lock"

DRY=()
[[ "${1:-}" == --dry-run ]] && DRY=(--dry-run)

mkdir -p "$(dirname "$LOG")" "$STATE" "$BACKUPS" "$(dirname "$ZALOHA_LOCK")"
log() { printf '[%s] %s\n' "$(date '+%F %T')" "$*" >>"$LOG"; }

# Nesmí běžet zároveň se zálohou (stejný zámek); počká nejvýše 5 minut.
exec 9>"$ZALOHA_LOCK"
flock -w 300 9 || { log "Zámek zálohy obsazen, přeskakuji."; exit 0; }

[[ -d "$LOCAL" ]] || { log "Chybí lokální složka $LOCAL"; exit 1; }

# Rotace logu
[[ -f "$LOG" && $(stat -c %s "$LOG") -gt 524288 ]] && mv -f "$LOG" "$LOG.1"

log "Start${DRY:+ (dry-run)}."
if rclone copy "$REMOTE" "$LOCAL" \
    --update \
    --drive-skip-gdocs \
    --backup-dir "$BACKUPS/$(date +%F_%H%M%S)" \
    --exclude '/_Potenciál/Prioritizace_ukolu.xlsx' \
    --exclude '/_Potenciál/zalohy/**' \
    --exclude '.~lock.*' \
    --exclude '/_AI_[Kk]nowledge/**' \
    --exclude 'node_modules/**' --exclude '.git/**' \
    --exclude 'venv/**' --exclude '.venv/**' \
    --exclude '__pycache__/**' --exclude '*.pyc' \
    --exclude 'coverage/**' --exclude '.vercel/**' --exclude '.pytest_cache/**' \
    --create-empty-src-dirs \
    --timeout 5m --contimeout 30s --retries 4 --low-level-retries 10 \
    --stats-one-line --stats 1m \
    --log-file "$LOG" --log-level INFO \
    "${DRY[@]}"; then
  echo 0 >"$STATE/fails"
  date --iso-8601=seconds >"$STATE/last-ok"
  log "Hotovo."
  # Smaž prázdné adresáře záloh a zálohy starší 30 dní
  find "$BACKUPS" -mindepth 1 -type d -empty -delete 2>/dev/null || true
  find "$BACKUPS" -type f -mtime +30 -delete 2>/dev/null || true
else
  rc=$?
  n=$(( $(cat "$STATE/fails" 2>/dev/null || echo 0) + 1 )); echo "$n" >"$STATE/fails"
  log "CHYBA: rclone skončil kódem $rc (po sobě $n)."
  (( n >= 3 )) && command -v notify-send >/dev/null &&
    notify-send -u critical "OVB stahování z Disku selhává" "Podrobnosti: $LOG" || true
  exit "$rc"
fi
