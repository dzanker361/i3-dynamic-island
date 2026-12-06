# i3 Dynamic Island 1.7.0 – znak u zobrazené plochy, ostatní tečky

V `~/.config/i3-island/island.conf` (nad první sekcí `[..]`):

    tagznak = 󰮯
    tagostatni = tecky

Instalace oba řádky do stávající konfigurace přidá sama (jednou) a znak
z 1.6 vymění za nový.

- **Oranžový znak se září** = zobrazená plocha. Po přepnutí poskočí a záře
  krátce zesílí, pak zesílí jednou za 6 s.
- **Velká šedá tečka** = plocha s okny.
- **Červená tečka** (nebo červený znak) = okno chce pozornost.
- Stejné v zabalené i rozbalené kapsli, uprostřed. Klik otevře plochu,
  kolečko přepíná dál.
- `tagostatni = znak` = znak u všech ploch jako v 1.6.
  Smaž `tagznak` = zpátky blobíci.

Instalace: `bash install.sh`.
