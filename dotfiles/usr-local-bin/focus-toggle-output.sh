#!/bin/bash
# Přepne focus mezi eDP-1 (vestavěný) a DP-2 (externí)

CURRENT=$(i3-msg -t get_workspaces | python3 -c "
import json, sys
ws = json.load(sys.stdin)
focused = next(w for w in ws if w['focused'])
print(focused['output'])
")

if [ "$CURRENT" = "eDP-1" ]; then
    i3-msg focus output DP-2
else
    i3-msg focus output eDP-1
fi
