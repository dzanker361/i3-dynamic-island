# i3 Dynamic Island 1.0.21 – sloučení 1.0.18 (Caffeine) a 1.0.19 (stabilní časovač)

Notebook měl panel starší verze (bez tlačítka Restart) a helper 1.0.19. Zdroják panelu
z té doby nebyl k dispozici, proto tato verze vychází z úplného zdrojáku
**1.0.18-caffeine** (Google Disk, 3. 11. 2026, upravený v opencode) a vrací do něj
opravu časovače z **1.0.19-timer-stability**.

## Co obsahuje
- Z 1.0.18: Caffeine (ikona šálku vpravo od počasí), cyklus **50 min práce / 10 min pauza**
  bez konce, tlačítko **Restart** v běžícím odpočtu, export CSV.
- Z 1.0.19: časovač **běží dál** při nečinnosti, zamčené obrazovce i po probuzení z uspání
  (čas spánku se nepočítá). Po restartu služby pokračuje ve stejném stavu, i s časem, kdy
  služba neběžela. Po rebootu zůstává pozastavený. Ruční Pozastavit a Zastavit platí dál.
- Upozornění „Časovač pozastaven po probuzení“ z 1.0.18 je pryč.
- Nový test `test_merge_v1021.py` ověřuje 50/10, Restart a pokračování dohromady.

## Instalace
```bash
bash install-arch.sh
```
Panel se vždy znovu sestaví na notebooku (s Xft), spustí testy a staré programy se zálohují do
`~/.local/state/i3-island/backups/<datum>/`. Stav časovače a evidence zůstávají.

## Návrat k předchozí verzi
```bash
bash restore-backup.sh            # poslední záloha
bash restore-backup.sh <složka>   # konkrétní záloha
```
Vrátí panel, helper i skripty a restartuje jen Island (ne celé i3).

## Co zkontrolovat po instalaci
- Panel vypadá jako dřív, navíc ikona Caffeine napravo od počasí.
- Časovač: Projekt → 50:00 běží; tlačítko Restart vrátí na 50:00.
- Uspi notebook s běžícím časovačem: po probuzení běží dál, bez upozornění na pozastavení.
- Kalendář, počasí, taháky a zvuk fungují jako dřív.
