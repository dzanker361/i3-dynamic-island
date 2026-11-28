#!/bin/bash
CACHE_DIR="$HOME/.cache"
CACHE_FILE="$CACHE_DIR/weather.txt"
DEBUG_FILE="$CACHE_DIR/weather_i3blocks_debug.log"

# Debug log
debug_log() {
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $1" >> "$DEBUG_FILE"
}

debug_log "=== SCRIPT START ==="
debug_log "BLOCK_BUTTON: '$BLOCK_BUTTON'"
debug_log "Arg 1: '$1'"

# Mapování ikon
map_icon() {
    case "$1" in
    0) echo "" ;;     # nf-weather_sun (e300)
    1|2) echo "" ;;   # nf-weather_cloudy_gusts (e303)
    3) echo "" ;;     # nf-weather_cloud (e30c)
    45|48) echo "" ;; # nf-weather_fog (e35d)
    51|53|55) echo "" ;; # nf-weather_showers (e325)
    61|63|65|80|81|82) echo "" ;; # nf-weather_rain (e308)
    71|73|75|77|85|86) echo "" ;; # nf-weather_snow (e30a)
    95|96|99) echo "" ;; # nf-weather_thunder (e307)
    *) echo "" ;;          # nf-weather_unknown (e370)
    esac
}

# Funkce pro získání týdenní předpovědi
get_forecast() {
    debug_log "get_forecast() called"

    # Pokus 1: Open-Meteo
    FORECAST_DATA=$(curl -s --max-time 10 \
        "https://api.open-meteo.com/v1/forecast?latitude=50.0755&longitude=14.4378&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&temperature_unit=celsius&timezone=Europe/Prague&forecast_days=7" 2>/dev/null)

    debug_log "FORECAST_DATA length: ${#FORECAST_DATA}"

    # Zkontrolujeme, jestli je odpověď chybová
    if echo "$FORECAST_DATA" | grep -q "error.*true"; then
        debug_log "Open-Meteo API error detected, trying wttr.in fallback"

        # Pokus 2: wttr.in fallback
        WTTR_DATA=$(curl -s --max-time 10 "https://wttr.in/Praha?format=j1" 2>/dev/null)

        if [ -z "$WTTR_DATA" ]; then
            debug_log "ERROR: Both APIs failed"
            notify-send -t 10000 "🌤️  Předpověď počasí" "Nepodařilo se načíst data (API limit?)"
            return
        fi

        # Parsujeme wttr.in data
        FORECAST_TEXT=""
        for i in {0..6}; do
            date=$(echo "$WTTR_DATA" | jq -r ".weather[$i].date" 2>/dev/null)
            tmax=$(echo "$WTTR_DATA" | jq -r ".weather[$i].maxtempC" 2>/dev/null)
            tmin=$(echo "$WTTR_DATA" | jq -r ".weather[$i].mintempC" 2>/dev/null)

            if [ "$date" = "null" ] || [ -z "$date" ]; then
                break
            fi

            # Formátujeme datum
            day_name=$(date -d "$date" +"%a %d.%m." 2>/dev/null | sed 's/Mon/Po/;s/Tue/Út/;s/Wed/St/;s/Thu/Čt/;s/Fri/Pá/;s/Sat/So/;s/Sun/Ne/')

            FORECAST_TEXT="${FORECAST_TEXT}${day_name}: 🌡 ${tmin}°/${tmax}°C\n"
            debug_log "Day $i (wttr): $day_name ${tmin}°/${tmax}°C"
        done

        debug_log "Using wttr.in forecast"
        notify-send -t 10000 "🌤️  Týdenní předpověď - Praha (wttr.in)" "$(echo -e "$FORECAST_TEXT")"
        return
    fi

    if [ -z "$FORECAST_DATA" ]; then
        debug_log "ERROR: No forecast data received"
        notify-send -t 10000 "🌤️  Předpověď počasí" "Nepodařilo se načíst data"
        return
    fi

    # Parsujeme Open-Meteo data pomocí jq do polí
    mapfile -t DATES < <(echo "$FORECAST_DATA" | jq -r '.daily.time[]' 2>/dev/null)
    mapfile -t CODES < <(echo "$FORECAST_DATA" | jq -r '.daily.weather_code[]' 2>/dev/null)
    mapfile -t TEMP_MAX < <(echo "$FORECAST_DATA" | jq -r '.daily.temperature_2m_max[]' 2>/dev/null)
    mapfile -t TEMP_MIN < <(echo "$FORECAST_DATA" | jq -r '.daily.temperature_2m_min[]' 2>/dev/null)
    mapfile -t PRECIP < <(echo "$FORECAST_DATA" | jq -r '.daily.precipitation_probability_max[]' 2>/dev/null)

    debug_log "Number of days: ${#DATES[@]}"

    # Sestavíme notifikaci
    FORECAST_TEXT=""
    for i in "${!DATES[@]}"; do
        date="${DATES[$i]}"
        code="${CODES[$i]}"
        tmax="${TEMP_MAX[$i]}"
        tmin="${TEMP_MIN[$i]}"
        prec="${PRECIP[$i]}"

        icon=$(map_icon "$code")

        # Formátujeme datum (den v týdnu)
        day_name=$(date -d "$date" +"%a %d.%m." 2>/dev/null | sed 's/Mon/Po/;s/Tue/Út/;s/Wed/St/;s/Thu/Čt/;s/Fri/Pá/;s/Sat/So/;s/Sun/Ne/')

        FORECAST_TEXT="${FORECAST_TEXT}${day_name}: ${icon} ${tmin}°/${tmax}°C"

        # Přidáme srážky pokud jsou relevantní
        if [ "$prec" != "null" ] && [ "$prec" != "0" ] && [ -n "$prec" ]; then
            FORECAST_TEXT="${FORECAST_TEXT} (💧${prec}%)"
        fi

        FORECAST_TEXT="${FORECAST_TEXT}\n"

        debug_log "Day $i: $day_name ${tmin}°/${tmax}°C ($icon)"
    done

    debug_log "Sending notification..."

    # Zobrazíme notifikaci
    notify-send -t 10000 "🌤️  Týdenní předpověď - Praha" "$(echo -e "$FORECAST_TEXT")"
    NOTIFY_EXIT=$?

    debug_log "notify-send exit code: $NOTIFY_EXIT"
}

