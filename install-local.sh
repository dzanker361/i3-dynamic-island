#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
command -v cc >/dev/null || { echo 'Chybí překladač C (base-devel).' >&2; exit 1; }
command -v pkg-config >/dev/null || { echo 'Chybí pkgconf.' >&2; exit 1; }
pkg-config --exists xft fontconfig || { echo 'Chybí Xft nebo fontconfig. Instalaci zastavuji, aby se nepoškodilo vykreslování fontů a tagů.' >&2; exit 1; }
pkg-config --exists x11 json-c || { echo 'Chybí knihovny libx11 nebo json-c (včetně hlaviček).' >&2; exit 1; }
command -v python3 >/dev/null || { echo 'Chybí Python 3.' >&2; exit 1; }
command -v xset >/dev/null || { echo "Chybí xset (xorg-xset)." >&2; exit 1; }
command -v dunstctl >/dev/null || { echo "Chybí dunstctl (dunst)." >&2; exit 1; }
command -v systemd-inhibit >/dev/null || { echo "Chybí systemd-inhibit." >&2; exit 1; }
command -v readelf >/dev/null || { echo 'Chybí readelf (balíček binutils).' >&2; exit 1; }
# Always compile on the target machine, even if extracted archives contain
# newer prebuilt executables. Otherwise i3-island can silently lose Xft fonts.
(cd "$HERE" && make -B -j2 all && make test >/dev/null)
if ! readelf -d "$HERE/i3-island" | grep -q 'libXft\.so'; then
  echo 'Chyba: i3-island byl sestaven bez podpory Xft. Původní instalace zůstala beze změny.' >&2
  exit 1
fi
LIB="$HOME/.local/libexec/i3-island"
BIN="$HOME/.local/bin"
BACKUP="$HOME/.local/state/i3-island/backups/$(date +%Y%m%d-%H%M%S)-$$"
mkdir -p "$LIB" "$BIN" "$BACKUP" "$HOME/.local/share/i3-island"
# Preserve work statistics and timer state independently from executable backups.
STATE_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/i3-island"
for data in timer.state timer-v3.state timer-report.csv; do
  if [[ -f "$STATE_DIR/$data" ]]; then
    mkdir -p "$BACKUP/data"
    cp -p -- "$STATE_DIR/$data" "$BACKUP/data/$data"
  fi
done
for b in "$BIN/i3-island" "$BIN/i3-island-session" "$LIB/i3-helper" "$LIB/quick-notes-x11" "$LIB/google-calendar.py" "$LIB/island-weather.sh" "$LIB/caffeine-session.py" "$HOME/.local/share/i3-island/timer-done.wav"; do
  [[ ! -f "$b" ]] || cp -a -- "$b" "$BACKUP/$(basename "$b")"
done
install -m 755 "$HERE/i3-island" "$BIN/i3-island.tmp.$$"
install -m 755 "$HERE/i3-helper" "$LIB/i3-helper.tmp.$$"
install -m 755 "$HERE/quick-notes-x11" "$LIB/quick-notes-x11.tmp.$$"
install -m 700 "$HERE/google-calendar.py" "$LIB/google-calendar.py.tmp.$$"
install -m 755 "$HERE/island-weather.sh" "$LIB/island-weather.sh.tmp.$$"
install -m 755 "$HERE/caffeine-session.py" "$LIB/caffeine-session.py.tmp.$$"
# Never overwrite a custom timer sound (restored after prior version).
if [[ ! -e "$HOME/.local/share/i3-island/timer-done.wav" ]]; then
  install -m 644 "$HERE/assets/timer-done.wav" "$HOME/.local/share/i3-island/timer-done.wav"
fi
install -m 755 "$HERE/i3-island-session" "$BIN/i3-island-session.tmp.$$"
mv -f "$BIN/i3-island.tmp.$$" "$BIN/i3-island"
mv -f "$LIB/i3-helper.tmp.$$" "$LIB/i3-helper"
mv -f "$LIB/quick-notes-x11.tmp.$$" "$LIB/quick-notes-x11"
mv -f "$LIB/google-calendar.py.tmp.$$" "$LIB/google-calendar.py"
mv -f "$LIB/island-weather.sh.tmp.$$" "$LIB/island-weather.sh"
mv -f "$LIB/caffeine-session.py.tmp.$$" "$LIB/caffeine-session.py"
mv -f "$BIN/i3-island-session.tmp.$$" "$BIN/i3-island-session"
printf 'Hotovo. Záloha: %s\n' "$BACKUP"
if [[ -z "${I3_ISLAND_ARCH_WRAPPER:-}" ]]; then
  printf 'Konfigurace i3 ani Polybar nebyly změněny.\n'
  printf 'Pro trvale spuštěný Island pokračuj: bash restart-live.sh (bez změny Picomu).\n'
fi
