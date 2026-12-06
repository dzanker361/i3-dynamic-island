# i3 Dynamic Island 2.0.0 – živé aktivity

Zabalená kapsle zůstává malá (plochy a čas). Když se něco stane, sama se
na chvíli rozšíří. Před plochy přibude řádek a počasí mezitím ustoupí:

- **Nová písnička** (3 s), z `playerctl`: `♪ Interpret - Název`.
  Bez playerctl tahle část mlčí: `sudo pacman -S --needed playerctl`.
- **Událost z Google kalendáře za 10 minut** (10 s): `za 10 min: Porada`.
  Dnešní program se načítá na pozadí každých 10 minut, když není otevřený
  kalendář a Google je připojený.
- **Okno chce pozornost** (5 s): červená tečka a název okna.
- Silnější přebije slabší: pozornost > kalendář > písnička.
- Schovaný island kvůli nim vyjede. Klik na řádek: kalendář otevře
  kalendář, okno přepne na okno, písnička pozastaví/spustí.
- Caffeine je vypne, stejně jako ostatní upozornění.

Časovač:

- **Poslední minuta odpočtu je oranžová.**
- **Konec časovače je jen zvuk,** kapsle se už nerozbaluje.

Rozbalení najetím myší zůstává, jak bylo.

Instalace: `bash install.sh`.
