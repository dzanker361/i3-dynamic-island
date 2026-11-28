#!/bin/bash

for f in ~/Dokumenty/_Wallpaper/_Animated_HD/*.mp4; do
  ffmpeg -n -i "$f" -an -vf "scale=-2:'min(720,ih)',fps=24" -c:v libx264 -preset slow -crf 26 -pix_fmt yuv420p -movflags +faststart ~/Dokumenty/_Wallpaper/_Animated_Light/"$(basename "$f")"
done
