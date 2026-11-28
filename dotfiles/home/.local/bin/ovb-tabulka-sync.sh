#!/usr/bin/env bash
# ovb-tabulka-sync.sh – bezpečná obousměrná synchronizace Prioritizace_ukolu.xlsx s Google Diskem.
#
# Princip (třícestné porovnání podle MD5):
#   L = lokální soubor, R = soubor .xlsx na Disku, B = verze, na které se obě strany naposledy shodly.
#   L == R            -> nic
#   L == B, R != B    -> změnil se Disk       -> stáhnout
#   R == B, L != B    -> změnil se lokál      -> nahrát
#   jinak (obojí se změnilo / B neznámé) -> KONFLIKT: vyhraje novější čas změny,
#                                           přepsaná verze se uloží bokem + kritické upozornění
#
# Google tabulka se stejným názvem (vznikne např. „Uložit jako Tabulky Google“ v prohlížeči):
#   Když se změní po poslední synchronizaci a .xlsx se mezitím nezměnil ani lokálně, ani na Disku,
#   její obsah se exportuje do .xlsx, nahradí lokální soubor a nahraje se na Disk.
#   Když se změnil i .xlsx, nic se nepřepíše – export Google tabulky se uloží bokem + kritické upozornění.
#
# Nikdy se nepřepíše nic bez uložené kopie přepsané verze.
#
# Použití:  ovb-tabulka-sync.sh [--manual] [--dry-run]
#   --manual   vypisuje na terminál, v případě běhu jiné instance počká až 120 s
#   --dry-run  jen vypíše, co by udělal (nic nezapisuje, neposílá upozornění)

set -uo pipefail
umask 077

REMOTE_NAME="OVB Aktualne backup"
REMOTE_DIR="$REMOTE_NAME:_OVB/__Aktuálně/_Potenciál"
NAME="Prioritizace_ukolu.xlsx"
LOCAL_DIR="${OVB_LOCAL_DIR:-$HOME/Dokumenty/_OVB/__Aktuálně/_Potenciál}"
LOCAL="$LOCAL_DIR/$NAME"
REMOTE="$REMOTE_DIR/$NAME"

STATE="$HOME/.local/state/ovb-tabulka-sync"
OVER="$STATE/overwritten"
LOG="$HOME/.local/share/ovb_tabulka_sync.log"
KEEP=60
MIN_AGE=15          # s – čerstvě měněný lokální soubor (zápis právě probíhá) necháme na další běh
GS_MIN_AGE=120      # s – Google tabulku převezmeme až chvíli po poslední úpravě (ať se nepřebírá rozepsaná)
FAILS_BEFORE_ALERT=3

MANUAL=0; DRY=0
for a in "$@"; do
  case "$a" in
    --manual) MANUAL=1 ;;
    --dry-run) DRY=1; MANUAL=1 ;;
  esac
done

RC_BASE=(rclone --timeout 60s --contimeout 20s --retries 4 --low-level-retries 10)
RC=("${RC_BASE[@]}" --drive-skip-gdocs)     # pro práci se souborem .xlsx (Google tabulku nevidí)

mkdir -p "$STATE" "$OVER" "$(dirname "$LOG")" "$LOCAL_DIR"

# --- zámek ------------------------------------------------------------------
exec 9>"$STATE/lock"
if (( MANUAL )); then
  flock -w 120 9 || { echo "Synchronizace už běží, zkuste to za chvíli."; exit 0; }
else
  flock -n 9 || exit 0
fi

ERR="$(mktemp -p "$STATE" err.XXXXXX)"
trap 'rm -rf -- "$ERR" "$STATE/incoming.xlsx" "$STATE/gsheet-dl"' EXIT

# --- pomocné funkce -----------------------------------------------------------
log() {
  (( DRY )) && return 0
  if [[ -f "$LOG" ]] && (( $(stat -c %s "$LOG") > 524288 )); then mv -f "$LOG" "$LOG.1"; fi
  printf '[%s] %s\n' "$(date '+%F %T')" "$*" >>"$LOG"
}
say() { log "$*"; (( MANUAL )) && echo "$*"; return 0; }

