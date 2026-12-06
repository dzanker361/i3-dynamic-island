# i3 Dynamic Island 1.1.0 – jedna kapsle

Stejný vzhled jako dwm Island 4.0.1: místo tří kapslí jen jedna uprostřed.

**V klidu** kapsle ukazuje tečky pracovních ploch, počasí a čas. Jedna tečka
za každou plochu, která existuje (běží na ní aspoň jedno okno, nebo je
zobrazená); zobrazená plocha je protažená zlatá tečka, červená = okno na té
ploše chce pozornost. Další věci se ukážou jen když se něco děje: běžící
časovač s odpočtem, zapnutý caffeine, baterie pod 20 % bez nabíječky a
kroužky sítě/CPU/RAM při problému (bez internetu, CPU nebo RAM nad
`cpu_crit`/`ram_crit`).

**Najetí myší** kapsli plynule (120 ms) rozšíří o všechno z řádků `center`
a `right` v `island.conf`; tečky se změní na ikony ploch (klik = přepnout).
Odjetím se zase zúží. Otevřený panel ji nechá rozšířenou a visí pod ní.

**Myš**: kolečko přepíná existující plochy monitoru, prostřední tlačítko
přehraje / pozastaví (`playerctl play-pause`).

Nastavení nahoře v `~/.config/i3-island/island.conf` (nad první sekcí):
`style = classic` vrátí tři kapsle, `animace = 0` vypne animaci.

Instalace: `bash install.sh`.
