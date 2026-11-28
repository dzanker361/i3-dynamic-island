#!/bin/bash
# Poslední argument je vždy cílový soubor od qutebrowseru
outfile="${@: -1}"
args=("${@:1:$#-1}")  # všechny argumenty kromě posledního

chosen=$(zenity "${args[@]}" --file-selection 2>/dev/null)
if [ -n "$chosen" ]; then
    echo "$chosen" > "$outfile"
fi
