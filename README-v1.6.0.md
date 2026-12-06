# i3 Dynamic Island 1.6.0 – znak z Nerd Fontu místo blobíků

V `~/.config/i3-island/island.conf` (nad první sekcí `[..]`):

    tagznak = 󰯉

Instalace ten řádek do stávající konfigurace přidá sama (jednou).

- Každá plocha s okny ukáže ten znak, kreslí ho tvůj MesloLGM Nerd Font
  (případně Symbols Nerd Font nebo Material Design Icons).
- **Šedý, menší** = plocha s okny.
- **Oranžový, větší, se září** = zobrazená plocha. Po přepnutí poskočí
  a záře krátce zesílí, pak zesílí jednou za 6 s.
- **Červený** = okno na té ploše chce pozornost.
- Stejné v zabalené i rozbalené kapsli, uprostřed. Klik na znak otevře
  plochu, kolečko přepíná dál.
- Jiný znak: přepiš ho v `tagznak`, projeví se do 5 s.
  Smaž řádek = zpátky blobíci. Font znak nemá = taky blobíci.
- `anim = 0` vypne poskok i zesilování záře.

Instalace: `bash install.sh`.
