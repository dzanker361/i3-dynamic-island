# i3 Dynamic Island 1.0.12 – glass & layouts

Založeno na otestované trvalé instalaci v1.0.11. Změny **pouze v panelu a Picomu**.

- Hlavní kapsle: maximální zaoblení (`radius = height/2`), pozadí ~85% krytí.
- Rozbalený kalendář, počasí a časovač: zaoblení 20 px, pozadí ~92% krytí.
- Text a ikony: plné krytí. Transparentní pixely jsou ARGB premultiplied, při neexistujícím ARGB fallback neprůhledný.
- `WM_CLASS` hlavní kapsle i popupu: `I3Island`, a v samostatném `picom-island.conf` cílené pravidlo `blur-background=true`, `opacity=1.0`, `corner-radius=0` (samotná aplikace kreslí zaoblené rohy).
- Rozložení: levý klik na ikonu vlevo od časovače = `focus parent; layout toggle splith splitv stacking; focus child`; pravý klik = `focus parent; layout toggle split; focus child`. Případné chyby i3 IPC se vypisují do logu. Doporučený test: **alespoň dvě okna na jedné pracovní ploše**.
- Žádná změna příkazů časovače, baterie, počasí, Google Kalendáře, autostartu i3 ani pracovních ploch.

## Instalace na notebooku (Island už běží natrvalo)

1. Rozbal balíček a spusť **uvnitř jeho složky**:

   ```bash
   bash install-local.sh
   bash apply-glass.sh
   ```

   První příkaz sestaví panel a zálohuje předchozí instalaci. Druhý prověří, že se `~/.config/picom/picom.conf` od uživatelem dodaného souboru nezměnil, provede zálohu, nasadí upravený Picom, restartuje kompozitor a běžící Island (bez reloadu i3).

2. **Nepouštěj `run-test.sh`**, ten je určen pro starý dočasný režim s Polybarem, který už nepoužíváš.

3. Testuj se dvěma otevřenými okny, levým i pravým kliknutím na ikonu rozložení a pak s rozbaleným kalendářem/počasím.

## Vrácení vzhledu

Picom zálohu vytvořenou `apply-glass.sh` skript vypíše, např. `~/.config/picom/picom.conf.before-i3-island-DATUM`. K obnově použij záložní soubor namísto aktuálního `picom.conf` a restartuj Picom. Předešlá binárka panelu je v poslední složce `~/.local/state/i3-island/backups/` v podadresáři s časem.

## Technické poznámky

- Nová instalace **nemění** `~/.config/i3/config`, Picom se spouští stále přes existující `exec_always` řádek.
- Pokud se Picom konfigurace od posledního sdílení změnila, `apply-glass.sh` se **zastaví bez změny** a vyžádá ruční sloučení.
- `apply-glass.sh` při chybě spuštění Picomu vrací zálohu; Island běžící natrvalo se restartuje bez obnovy Polybaru.
- Testy pokrývají pomocné logiky; Xft vykreslení, blur i aktuální rozložení oken je třeba ověřit přímo na notebooku s Picom v13.
