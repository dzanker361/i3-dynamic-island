#!/usr/bin/env bash
# ranger.sh – file chooser pro qutebrowser pomocí ranger + st
#
# Použití v config.py:
#   c.fileselect.handler = 'external'
#   c.fileselect.single_file.command    = ['ranger.sh', '{}']
#   c.fileselect.multiple_files.command = ['ranger.sh', '--multiple', '{}']
#   c.fileselect.folder.command         = ['ranger.sh', '--folder', '{}']
#
# i3 config (plovoucí okno s titulkem pouze pro tento případ):
#   for_window [instance="qute-filechooser"] floating enable
#   for_window [instance="qute-filechooser"] border normal

set -euo pipefail

# ── argumenty ──────────────────────────────────────────────────────────────
MODE="single"
TARGET_FILE=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --multiple) MODE="multiple" ;;
        --folder)   MODE="folder"   ;;
        *)          TARGET_FILE="$1" ;;
    esac
    shift
done

if [[ -z "$TARGET_FILE" ]]; then
    echo "Chybí cílový soubor ({})" >&2
    exit 1
fi

# ── dočasné soubory ────────────────────────────────────────────────────────
TMP_CHOSEN=$(mktemp /tmp/qute-filechooser-chosen.XXXXXX)
trap 'rm -f "$TMP_CHOSEN"' EXIT

# ── startovací adresář ─────────────────────────────────────────────────────
START_DIR="/home/dl/Downloads"

# ── spuštění rangeru ───────────────────────────────────────────────────────
case "$MODE" in

    folder)
        # --choosedir zapíše aktuální adresář při ukončení rangeru.
        # <Enter> normálně vstupuje do složky – to je žádoucí pro navigaci.
        # Alt+l nebo F10 potvrdí AKTUÁLNÍ složku a zavře ranger.
        st \
            -n "qute-filechooser" \
            -t "Výběr složky  [Enter=vstoupit  Alt+l=vybrat tuto  F10=vybrat tuto  q=zrušit]" \
            -g 120x35 \
            -e ranger \
                --choosedir="$TMP_CHOSEN" \
                --cmd="set show_hidden true" \
                --cmd="map <alt>l chain shell echo %d > $TMP_CHOSEN; quit" \
                --cmd="map <F10>  chain shell echo %d > $TMP_CHOSEN; quit" \
                "$START_DIR"
        ;;

    multiple)
        # <Space> označuje soubory, <Enter> potvrdí výběr.
        st \
            -n "qute-filechooser" \
            -t "Výběr souborů  [Space=označit  Enter=potvrdit  q=zrušit]" \
            -g 120x35 \
            -e ranger \
                --choosefiles="$TMP_CHOSEN" \
                --cmd="set show_hidden true" \
                "$START_DIR"
        ;;

    single)
        st \
            -n "qute-filechooser" \
            -t "Výběr souboru  [Enter=vybrat  q=zrušit]" \
            -g 120x35 \
            -e ranger \
                --choosefile="$TMP_CHOSEN" \
                --cmd="set show_hidden true" \
                "$START_DIR"
        ;;
esac

# ── přečtení výsledku ──────────────────────────────────────────────────────
if [[ ! -s "$TMP_CHOSEN" ]]; then
    exit 0
fi

cp "$TMP_CHOSEN" "$TARGET_FILE"
