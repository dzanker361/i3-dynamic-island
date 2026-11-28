#!/bin/zsh

# Zjistí, jestli redshift běží
if ! pgrep -x redshift > /dev/null; then
    redshift -l 50.0328964:14.3898428 -t 6500:4800 &
    notify-send "Redshift ON"
else
    notify-send "Redshift už běží"
fi

