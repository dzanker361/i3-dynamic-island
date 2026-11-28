#!/usr/bin/env bash
# i3 Island weather: Open-Meteo + wttr.in fallback, Python stdlib JSON parsing.
# Writes one protocol line; a failed request never poisons the successful cache.
set -uo pipefail
LAT="${I3_ISLAND_WEATHER_LAT:-50.0755}"
LON="${I3_ISLAND_WEATHER_LON:-14.4378}"
CITY="${I3_ISLAND_WEATHER_CITY:-Praha}"
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/i3-island-weather.txt"
mkdir -p -- "$(dirname -- "$CACHE")"

save_line() {
  local temporary
  temporary="$(mktemp "${CACHE}.XXXXXX")" || { printf '%s\n' "$1"; return; }
  printf '%s\n' "$1" > "$temporary"
  chmod 600 "$temporary"
  mv -f -- "$temporary" "$CACHE"
  printf '%s\n' "$1"
}

if ! command -v python3 >/dev/null 2>&1; then
  printf 'i3-island-weather: chybí python3\n' >&2
else
  if command -v curl >/dev/null 2>&1; then
    response="$(curl -fLsS --retry 1 --connect-timeout 4 --max-time 12 --get \
      --data-urlencode "latitude=$LAT" \
      --data-urlencode "longitude=$LON" \
      --data-urlencode 'current=temperature_2m,weather_code' \
      --data-urlencode 'daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max' \
      --data-urlencode 'timezone=Europe/Prague' \
      --data-urlencode 'forecast_days=3' \
      'https://api.open-meteo.com/v1/forecast' 2>&1)" || {
        printf 'i3-island-weather: Open-Meteo: %s\n' "${response:0:180}" >&2
        response=''
      }
    if [[ -n "$response" ]]; then
      line="$(python3 -c '
import sys,json,datetime,math
try:
    x=json.load(sys.stdin); current=x["current"]; daily=x["daily"]
    temp=float(current["temperature_2m"])
    assert math.isfinite(temp)
    data=["W", str(round(temp)), str(int(current["weather_code"]))]
    for i in range(3):
        date=str(daily["time"][i]); datetime.date.fromisoformat(date)
        lo=float(daily["temperature_2m_min"][i]); hi=float(daily["temperature_2m_max"][i])
        assert math.isfinite(lo) and math.isfinite(hi)
        rain=daily.get("precipitation_probability_max",[0,0,0])[i]
        rain=0 if rain is None else round(float(rain))
        code=int(daily["weather_code"][i])
        data.append(f"{date},{round(lo)},{round(hi)},{rain},{code}")
    print("|".join(data))
except (KeyError,TypeError,IndexError,ValueError,AssertionError,OverflowError) as exc:
    sys.exit(2)
' <<< "$response" 2>/dev/null)" || line=''
      if [[ "$line" == W\|* ]]; then save_line "$line"; exit 0; fi
      printf 'i3-island-weather: Open-Meteo vrátilo neúplná data\n' >&2
    fi

    # Backup service – bounded separately from the primary request.
    wttr="$(curl -fLsS --retry 0 --connect-timeout 4 --max-time 9 \
      "https://wttr.in/${CITY}?format=j1" 2>&1)" || {
        printf 'i3-island-weather: wttr.in: %s\n' "${wttr:0:180}" >&2
        wttr=''
      }
    if [[ -n "$wttr" ]]; then
      line="$(python3 -c '
import sys,json,datetime

def code(v):
    x=int(v)
    if x==113:return 0
    if x==116:return 2
    if x in (119,122):return 3
    if x in (143,248,260):return 45
    if x in (200,386,389,392,395):return 95
    if x in (179,182,185,227,230,281,284,311,314,317,320,323,326,329,332,335,338,350,368,371,374,377):return 71
    if x in (176,263,266,293,296,299,302,305,308,353,356,359,362,365):return 61
    return -1
try:
    x=json.load(sys.stdin)
    data=["W",str(int(float(x["current_condition"][0]["temp_C"]))),str(code(x["current_condition"][0]["weatherCode"]))]
    for day in x["weather"][:3]:
        date=str(day["date"]);datetime.date.fromisoformat(date)
        rains=[int(h.get("chanceofrain",0)) for h in day.get("hourly",[])]
        hourly=day.get("hourly",[]); icon=code(hourly[min(4,len(hourly)-1)]["weatherCode"]) if hourly else -1
        lo=int(day["mintempC"]); hi=int(day["maxtempC"])
        data.append(f"{date},{lo},{hi},{max(rains,default=0)},{icon}")
    assert len(data)==6
    print("|".join(data))
except (KeyError,TypeError,IndexError,ValueError,AssertionError) as exc:
    sys.exit(2)
' <<< "$wttr" 2>/dev/null)" || line=''
      if [[ "$line" == W\|* ]]; then save_line "$line"; exit 0; fi
      printf 'i3-island-weather: wttr.in vrátilo neúplná data\n' >&2
    fi
  else
    printf 'i3-island-weather: chybí příkaz curl\n' >&2
  fi
fi

# Only a successfully parsed result is cached; never cache an unavailable frame.
if [[ -s "$CACHE" ]]; then
  IFS= read -r line < "$CACHE"
  if [[ "$line" == W\|* && "$line" != W\|--\|* ]]; then
    printf '%s|STALE\n' "${line%|STALE}"
    exit 0
  fi
fi
printf '%s\n' 'W|--|-1|0000-00-00,0,0,0,-1|0000-00-00,0,0,0,-1|0000-00-00,0,0,0,-1|STALE'
