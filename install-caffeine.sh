#!/usr/bin/env bash
# One-command, guarded Caffeine installation for a running i3 session.
set -euo pipefail
DIR="$(cd -- "$(dirname -- "$0")" && pwd)"
[[ -n "${DISPLAY:-}" ]] || { echo "Spusť instalaci v grafické relaci i3." >&2; exit 1; }
command -v i3-msg >/dev/null || { echo "Nenalezen i3-msg (spouštěj v i3)." >&2; exit 1; }
i3-msg -t get_version >/dev/null 2>&1 || { echo "Aktivní i3 není dostupné." >&2; exit 1; }
bash "$DIR/install-local.sh"
bash "$DIR/restart-live.sh"
