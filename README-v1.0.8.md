# i3 Dynamic Island 1.0.8 – oprava složky a pravé kapsle

Tato testovací verze navazuje na funkční 1.0.7. Nemění ovládání panelu,
Google Kalendář, časovač, baterii, počasí, rezervaci 32/24 px ani konfiguraci i3.

## Opravené zobrazení

- **Pracovní plocha 3:** místo problémového fontového znaku `` (U+F413)
  vykresluje vlastní jednoduchý obrys složky. Na obou monitorech se škáluje
  podle výšky kapsle a používá původní barvu aktivního či neaktivního tagu.
  Ostatní pracovní plochy používají dosavadní symboly z Polybaru.
- **Pravá kapsle:** nemá pevnou šířku 338/289 px a uměle velké mezery.
  Šířku dopočítá podle skutečného textu baterie, data a času. Jednotlivé části
  oddělují tenké čáry a stejné malé mezery. Čas ani procenta se nesmějí oříznout.
- **Makefile:** při použití Xft přidává při linkování také Fontconfig
  (`pkg-config --libs xft fontconfig`). Není potřeba ručně opravovat Makefile.

## Bezpečná instalace a test

Rozbal balíček a spusť v jeho adresáři:

```bash
bash install-local.sh
bash run-test.sh
```

`install-local.sh` vytvoří zálohu uživatelských binárek a nepřepíše konfiguraci
`~/.config/i3/config`, Picom, Dunst ani Polybar. OAuth tokeny a nastavení
Google Kalendáře zůstanou beze změny.

`run-test.sh` dočasně vypne Polybar a po stisku `Ctrl+C` ho obnoví.
Trvalé zapnutí stále odkládáme do otestování externího monitoru.

## Ověření

Zkontroluj, že tag 3 je rozpoznatelná složka, odstupy mezi datem a časem
jsou přirozené a pravý údaj o čase není oříznutý. Pokud něco nesedí,
pošli snímek levé a pravé kapsle; pozice pak lze doladit bez zásahu do
ostatních funkcí.

V pracovním prostředí proběhl překlad bez Xft a 13 offline testů.
Překlad s Xft/Fontconfig a výsledné vykreslení bude nutné ověřit na Arch Linuxu.
