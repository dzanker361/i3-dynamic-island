# i3 Dynamic Island 1.0.26 – spouštěč (Alt+Space) a nižší zátěž

## Spouštěč

**Alt+Space** otevře pod střední kapslí vyhledávání. Hledá se během psaní,
bez diakritiky a i podle přeskakovaných písmen („prohl“ → Prohlížeč,
„zb“ → zen-browser).

- **Co najde:** aplikace (.desktop), příkazy z `$PATH`, otevřená okna,
  akce ostrůvku (kalendář, počasí, časovače, poznámky, caffeine, RAM/CPU/síť,
  uspat/restart/vypnout/odhlásit), klientské složky a nedávné soubory.
- **Kontext:** pořadí se učí z toho, co spouštíš, jak často, jak nedávno,
  **na které ploše** a **v kterou denní dobu**. Prázdné pole rovnou nabídne,
  co tady a teď používáš.
- **Běžící aplikace:** Enter přepne na její okno, Shift+Enter spustí další.
- **Zkratky v poli:** `= 2*21,5` kalkulačka (Enter zkopíruje výsledek,
  potřebuje `xclip`), `> příkaz` spustí příkaz (Shift+Enter v terminálu),
  `t 25` nebo `25 min` spustí časovač.
- **Režimy (Tab / Shift+Tab, klik do pole):** Vše · Aplikace · Okna · Klienti
  · Soubory.
- **Klávesy:** ↑↓ nebo Ctrl+J/K výběr, PgUp/PgDn, Enter spustit, Shift+Enter
  nové okno / terminál / správce souborů, Ctrl+W smazat slovo, Ctrl+U smazat
  vše, Esc nebo znovu Alt+Space zavřít. Vypnout/restart/odhlásit chce druhý
  Enter.

### Klientské složky – rychlejší hledání

Režim **Klienti** prohledává `~/Dokumenty/_OVB` nativně (všechna slova musí
být v cestě, `__Aktuálně` první). Seznam drží helper v paměti a obnovuje ho
na pozadí, takže okno je tu hned. Enter otevře složku stejně jako dřív
(běžící ranger, plocha 3) přes `island-client-search.py --open`, Shift+Enter ve
správci souborů. Disk Google zůstává v původním okně: poslední řádek
„Hledat na Disku Google…“ ho otevře rovnou na Disku s tím, co jsi napsal.

Zkratka jen pro klienty: v `island.conf` nastav `clients_key = super+shift+e`
(a tu samou zkratku odeber z i3 configu / sxhkd, jinak ji ostrůvek nedostane).

### Nastavení (`~/.config/i3-island/island.conf`)

    [launcher]
    terminal = alacritty
    clients  = ~/Dokumenty/_OVB
    current  = __Aktuálně
    key      = alt+space
    clients_key =

Když je zkratka už obsazená (např. `bindsym Mod1+space` v i3 configu),
ostrůvek to jednou ukáže jako upozornění – změň `key` nebo i3 config.

### Spouštěč zůstává otevřený

Zavře ho jen Esc, znovu Alt+Space, Enter nebo klik mimo. Změna fokusu,
přepnutí plochy, restart helperu ani nové `island.conf` ho nezavřou.
Důležité upozornění počká, až spouštěč zavřeš. Řádek „Hledat na Disku
Google…“ je v režimu Klienti vždy mezi prvními osmi řádky.

## Nižší zátěž

- **i3-helper spí v `poll()`** do nejbližšího úkolu místo buzení každých
  200 ms (v testu 300 → ~50 probuzení za minutu v klidu). Kliknutí
  na ostrůvek dostane helper hned, ne až po 200 ms.
- **Test internetu:** po změně sítě (netlink) za 2 s, jinak při připojení
  jednou za 2 min (na baterii 5 min) místo 30/90 s. Výpadek bez změny
  rozhraní se tak pozná do 2 minut.
- `i3 --get-socketpath` se volá jen jednou (bez `I3SOCK`).

## Protokol

Nové prefixy, nekryjí se s ostatními: helper → UI `A|` (výsledky),
UI → helper `C|L|…`. Popis je na začátku `island-launcher.h`.

## Instalace

    bash install.sh --zkouska && bash install.sh

`island-client-search.py` se 3cestně sloučí (nové jen přepínače `--open`,
`--drive`, `--query`). Testy: `make test` (80 testů, nový `test_launcher.py`).
