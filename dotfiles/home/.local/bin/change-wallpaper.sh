#!/bin/bash
# change-wallpaper.sh – statické i animované tapety pro dwm (X11)
#
#   change-wallpaper.sh              # spustí démona, resp. přepne hned na další tapetu (a vynuluje časovač)
#   change-wallpaper.sh next         # totéž, výslovně
#   change-wallpaper.sh static       # od teď jen statické tapety (feh) a ukončí animaci
#   change-wallpaper.sh animated     # od teď jen animované tapety (xwinwrap + mpv)
#   change-wallpaper.sh alternate    # střídá: jednou animovaná, podruhé statická, a tak pořád dokola
#   change-wallpaper.sh mix          # náhodně střídá statické a animované (ANIM_CHANCE v %)
#   change-wallpaper.sh status       # vypíše aktuální režim
#
# Běží vždy jediná instance. Další spuštění jen nastaví režim a pošle jí signál USR1.
# Závislosti: feh; pro animace navíc xwinwrap (AUR: xwinwrap-git), mpv, xrandr
# Nastavení pro konkrétní stroj: ~/.config/change-wallpaper.conf (viz níže)

# Volitelná konfigurace pro konkrétní stroj; přepíše výchozí hodnoty níže.
# Lze v ní nastavit: IMAGE_DIR, ANIM_DIR, INTERVAL, ANIM_CHANCE, WALL_HWDEC, DEFAULT_MODE, MPV_EXTRA,
# WID_PLACEHOLDER (jen když se placeholder pro okno nerozpozná sám),
# ANIM_MONITORS (mezerou oddělené názvy monitorů z xrandr, kde se animuje; prázdné = všechny),
# ANIM_BATTERY (no = na baterii jen statická tapeta), WALL_NICE (priorita přehrávače, výchozí 10)
CONF="${XDG_CONFIG_HOME:-$HOME/.config}/change-wallpaper.conf"
# shellcheck source=/dev/null
[[ -f "$CONF" ]] && . "$CONF"

IMAGE_DIR="${IMAGE_DIR:-$HOME/Dokumenty/_Wallpaper}"
ANIM_DIR="${ANIM_DIR:-$IMAGE_DIR/_Animated}"
INTERVAL="${INTERVAL:-600}"
ANIM_CHANCE="${ANIM_CHANCE:-50}" # jen pro režim mix
HWDEC="${WALL_HWDEC:-auto-safe}" # zkuste nvdec, případně no (softwarový dekodér)
DEFAULT_MODE="${DEFAULT_MODE:-alternate}"
FEH="${FEH:-/usr/bin/feh}"

RUN_DIR="${XDG_RUNTIME_DIR:-/tmp}"
STATE_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/change-wallpaper"
PIDFILE="$RUN_DIR/change-wallpaper.pid"
MODEFILE="$STATE_DIR/mode"
POWER_DIR="${POWER_SUPPLY_DIR:-/sys/class/power_supply}"
LOGFILE="$STATE_DIR/log"        # chyby i výstup přehrávače (autostart nemá terminál)
KINDFILE="$STATE_DIR/last-kind" # co se zobrazilo naposledy (pro režim alternate)

mkdir -p "$STATE_DIR"
[[ $(stat -c %s "$LOGFILE" 2>/dev/null || echo 0) -gt 102400 ]] && : >"$LOGFILE"
log() {
  echo "change-wallpaper: $*" >&2
  echo "$(date +%T) $*" >>"$LOGFILE"
}
read_mode() {
  local m
  m=$(cat "$MODEFILE" 2>/dev/null)
  echo "${m:-$DEFAULT_MODE}"
}

# --- Argument ----------------------------------------------------------------
case "${1:-next}" in
static | animated | alternate | mix) echo "$1" >"$MODEFILE" ;;
next) ;;
status)
  echo "režim: $(read_mode)"
  exit 0
  ;;
*)
  sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'
  exit 1
  ;;
esac

# --- Už běží? Pošli signál a skonči --------------------------------------------
if [[ -f "$PIDFILE" ]] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null; then
  kill -USR1 "$(cat "$PIDFILE")"
  exit 0
fi
echo $$ >"$PIDFILE"

SLEEP_PID=""
PENDING=0
PLAYERS=() # PID xwinwrap procesů (jeden na monitor)

