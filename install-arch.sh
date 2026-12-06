#!/usr/bin/env bash
# Jednokrokový instalátor pro Arch Linux. Instaluje do ~/.local, bez sudo.
set -euo pipefail

HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
AUTOSTART=1
START=1

usage() {
  cat <<'EOF'
Použití: bash install-arch.sh [--no-autostart] [--no-start]

  --no-autostart  neměnit ~/.config/i3/config
  --no-start      po instalaci nespouštět Island
EOF
}

for arg in "$@"; do
  case "$arg" in
    --no-autostart) AUTOSTART=0 ;;
    --no-start) START=0 ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Neznámý parametr: %s\n' "$arg" >&2; usage >&2; exit 2 ;;
  esac
done

die()  { printf 'Chyba: %s\n' "$*" >&2; exit 1; }
warn() { printf 'Upozornění: %s\n' "$*" >&2; }

[[ ${EUID:-$(id -u)} -ne 0 ]] || die "Nespouštěj instalaci jako root; patří do tvého ~/.local."
[[ -n "${HOME:-}" ]] || die "Chybí HOME."
[[ -f "$HERE/Makefile" && -f "$HERE/i3-island.c" ]] || \
  die "Skript musí ležet v rozbalené složce projektu."

# 1. Závislosti pro kompilaci i běh.
missing=()
for cmd in cc make pkg-config readelf python3 xset dunstctl systemd-inhibit \
           flock i3 i3-msg curl; do
  command -v "$cmd" >/dev/null 2>&1 || missing+=("$cmd")
done
if command -v pkg-config >/dev/null 2>&1; then
  for lib in x11 json-c xft fontconfig; do
    pkg-config --exists "$lib" >/dev/null 2>&1 || missing+=("knihovna $lib")
  done
fi
if ((${#missing[@]})); then
  printf 'Chybí tyto závislosti:\n' >&2
  printf '  - %s\n' "${missing[@]}" >&2
  cat >&2 <<'EOF'

Na Arch Linuxu je nainstaluj:
  sudo pacman -S --needed base-devel pkgconf libx11 libxft fontconfig json-c \
    python xorg-xset dunst util-linux i3-wm curl

Potom spusť tento skript znovu.
EOF
  exit 1
fi

if ! command -v pw-play >/dev/null 2>&1 && \
   ! command -v paplay >/dev/null 2>&1 && \
   ! command -v aplay >/dev/null 2>&1; then
  warn "Není pw-play/paplay/aplay; gong časovače zůstane tichý."
fi
if command -v fc-match >/dev/null 2>&1 && \
   ! fc-list 2>/dev/null | grep -qi 'MesloLGM Nerd Font'; then
  warn "Font MesloLGM Nerd Font (jako v dwm) nebyl nalezen: sudo pacman -S --needed ttf-meslo-nerd. Do té doby panel použije Commit Mono."
fi
if ! command -v playerctl >/dev/null 2>&1; then
  warn "Není playerctl; island neukáže novou písničku: sudo pacman -S --needed playerctl."
fi

# 2. Kompilace, testy a instalace do ~/.local.
printf '==> Sestavuji, testuji a instaluji do %s/.local\n' "$HOME"
I3_ISLAND_ARCH_WRAPPER=1 bash "$HERE/install-local.sh"

# 3. Autostart v i3. Systémová služba tu není vhodná: Island potřebuje
#    živé X11 a i3 IPC, které při startu systemd uživatele nejsou dostupné.
CONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/i3/config"
AUTOSTART_OK=0
if ((AUTOSTART)); then
  if [[ -L "$CONFIG" ]]; then
    warn "i3 config je symlink; automatický autostart se nemění."
  elif [[ ! -f "$CONFIG" ]]; then
    warn "Nenalezen $CONFIG; autostart se nenastavuje."
  else
    # Umožní návrat k Polybaru i po smazání této složky.
    install -Dm700 "$HERE/island-autostart.py" \
      "$HOME/.local/libexec/i3-island/island-autostart.py"
    install -Dm755 "$HERE/restore-polybar.sh" \
      "$HOME/.local/bin/i3-island-restore-polybar"
    if python3 "$HERE/island-autostart.py" activate; then
      if command -v i3 >/dev/null 2>&1 && ! i3 -C -c "$CONFIG" >/dev/null 2>&1; then
        python3 "$HERE/island-autostart.py" restore >/dev/null || true
        warn "i3 -C odmítl upravenou konfiguraci; autostart byl vrácen."
      else
        AUTOSTART_OK=1
        printf '==> Autostart Islandu je nastaven v %s\n' "$CONFIG"
        printf '    Návrat k Polybaru: %s/.local/bin/i3-island-restore-polybar\n' "$HOME"
      fi
    else
      warn "Autostart se nepodařilo nastavit (chybí řádek Polybaru nebo je autostart ručně změněný)."
      warn "Binárky jsou nainstalované; Island můžeš spustit ručně."
    fi
  fi
else
  printf '==> Autostart jsem přeskočil (--no-autostart).\n'
  if [[ -f "$CONFIG" ]] && \
     grep -Eq '^[[:space:]]*exec(_always)?[[:space:]].*i3-island-session' "$CONFIG"; then
    AUTOSTART_OK=1
    printf '    V konfiguraci už je aktivní řádek i3-island-session; použiji ho.\n'
  fi
fi

# 4. Spuštění v právě běžící i3 relaci. Polybar ukončím jen tehdy, když je
#    Island skutečně nastavený jako jeho náhrada; jinak by mohl zmizet panel
#    bez náhrady.
printf '\n==> Instalace hotova.\n'
RUNNING=0
if ((START)) && ((AUTOSTART_OK)) && command -v i3-msg >/dev/null 2>&1 && \
   i3-msg -t get_outputs >/dev/null 2>&1; then
  printf '==> Spouštím Island v této i3 relaci...\n'
  if bash "$HERE/restart-live.sh"; then
    if pgrep -u "$(id -u)" -x i3-island >/dev/null 2>&1; then
      RUNNING=1
      pkill -u "$(id -u)" -x polybar >/dev/null 2>&1 || true
      printf '    Island běží; Polybar byl ukončen, aby se panely nepřekrývaly.\n'
    fi
  else
    warn "Island se nepodařilo spustit; log: $HOME/.local/state/i3-island/island-live.log"
  fi
fi

if ((RUNNING)); then
  printf '\nIsland právě běží.\n'
elif ((AUTOSTART_OK)); then
  printf '\nIsland se spustí automaticky při příštím přihlášení do i3.\n'
else
  printf '\nIsland teď neběží. Spusť ho v i3 relaci:\n'
  printf '  bash %s/restart-live.sh\n' "$HERE"
  printf 'Polybar jsem neukončil; před ručním spuštěním ho případně ukonči:\n'
  printf '  pkill -x polybar\n'
fi
printf 'Ruční spuštění: %s/.local/bin/i3-island-session\n' "$HOME"
printf 'Log:            %s/.local/state/i3-island/island-live.log\n' "$HOME"
if ((AUTOSTART_OK == 0)); then
  printf 'Autostart není nastaven; po odhlášení bude potřeba Island spustit znovu.\n'
fi
