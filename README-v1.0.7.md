# i3 Dynamic Island 1.0.7 – ikony pracovních ploch a počasí

Tato **testovací** verze navazuje na funkční 1.0.6. Opravy se týkají jen
levé kapsle a načítání počasí; rezervace 32 px na eDP-1 (24 px na DP-2),
časovač, baterie a Google Kalendář zůstávají beze změny.

## Levá kapsle

Vrací symboly z Polybaru uživatele:

| Plocha | Znak |
| --- | --- |
| 1 | `` |
| 2 | `` |
| 3 | `` |
| 4–9 | `` |

Při dostupném Xft knihovna Fontconfig najde pro každý znak font, který ho
opravdu obsahuje. Není nutné měnit Commit Mono pro ostatní text. Pokud font
není dostupný, bezpečná záloha je původní číslo plochy; v terminálu se zobrazí
varování s Unicode kódem chybějícího znaku.

## Počasí

Původní výpis `W|--|-1|...|STALE` znamenal nedostupná data, nikoliv jen
nesprávnou ikonu. Nový `island-weather.sh` používá **Python 3 místo `jq`**;
nejprve Open-Meteo, při selhání wttr.in. Platnou předpověď ukládá do
`~/.cache/i3-island-weather.txt`; neúspěšný požadavek ji nepřepíše.

Pokud není dostupný internet ani záložní služba, uvidíš `--` a text
„Počasí nedostupné“, nikoliv smyšlené hodnoty. Při ručním spuštění skript
vypíše důvod neúspěchu na stderr.

Pro ruční ověření po instalaci:

```bash
bash ~/.local/libexec/i3-island/island-weather.sh
```

Příklad úspěšného výstupu začíná `W|14|3|...`, nikoli `W|--|...`.
Pro připojení je stále potřeba fungující `curl`, DNS a HTTPS.
Místo Prahy lze volitelně upravit souřadnice přes prostředí
`I3_ISLAND_WEATHER_LAT` / `I3_ISLAND_WEATHER_LON` a město pro záložní službu
`I3_ISLAND_WEATHER_CITY`.

## Instalace a bezpečné vyzkoušení

```bash
bash install-local.sh
bash run-test.sh
```

Instalátor zálohuje uživatelské binárky a skripty. Nemění config i3,
Polybar, Picom, Dunst, OAuth JSON ani uložené Google tokeny.
Po ukončení testu klávesami `Ctrl+C` se obnoví Polybar.

**Nespouštěj zatím trvalou aktivaci** (`enable-after-test.sh`). Externí monitor
DP-2 ještě nebyl otestován v reálném prostředí.

## Ověření

- Testy Pythonu pokrývají původních 9 scénářů a 4 nové scénáře počasí.
- C variantu bez Xft lze sestavit zde. Překlad s Xft a vizuální vzhled
  fontů je potřeba ověřit na notebooku s Arch Linuxem.
