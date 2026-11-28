# i3 Dynamic Island 1.0.25 – velikost písma podle počítače

Nový soubor `~/.config/i3-island/vzhled.conf` (instalátor ho vytvoří, pokud chybí):

```
pismo = 80
```

- Procenta 50–150 zmenší nebo zvětší **všechna** písma Islandu (panel, ikony ploch,
  kalendář, časovače, panely Síť/CPU/RAM). Výchozí 100 = beze změny.
- Nastavení je jen pro daný počítač (není v dotfiles ani v gitu), takže MacBook
  může mít 100 a notebook s 1366×768 třeba 80.
- Šířky kapslí se přizpůsobí textu; výška panelu se nemění (32 px, na `eDP-1` 43 px).
- Čte se při startu Islandu: po změně `bash ~/.config/i3-dynamic-island/restart-live.sh`.
- Neplatná hodnota se ignoruje (zůstane 100) a do logu se zapíše upozornění.

Oprava: `install.sh` lze spouštět přímo z klonu repozitáře (`git clone`); složky
`.git` a `.github` se do projektu `~/.config/i3-dynamic-island` nekopírují ani neslučují.

Instalace: `bash install.sh --zkouska`, pak `bash install.sh`.
