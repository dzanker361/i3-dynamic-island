#!/bin/bash

# Zjistíme, jestli qutebrowser už běží
if pgrep -x qutebrowser > /dev/null; then
    # Získáme ID aktivního okna
    active_window=$(xdotool getactivewindow 2>/dev/null)
    
    # Zjistíme třídu aktivního okna
    active_class=$(xprop -id "$active_window" WM_CLASS 2>/dev/null | grep -o '"[^"]*"' | tail -n1 | tr -d '"')
    
    # Pokud je aktivní okno qutebrowser, otevřeme nový tab
    if [ "$active_class" = "qutebrowser" ]; then
        qutebrowser ":open -t $1" 2>/dev/null &
    else
        # Jinak spustíme nové okno (buď je qutebrowser na jiném tagu, nebo jiném monitoru, nebo není ve focus)
        qutebrowser "$1" 2>/dev/null &
    fi
else
    # Pokud vůbec neběží, spustíme nové okno
    qutebrowser "$1" 2>/dev/null &
fi

# Oddělíme proces od terminálu
disown
