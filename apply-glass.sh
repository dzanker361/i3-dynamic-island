#!/usr/bin/env bash
# Only apply to the picom.conf the user supplied and approved; backup first.
set -euo pipefail
HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
DEST="$HOME/.config/picom/picom.conf"
[[ -f "$DEST" ]] || { echo "Chybí $DEST" >&2; exit 1; }
command -v picom >/dev/null || { echo "Chybí picom." >&2; exit 1; }
[[ -n "${DISPLAY:-}" ]] || { echo "Spusť uvnitř běžící X11/i3 relace." >&2; exit 1; }
EXPECTED_SHA='bb3484544999cc323515c340bd7b302b3ff5c95b0c824bc02a23862593c3150a'
ACTUAL_SHA="$(sha256sum "$DEST" | awk '{print $1}')"
if [[ "$ACTUAL_SHA" != "$EXPECTED_SHA" ]]; then
    echo "Picom se od poskytnutého souboru liší – automaticky jej nepřepíšu." >&2
    echo "Porovnej $DEST s $HERE/picom-island.conf a uprav pravidla ručně." >&2
    exit 1
fi
BACKUP="$DEST.before-i3-island-$(date +%Y%m%d-%H%M%S)"
cp -a -- "$DEST" "$BACKUP"
cp -- "$HERE/picom-island.conf" "$DEST"
# Old picom must end before creating a new compositor.
pkill -x picom 2>/dev/null || true
sleep 1
if ! picom --config "$DEST" --daemon; then
    cp -- "$BACKUP" "$DEST"
    picom --config "$DEST" --daemon || true
    echo "Picom odmítl nové nastavení; vrátil jsem zálohu $BACKUP" >&2
    exit 1
fi
sleep 1
if ! pgrep -x picom >/dev/null; then
    cp -- "$BACKUP" "$DEST"
    picom --config "$DEST" --daemon || true
    echo "Picom neběží, původní konfigurace je obnovena: $BACKUP" >&2
    exit 1
fi
printf 'Picom běží s blur pro Island. Záloha: %s\n' "$BACKUP"
"$HERE/restart-live.sh"
