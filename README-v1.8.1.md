# i3 Dynamic Island 1.8.1 – ikona plochy i bez řádku v island.conf

Ikona 󰮯 u zobrazené plochy a velké tečky u ostatních jsou teď výchozí,
i když v `~/.config/i3-island/island.conf` řádky `tagznak`/`tagostatni`
chybí (v 1.8.0 bez nich zůstali blobíci).

- `tagznak = -` = blobíci, `tagznak = <jiný znak>` = jiná ikona.
- `tagostatni = znak` = ikona u všech ploch.

Instalace: `bash install.sh`.
