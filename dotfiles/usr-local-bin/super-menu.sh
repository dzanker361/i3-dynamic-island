#!/usr/bin/env bash
# Super menu – hlavní rozcestník

THEME="$HOME/.config/rofi/super-menu.rasi"
ROFI_CMD="rofi -dmenu -i -theme $THEME -name super-menu"

# ---------------------------------------------------------------------------
# Pomocné funkce
# ---------------------------------------------------------------------------

notify_ok() { notify-send "$1" "✓ $2"; }
notify_err() { notify-send -u critical "$1" "✗ $2"; }

twitch_save_history() {
  local query="$1"
  [ -z "$query" ] && return

  mkdir -p "$(dirname "$TWITCH_HISTORY")"
  touch "$TWITCH_HISTORY"

  {
    printf '%s
' "$query"
    cat "$TWITCH_HISTORY"
  } | awk 'NF && !seen[$0]++' | head -n 100 >"${TWITCH_HISTORY}.tmp"

  mv "${TWITCH_HISTORY}.tmp" "$TWITCH_HISTORY"
}

twitch_prompt_query() {
  mkdir -p "$(dirname "$TWITCH_HISTORY")"
  touch "$TWITCH_HISTORY"

  tac "$TWITCH_HISTORY" | $ROFI_CMD -theme-str 'window { width: 420px; }' -kb-accept-entry '!Alt-Return,Return' -p "󰍉 Twitch hledat"
}

twitch_lang_label() {
  case "$1" in
  cs) echo "čeština" ;;
  sk) echo "slovenština" ;;
  en) echo "angličtina" ;;
  de) echo "němčina" ;;
  pl) echo "polština" ;;
  fr) echo "francouzština" ;;
  es) echo "španělština" ;;
  it) echo "italština" ;;
  pt) echo "portugalština" ;;
  ja) echo "japonština" ;;
  ko) echo "korejština" ;;
  zh) echo "čínština" ;;
  ru) echo "ruština" ;;
  tr) echo "turečtina" ;;
  *) echo "${1:-?}" ;;
  esac
}

disk_mount() {
  local entry dev label mountpoint
  entry=$(lsblk -rpo "NAME,SIZE,TYPE,MOUNTPOINT" |
    awk '$3=="part" && $4=="" {print $1 "  " $2}' |
    $ROFI_CMD -theme-str 'window { width: 360px; }' -p "󰆐 Připojit disk")
  [ -z "$entry" ] && return
  dev=$(awk '{print $1}' <<<"$entry")
  label=$(lsblk -rno LABEL "$dev" 2>/dev/null)
  [ -z "$label" ] && label=$(basename "$dev")
  mountpoint="/media/dl/$label"
  sudo mkdir -p "$mountpoint"
  if sudo mount "$dev" "$mountpoint"; then
    notify_ok "Disk Mount" "$dev → $mountpoint"
  else
    notify_err "Disk Mount" "Chyba: $dev"
  fi
}

disk_umount() {
  local entry dev mountpoint
  entry=$(lsblk -rpo "NAME,TYPE,MOUNTPOINT" |
    awk '$2=="part" && $3!="" && $3!="/" && $3!~/^\/boot/ {print $1 "  " $3}' |
    $ROFI_CMD -theme-str 'window { width: 400px; }' -p "󰆑 Odpojit disk")
  [ -z "$entry" ] && return
  dev=$(awk '{print $1}' <<<"$entry")
  mountpoint=$(lsblk -rno MOUNTPOINT "$dev" 2>/dev/null)
  if [ -z "$mountpoint" ]; then
    notify_err "Disk Umount" "Nelze zjistit mountpoint pro $dev"
    return
  fi
  if sudo umount "$mountpoint"; then
    notify_ok "Disk Umount" "Odpojeno: $mountpoint"
  else
    notify_err "Disk Umount" "Chyba: $mountpoint"
  fi
}

power_menu() {
  local choice
  choice=$(printf "󰍃\n󰜉\n󰐥\n󰌾" |
    rofi -dmenu -i -no-custom -theme "$THEME" \
      -theme-str '
        window    { width: 220px; }
        mainbox   { children: [listview]; padding: 8px; spacing: 0px; }
        listview  { columns: 4; lines: 1; spacing: 8px; fixed-height: true; }
        element   { padding: 14px 8px; border-radius: 10px; }
        element-text { font: "Commit Mono 24"; horizontal-align: 0.5; vertical-align: 0.5; }
        element selected.normal {
          background-color: @bg-sel;
          text-color:       @accent;
          border:           2px;
          border-color:     @accent;
        }' \
      -p "")
  [ $? -ne 0 ] && return 1
  case "$choice" in
  "󰍃") i3-msg exit ;;
  "󰜉") systemctl reboot ;;
  "󰐥") systemctl poweroff ;;
  "󰌾") i3lock -i /home/dl/Dokumenty/_Wallpaper/bspwm_rice_gh0stzk/emilia/wall-06.png --scale ;;
  esac
}

# ---------------------------------------------------------------------------
# Twitch vyhledávání přes API
# ---------------------------------------------------------------------------

