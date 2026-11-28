#!/bin/bash

# Skript pro hromadné oříznutí PNG obrázků na levou polovinu (1920x1080)
# Použití: ./crop-screenshots.sh [složka]
# Výchozí složka: aktuální adresář

TARGET_DIR="${1:-.}"

if [[ ! -d "$TARGET_DIR" ]]; then
    echo "Chyba: Složka '$TARGET_DIR' neexistuje"
    exit 1
fi

COUNT=0

for f in "$TARGET_DIR"/*.png; do
    if [[ -f "$f" ]]; then
        echo "Ořezávám: $f"
        magick "$f" -crop 1920x1080+0+0 +repage "$f"
        ((COUNT++))
    fi
done

echo "Hotovo! Zpracováno $COUNT obrázků."
