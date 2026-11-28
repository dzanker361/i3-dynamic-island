# i3 Dynamic Island 1.0.16 – český den a nové stopky

Aktualizace verze 1.0.15, beze změny souboru nastavení i3, Picomu a zápisníku.

- Datum v pravé kapsli nyní používá české zkratky **Ne, Po, Út, St, Čt, Pá, So**
  (například `Ne 18.10.`), nezávisle na `LC_TIME` operačního systému.
- Vedle časovače jsou nové minimalistické **stopky** kreslené přímo pomocí X11,
  bez fontových ikon a dalších závislostí. Zelená = časovač běží,
  zlatá = pauza, tlumená = neaktivní. Klikání je shodné s předchozí verzí.
- Rozměry kapslí, kalendář, počasí, gong, zápisník a ukládání dat zůstávají stejné.

## Instalace na notebooku (trvale běžící Island)

```bash
bash install-local.sh
bash restart-live.sh
```

Instalační skript zálohuje původní spustitelné soubory do
`~/.local/state/i3-island/backups/`. Nemění konfiguraci i3, Picomu ani Polybaru.
