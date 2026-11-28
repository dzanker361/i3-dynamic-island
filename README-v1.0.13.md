# i3 Dynamic Island 1.0.13 – gong, 1/3 větší panel, nová ikona adresáře

Navazuje na trvale běžící verzi 1.0.12. Žádné úpravy v `~/.config/i3/config`, Google Kalendáři ani Picomu.

- Nový gong při ukončení časovače: tibetská meditační mísa, cca 7 sekund. Stejný soubor jako na dwm desktopu. `~/.local/share/i3-island/timer-done.wav` se během instalace zálohuje a vymění.
- Výška panelu notebooku `eDP-1`: **32 → 43 px**, externího `DP-2`: **24 → 32 px**. S tím úměrně rostou fonty, kreslené ikony, mezery a klikací plochy. Dynamická šířka prostřední kapsle zůstává aktivní a pravá kapsle se dál přizpůsobuje textu.
- Zaoblení kapslí je cca **39 % výšky** (místo 50 %), tedy 17 px notebook / 12 px externí monitor. Popupy: 15 px místo 20 px.
- Tag 3: vlastní plná ikona otevřené složky s klopou, bez závislosti na ikonovém fontu.
- Ostatní: Picom glass/blur, rozložení i3, timer, kalendář, baterie, počasí, autostart a klávesové zkratky beze změn.

## Instalace na již trvale spuštěném Islandu

Ve složce rozbalené verze spusť:

```bash
bash install-local.sh
bash restart-live.sh
```

Nevolej `apply-glass.sh`: konfigurace Picomu se v této aktualizaci nemění. Nespouštěj `run-test.sh`, ten slouží pro původní testovací režim.

### Samostatná zkouška gongu

```bash
pw-play ~/.local/share/i3-island/timer-done.wav
```

Po úspěšné instalaci ověř výšku panelu, prostor pro otevřená okna, nový adresář na tagu 3 a časovač. Externí monitor otestuj později v kanceláři.

### Záloha

`install-local.sh` před instalací vypíše složku `~/.local/state/i3-island/backups/...` s původními binárkami a původním `timer-done.wav`. Pokud Island nenaběhne, podívej se do `~/.local/state/i3-island/island-live.log` a vrať `i3-island`, `i3-helper` a `timer-done.wav` z této zálohy.
