mkdir -p ~/.local/bin
cat >~/.local/bin/shot-edp <<'EOF'
#!/bin/sh
dir=$HOME/Pictures/ScreenShots
mkdir -p "$dir"

geom=$(xrandr --query | awk '/^eDP-1 connected/ {
  for (i = 3; i <= NF; i++)
    if ($i ~ /^[0-9]+x[0-9]+\+[0-9]+\+[0-9]+$/) { print $i; exit }
}')

if [ -z "$geom" ]; then
  notify-send "Screenshot" "eDP-1 nenalezen"
  exit 1
fi

maim -g "$geom" "$dir/$(date +%Y-%m-%d_%H-%M-%S).png" \
  && notify-send "Screenshot" "Displej MacBooku uložen"
EOF
chmod +x ~/.local/bin/shot-edp
