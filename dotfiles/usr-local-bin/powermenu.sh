#!/bin/bash

choice=$(echo -e "⏻ Vypnout\n Restartovat\n Odhlásit" | \
    rofi -dmenu -p "Power:" -lines 3 -width 20)

case "$choice" in
    "⏻ Vypnout")   systemctl poweroff ;;
    " Restartovat") systemctl reboot ;;
    " Odhlásit")   i3-msg exit ;;
esac
