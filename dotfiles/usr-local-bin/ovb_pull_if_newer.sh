#!/usr/bin/env bash
# Náhrada původního skriptu. Zachována jen kvůli volání z dwm-session.sh a ručnímu spouštění;
# veškerou práci dělá ~/.local/bin/ovb-tabulka-sync.sh (pull + push s kontrolou konfliktů).
if [[ -t 1 ]]; then
  exec "$HOME/.local/bin/ovb-tabulka-sync.sh" --manual
else
  exec "$HOME/.local/bin/ovb-tabulka-sync.sh"
fi
