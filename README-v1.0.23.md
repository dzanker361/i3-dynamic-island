# i3 Dynamic Island 1.0.23 – tečky v kalendáři se obnovují

Oprava 1.0.22: panel si tečky v měsíci (obsazenost) načetl jednou a držel je, dokud běžel.
Když se tečky načetly před zapnutím filtru schůzek nebo před změnou událostí, ukazovaly dny,
kde program dne nic nenašel. Teď tečky platí 5 minut (stejně jako na desktopu). Při dalším
otevření kalendáře se načtou znovu.

Instalace: `bash install.sh --zkouska`, pak `bash install.sh`. Projekt 1.0.22
v `~/.config/i3-dynamic-island` se aktualizuje sloučením, tvoje úpravy zůstanou.
