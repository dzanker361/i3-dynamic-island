# i3 Dynamic Island 1.5.0 – svítící blobíci místo ploch

Kapsle v klidu: **počasí · blobíci · baterie · den čas**. Blobíci vypadají
stejně v zabalené i rozbalené kapsli a jsou uprostřed.

- Každá plocha s okny = malý pixelový blobík (7×6 bodů, na vyšším panelu
  notebooku 3 px na bod). Tři různé tvary se střídají.
- **Šedý spící** = plocha s okny.
- **Oranžový vzhůru se září** = zobrazená plocha. Po přepnutí poskočí
  a mrkne, pak mrká jednou za 6 s.
- **Červený** = okno na té ploše chce pozornost.
- Klik na blobíka otevře jeho plochu, kolečko přepíná dál.
- Animace stojí skoro nic: mimo poskok jen 2 překreslení za 6 s.
  `anim = 0` v island.conf je vypne úplně.

Instalace: `bash install.sh`.
