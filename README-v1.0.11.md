# i3 Dynamic Island 1.0.11 – trvalá aktivace

Verze 1.0.11 zachovává **beze změny** zdrojové kódy 1.0.10, dynamické prostřední kapsle, počasí, časovač, Google Kalendář i baterii. Přidává jen bezpečné zapnutí trvalého autostartu a návrat na Polybar.

## Aktivační postup

Ukončete případný `run-test.sh` pomocí **Ctrl+C**, aby se obnovil Polybar.
V rozbalené složce 1.0.11 spusťte:

```bash
bash enable-after-test.sh
```

Skript vyžaduje již nainstalovanou a vyzkoušenou verzi Islandu; **není nutné opakovat instalaci**. Zazálohuje konfiguraci i3, bezpečně zakomentuje pouze známé `exec`/`exec_always` řádky Polybaru a přidá `exec_always --no-startup-id ~/.local/bin/i3-island-session`. Potom ověří konfiguraci pomocí `i3 -C`, načte ji znovu a ukončí Polybar teprve po startu Islandu. Pokud nenajde řádky Polybaru, nic nemění; požádá o výpis konfigurace.

Autostart Islandu nezasahuje do Picomu, Dunstu, kláves, monitorů nebo souborů OAuth.

## Návrat k Polybaru

```bash
~/.local/bin/i3-island-restore-polybar
```

Příkaz obnoví původní řádky autostartu Polybaru a odstraní pouze spravovaný blok Islandu. Zálohy i3 konfigurace jsou v `~/.local/state/i3-island/backups/`.

## Důležité

Pokud se Polybar spouští z externího skriptu nebo systémové služby bez zmínky o Polybaru v `~/.config/i3/config`, automatická aktivace z bezpečnostních důvodů skončí bez změn. V takovém případě je potřeba nejdřív zjistit skutečný autostart.

Po přihlášení se Island spouští pomocí `i3-island-session` s procesním zámkem, takže opakovaný `i3-msg reload` nevytváří další instance. Všechny ostatní funkce odpovídají 1.0.10. Použití na externím monitoru je zatím potřeba ověřit v kanceláři.
