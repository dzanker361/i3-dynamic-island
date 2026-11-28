#!/usr/bin/env bash
# TEMPORARY preview. Polybar comes back when this process ends.
set -euo pipefail
[[ -n "${I3SOCK:-}" ]] || command -v i3-msg >/dev/null || { echo 'Spouštěj uvnitř i3.' >&2; exit 1; }
command -v polybar >/dev/null || { echo 'Polybar není v PATH; ověř jeho instalaci.' >&2; exit 1; }
command -v i3-msg >/dev/null || { echo 'Není nainstalováno i3-msg.' >&2; exit 1; }
i3-msg -t get_outputs >/dev/null
had_polybar=0
pgrep -x polybar >/dev/null && had_polybar=1 || true
restore(){
 if ((had_polybar)); then
  echo 'Obnovuji Polybar…'
  polybar main >/dev/null 2>&1 &
  polybar secondary >/dev/null 2>&1 &
 fi
}
trap restore EXIT
pkill -x polybar || true
sleep 1
printf '\nTest rezervace 32 px na eDP-1 / 24 px na DP-2. Ctrl+C obnoví Polybar.\n\n'
I3_ISLAND_PREVIEW=1 I3_ISLAND_RESERVE=1 I3_ISLAND_DEBUG=1 "$HOME/.local/bin/i3-island-session"
