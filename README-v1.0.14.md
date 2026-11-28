# i3 Dynamic Island 1.0.14 – mezery kolem počasí a čitelnější doplňky

Navazuje na trvale spuštěnou verzi 1.0.13. **Hlavní kapsle, gong, zaoblení, Picom, autostart, baterie a kalendářové přihlášení zůstávají zachované.**

- Prostřední kapsle: kolem kreslené ikony počasí je nově volný prostor; název okna ani teplota se ikony nedotýkají. Šířka kapsle se dál přizpůsobuje obsahu.
- Písmo rozbalených nabídek (kalendář, předpověď, časovač a nastavení): větší o přibližně 1–2 typografické body, podle displeje a použití. **Písmo hlavní lišty neměníme.**
- Denní program Kalendáře má mírně vyšší okno a větší řádkování, aby se události nepřekrývaly. Klikací oblast tlačítka „Zpět“ odpovídá novému umístění.
- Původní velikosti kapslí: 43 px `eDP-1`, 32 px externí monitor.

## Instalace na již trvale spuštěném Islandu

Po rozbalení ZIPu ve složce této verze spusť:

```bash
bash install-local.sh
bash restart-live.sh
```

Nespouštěj `apply-glass.sh` ani `run-test.sh`. Picom a i3 konfigurace se nemění. Instalační skript vytvoří zálohu souborů v `~/.local/state/i3-island/backups/`.

## Kontrola

1. Otevři několik oken a zkontroluj, že se ikona počasí nedotýká názvu okna ani čísla teploty.
2. Otevři kalendář, denní program, časovač a třídenní předpověď; ověř čitelnost většího písma.
3. Pokud se Island po aktualizaci nespustí, diagnostika je v `~/.local/state/i3-island/island-live.log`.