TWITCH_CONFIG="$HOME/.config/twitch-rofi.conf"
TWITCH_TOKEN_CACHE="$HOME/.cache/twitch-rofi-token"
TWITCH_HISTORY="$HOME/.cache/twitch-rofi-history"

twitch_get_token() {
  local response token expires_in expiry
  response=$(curl -sf -X POST "https://id.twitch.tv/oauth2/token" \
    -d "client_id=${TWITCH_CLIENT_ID}" \
    -d "client_secret=${TWITCH_CLIENT_SECRET}" \
    -d "grant_type=client_credentials")
  if [ $? -ne 0 ] || [ -z "$response" ]; then
    notify_err "Twitch" "Nelze získat access token"
    return 1
  fi
  token=$(jq -r '.access_token' <<<"$response")
  expires_in=$(jq -r '.expires_in' <<<"$response")
  expiry=$(($(date +%s) + expires_in - 60))
  printf '%s\n%s\n' "$token" "$expiry" >"$TWITCH_TOKEN_CACHE"
  chmod 600 "$TWITCH_TOKEN_CACHE"
  echo "$token"
}

twitch_load_token() {
  local token expiry now
  if [ ! -f "$TWITCH_TOKEN_CACHE" ]; then
    twitch_get_token
    return
  fi
  token=$(sed -n '1p' "$TWITCH_TOKEN_CACHE")
  expiry=$(sed -n '2p' "$TWITCH_TOKEN_CACHE")
  now=$(date +%s)
  if [ -z "$token" ] || [ -z "$expiry" ] || [ "$now" -ge "$expiry" ]; then
    twitch_get_token
    return
  fi
  echo "$token"
}

