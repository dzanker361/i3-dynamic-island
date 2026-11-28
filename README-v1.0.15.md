# i3 Dynamic Island 1.0.15 – Obchodní taháky (dwm 2.6 parity)

V prostřední kapsli je vedle časovače ikona zápisníku. Její stisknutí otevře stejný
nativní editor X11/Xft jako desktopové dwm 2.6, bez Tkinteru, browseru a internetu.

- Na eDP-1 se otevře na nejbližší neobsazené pracovní ploše 1–5; na DP-2 na 6–9.
  Obsaditelnost vyhodnocuje podle oken, nikoli existence workspace.
- Pokud již editor existuje, pouze se na něj přepne, bez vytváření kopie.
- Jedno kliknutí umístí kurzor, dvojklik vybere slovo, trojklik větu; tažení označí text.
- Ctrl+C/Ctrl+A/Ctrl+V/Ctrl+S/Ctrl+N, F2, a tlačítka Nový/Smazat/Uložit/Zavřít.
- Viditelná odezva tlačítek při najetí a stisknutí.
- První postup: „Snaprime úvěry - postup“ v úplném původním znění.
- Vlastní zápisky: `${XDG_STATE_HOME:-$HOME/.local/state}/i3-island/quick-notes/notes.json`
  (na desktopovém dwm jsou **jiné**, nedochází k nechtěné synchronizaci ani přepsání).

## Instalace do trvale běžícího i3 Islandu

```bash
bash install-local.sh
bash restart-live.sh
```

Konfigurace i3, autostart a Picom se **nemění**. Po instalaci je možné editor
otestovat přímo příkazem `~/.local/libexec/i3-island/quick-notes-x11`.
Zálohy původních spustitelných souborů jsou v `~/.local/state/i3-island/backups/`.
Editor má vlastní file-lock, aby současná spuštění nemohla poškodit data.
