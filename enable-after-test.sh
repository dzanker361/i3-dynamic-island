#!/usr/bin/env bash
# Switch tested i3 Island to permanent dock autostart. Never touch other config.
set -euo pipefail
HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
BIN="$HOME/.local/bin/i3-island"
SESSION="$HOME/.local/bin/i3-island-session"
HELP="$HOME/.local/libexec/i3-island/i3-helper"
CONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/i3/config"
[[ -x "$BIN" && -x "$SESSION" && -x "$HELP" ]] || {
  echo 'Nejdřív nainstaluj a otestuj verzi 1.0.10 (install-local.sh).' >&2; exit 1;
}
command -v i3-msg >/dev/null || { echo 'Chybí i3-msg.' >&2; exit 1; }
command -v flock >/dev/null || { echo 'Chybí flock (util-linux).' >&2; exit 1; }
i3-msg -t get_outputs >/dev/null || { echo 'Spusť skript uvnitř běžící relace i3.' >&2; exit 1; }
if pgrep -u "$(id -u)" -x i3-island >/dev/null; then
  echo 'Island právě běží. Nejdřív ukonči test Ctrl+C, pak zopakuj aktivaci.' >&2
  exit 1
fi
# Make rollback available even if Downloads are later removed.
install -Dm700 "$HERE/island-autostart.py" "$HOME/.local/libexec/i3-island/island-autostart.py"
install -Dm755 "$HERE/restore-polybar.sh" "$HOME/.local/bin/i3-island-restore-polybar"
python3 "$HERE/island-autostart.py" activate
# Validate i3 syntax before applying a live reload; revert safely on errors.
if command -v i3 >/dev/null && ! i3 -C -c "$CONFIG" >/dev/null 2>&1; then
  python3 "$HERE/island-autostart.py" restore >/dev/null
  echo 'Nová konfigurace neprošla kontrolou i3 -C; změny jsem vrátil.' >&2
  exit 1
fi
i3-msg reload >/dev/null
# exec_always starts island asynchronously; do not kill Polybar until it exists.
for _ in 1 2 3 4 5; do
  if pgrep -u "$(id -u)" -x i3-island >/dev/null; then
    pkill -u "$(id -u)" -x polybar || true
    echo 'Island je aktivní a nastavený pro automatické spouštění. Polybar je záloha.'
    echo 'Návrat: ~/.local/bin/i3-island-restore-polybar'
    exit 0
  fi
  sleep 1
done
python3 "$HERE/island-autostart.py" restore >/dev/null
i3-msg reload >/dev/null || true
echo 'Island se po reloadu nespustil; konfiguraci jsem vrátil k Polybaru.' >&2
exit 1
