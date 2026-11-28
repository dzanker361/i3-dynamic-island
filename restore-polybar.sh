#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
MANAGER="$HOME/.local/libexec/i3-island/island-autostart.py"
[[ -f "$MANAGER" ]] || MANAGER="$HERE/island-autostart.py"
[[ -f "$MANAGER" ]] || { echo 'Chybí island-autostart.py.' >&2; exit 1; }
python3 "$MANAGER" restore
pkill -u "$(id -u)" -x i3-island || true
pkill -u "$(id -u)" -x i3-helper || true
i3-msg reload >/dev/null
# Most installations use exec_always for Polybar. If exec only was used,
# restart it manually, without changing the user's original config.
if command -v polybar >/dev/null && ! pgrep -u "$(id -u)" -x polybar >/dev/null; then
  (polybar main >/dev/null 2>&1 &)
  (polybar secondary >/dev/null 2>&1 &)
fi
echo 'Obnoven původní autostart Polybaru. i3 Island zůstává nainstalovaný.'
