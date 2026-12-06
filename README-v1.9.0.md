# i3 Dynamic Island 1.9.0 – tagy z island.conf a schovávání (Alt+Space)

## Vzhled ploch: sekce `[tagy]` v `~/.config/i3-island/island.conf`

    [tagy]
    aktivni = 󰮯              # zobrazená plocha (výchozí)
    ostatni = tecka          # ostatní plochy s okny (výchozí)
    barva_aktivni = #fe8019
    barva_ostatni = #7c6f64
    1 = 󰈹 tecka              # plocha 1: zobrazená / ostatní
    3 = blob                 # plocha 3: blobík v obou stavech

- Hodnota je znak z Nerd Fontu, `tecka` nebo `blob`.
- Řádek s číslem platí jen pro tu plochu. S jednou hodnotou platí pro oba stavy.
- Co v souboru chybí, zůstává jako dřív: zobrazený 󰮯, ostatní šedé tečky,
  červená = okno chce pozornost.
- Instalace do tvé konfigurace jednou přidá zakomentovanou ukázku `[tagy]`.
  Smaž `#` u řádků, které chceš použít. Změna se projeví do 5 s.

## Schovávání

- **Alt+Space** přepíná připnutý island a schovávaný.
- Schovaný: okna mají celou obrazovku. Island vyjede přes okna, když dojedeš myší
  k hornímu okraji, a zmizí 0,5 s po odjetí. Otevřený panel ho drží.
- Okno, které chce pozornost, ho ukáže na 4 s. Upozornění islandu ho drží,
  dokud nezmizí.
- `skryvani = 1` = schovávaný hned po startu, `skryt_klavesa = -` = bez zkratky.

Instalace: `bash install.sh`. Alt+Space nesmí mít v i3 configu jiná zkratka.