twitch_search() {
  # Načtení credentials
  if [ ! -f "$TWITCH_CONFIG" ]; then
    notify_err "Twitch" "Chybí config: $TWITCH_CONFIG"
    return
  fi
  # shellcheck source=/dev/null
  source "$TWITCH_CONFIG"
  if [ -z "$TWITCH_CLIENT_ID" ] || [ -z "$TWITCH_CLIENT_SECRET" ]; then
    notify_err "Twitch" "CLIENT_ID nebo CLIENT_SECRET chybí v configu"
    return
  fi

  local token query encoded selected login
  token=$(twitch_load_token)
  [ $? -ne 0 ] || [ -z "$token" ] && return

  query=$(twitch_prompt_query)
  [ $? -ne 0 ] || [ -z "$query" ] && return
  twitch_save_history "$query"

  encoded=$(python3 -c "import urllib.parse,sys; print(urllib.parse.quote(sys.argv[1]))" "$query")

  local search_response streams_response logins_query
  search_response=$(curl -sf -H "Client-ID: ${TWITCH_CLIENT_ID}" -H "Authorization: Bearer ${token}" "https://api.twitch.tv/helix/search/channels?query=${encoded}&live_only=true&first=20")
  if [ $? -ne 0 ] || [ -z "$search_response" ]; then
    notify_err "Twitch" "Chyba při volání API"
    return
  fi

  declare -a logins
  while IFS= read -r channel_login; do
    [ -n "$channel_login" ] && [ "$channel_login" != "null" ] && logins+=("$channel_login")
  done < <(jq -r '.data[].broadcaster_login' <<<"$search_response")

  if [ ${#logins[@]} -eq 0 ]; then
    notify-send "Twitch" "Žádné živé streamy pro: $query"
    return
  fi

  logins_query=$(printf '&user_login=%s' "${logins[@]}")
  streams_response=$(curl -sf -H "Client-ID: ${TWITCH_CLIENT_ID}" -H "Authorization: Bearer ${token}" "https://api.twitch.tv/helix/streams?first=100${logins_query}")

  declare -A viewers_map
  if [ -n "$streams_response" ]; then
    while IFS= read -r row; do
      local s_login s_viewers
      s_login=$(jq -r '.user_login' <<<"$row")
      s_viewers=$(jq -r '.viewer_count' <<<"$row")
      viewers_map["$s_login"]="$s_viewers"
    done < <(jq -c '.data[]' <<<"$streams_response")
  fi

  declare -a display_lines
  declare -A login_map

  while IFS= read -r line; do
    local channel_login name game lang viewers label
    channel_login=$(jq -r '.broadcaster_login' <<<"$line")
    name=$(jq -r '.display_name' <<<"$line")
    game=$(jq -r '.game_name' <<<"$line")
    lang=$(twitch_lang_label "$(jq -r '.broadcaster_language' <<<"$line")")

    [ "$game" = "null" ] || [ -z "$game" ] && game="—"
    [ "$lang" = "null" ] || [ -z "$lang" ] && lang="?"
    viewers="${viewers_map[$channel_login]}"
    [ -z "$viewers" ] && viewers="0"

    label="󰕲  ${name}  ·  ${game}  ·  ${lang}  ·  👁 ${viewers}"
    display_lines+=("$label")
    login_map["$label"]="$channel_login"
  done < <(jq -c '.data[]' <<<"$search_response")

  if [ ${#display_lines[@]} -eq 0 ]; then
    notify-send "Twitch" "Žádné živé streamy pro: $query"
    return
  fi

  selected=$(printf '%s
' "${display_lines[@]}" |
    $ROFI_CMD -theme-str 'window { width: 900px; } listview { lines: 12; }' -p "󰕲 Vybrat stream")
  [ $? -ne 0 ] || [ -z "$selected" ] && return

  login="${login_map[$selected]}"
  if [ -z "$login" ]; then
    notify_err "Twitch" "Nepodařilo se zjistit login pro výběr"
    return
  fi

  notify-send "Twitch" "Spouštím: $login"
  streamlink --player mpv "twitch.tv/${login}" best &
}

# ---------------------------------------------------------------------------
# Flat menu
# Formát: "KLÍČ\tZOBRAZENÍ" – rofi ukáže zobrazení, my parsujeme klíč
# ---------------------------------------------------------------------------

build_menu() {
  printf '%s\t%s\n' \
    "programs" "󰣆  Programs" \
    "files" "󰉋  Files" \
    "keep" "󰆊  Google Keep" \
    "eanalyza" "󰈦  eAnalýza PDF" \
    "refdesky" "󰈧  Referenční desky" \
    "clipboard" "󰅌  Clipboard" \
    "disk-mount" "󰆐  Připojit disk" \
    "disk-umount" "󰆑  Odpojit disk" \
    "power" "󰐥  Power" \
    "darksouls2" "󰖺  Dark Souls 2" \
    "heroic" "󰊗  Heroic" \
    "lutris" "󰊗  Lutris" \
    "themepicker" "󰔎  Theme Picker" \
    "anicli" "󰎁  ani-cli" \
    "mpv-history" "󰕼  MPV Historie" \
    "youtube" "󰕇  YouTube → MPV" \
    "twitch-karpo" "󰕲  Twitch › Karpo_cz" \
    "twitch-lobos" "󰕲  Twitch › LobosJr" \
    "twitch-mikkaa" "󰕲  Twitch › MissMikkaa" \
    "twitch-search" "󰍉  Twitch › Hledat..."
}

# ---------------------------------------------------------------------------
# Hlavní menu
# ---------------------------------------------------------------------------

main_menu() {
  local raw_choice key

  raw_choice=$(build_menu |
    awk -F'\t' '{print $2}' |
    $ROFI_CMD \
      -theme-str 'window { width: 420px; }' \
      -p "󰍜 Menu")

  # ESC nebo zavření → konec
  [ $? -ne 0 ] && exit 0
  [ -z "$raw_choice" ] && exit 0

  # Přeložíme zobrazovací text zpět na klíč
  key=$(build_menu | awk -F'\t' -v sel="$raw_choice" '$2==sel {print $1; exit}')

  case "$key" in
  programs)
    rofi -show drun -modi "drun,run,filebrowser" -show-icons -theme "$THEME"
    ;;
  files)
    local selected
    selected=$(fd --type f --hidden \
      --exclude .cache --exclude .git --exclude node_modules \
      . "$HOME" 2>/dev/null |
      $ROFI_CMD -theme-str 'window { width: 800px; }' -p "󰍜 Soubory")
    [ -n "$selected" ] && xdg-open "$selected"
    ;;
  keep) qutebrowser https://keep.google.com/#home ;;
  eanalyza) zathura "/home/dl/Dokumenty/_OVB/_eAnalýza/eAnalyza.pdf" ;;
  refdesky) zathura "/home/dl/Dokumenty/_OVB/_eAnalýza/Referenční desky.pdf" ;;
  clipboard)
    greenclip print |
      $ROFI_CMD -theme-str 'window { width: 700px; }' |
      xargs -r greenclip get
    sleep 0.2
    xdotool type "$(xclip -o -selection clipboard)"
    ;;
  disk-mount) disk_mount ;;
  disk-umount) disk_umount ;;
  power)
    power_menu
    [ $? -ne 0 ] && main_menu
    ;;
  darksouls2) /usr/local/bin/darksouls2 ;;
  heroic) heroic ;;
  lutris) lutris ;;
  cheatsheet) qutebrowser "file:///home/dl/.config/qutebrowser/cheatsheet.html" ;;
  themepicker) /home/dl/.config/polybar/theme-rofi.sh ;;
  anicli)
    i3-msg '[instance="ani-cli"] scratchpad show' 2>/dev/null ||
      alacritty --class ani-cli -e ani-cli &
    ;;
  mpv-history) /home/dl/.config/qutebrowser/userscripts/mpv-pick-history ;;
  youtube) /usr/local/bin/youtube-rofi.sh ;;
  twitch-karpo) streamlink --player mpv twitch.tv/Karpo_cz best & ;;
  twitch-lobos) streamlink --player mpv twitch.tv/LobosJr best & ;;
  twitch-mikkaa) streamlink --player mpv twitch.tv/MissMikkaa best & ;;
  twitch-search) twitch_search ;;
  esac
}

main_menu
