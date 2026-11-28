# i3 Dynamic Island 1.0.24 – kroužky Síť, CPU a RAM

V pravé kapsli jsou před baterií tři malé kroužky: **síť | CPU | RAM**. Klik na
kroužek otevře panel s podrobnostmi pod pravou kapslí, další klik ho zavře.
Baterie, datum a čas dál otevírají kalendář.

- **RAM** – využitá paměť (stejné číslo jako `free`/htop, cache se nepočítá),
  barva zelená / žlutá od 70 % / červená od 85 %. Panel: využito, dostupné,
  cache, swap a 5 programů s největší pamětí (sečtené procesy, např. chrome ×24).
- **CPU** – vytížení procesoru, žlutá od 60 %, červená od 85 %. Panel:
  každé jádro zvlášť, zátěž 1/5/15 min, průměrná frekvence a 5 programů
  s největším vytížením (v % celého procesoru).
- **Síť** – modrý kroužek podle aktuální rychlosti na rozhraní s výchozí trasou,
  logaritmická stupnice (10 kB/s ≈ čtvrtina, 100 Mbit/s = plný). Bez připojení
  je kroužek celý červený. Panel: graf stahování/odesílání za poslední 2 minuty,
  aktuální rychlosti a přenesená data od připojení.

Helper čte jen `/proc` (žádná síť, žádné externí příkazy): každé 2 s na
napájení, každých 5 s na baterii. Procházení procesů pro žebříčky běží jen
při otevřeném panelu RAM nebo CPU.

Prahy a rychlost linky lze přepsat při překladu, např.
`make CFLAGS="-O2 -Wall -Wextra -DISLAND_NET_MAX_MBIT=300 -DISLAND_CPU_WARN=70"`
(také `ISLAND_CPU_CRIT`, `ISLAND_RAM_WARN`, `ISLAND_RAM_CRIT`).

Protokol helper → UI: `R|` RAM, `P|` top RAM, `U|` CPU, `Q|` top CPU,
`L|` síť (`N|` zůstává pro upozornění); UI → helper `C|RAM|OPEN/CLOSE`,
`C|CPU|OPEN/CLOSE`.

Instalace: `bash install.sh --zkouska`, pak `bash install.sh`. Projekt 1.0.23
v `~/.config/i3-dynamic-island` se aktualizuje sloučením, tvoje úpravy zůstanou.
