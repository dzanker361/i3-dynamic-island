#!/usr/bin/env bash
# ==========================================================
#  st-theme-apply.sh — přepne barevné schéma st a zkompiluje
#  Použití: st-theme-apply.sh <název_tématu>
# ==========================================================

THEME="${1:-gruvbox}"
THEMES_DIR="$HOME/.config/st/themes"
ST_DIR="$HOME/Downloads/st"
CONFIG_H="$ST_DIR/config.h"
THEME_FILE="$THEMES_DIR/${THEME}.h"

if [ ! -f "$THEME_FILE" ]; then
    echo "st téma '$THEME' neexistuje v $THEMES_DIR"
    exit 1
fi

# Odemkni config.h pro zápis
chmod u+w "$CONFIG_H"

# Nahraď blok colorname[] novým tématem
# Najde začátek a konec pole a nahradí ho obsahem theme souboru
python3 - "$CONFIG_H" "$THEME_FILE" << 'EOF'
import sys, re

config_path = sys.argv[1]
theme_path = sys.argv[2]

with open(config_path, 'r') as f:
    config = f.read()

with open(theme_path, 'r') as f:
    theme = f.read()

# Vytáhni jen blok colorname[] z theme souboru (bez komentáře na začátku)
match = re.search(r'(static const char \*colorname\[\] = \{.*?\};)', theme, re.DOTALL)
if not match:
    print("Chyba: theme soubor neobsahuje colorname[]")
    sys.exit(1)

new_block = match.group(1)

# Nahraď stávající colorname[] blok v config.h
updated = re.sub(
    r'static const char \*colorname\[\] = \{.*?\};',
    new_block,
    config,
    flags=re.DOTALL
)

with open(config_path, 'w') as f:
    f.write(updated)

print(f"✓ Barvy přepsány: {theme_path}")
EOF

if [ $? -ne 0 ]; then
    echo "Chyba při aktualizaci config.h"
    exit 1
fi

# Zkompiluj a nainstaluj
echo "Kompilace st..."
sudo make -C "$ST_DIR" clean install 2>&1 | tail -5

echo "✓ st zkompilován s tématem: $THEME"
echo "  Nové okna st použijí nové téma. Existující instance zůstanou nezměněny."
