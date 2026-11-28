# i3 Dynamic Island 1.0.17 – 3 časovače a evidence práce

Aktualizace původní i3 verze 1.0.16. **Nemění konfiguraci i3, Picomu, Google Kalendáře, obchodního zápisníku ani službu jeho synchronizace.** Staré `timer.state` se nemaže.

## Režimy

- **Projekt** – vlastní cyklus 50 min práce / 10 min plánovaná pauza / 50 min práce / 10 min pauza / 50 min práce / 20 min pauza, stále dokola.
- **Poradenská práce** – stejný cyklus, ale nezávislý průběh i statistiky.
- **Vlastní časovač** – odpočet 1 až 720 minut; gong na konci, žádný vliv na evidenci práce.

Současně běží **nejvýše jeden časovač**. Výběrem druhého pracovního režimu se předchozí pozastaví v přesné fázi. Po návratu pokračuje tam, kde skončil. Přestávky dané cyklem se evidují zvlášť; při ručním pozastavení se žádný čas nenačítá. Po uspání a **po restartu** čeká rozpracovaný časovač na manuální pokračování. Gong upozorní na konec každé fáze i vlastního časovače.

## Používání

Kliknutí na stopky v prostřední kapsli otevře běžící odpočet, nebo výběr tří režimů. V aktivním odpočtu lze:

- pozastavit/pokračovat;
- přejít přes **Režimy** na další pracovní činnost;
- vidět dnešní i celkovou odpracovanou dobu a plánované přestávky;
- exportovat CSV.

Pro vlastní časovač vyplňte minuty a potvrďte Enter. Původní gong a jeho vypínání/zapínání jsou zachovány.

## Ukládání a export

Data jsou v `${XDG_STATE_HOME:-$HOME/.local/state}/i3-island/`:

- `timer-v3.state` – všechny rozpracované fáze a oddělené záznamy po dnech;
- `timer-report.csv` – vznikne stisknutím **Export CSV**; obsahuje jeden řádek za den a režim + celkové součty obou režimů. Oddělovač `;`, text v UTF-8, časy `hodiny:minuty:sekundy`;
- `timer.state` – ponechán jako záloha původního časovače (v1.0.16), případný aktivní vlastní odpočet se při prvním spuštění importuje jako pozastavený.

Po pádu procesu může chybět nejvýše zhruba posledních 15 sekund nesynchronizované evidence. CSV je snímek k okamžiku stisku Export; aktuální evidence je ukládána průběžně v `timer-v3.state`.

## Instalace na Arch Linuxu (notebook i3)

V rozbalené složce:

```bash
bash install-local.sh
bash restart-live.sh
```

`install-local.sh` spouští testy a před výměnou binárek zálohuje jejich staré verze i stav časovačů do `~/.local/state/i3-island/backups/<datum>/`. Na systému musí být `base-devel`, `pkgconf`, `libx11`, `libxft`, `fontconfig`, `json-c` a Python 3. Instalace nepotřebuje `sudo`, nespouští `i3-msg restart` a nedotýká se služeb synchronizace poznámek.

Záloha původních souborů je vratná ručně; v případě potřeby vrátíte starou verzi souborů `i3-island` a `i3-helper` z posledního adresáře `backups/` do jejich původních umístění a spustíte `bash restart-live.sh` ze stažené složky.

## Kontrola

```bash
make test
```

Testy ověřují zachování rozložení obrazovky a interakcí původního panelu, výměnu režimů, celý pracovní cyklus, pause/resume, CSV po dnech včetně půlnoci a DST, obnovení stavu a izolaci vlastního časovače.
