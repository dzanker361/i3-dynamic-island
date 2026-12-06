# i3 Dynamic Island 1.2.1 – ručičkový budík ploch

Plochy v klidu ukazuje malý budík místo písma Predator:

- půlkruhová stupnice 1–9 zleva doprava, ryska za každou plochu,
- světlá ryska = plocha existuje, zlatá = zobrazená, červená = okno na ní
  chce pozornost, tmavá = prázdná,
- zlatá ručička ukazuje na zobrazenou plochu a při přepnutí se za 200 ms
  plynule otočí (s `animace = 0` skočí hned),
- vpravo od stupnice zlaté číslo zobrazené plochy,
- klik na rysku plochu přepne, kolečko přepíná dál.

Čáry jsou vyhlazené (XRender), žádný font navíc není potřeba.
Písmo místo budíku jde dál zapnout řádkem `tagfont = Název rodiny`
nahoře v `~/.config/i3-island/island.conf`.

Instalace: `bash install.sh`.
