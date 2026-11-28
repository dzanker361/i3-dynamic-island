#!/bin/bash

# Nejdřív nastav externí (pokud existuje) s nízkým DPI
EXTERNAL=$(xrandr | grep " connected" | grep -v "eDP-1" | head -1 | cut -d' ' -f1)

if [ -n "$EXTERNAL" ]; then
    xrandr --output "$EXTERNAL" --mode 1920x1080 --scale 1x1 --dpi 96 --right-of eDP-1
fi

# Pak interní s vysokým DPI
xrandr --output eDP-1 --scale 0.9x0.9 --dpi 144 --primary

[ -n "$EXTERNAL" ] && notify-send "eDP-1: DPI 144, $EXTERNAL: DPI 96"
