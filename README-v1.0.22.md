# i3 Dynamic Island 1.0.22 – stejné změny jako dwm Island 3.2

Navazuje na 1.0.21 (Caffeine, 50/10, Restart, stabilní časovač z 1.0.19).

## Instalace
```bash
bash install.sh --zkouska   # vše ověří a sestaví nanečisto, nic nezmění
bash install.sh
```
`install.sh` nahrazuje přímé spouštění `install-arch.sh` (ten volá sám a předá mu
`--no-autostart` / `--no-start`). Co dělá navíc:
- zdrojáky uloží do `~/.config/i3-dynamic-island` jako git repozitář s historií
  (tag `i3-island-v1.0.22`). Tvoje úpravy tam se při další instalaci 3cestně sloučí,
- `google-calendar.py` a `island-client-search.py` sloučí s nainstalovanými kopiemi,
  ruční úpravy zůstanou. Při překryvu se nic nezmění a vznikne složka `konflikty/`,
- vytvoří `~/.config/i3-island/timer.conf` a `kalendar.conf`, pokud chybí.

Návrat: `bash ~/.config/i3-dynamic-island/restore-backup.sh`. Vrátí i vyhledávač.

## Časovač: denní vynulování a `~/.config/i3-island/timer.conf`
- Když začne nový pracovní den (výchozí 4:00), pozastavený cyklus Projektu nebo Poradenské práce
  se vrátí na začátek práce. Stejně se to stane při prvním spuštění nebo pokračování nového dne.
  Běžící časovač se nepřeruší, evidence a CSV zůstávají. Restart dál funguje kdykoli.
- `prace_min`, `pauza_min`, `posledni_pauza_min`, `kola`, `denni_vynulovani`, `zacatek_dne`.
  Výchozí `kola = 1` je dosavadní 50/10 bez konce. Změna platí do 5 s bez restartu.
  Island ji potvrdí, nebo upozorní na neplatný řádek.

## Kalendář jen se schůzkami
- Program dne i tečky v měsíci ukazují jen události s názvem „TA / ST / PR + jméno klienta“.
  Pevné akce, školení a ostatní se nezobrazují. Texty: „Zlatá tečka = schůzka“,
  „Žádné schůzky pro tento den“.
- `~/.config/i3-island/kalendar.conf`: `jen_schuzky = ano|ne`, `zkratky = TA ST PR`,
  `ukoly = ne`. Google Úkoly jsou vypnuté, API u nich nevrací čas.

## Vyhledávač (Mod+Shift+E): heslo k Disku jednou za přihlášení
- Po správném hesle se odvozený klíč (ne heslo) uloží do klíčenky linuxového jádra pro relaci.
  Další vyhledávání se už neptají. Po odhlášení nebo restartu se klíč zapomene.
- **Ctrl+L** zamkne Disk hned. Nový nebo jinak zašifrovaný seznam starý klíč nepoužije.
- Notebooková varianta (i3, `~/.local/libexec/dwm-island/island-client-search.py`) zůstává,
  jen přibylo zapamatování klíče.

## Testy
Nové: `test_timer_config_daily.py`, `test_client_search_keyring.py`, filtr v `test_google.py`.
Upravené kontroly zdrojáku v `test_timer_restart.py` (cyklus 50/10 je teď výchozí `kola = 1`).
