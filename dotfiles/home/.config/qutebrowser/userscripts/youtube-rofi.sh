#!/usr/bin/env bash
# youtube-rofi.sh – vyhledávání YouTube přes rofi → přehrání v MPV

THEME="$HOME/.config/rofi/super-menu.rasi"
HISTORY_FILE="$HOME/.local/share/mpv-url-history"
RESULTS=50
PAGE_SIZE=10
MIN_DURATION=1200  # 20 minut v sekundách

# --- 1. Zadání search termu ---
query=$(rofi -dmenu -i \
  -theme "$THEME" \
  -theme-str '
    window    { width: 700px; }
    mainbox   { children: [ inputbar ]; }
    inputbar  { enabled: true; padding: 12px; }
    listview  { enabled: false; }
  ' \
  -p "󰕼 YouTube:" < /dev/null)

[ -z "$query" ] && exit 0

# --- 2. Vyhledání přes yt-dlp, filtr délky až po stažení metadat ---
notify-send -t 5000 "YouTube" "Hledám: $query…"

mapfile -t results < <(
  yt-dlp \
    --flat-playlist \
    --no-warnings \
    --playlist-end "$RESULTS" \
    --print "%(duration)s\t%(duration_string)s\t%(channel)s\t%(title)s\t%(webpage_url)s" \
    "ytsearch${RESULTS}:${query}" 2>/dev/null \
  | awk -F'\t' -v min="$MIN_DURATION" '
    NF==5 && $1+0 >= min {
      secs = $1+0
      printf "%06d\t%s\t%s\t%s\t%s\n", secs, $2, $3, $4, $5
    }' \
  | sort -rn \
  | cut -f2-
)

if [ ${#results[@]} -eq 0 ]; then
  notify-send -u critical "YouTube" "Žádné výsledky (>20 min) pro: $query"
  exit 1
fi

# --- 3. Výběr v rofi po PAGE_SIZE položkách ---
page=0
total=${#results[@]}
total_pages=$(( (total + PAGE_SIZE - 1) / PAGE_SIZE ))

while true; do
  start=$(( page * PAGE_SIZE ))
  end=$(( start + PAGE_SIZE ))
  [ $end -gt $total ] && end=$total

  menu_items=()
  [ $start -gt 0 ] && menu_items+=("← Předchozí stránka")

  for (( i=start; i<end; i++ )); do
    dur=$(echo "${results[$i]}"   | cut -f1)
    chan=$(echo "${results[$i]}"  | cut -f2)
    title=$(echo "${results[$i]}" | cut -f3)
    menu_items+=("$(printf '%-9s  %-22s  %s' "$dur" "$chan" "$title")")
  done

  [ $end -lt $total ] && menu_items+=("→ Další stránka")

  chosen=$(printf '%s\n' "${menu_items[@]}" | \
    rofi -dmenu -i \
    -theme "$THEME" \
    -theme-str '
      window       { width: 1100px; }
      listview     { lines: 12; }
      element-text { font: "Commit Mono 13"; }
    ' \
    -p "$(printf '󰕼 YT  %d/%d' $((page+1)) $total_pages)")

  ret=$?
  [ $ret -eq 1 ] && exit 0
  [ -z "$chosen" ] && exit 0

  case "$chosen" in
    "← Předchozí stránka") (( page-- )); continue ;;
    "→ Další stránka")     (( page++ )); continue ;;
  esac

  url=""
  for (( i=start; i<end; i++ )); do
    dur=$(echo "${results[$i]}"   | cut -f1)
    chan=$(echo "${results[$i]}"  | cut -f2)
    title=$(echo "${results[$i]}" | cut -f3)
    candidate="$(printf '%-9s  %-22s  %s' "$dur" "$chan" "$title")"
    if [ "$chosen" = "$candidate" ]; then
      url=$(echo "${results[$i]}"   | cut -f4)
      display_title="$title [$chan]"
      break
    fi
  done

  [ -z "$url" ] && exit 1

  echo "$(date '+%Y-%m-%d %H:%M')  ${display_title}  |  ${url}" >> "$HISTORY_FILE"

  nohup /usr/bin/mpv \
    --cache=yes \
    --demuxer-max-bytes=50MiB \
    --demuxer-readahead-secs=30 \
    --video-sync=audio \
    --ytdl-format="bestvideo[height<=720]+bestaudio/best[height<=720]" \
    "$url" &>/dev/null &

  exit 0
done
