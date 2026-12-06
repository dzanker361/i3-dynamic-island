# i3 Dynamic Island 2.1.0 – notch a mini-notch

Stejné změny jako dwm Island 5.1, navíc baterie v mini-notchi.

## Notch

- Kapsle jsou nahoře rovně přilepené k okraji obrazovky, zaoblené jsou
  jen spodní rohy. Platí v připnutém i schovávaném režimu.
- Zmizela světlá linka nahoře, teď je tam okraj obrazovky.
- Panely (kalendář, časovač …) zůstávají jako dosud: samostatné karty
  pod kapslí.

## Mini-notch (skryvani = 1)

Místo hodin v pravém rohu zůstane uprostřed nahoře malý notch:

- **Počasí** (ikona a teplota) vlevo od času, jako v kapsli.
- **Čas** `HH:MM`.
- **Baterie, vždy:** pět segmentů (každý = 20 %) jako ukazatel v kapsli
  a vedle nich přesná procenta, menším písmem a v barvě segmentů. Zelená, zlatá do 50 %, červená do 20 %, při nabíjení zelená.
  Bez baterie (stolní počítač) se nezobrazí.
- **Běžící časovač:** pruh po horní hraně notche, který se zleva
  prodlužuje; přes celou šířku = konec. Zelená = práce/odpočet,
  modrá = přestávka, oranžová = poslední minuta. Pozastavený nebo
  zastavený časovač se neukazuje.
- **Události časovače:** při startu (▶ 30:00), pauze (‖ 18:24),
  pokračování (▶), konci fáze (✓ Přestávka / ✓ Práce) a konci časovače
  (✓ Hotovo) se notch na ~2 s rozšíří (událost se ukáže vpravo od času)
  a pak se smrskne zpátky.
  Funguje i nad celoobrazovkovým oknem.
- Je vidět i nad celoobrazovkovým oknem.
- Najetí myší na notch nebo k hornímu okraji island vysune.
- Klik na notch ukáže island na 3 s (ne nad celoobrazovkovým oknem).

## Vysouvání

- Island naroste z mini-notche: za 150 ms se rozšíří a vysune shora dolů.
  Zpátky do notche zajede za 120 ms. Když na něj při zajíždění najedeš
  myší, vrátí se.
- `animace = 0` v island.conf vypne i tohle.

## Instalace

Instalátor se teď jmenuje podle verze: `bash install-v2.1.0.sh`
(zkouška nanečisto: `bash install-v2.1.0.sh --zkouska`). Starý `install.sh`
z projektu v `~/.config/i3-dynamic-island` zmizí, v gitu zůstane.