notify() {   # notify <urgency> <klíč> <minut_mezi_opakováním> <text>
  (( DRY )) && return 0
  local urg="$1" key="$2" every="$3" body="$4" f last now
  f="$STATE/notified.$key"; now=$(date +%s); last=$(cat "$f" 2>/dev/null || echo 0)
  (( now - last < every * 60 )) && return 0
  echo "$now" >"$f"
  command -v notify-send >/dev/null 2>&1 && notify-send -u "$urg" "OVB – tabulka" "$body" || true
}

fail_soft() {  # přechodná chyba (síť, Drive) – upozorní až po opakování
  local n=0
  if (( ! DRY )); then
    n=$(( $(cat "$STATE/fails" 2>/dev/null || echo 0) + 1 )); echo "$n" >"$STATE/fails"
  fi
  log "CHYBA ($n. v řadě): $1"; (( DRY )) || tail -n 4 "$ERR" 2>/dev/null | sed 's/^/    /' >>"$LOG"
  (( MANUAL )) && { echo "CHYBA: $1"; tail -n 4 "$ERR" 2>/dev/null; }
  (( n >= FAILS_BEFORE_ALERT )) && notify critical fail 60 "Synchronizace s Diskem selhává ($n× po sobě): $1. Log: $LOG"
  exit 1
}
fail_hard() {  # chyba, která vyžaduje pozornost hned
  log "CHYBA: $1"; (( MANUAL )) && echo "CHYBA: $1"
  notify critical hard 30 "$1. Log: $LOG"
  exit 1
}
ok_done() {
  if (( ! DRY )); then echo 0 >"$STATE/fails"; date --iso-8601=seconds >"$STATE/last-ok"; fi
  exit 0
}

md5() { md5sum -- "$1" | cut -d' ' -f1; }

lo_open() {  # 0 = tabulka je otevřená v LibreOffice; zastaralý zámek (LibreOffice neběží) odstraní
  local lk="$LOCAL_DIR/.~lock.$NAME#"
  [[ -e "$lk" ]] || return 1
  pgrep -u "$(id -u)" -x soffice.bin >/dev/null 2>&1 && return 0
  if (( DRY )); then
    echo "  (zámek LibreOffice je zastaralý – LibreOffice neběží; ostrý běh ho odstraní)"
  else
    rm -f -- "$lk"; log "Odstraněn zastaralý zámek LibreOffice (LibreOffice neběží)."
  fi
  return 1
}

