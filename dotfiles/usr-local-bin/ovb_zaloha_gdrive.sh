#!/usr/bin/env bash
set -Eeuo pipefail
umask 077

SRC="$HOME/Dokumenty/_OVB/__Aktuálně"
DST="OVB Aktualne backup:_OVB/__Aktuálně"
LOG="$HOME/.local/share/ovb_gdrive_backup.log"
STATE="$HOME/.local/state/ovb-zaloha"
VERSIONS="$HOME/.local/state/prioritizace-sync/backups"
PRIORITY="$SRC/_Potenciál/Prioritizace_ukolu.xlsx"
REMOTE_VERSIONS="$DST/_Potenciál/zalohy"
KEEP_VERSIONS=200   # kolik verzí tabulky ponechat (lokálně i na Disku)
# jen soubory, které vytváří tento skript – jiné soubory ve složce zalohy se nikdy nemažou
VERSION_RE='^Prioritizace_ukolu_[0-9]{8}_[0-9]{6}_[0-9]+\.xlsx$'

mkdir -p "$(dirname "$LOG")" "$STATE" "$VERSIONS"
exec 9>"$STATE/backup.lock"
flock -n 9 || exit 0

log() {
  printf '[%s] %s\n' "$(date '+%F %T')" "$*" >>"$LOG"
}

failed() {
  local rc="$1"
  trap - ERR
  log "CHYBA: záloha nedokončena, návratový kód $rc." || true
  if command -v notify-send >/dev/null 2>&1; then
    notify-send -u critical "OVB záloha selhala" \
      "Podrobnosti: $LOG" || true
  fi
  exit "$rc"
}
trap 'failed "$?"' ERR

# Promazání starých verzí. Názvy obsahují datum a čas, takže abecední řazení = chronologické.
# Volá se jako `prune_… || log …` – případná chyba zálohu neshodí.
prune_local() {
  local old
  old=$(find "$VERSIONS" -maxdepth 1 -type f -printf '%f\n' | grep -E "$VERSION_RE" | sort | head -n -"$KEEP_VERSIONS") || true
  [[ -z "$old" ]] && return 0
  printf '%s\n' "$old" | (cd "$VERSIONS" && xargs -d '\n' rm -f --)
  log "Lokálně smazáno starých verzí tabulky: $(printf '%s\n' "$old" | wc -l)."
}
prune_remote() {   # smazané soubory jdou na Disku do koše
  local list old n
  list=$(rclone lsf "$REMOTE_VERSIONS" --files-only --max-depth 1 --drive-skip-gdocs) || return 1
  old=$(printf '%s\n' "$list" | grep -E "$VERSION_RE" | sort | head -n -"$KEEP_VERSIONS") || true
  [[ -z "$old" ]] && return 0
  n=$(printf '%s\n' "$old" | wc -l)
  printf '%s\n' "$old" | rclone delete "$REMOTE_VERSIONS" --files-from-raw - --max-depth 1 \
    --drive-skip-gdocs --log-file "$LOG" --log-level NOTICE || return 1
  log "Na Disku přesunuto do koše starých verzí tabulky: $n."
}

log "Skript spuštěn."

if [[ ! -d "$SRC" ]]; then
  log "Zdrojová složka neexistuje: $SRC"
  failed 1
fi

# Verzovaná kopie tabulky před hlavním přenosem.
# Při chybě uploadu se příště znovu použije stejná kopie.
# Chybějící tabulka zálohu neshodí – zbytek složky se zálohuje dál
# (tabulku obnoví ze Disku ovb-tabulka-sync).
if [[ -f "$PRIORITY" ]]; then
  shopt -s nullglob
  snapshots=("$VERSIONS"/Prioritizace_ukolu_*.xlsx)
  latest=""
  for candidate in "${snapshots[@]}"; do
    if [[ -z "$latest" || "$candidate" > "$latest" ]]; then
      latest="$candidate"
    fi
  done

  new_version=0
  if [[ -z "$latest" ]] || ! cmp -s -- "$PRIORITY" "$latest"; then
    latest="$VERSIONS/Prioritizace_ukolu_$(date +%Y%m%d_%H%M%S_%N).xlsx"
    cp -- "$PRIORITY" "$latest.tmp"
    mv -- "$latest.tmp" "$latest"
    log "Vytvořena nová lokální verze tabulky."
    new_version=1
  fi

  rclone copyto "$latest" "$REMOTE_VERSIONS/$(basename "$latest")" \
    --log-file "$LOG" --log-level INFO
  log "Verzovaná kopie tabulky na Drive ověřena příkazem copyto."

  # promazávat jen po vzniku nové verze (jinak není co mazat) a jednou denně pro jistotu
  if (( new_version )) || [[ ! -f "$STATE/last-prune" ]] || \
     (( $(date +%s) - $(stat -c %Y -- "$STATE/last-prune") > 86400 )); then
    prune_local  || log "UPOZORNĚNÍ: promazání lokálních verzí selhalo."
    if prune_remote; then touch -- "$STATE/last-prune"
    else log "UPOZORNĚNÍ: promazání verzí na Disku selhalo, zkusím příště."; fi
  fi
else
  log "UPOZORNĚNÍ: tabulka Prioritizace_ukolu.xlsx nenalezena – verze přeskočena, zbytek se zálohuje."
fi

log "Spouštím hlavní přenos."
# Tabulku Prioritizace_ukolu.xlsx synchronizuje samostatně ovb-tabulka-sync (pull+push, kontrola konfliktů),
# proto ji zde vynecháváme. --update: starší lokální soubor nikdy nepřepíše novější na Disku.
rclone copy "$SRC" "$DST" \
  --update \
  --timeout 5m --contimeout 30s \
  --exclude '/_Potenciál/Prioritizace_ukolu.xlsx' \
  --exclude '.~lock.*' \
  --create-empty-src-dirs \
  --stats 1m \
  --stats-one-line \
  --drive-skip-gdocs \
  --exclude '/_AI_[Kk]nowledge/**' \
  --exclude 'node_modules/**' --exclude '.git/**' \
  --exclude 'venv/**' --exclude '.venv/**' \
  --log-file "$LOG" \
  --log-level INFO

date --iso-8601=seconds >"$STATE/last-success.tmp"
mv -- "$STATE/last-success.tmp" "$STATE/last-success"
log "Záloha úspěšně dokončena."
