#!/usr/bin/env bash
# ==========================================================
#  theme-rofi.sh — rofi picker pro výběr tématu
#  Zavolej tímto skriptem z sxhkd nebo i3 bindingu
# ==========================================================

THEMES_DIR="$HOME/.config/polybar/themes"
SWITCH="$HOME/.config/polybar/theme-switch.sh"

# Načti dostupná témata (vynech active.ini)
THEMES=$(ls "$THEMES_DIR"/*.ini \
    | xargs -n1 basename \
    | sed 's/\.ini//' \
    | grep -v '^active$' \
    | sort)

# Zjisti aktuální téma (z active.ini symlinku)
CURRENT=$(readlink "$THEMES_DIR/active.ini" 2>/dev/null \
    | xargs basename 2>/dev/null \
    | sed 's/\.ini//')

# Seřaď — aktuální téma první
SORTED=$(echo "$CURRENT"; echo "$THEMES" | grep -v "^$CURRENT$")

# Rofi výběr
SELECTED=$(echo "$SORTED" | rofi \
    -dmenu \
    -p "Téma" \
    -mesg "Aktuální: $CURRENT" \
    -i \
    -no-custom \
    -format s)

# Pokud uživatel nic nevybral, konec
[ -z "$SELECTED" ] && exit 0

# Přepni téma
"$SWITCH" "$SELECTED"
