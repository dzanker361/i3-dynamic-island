#!/bin/bash

# Vypne externí monitor před zamčením
xrandr --output DP-2 --off

# Zamkne obrazovku
betterlockscreen -l fill

# Po odemčení zapne externí monitor zpět
xrandr --output DP-2 --auto --left-of eDP-1

# Počká než xrandr doběhne, pak restartuje i3
sleep 1 && i3-msg restart
