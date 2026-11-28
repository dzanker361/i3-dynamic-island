# i3 Dynamic Island v1.0.18 – Caffeine

Port režimu Caffeine z DWM v3.0 na i3, zachovává vzhled notebookové
verze v1.0.17, rozšířené pracovní časovače a export CSV.

## Funkce

- Pouze kreslená ikona šálku napravo od počasí (šedá vypnuto, zelená zapnuto,
  žlutá přechod). Bez textového popisku a závislosti na symbolových fontech.
- Kliknutí zapne/vypne do ručního přepnutí či ukončení Islandu.
- systemd logind idle/sleep inhibitor, X11 spořič a DPMS, pozastavení Dunst
  včetně původního stavu, potlačení oznámení samotného Islandu.
- Na i3 navíc dočasné pozastavení běžícího `xidlehook` bez úpravy konfigurace;
  po vypnutí se obnoví původní proces a nastavení. Takto se blokuje i
  automatické zamykání, které systémové inhibit mechanizmy neřeší.
- Pracovní časovač a jeho původní zvuk i při Caffeine ON běží dál.
- Nechrání před ručně vyvolaným zamknutím, externím skriptem s jiným názvem,
  přímým příkazem suspend nebo hardwarovým vypínačem.
- Ochranný proces obnovuje původní stav při normálním ukončení a sleduje
  nadřazený proces; nucené ukončení celého procesu SIGKILL, výpadek proudu
  nebo zásah jiných programů mohou obnovu ovlivnit.

## Časovače

- Projekt i Poradenská práce střídají **50 minut práce a 10 minut pauzy**
  bez konce. Dřívější třetí, dvacetiminutová pauza už není součástí cyklu.
- V běžícím odpočtu je třetí tlačítko **Restart**. Vrátí právě zobrazený
  časovač na začátek (u práce na 50:00, u vlastního odpočtu na původní délku)
  a spustí ho. Evidence odpracovaného času se nemaže a druhý pracovní režim
  si ponechá svou pozici.
- Starší uložený šestiminutový stav se při načtení převede na cyklus 50/10;
  rozpracovaný časovač zůstane po startu pozastavený.

## Instalace – Arch Linux notebook

Rozbal ZIP a v rozbalené složce spusť jeden příkaz:

```bash
bash install-arch.sh
```

Instalátor zkontroluje závislosti, znovu zkompiluje projekt, spustí testy,
nainstaluje programy do `~/.local`, nastaví autostart v i3 (pokud najde
`~/.config/i3/config` s řádkem Polybaru), spustí Island v aktuální relaci
a ukončí překrývající se Polybar. Konfiguraci i3 před změnou zálohuje.
Polybar ukončí jen tehdy, když je autostart Islandu skutečně aktivní; když
autostart nastavit nelze, Polybar nechá běžet a vypíše ruční postup.

Volitelné přepínače:

```bash
bash install-arch.sh --no-autostart   # neměnit ~/.config/i3/config
bash install-arch.sh --no-start       # po instalaci Island nespouštět
```

Systémovou systemd službu instalátor nevytváří: Island potřebuje živé X11
a i3 IPC, takže spolehlivě funguje spuštění z i3. Návrat k Polybaru:

```bash
~/.local/bin/i3-island-restore-polybar
```

Případně po částech (bez automatického autostartu):

```bash
bash install-local.sh
bash restart-live.sh
```

Instalace nepotřebuje `sudo` a nikdy nespouští `i3-msg restart`.

Instalátor nepřepisuje již existující `~/.local/share/i3-island/timer-done.wav`.
Pokud tam zvuk zatím není, nainstaluje se původní gong dodaný uživatelem.

Nutné programy: `xset`, `dunstctl`, `systemd-inhibit`, Python 3.
Vývojové závislosti: Xft, fontconfig, libX11, json-c, překladač C, pkg-config.

## Diagnostika

```bash
tail -n 80 ~/.local/state/i3-island/island-live.log
```

Pokud je šálek žlutý, aktivace se dokončuje. Po chybě se vypne a
objeví se oznámení. Když ikona zezelená, ochranný proces je aktivní.

Zálohy: `~/.local/state/i3-island/backups/`.
