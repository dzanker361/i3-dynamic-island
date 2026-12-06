# i3 Dynamic Island 1.0.30 – Zen: nový panel místo nového okna

Zen 1.25 otevírá každý odkaz z příkazové řádky v novém okně, i když
`browser.link.open_newwindow` i `…override.external` jsou na 3. Spouštěč to
proto u Zenu obchází:

1. přepne na okno Zenu (to na aktuální ploše má přednost),
2. `xdotool` pošle Ctrl+T, napíše adresu a Enter.

Platí pro YouTube (Enter), Twitch, mrkaj.me i ostatní webové výsledky.
Potřebuje `xdotool` (`sudo pacman -S xdotool`). Bez něj, nebo když Zen
neběží, se odkaz otevře jako dřív (`zen-browser --new-tab …`).
Ostatní prohlížeče se nemění.

Instalace: `bash install.sh`.
