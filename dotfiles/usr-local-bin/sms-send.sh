#!/usr/bin/env bash
# sms-send.sh — odeslání SMS přes KDE Connect + rofi
# Závislosti: kdeconnect-cli, rofi, notify-send
# Konfigurace: ~/.config/sms-send/contacts.txt a replies.txt

DEVICE_ID="d352eb7b25944f76807fb2d20adb3253"
CONFIG_DIR="$HOME/.config/sms-send"
CONTACTS_FILE="$CONFIG_DIR/contacts.txt"
REPLIES_FILE="$CONFIG_DIR/replies.txt"

# ── Vytvoření config složky a ukázkových souborů ──────────────────────────────
mkdir -p "$CONFIG_DIR"

if [ ! -f "$CONTACTS_FILE" ]; then
cat > "$CONTACTS_FILE" << 'EOF'
# Kontakty — formát: Jméno Příjmení:+420xxxxxxxxx
# Řádky začínající # jsou ignorovány
Lukas Kacmarik:+420776749771
Petak:+420608644088
Tata:+420605712984
Bracha:+420604753728
Mira Knazek:+420775689406
Milan Kovář:+420603280759
EOF
fi

if [ ! -f "$REPLIES_FILE" ]; then
cat > "$REPLIES_FILE" << 'EOF'
# Předpřipravené odpovědi — jedna na řádek
# Řádky začínající # jsou ignorovány
Doprava mě testuje na trpělivost – dorazím za cca 20 min.
Teď jsem v přetíženém režimu, ozvu se hned, jak se restartuju.
Schůzku potvrzuji, těším se na setkání.
Bohužel v daný termín nemohu, navrhněte prosím jiný čas.
EOF
fi

# ── Načtení kontaktů (bez komentářů) ─────────────────────────────────────────
mapfile -t CONTACT_LINES < <(grep -v '^\s*#' "$CONTACTS_FILE" | grep -v '^\s*$')
CONTACT_NAMES=$(printf '%s\n' "${CONTACT_LINES[@]}" | cut -d: -f1)

# ── Krok 1: Výběr kontaktu ────────────────────────────────────────────────────
SELECTED=$(printf '%s\n[ zadat rucne ]' "$CONTACT_NAMES" | rofi -dmenu \
    -p "Prijemce:" \
    -theme-str 'window {width: 500px;}' \
    -i)

[ -z "$SELECTED" ] && exit 0

if [ "$SELECTED" = "[ zadat rucne ]" ]; then
    RECIPIENT=$(rofi -dmenu \
        -p "Cislo (+420...):" \
        -theme-str 'window {width: 500px;}' \
        -lines 0)
    [ -z "$RECIPIENT" ] && exit 0
else
    RECIPIENT=$(printf '%s\n' "${CONTACT_LINES[@]}" | grep "^$SELECTED:" | cut -d: -f2)
fi

# ── Načtení předpřipravených odpovědí (bez komentářů) ────────────────────────
mapfile -t REPLY_LINES < <(grep -v '^\s*#' "$REPLIES_FILE" | grep -v '^\s*$')

# ── Krok 2: Výběr nebo napsání zprávy ────────────────────────────────────────
SELECTED_REPLY=$(printf '%s\n[ vlastni zprava ]' "${REPLY_LINES[@]}" | rofi -dmenu \
    -p "Zprava pro $SELECTED:" \
    -theme-str 'window {width: 700px;}')

[ -z "$SELECTED_REPLY" ] && exit 0

if [ "$SELECTED_REPLY" = "[ vlastni zprava ]" ]; then
    MESSAGE=$(rofi -dmenu \
        -p "Vlastni zprava:" \
        -theme-str 'window {width: 700px;}' \
        -lines 0)
    [ -z "$MESSAGE" ] && exit 0
else
    # Volitelná úprava vybrané odpovědi
    MESSAGE=$(echo "$SELECTED_REPLY" | rofi -dmenu \
        -p "Upravit (nebo rovnou Enter):" \
        -theme-str 'window {width: 700px;}' \
        -lines 0)
    [ -z "$MESSAGE" ] && exit 0
fi

# ── Odeslání ──────────────────────────────────────────────────────────────────
kdeconnect-cli -d "$DEVICE_ID" \
    --send-sms "$MESSAGE" \
    --destination "$RECIPIENT"

if [ $? -eq 0 ]; then
    notify-send -t 3000 "SMS odesláno" "-> ${SELECTED:-$RECIPIENT}: $MESSAGE"
else
    notify-send -t 4000 -u critical "SMS selhalo" "Zkontroluj KDE Connect"
fi