# Při kliknutí (BLOCK_BUTTON nebo parametr "click") zobrazíme týdenní předpověď
if [ -n "$BLOCK_BUTTON" ] || [ "$1" = "click" ]; then
    debug_log "Click detected (BLOCK_BUTTON='$BLOCK_BUTTON' or arg='$1')"
    get_forecast
    # Pokud byl volán s parametrem "click", skončíme (nepotřebujeme zobrazit teplotu)
    if [ "$1" = "click" ]; then
        debug_log "=== SCRIPT END (click mode) ==="
        exit 0
    fi
fi

# Zobrazíme aktuální počasí (původní logika)
mkdir -p "$CACHE_DIR"

# Pokus 1: Open-Meteo
DATA=$(curl -s --max-time 5 "https://api.open-meteo.com/v1/forecast?latitude=50.0755&longitude=14.4378&current=temperature_2m,weather_code&temperature_unit=celsius" 2>/dev/null)
TEMP=$(echo "$DATA" | jq -r '.current.temperature_2m' 2>/dev/null)
CODE=$(echo "$DATA" | jq -r '.current.weather_code' 2>/dev/null)

debug_log "Current temp: $TEMP, code: $CODE"

# Pokus 2: wttr.in fallback
if [[ -z "$TEMP" || "$TEMP" == "null" ]]; then
  WTTR=$(curl -s --max-time 5 "https://wttr.in/Praha?format=%t" 2>/dev/null)
  TEMP=$(echo "$WTTR" | grep -oP '[+-]?\d+' | head -1)
  CODE="99"
  debug_log "Using wttr.in fallback: $TEMP"
fi

ICON=$(map_icon "$CODE")

# Pokus 3: Lokální cache
if [[ -z "$TEMP" || "$TEMP" == "null" ]]; then
  if [[ -f "$CACHE_FILE" ]]; then
    TEMP=$(cat "$CACHE_FILE" | cut -d' ' -f1)
    ICON=$(cat "$CACHE_FILE" | cut -d' ' -f2)
    debug_log "Using cache: $TEMP $ICON"
  else
    TEMP="--"
    ICON=""
    debug_log "No data available"
  fi
fi

# Zobraz výstup
OUTPUT="$ICON ${TEMP}°C"
debug_log "Output: $OUTPUT"
echo "$OUTPUT"

# Ulož do cache
echo "$TEMP $ICON" > "$CACHE_FILE" 2>/dev/null

debug_log "=== SCRIPT END ==="
