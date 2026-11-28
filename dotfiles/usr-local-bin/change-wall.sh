#!/bin/bash

# Adresář s obrázky
IMAGE_DIR="/home/dl/Dokumenty/_Wallpaper/"

# Náhodný výběr jednoho obrázku z adresáře podle přípon
RANDOM_IMAGE=$(find "$IMAGE_DIR" -type f \( -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.png' \) | shuf -n 1)

# Ověření, že jsme opravdu vybrali nějaký obrázek
if [[ -z "$RANDOM_IMAGE" ]]; then
    echo "No image found in $IMAGE_DIR"
    exit 1
fi

# Nastavení tapety přes feh
feh --bg-fill "$RANDOM_IMAGE"

