# i3 Dynamic Island 1.0.25 – moduly podle island.conf

Co ostrůvek ukazuje, ve které kapsli a v jakém pořadí, určuje
`~/.config/i3-island/island.conf`. Instalátor ho při prvním spuštění vytvoří
z `island.conf.example` (= vzhled 1.0.24, pixelově shodný); existující soubor
nepřepisuje. Změna se projeví do 5 s bez kompilace a restartu.

    left   = tags
    center = layout timer notes title weather caffeine
    right  = net cpu ram | battery | date | time

- Moduly: tags layout timer notes title weather caffeine net cpu ram battery
  date time; `|` je oddělovač. Co v souboru není, se nezobrazí a helper pro
  to nesbírá data (počasí, CPU, RAM, síť).
- `title` jde jen do středu; bez něj je odpočet časovače vedle stopek.
- Prázdný řádek (`left =`) kapsli schová, chybějící řádek = výchozí obsah.
- Panel se otevře pod kapslí svého modulu (vlevo zarovnaný pod levou,
  vpravo pod pravou, jinak uprostřed).
- Sekce `[ram]`, `[cpu]` (warn, crit v %) a `[net]` (max_mbit) nahrazují
  přepínače `-DISLAND_…` při překladu; ty zůstávají jako výchozí hodnoty.
- Chyby v souboru (neznámý modul, modul dvakrát, špatná hodnota) se přeskočí
  a ukážou jako upozornění, např. „island.conf: neznámý modul ‚wether‘ (řádek 2)“.

Stejný formát má dwm Island 3.5 (tam navíc modul `media`, bez `battery`).

Protokol: helper → UI `K|RELOAD` po změně souboru. Parser je
`island-conf.h` (sdílí ho UI i helper).

Instalace: `bash install.sh --zkouska`, pak `bash install.sh`.
