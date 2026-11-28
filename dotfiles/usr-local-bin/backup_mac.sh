#!/bin/bash
# Záloha dotfiles MacBook do ~/.dotfiles_mac a push na GitHub

DOTFILES_DIR="$HOME/.dotfiles_mac"
CONFIG_DIR="$HOME/.config"

echo "Zálohuji dotfiles (MacBook)..."

bkp() {
  if [ -e "$1" ]; then
    mkdir -p "$(dirname "$DOTFILES_DIR/$2")"
    cp -r "$1" "$DOTFILES_DIR/$2"
  else
    echo "  chybí: $1"
  fi
}

# i3
bkp "$CONFIG_DIR/i3/config" "i3/config"
bkp "$CONFIG_DIR/i3/themes" "i3/themes"
bkp "$CONFIG_DIR/i3/switch-keyboard.sh" "i3/switch-keyboard.sh"

# polybar
bkp "$CONFIG_DIR/polybar/config.ini" "polybar/config.ini"

# sxhkd
bkp "$CONFIG_DIR/sxhkd/sxhkdrc" "sxhkd/sxhkdrc"

# Compositor & notifikace
bkp "$CONFIG_DIR/picom/picom.conf" "picom/picom.conf"
bkp "$CONFIG_DIR/dunst/dunstrc" "dunst/dunstrc"

# Aplikace
bkp "$CONFIG_DIR/alacritty" "alacritty"
bkp "$CONFIG_DIR/atril" "atril"
bkp "$CONFIG_DIR/autotiling" "autotiling"
bkp "$CONFIG_DIR/Bitwarden CLI" "Bitwarden CLI"
bkp "$CONFIG_DIR/eog" "eog"
bkp "$CONFIG_DIR/fastfetch" "fastfetch"
bkp "$CONFIG_DIR/FreeTube" "FreeTube"
bkp "$CONFIG_DIR/galculator" "galculator"
bkp "$CONFIG_DIR/geany" "geany"
bkp "$CONFIG_DIR/gtk-2.0" "gtk-2.0"
bkp "$CONFIG_DIR/gtk-3.0" "gtk-3.0"
bkp "$CONFIG_DIR/gtk-4.0" "gtk-4.0"
bkp "$CONFIG_DIR/kitty" "kitty"
bkp "$CONFIG_DIR/mpv" "mpv"
bkp "$CONFIG_DIR/qutebrowser" "qutebrowser"
bkp "$CONFIG_DIR/vim" "vim"
bkp "$CONFIG_DIR/ncmpcpp" "ncmpcpp"
bkp "$CONFIG_DIR/mpd" "mpd"
bkp "$CONFIG_DIR/greenclip.toml" "greenclip.toml"

# Skripty v /usr/local/bin
mkdir -p "$DOTFILES_DIR/scripts"
for f in /usr/local/bin/*; do
  [ -f "$f" ] && bkp "$f" "scripts/$(basename "$f")"
done

# Shell
bkp "$HOME/.bashrc" "bash/.bashrc"
bkp "$HOME/.bash_profile" "bash/.bash_profile"
bkp "$HOME/.zshrc" "zsh/.zshrc"

cd "$DOTFILES_DIR"

# Zkontroluj, že jde o git repozitář
if ! git rev-parse --git-dir >/dev/null 2>&1; then
  echo "CHYBA: $DOTFILES_DIR není git repozitář. Inicializuj ho pomocí 'git init' a nastav remote."
  exit 1
fi

if git diff --quiet && git diff --cached --quiet; then
  echo "Žádné změny k záloze."
else
  git add .
  git commit -m "backup $(date '+%d.%m.%Y %H:%M')"
  git push
  echo "Hotovo — záloha nahrána na GitHub."
fi
