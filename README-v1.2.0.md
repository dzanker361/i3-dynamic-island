# i3 Dynamic Island 1.2.0 – přístrojová deska

Nový vzhled kapsle v klidu, zleva doprava:

**počasí · plochy · baterie · den + čas**

- **Plochy** se kreslí písmem z `tagfont` (v 1.2.0 výchozí `Predator`, od 1.2.1 budík): každá
  existující plocha svým znakem, zobrazená zlatě se zlatou svatozáří,
  červená = okno na ní chce pozornost. Bez toho fontu (nebo s
  `tagfont = -`) zůstanou tečky jako v 1.1.x.
- **Baterie** jako ukazatel z 5 segmentů (zelená nad 50 %, zlatá do 50 %,
  červená do 20 %, při nabíjení zelená) a procenta.
- **Den a čas** úplně vpravo v tmavém „displeji“.
- Kapsle má ostřejší rohy a jemně prosvícenou horní hranu.
- Běžící časovač je vlevo, caffeine a varovné kroužky před displejem.

Font Predator: soubor `.ttf` do `~/.local/share/fonts/`, pak `fc-cache -f`.
Jiný font pro plochy: `tagfont = Název rodiny` nahoře v
`~/.config/i3-island/island.conf` (název ukáže `fc-list`).

Instalace: `bash install.sh`.