get_remote() {  # nastaví R_STATE (OK|MISSING|DUP), R_MD5, R_MTIME a G_ID (ID|-|DUP), G_MTIME
  local json info
  json=$(timeout 120 "${RC_BASE[@]}" lsjson "$REMOTE_DIR" --files-only --max-depth 1 \
         --drive-export-formats xlsx --hash --hash-type md5 2>>"$ERR") || return 1
  info=$(printf '%s' "$json" | python3 -I -c '
import sys, json, re, datetime
name = sys.argv[1]
def ts(s):
    s = re.sub(r"\.\d+", "", s).replace("Z", "+00:00")
    return int(datetime.datetime.fromisoformat(s).timestamp())
items = [x for x in json.load(sys.stdin) if not x.get("IsDir")]
# skutečný soubor .xlsx má velikost >= 0, Google tabulka (export) má Size -1
files = [x for x in items if x.get("Name") == name and x.get("Size", -1) >= 0]
docs  = [x for x in items if x.get("Name") in (name, name + ".xlsx") and x.get("Size", -1) < 0]
if not files:       r = "MISSING - 0"
elif len(files) > 1: r = "DUP - 0"
else:
    x = files[0]
    r = "OK %s %d" % (x.get("Hashes", {}).get("md5") or "-", ts(x["ModTime"]))
if not docs:        g = "- 0"
elif len(docs) > 1:  g = "DUP 0"
else:               g = "%s %d" % (docs[0]["ID"], ts(docs[0]["ModTime"]))
print(r, g)
' "$NAME") || return 1
  read -r R_STATE R_MD5 R_MTIME G_ID G_MTIME <<<"$info"
  [[ -n "${G_MTIME:-}" ]]
}

export_gsheet() {  # export_gsheet <cíl> – stáhne Google tabulku (podle ID) jako .xlsx
  local dl="$STATE/gsheet-dl" f
  rm -rf -- "$dl"; mkdir -p -- "$dl"
  timeout 300 "${RC_BASE[@]}" --drive-export-formats xlsx backend copyid "$REMOTE_NAME:" "$G_ID" "$dl/" 2>>"$ERR" \
    || fail_soft "export Google tabulky se nepodařilo stáhnout"
  f=$(find "$dl" -maxdepth 1 -type f -print -quit)
  [[ -n "$f" ]] && unzip -tq "$f" >/dev/null 2>&1 || fail_soft "export Google tabulky není platný .xlsx"
  mv -f -- "$f" "$1"
}

keep_copy() {  # keep_copy <soubor> <štítek>
  cp -p -- "$1" "$OVER/Prioritizace_ukolu_$(date +%Y%m%d_%H%M%S)_$2.xlsx"
  # ponechat jen posledních $KEEP
  ls -1t "$OVER"/Prioritizace_ukolu_*.xlsx 2>/dev/null | tail -n +$((KEEP + 1)) | xargs -r -d '\n' rm -f --
}

# --- zjištění stavu ----------------------------------------------------------
get_remote || fail_soft "nelze zjistit stav souboru na Disku"
[[ "$R_STATE" == DUP ]] && fail_hard "Na Disku jsou dva soubory $NAME (duplicitní název) – nutný zásah"
[[ "$R_STATE" == OK && "$R_MD5" == "-" ]] && fail_soft "Disk nevrátil kontrolní součet souboru"

now=$(date +%s)
if [[ -f "$LOCAL" ]]; then L_MD5=$(md5 "$LOCAL"); L_MTIME=$(stat -c %Y -- "$LOCAL"); else L_MD5=""; L_MTIME=0; fi
B=$(cat "$STATE/base.md5" 2>/dev/null || true)
fresh_ok=0   # 1 = lokální soubor jsme právě zapsali sami (neodkládat kvůli MIN_AGE)

# --- Google tabulka se stejným názvem ----------------------------------------
gs_pending=0
if [[ "$G_ID" == DUP ]]; then
  log "Na Disku je víc Google tabulek se jménem ${NAME%.xlsx} – převzetí z nich vynecháno."
  notify critical gdup 360 "Na Disku je víc Google tabulek „${NAME%.xlsx}“ – jejich změny nepřebírám, nutný zásah."
elif [[ "$G_ID" != - ]]; then
  if [[ -f "$STATE/gsheet.imported" ]]; then
    thr=$(cat "$STATE/gsheet.imported")
  else  # první setkání: novější než poslední shoda = neprevzaté změny
    thr=$(stat -c %Y -- "$STATE/base.md5" 2>/dev/null || echo 0)
  fi
  if (( G_MTIME > thr )); then
    gs_pending=1
  elif [[ ! -f "$STATE/gsheet.imported" ]] && (( ! DRY )); then
    echo "$G_MTIME" >"$STATE/gsheet.imported"   # starší Google tabulka – zapamatovat, další úpravy poznáme
  fi
fi

if (( gs_pending )); then
  gs_when=$(date -d "@$G_MTIME" '+%F %T')
  if (( DRY )); then
    echo "DRY-RUN: Google tabulka změněná $gs_when čeká na převzetí (stav .xlsx: L=$L_MD5 R=${R_MD5:-} B=$B)."
    if [[ -n "$B" && ( -z "$L_MD5" || "$L_MD5" == "$B" ) && ( "$R_STATE" == MISSING || "$R_MD5" == "$B" ) ]]; then
      echo "  -> ostrý běh ji převezme do $NAME a nahraje na Disk"
    else
      echo "  -> .xlsx se mezitím také změnil: ostrý běh Google verzi jen uloží bokem (konflikt)"
    fi
    lo_open && echo "  -> ostrý běh převzetí odloží: tabulka je otevřená v LibreOffice"
    (( now - G_MTIME < GS_MIN_AGE )) && echo "  -> ostrý běh převzetí odloží: Google tabulka byla upravena před chvílí"
    exit 0
  elif (( now - G_MTIME < GS_MIN_AGE )); then
    say "Google tabulka byla právě upravena ($gs_when), převzetí odloženo na další běh."; ok_done
  elif lo_open; then
    say "Google tabulka má novější změny, ale $NAME je otevřená v LibreOffice – převzetí odloženo."
    notify normal locked 120 "Na Disku jsou novější změny (Google tabulka), ale tabulku máte otevřenou. Zavřete ji a změny se převezmou samy."
    ok_done
  elif [[ -n "$B" && ( -z "$L_MD5" || "$L_MD5" == "$B" ) && ( "$R_STATE" == MISSING || "$R_MD5" == "$B" ) ]]; then
    # .xlsx se nikde nezměnil -> Google tabulka je jediná novější verze
    tmp="$STATE/incoming.xlsx"; rm -f -- "$tmp"
    export_gsheet "$tmp"
    if [[ -f "$LOCAL" ]]; then
      keep_copy "$LOCAL" "lokalni-pred-GSheet"
      chmod --reference="$LOCAL" -- "$tmp"
    else
      chmod 644 -- "$tmp"
    fi
    mv -f -- "$tmp" "$LOCAL"
    echo "$G_MTIME" >"$STATE/gsheet.imported"
    L_MD5=$(md5 "$LOCAL"); L_MTIME=$(stat -c %Y -- "$LOCAL"); fresh_ok=1
    say "Převzaty změny z Google tabulky (upravena $gs_when); nahrávám je do $NAME na Disku."
    notify normal gsheet 1 "Změny z Google tabulky „${NAME%.xlsx}“ byly převzaty do $NAME."
  else
    # změnil se i .xlsx – nic nepřepisovat, Google verzi uložit bokem
    safe="$OVER/Prioritizace_ukolu_$(date +%Y%m%d_%H%M%S)_GSheet-neprevzato.xlsx"
    export_gsheet "$safe"
    echo "$G_MTIME" >"$STATE/gsheet.imported"
    say "KONFLIKT: Google tabulka i $NAME byly změněny; .xlsx ponechán, Google verze uložena: $safe"
    notify critical conflict 5 "Tabulka byla upravena v Google Tabulkách i jako .xlsx. Nic jsem nepřepsal – verze z Google Tabulek je uložena v $OVER"
  fi
fi

# --- rozhodnutí pro .xlsx ----------------------------------------------------
conflict=0
if [[ "$R_STATE" == MISSING ]]; then
  [[ -z "$L_MD5" ]] && fail_hard "Tabulka neexistuje ani lokálně, ani na Disku"
  action=push
elif [[ -z "$L_MD5" ]]; then
  action=pull
elif [[ "$L_MD5" == "$R_MD5" ]]; then
  action=none
elif [[ -n "$B" && "$B" == "$L_MD5" ]]; then
  action=pull
elif [[ -n "$B" && "$B" == "$R_MD5" ]]; then
  action=push
else
  conflict=1
  if (( L_MTIME >= R_MTIME )); then action=push; else action=pull; fi
fi

if [[ "$action" == none ]]; then
  if (( ! DRY )) && [[ "$B" != "$L_MD5" ]]; then echo "$L_MD5" >"$STATE/base.md5"; log "Soubory se shodují, základ uložen."; fi
  (( MANUAL )) && echo "Beze změny – lokál i Disk jsou shodné."
  ok_done
fi

if (( DRY )); then
  echo "DRY-RUN: akce=$action konflikt=$conflict (L=$L_MD5 R=${R_MD5:-} B=$B)"
  if [[ -f "$LOCAL" ]] && (( now - L_MTIME < MIN_AGE )); then echo "  -> ostrý běh by akci odložil: soubor se právě mění"; fi
  if [[ "$action" == pull ]] && lo_open; then echo "  -> ostrý běh by stažení odložil: tabulka je otevřená v LibreOffice"; fi
  exit 0
fi

# --- pojistky ---------------------------------------------------------------
if (( ! fresh_ok )) && [[ -f "$LOCAL" ]] && (( now - L_MTIME < MIN_AGE )); then
  say "Soubor se právě mění, akce ($action) odložena na další běh."; ok_done
fi

# --- stažení ------------------------------------------------------------------
do_pull() {
  if lo_open; then
    say "Tabulka je otevřená v LibreOffice – stažení odloženo."
    notify normal locked 120 "Na Disku je novější tabulka, ale máte ji otevřenou. Zavřete ji a stáhne se sama."
    ok_done
  fi
  local tmp="$STATE/incoming.xlsx"; rm -f -- "$tmp"
  timeout 300 "${RC[@]}" copyto "$REMOTE" "$tmp" --checksum 2>>"$ERR" || fail_soft "stažení z Disku selhalo"
  unzip -tq "$tmp" >/dev/null 2>&1 || { rm -f -- "$tmp"; fail_hard "Soubor stažený z Disku je poškozený, lokální verze zůstala beze změny"; }
  [[ "$(md5 "$tmp")" == "$R_MD5" ]] || fail_soft "stažený soubor nesedí s kontrolním součtem Disku"
  if [[ -f "$LOCAL" ]]; then
    keep_copy "$LOCAL" "lokalni-pred-stazenim"
    chmod --reference="$LOCAL" -- "$tmp"
  else
    chmod 644 -- "$tmp"
  fi
  mv -f -- "$tmp" "$LOCAL"
  echo "$R_MD5" >"$STATE/base.md5"
  if (( conflict )); then
    say "KONFLIKT: změněno lokálně i na Disku; Disk je novější a byl stažen. Lokální verze uložena v $OVER"
    notify critical conflict 5 "Tabulka byla změněna na dvou místech. Použita novější (z Disku), vaše lokální verze je uložena v $OVER"
  else
    say "Stažena novější verze z Disku."
    notify normal pulled 1 "Tabulka byla aktualizována z Disku (novější verze)."
  fi
}

# --- nahrání ------------------------------------------------------------------
do_push() {
  unzip -tq "$LOCAL" >/dev/null 2>&1 || fail_hard "Lokální tabulka je poškozená (neprošla kontrolou), nenahrávám ji na Disk"
  if (( conflict )) && [[ "$R_STATE" == OK ]]; then
    local safe="$OVER/Prioritizace_ukolu_$(date +%Y%m%d_%H%M%S)_drive-pred-prepsanim.xlsx"
    timeout 300 "${RC[@]}" copyto "$REMOTE" "$safe" --checksum 2>>"$ERR" \
      || fail_soft "nelze uložit kopii verze z Disku před přepsáním"
  fi
  timeout 300 "${RC[@]}" copyto "$LOCAL" "$REMOTE" --checksum 2>>"$ERR" || fail_soft "nahrání na Disk selhalo"
  get_remote || fail_soft "nahráno, ale nelze ověřit výsledek"
  [[ "$R_MD5" == "$L_MD5" ]] || fail_soft "po nahrání nesedí kontrolní součet"
  echo "$L_MD5" >"$STATE/base.md5"
  if (( conflict )); then
    say "KONFLIKT: změněno lokálně i na Disku; lokální verze je novější a byla nahrána. Verze z Disku uložena v $OVER"
    notify critical conflict 5 "Tabulka byla změněna na dvou místech. Použita novější (lokální), verze z Disku je uložena v $OVER"
  else
    say "Nahrána novější lokální verze na Disk."
  fi
}

case "$action" in
  pull) do_pull ;;
  push) do_push ;;
esac
ok_done
