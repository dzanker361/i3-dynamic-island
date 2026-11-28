#!/usr/bin/env bash
# Vrátí programy i3 Dynamic Island ze zálohy, kterou vytvořil install-local.sh.
# Použití: bash restore-backup.sh            poslední záloha s panelem i3-island
#          bash restore-backup.sh <složka>   konkrétní záloha
# Stav časovače a evidence (timer-v3.state, CSV) se NEMĚNÍ – jsou kompatibilní.
set -euo pipefail
HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
ROOT="${XDG_STATE_HOME:-$HOME/.local/state}/i3-island/backups"
LIB="$HOME/.local/libexec/i3-island"
BIN="$HOME/.local/bin"
SHARE="$HOME/.local/share/i3-island"
if [[ $# -ge 1 ]]; then
  DIR="$1"
else
  DIR=""
  for d in $(ls -1d "$ROOT"/*/ 2>/dev/null | sort -r); do
    if [[ -f "$d/i3-island" ]]; then DIR="${d%/}"; break; fi
  done
fi
[[ -n "$DIR" && -f "$DIR/i3-island" ]] || { echo "Záloha s i3-island nenalezena v $ROOT" >&2; exit 1; }
printf 'Vracím zálohu: %s\n' "$DIR"
for name in i3-island i3-island-session; do
  [[ -f "$DIR/$name" ]] && install -m755 "$DIR/$name" "$BIN/$name" && printf '  %s\n' "$BIN/$name"
done
for name in i3-helper quick-notes-x11 island-weather.sh caffeine-session.py; do
  [[ -f "$DIR/$name" ]] && install -m755 "$DIR/$name" "$LIB/$name" && printf '  %s\n' "$LIB/$name"
done
[[ -f "$DIR/google-calendar.py" ]] && install -m700 "$DIR/google-calendar.py" "$LIB/google-calendar.py" && printf '  %s\n' "$LIB/google-calendar.py"
[[ -f "$DIR/island-client-search.py" ]] && install -m755 "$DIR/island-client-search.py" "$HOME/.local/libexec/dwm-island/island-client-search.py" && printf '  %s\n' "$HOME/.local/libexec/dwm-island/island-client-search.py"
[[ -f "$DIR/timer-done.wav" ]] && install -m644 "$DIR/timer-done.wav" "$SHARE/timer-done.wav"
printf 'Restartuji Island…\n'
bash "$HERE/restart-live.sh"
printf 'Hotovo: vrácena předchozí verze.\n'
