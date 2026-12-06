# i3 Dynamic Island 1.0.27 – spouštěč na Super+F, YouTube, Twitch, mrkaj.me

## Zkratka

Spouštěč je teď na **Super+F** (Alt+Space je volná). Instalátor převede řádek
`key = alt+space` v `island.conf` sám. Pokud má Super+F i3 config (výchozí i3
config tam má `fullscreen toggle`), ostrůvek jednou ukáže „super+f už má jiný
program“ – zkratku v i3 configu přesuň, nebo v `island.conf` nastav jinou
`key`.

## Služby přes předponu

Písmeno, mezera, text. Pole ukáže barevný štítek služby, Backspace ho smaže.

| Předpona | Co dělá |
|---|---|
| `y kočky` | YouTube: Enter hledá přes `yt-dlp`, výsledky (název, kanál, délka) přímo ve spouštěči. Enter přehraje v `mpv-history` (nebo `mpv`), Shift+Enter otevře v prohlížeči. Samotné `y ` ukáže historii hledání (sdílená s `youtube-rofi.sh`). |
| `t shroud` | Twitch v prohlížeči: kanál `twitch.tv/shroud`, hledání, a kanály, které jsi otevřel dřív (řazené podle toho, jak často a kdy). |
| `m futurama s02e02` | mrkaj.me: `mrkaj.me/tv/futurama/S02E02` (jde i `futurama 2 2`), bez dílu stránka seriálu. Druhý řádek hledá `site:mrkaj.me` přes DuckDuckGo – tak najdeš i filmy. Co jsi otevřel, nabídne příště samo. |
| `k novák` | klientské složky |
| `t 25` | pořád časovač (za `t` je číslo) |

Služby jdou zapnout i kliknutím na štítky pod polem.

## Vzhled

- Řádky na dva řádky: název, pod ním detail. Ikona v barevném zaobleném
  čtverečku podle druhu (aplikace zlatě, okna modře, YouTube červeně, Twitch
  fialově…).
- Štítky režimů a služeb pod polem, aktivní zvýrazněný; klik přepne.
- Výška se řídí počtem výsledků (max. 7 řádků, pak se posouvá).
- Spodní řádek říká, co udělá Enter u vybraného řádku; v klidu připomene
  předpony.

## Nastavení (`[launcher]` v `island.conf`)

    key      = super+f
    browser  = xdg-open     # Twitch, mrkaj.me, Shift+Enter u videa
    player   =              # prázdné = mpv-history, když je, jinak mpv

## Opravy

- Po dočtení klientských složek (nebo výsledků YouTube) helper posílal
  prázdný seznam – dotaz se kopíroval sám do sebe. Opraveno (chyba z 1.0.26).

## Instalace

    bash install.sh --zkouska && bash install.sh

Testy: `make test` (80 testů, `test_launcher.py` rozšířený o služby).
