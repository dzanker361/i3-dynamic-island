#!/bin/bash
# Instalacni skript pro i3 prostredi - MacBook (dl setup)

set -e
DOTFILES_DIR="$HOME/.dotfiles_mac"
CONFIG_DIR="$HOME/.config"

echo "======================================"
echo " i3 Setup Script — MacBook"
echo "======================================"

# --------------------------------------------------------------
# 1. BALICKY (pacman)
# --------------------------------------------------------------
echo "[1/5] Instalace balicku..."
sudo pacman -Syu
sudo pacman -S --needed \
    i3 i3blocks i3lock \
    picom dunst libnotify \
    sxhkd rofi \
    thunar ranger feh zathura zathura-pdf-poppler okular sxiv \
    mpd mpc ncmpcpp \
    pulseaudio alsa-utils \
    flameshot \
    qutebrowser \
    kitty \
    xclip xsel \
    autorandr arandr \
    unclutter dex xdotool xss-lock \
    galculator libreoffice atril eog \
    geany mpv fastfetch \
    brightnessctl \
    curl git jq wget socat \
    gtk2 gtk3 \
    vim zsh \
    || echo "Nektere balicky nejsou v repo, pokracuji..."

# --------------------------------------------------------------
# 2. AUR / rucni instalace
# --------------------------------------------------------------
echo "[2/5] AUR balicky..."

if ! command -v autotiling &>/dev/null; then
    pip install --user autotiling 2>/dev/null || echo "autotiling selhal, zkus: yay -S autotiling"
fi

if ! command -v greenclip &>/dev/null; then
    wget -q "https://github.com/erebe/greenclip/releases/latest/download/greenclip" -O /tmp/greenclip
    chmod +x /tmp/greenclip
    sudo mv /tmp/greenclip /usr/local/bin/greenclip
    echo "greenclip nainstalovan."
else
    echo "greenclip uz existuje."
fi

# --------------------------------------------------------------
# 3. KLONOVANI DOTFILES (pokud jeste nejsou)
# --------------------------------------------------------------
echo "[3/5] Dotfiles..."

if [ ! -d "$DOTFILES_DIR/.git" ]; then
    echo "Klonuji dotfiles_mac z GitHubu..."
    git clone git@github.com:dzanker361/dotfiles_mac.git "$DOTFILES_DIR"
else
    echo "Dotfiles uz existuji, aktualizuji..."
    git -C "$DOTFILES_DIR" pull
fi

# --------------------------------------------------------------
# 4. OBNOVENI CONFIGU ze zalohy
# --------------------------------------------------------------
echo "[4/5] Obnova configu..."

rst() {
    if [ -e "$DOTFILES_DIR/$1" ]; then
        mkdir -p "$(dirname "$CONFIG_DIR/$2")"
        cp -r "$DOTFILES_DIR/$1" "$CONFIG_DIR/$2"
        echo "  ok: $2"
    else
        echo "  chybi v zaloze: $1"
    fi
}

rst "i3/config"               "i3/config"
rst "i3/switch-keyboard.sh"   "i3/switch-keyboard.sh"
rst "i3blocks/config"         "i3blocks/config"
rst "i3blocks/scripts"        "i3blocks/scripts"
rst "sxhkd/sxhkdrc"           "sxhkd/sxhkdrc"
rst "picom/picom.conf"         "picom/picom.conf"
rst "dunst/dunstrc"            "dunst/dunstrc"
rst "atril"                    "atril"
rst "Bitwarden CLI"            "Bitwarden CLI"
rst "eog"                      "eog"
rst "fastfetch"                "fastfetch"
rst "galculator"               "galculator"
rst "geany"                    "geany"
rst "gtk-2.0"                  "gtk-2.0"
rst "gtk-3.0"                  "gtk-3.0"
rst "gtk-4.0"                  "gtk-4.0"
rst "kitty"                    "kitty"
rst "mpv"                      "mpv"
rst "qutebrowser"              "qutebrowser"
rst "vim"                      "vim"
rst "ncmpcpp"                  "ncmpcpp"
rst "mpd"                      "mpd"

[ -f "$DOTFILES_DIR/greenclip.toml" ] && cp "$DOTFILES_DIR/greenclip.toml" "$CONFIG_DIR/greenclip.toml"
[ -f "$DOTFILES_DIR/bash/.bashrc" ]       && cp "$DOTFILES_DIR/bash/.bashrc" "$HOME/.bashrc"
[ -f "$DOTFILES_DIR/bash/.bash_profile" ] && cp "$DOTFILES_DIR/bash/.bash_profile" "$HOME/.bash_profile"
[ -f "$DOTFILES_DIR/zsh/.zshrc" ]         && cp "$DOTFILES_DIR/zsh/.zshrc" "$HOME/.zshrc"

# Skripty do /usr/local/bin
echo "  Obnova skriptu do /usr/local/bin..."
for f in "$DOTFILES_DIR/scripts/"*; do
    [ -f "$f" ] && sudo cp "$f" /usr/local/bin/ && sudo chmod +x "/usr/local/bin/$(basename "$f")"
    echo "  ok: /usr/local/bin/$(basename "$f")"
done

# --------------------------------------------------------------
# 5. PRAVA A AUTOSTART
# --------------------------------------------------------------
echo "[5/5] Prava a finalizace..."

chmod +x "$CONFIG_DIR/i3blocks/scripts/"*.sh 2>/dev/null || true
chmod +x "$CONFIG_DIR/i3/switch-keyboard.sh" 2>/dev/null || true

# Nastav zsh jako vychozi shell
if [ "$SHELL" != "$(which zsh)" ]; then
    chsh -s "$(which zsh)"
    echo "zsh nastaven jako vychozi shell."
fi

echo ""
echo "======================================"
echo " Hotovo!"
echo "======================================"
echo ""
echo "Dalsi kroky:"
echo "  1. Nastav SSH klic na GitHubu: ssh-keygen -t ed25519"
echo "     cat ~/.ssh/id_ed25519.pub → github.com/settings/keys"
echo "  2. Restartuj i3: Super+Shift+r"
echo "  3. Over vystup monitoru v i3 configu (eDP-1, DP-2)"
echo "  4. Over wallpaper cestu v /usr/local/bin/change-wall.sh"
echo ""