stop_players() {
  ((${#PLAYERS[@]})) && kill "${PLAYERS[@]}" 2>/dev/null
  PLAYERS=()
}
cleanup() {
  [[ -n "$SLEEP_PID" ]] && kill "$SLEEP_PID" 2>/dev/null
  stop_players
  rm -f "$PIDFILE"
}
trap cleanup EXIT
trap 'exit 0' INT TERM
# USR1 jen přeruší čekání; PENDING pokryje signál, který dorazí uprostřed přepínání
trap 'PENDING=1; [[ -n "$SLEEP_PID" ]] && kill "$SLEEP_PID" 2>/dev/null' USR1

# --- Pomocné funkce -----------------------------------------------------------
pick_static() {
  find "$IMAGE_DIR" -path "$ANIM_DIR" -prune -o -type f \
    \( -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.png' \) -print | shuf -n 1
}
pick_animated() {
  [[ -d "$ANIM_DIR" ]] || return 0
  find "$ANIM_DIR" -type f \
    \( -iname '*.mp4' -o -iname '*.m4v' -o -iname '*.webm' -o -iname '*.mkv' \
    -o -iname '*.mov' -o -iname '*.avi' -o -iname '*.gif' \) | shuf -n 1
}

# Aktivní monitory jako řádky "šířka výška x y název" (z xrandr --listactivemonitors),
# případně jen ty, které jsou v ANIM_MONITORS
monitors() {
  local g n
  xrandr --listactivemonitors 2>/dev/null | awk 'NR>1{print $3, $4}' | while read -r g n; do
    [[ -z "${ANIM_MONITORS:-}" || " $ANIM_MONITORS " == *" $n "* ]] || continue
    if [[ $g =~ ^([0-9]+)/[0-9]+x([0-9]+)/[0-9]+\+(-?[0-9]+)\+(-?[0-9]+)$ ]]; then
      echo "${BASH_REMATCH[1]} ${BASH_REMATCH[2]} ${BASH_REMATCH[3]} ${BASH_REMATCH[4]} $n"
    fi
  done
}

on_battery() {
  local s
  for s in "$POWER_DIR"/BAT*/status; do
    [[ -r $s && $(<"$s") == Discharging ]] && return 0
  done
  return 1
}

set_static() {
  local img
  img=$(pick_static)
  if [[ -z "$img" ]]; then
    log "žádný statický obrázek v $IMAGE_DIR"
    return 1
  fi
  stop_players # animace by jinak zakrývala kořenové okno
  "$FEH" --bg-scale "$img"
  # python3 /usr/local/bin/wallpaper-theme.py "$img"
}

set_animated() {
  local file w h x y _n base old new=() alive=0 p wid_ph
  if [[ "${ANIM_BATTERY:-yes}" == no ]] && on_battery; then
    return 2 # na baterii jen statická tapeta (bez hlášky)
  fi
  for c in xwinwrap mpv xrandr; do
    command -v "$c" >/dev/null || {
      log "chybí $c, animace nejsou možné"
      return 1
    }
  done
  # Placeholder pro číslo okna: fork takase1121 (AUR xwinwrap-git) používá %WID, upstream ujjwal96 WID
  wid_ph="${WID_PLACEHOLDER:-}"
  if [[ -z "$wid_ph" ]]; then
    # nápovědu vypíše jen -h (bez argumentů fork takase1121 skončí chybou bez nápovědy)
    if xwinwrap -h 2>&1 </dev/null | grep -q -e '-sub'; then wid_ph='%WID'; else wid_ph='WID'; fi
  fi
  file=$(pick_animated)
  if [[ -z "$file" ]]; then
    log "žádné animace v $ANIM_DIR (složka neexistuje nebo je prázdná)"
    return 1
  fi
  old=("${PLAYERS[@]}")

  # animuje se jen část monitorů → ostatní dostanou statické pozadí
  if [[ -n "${ANIM_MONITORS:-}" ]]; then
    base=$(pick_static)
    [[ -n "$base" ]] && "$FEH" --bg-scale "$base"
  fi

  while read -r w h x y _n; do
    # -ov = override-redirect: dwm okno nespravuje a xwinwrap ho shodí na dno stohu
    nice -n "${WALL_NICE:-10}" xwinwrap -g "${w}x${h}+${x}+${y}" -ni -nf -ov -- \
      mpv -wid "$wid_ph" --no-config --msg-level=all=error --loop-file=inf --no-audio \
      --no-osc --no-osd-bar --no-input-default-bindings --no-input-cursor \
      --input-vo-keyboard=no --stop-screensaver=no --panscan=1.0 \
      --hwdec="$HWDEC" ${MPV_EXTRA:-} "$file" >>"$LOGFILE" 2>&1 &
    new+=("$!")
  done < <(monitors)

  if ((${#new[@]} == 0)); then
    log "žádný monitor k animaci (xrandr / ANIM_MONITORS=${ANIM_MONITORS:-všechny})"
    return 1
  fi
  sleep 1 # dej novým přehrávačům čas naběhnout, pak teprve zruš staré
  for p in "${new[@]}"; do kill -0 "$p" 2>/dev/null && alive=1; done
  if ((!alive)); then
    log "animace se nespustila ($file), viz $LOGFILE (zkuste WALL_HWDEC=no)"
    [[ -n "${old[*]:-}" ]] && kill "${old[@]}" 2>/dev/null
    PLAYERS=()
    return 1
  fi
  [[ -n "${old[*]:-}" ]] && kill "${old[@]}" 2>/dev/null
  PLAYERS=("${new[@]}")
}

apply() {
  local kind=static rc
  case "$(read_mode)" in
  animated) kind=animated ;;
  mix) ((RANDOM % 100 < ANIM_CHANCE)) && kind=animated ;;
  alternate)
    # střídání: po animované statická, po statické animovaná (bez historie začíná animovanou)
    [[ "$(cat "$KINDFILE" 2>/dev/null)" == animated ]] || kind=animated
    ;;
  esac
  if [[ $kind == animated ]]; then
    set_animated
    rc=$?
    if ((rc == 0)); then
      echo animated >"$KINDFILE"
      return 0
    fi
    ((rc == 1)) && log "přepínám na statickou tapetu"
  fi
  set_static && echo static >"$KINDFILE"
}

# --- Hlavní smyčka --------------------------------------------------------------
while true; do
  PENDING=0
  if ! apply; then
    ((${#PLAYERS[@]})) || {
      log "není co zobrazit, končím"
      exit 1
    }
  fi
  ((PENDING)) && continue # další stisk dorazil během přepínání → hned znovu
  sleep "$INTERVAL" &
  SLEEP_PID=$!
  ((PENDING)) && kill "$SLEEP_PID" 2>/dev/null
  wait "$SLEEP_PID" 2>/dev/null
  SLEEP_PID=""
done
