# Oprava zasekávání časovače (25. 10. 2026)

Změněny pouze `island-worktimer.h` a `i3-helper.c`.

- Průběžné uložení evidence (po 15 s) používá atomickou výměnu souboru bez synchronního `fsync()`. Nedochází tak k potenciálnímu zablokování pomocného procesu čekáním na disk.
- Při stisku ovládacích tlačítek, přechodech mezi fázemi, exportu a ukončení nadále probíhá trvalý synchronizovaný zápis.
- Logika odpočtu, jednotlivé režimy, pauzy, evidence i vzhled zůstávají nezměněny.

Instalace na Arch Linuxu: `bash install-local.sh` a následně `bash restart-live.sh`.

Testy: 36 automatických testů prošlo. V testovacím prostředí chybí Xft, takže kompletní sestavení nebylo možné provést zde; `i3-helper` se přeložil úspěšně. Instalátor na cílovém stroji kontroluje závislosti a spouští sestavení i testy před instalací.
