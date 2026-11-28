# i3 Dynamic Island 1.0.9 – předpověď a ovládání layoutu

Testovací aktualizace navazující na 1.0.8. Žádná trvalá změna i3, Polybaru, Dunstu nebo Picomu.

## Předpověď počasí

Kliknutím na počasí v prostřední kapsli se otevřou **tři přehledné sloupce**.
V každém je den v týdnu, ikona počasí, denní maximum / minimum v °C a
pravděpodobnost srážek v procentech. Pro jednotlivé dny se používají weather
kódy z Open-Meteo nebo záložní služby. Místo původního dlouhého, oříznutého
řádku zobrazujeme jednotlivé hodnoty samostatně. Je-li použita starší
mezipaměť, panel to uvede. Otevření panelu síťový požadavek nespouští.

## Ovládání rozložení i3

Místo nefunkčního indikátoru `[H]` je vlevo v prostřední kapsli **malá
kreslená ikona layoutu**. Není závislá na Nerd Fontu.

- **Levé kliknutí** přepíná `splith → splitv → stacking → splith`, tedy
  orientace a vrstvení podle původních klávesových zkratek i3
  `Mod+Ctrl+b`, `Mod+Ctrl+v`, `Mod+Ctrl+r`.
- **Pravé kliknutí** posílá `split toggle`, stejně jako `Mod+Ctrl+t`.
- Ikona zobrazuje zjištěné aktuální rozložení nadřazeného kontejneru
  aktivního okna (v i3 mohou být kontejnery vnořené).
- Ovládání má smysl vyzkoušet se **dvěma běžnými dlaždicovými okny** na
  stejné pracovní ploše. U jediného okna nemusí být vizuální změna patrná.

V i3 se layouty vztahují ke kontejnerům, nikoli globálně k celé ploše,
a proto zobrazená ikona odráží rozložení aktivního kontejneru.

## Instalace a bezpečný test

```bash
bash install-local.sh
bash run-test.sh
```

Test zastavíš `Ctrl+C`, potom se obnoví Polybar. Záloha binárek vznikne
při instalaci. Autorizace Google Kalendáře, nastavení kalendářů, zvuk
časovače a stav baterie se nemění.

Pokud by bylo potřeba zkontrolovat skutečné načtené hodnoty počasí,
použij:

```bash
bash ~/.local/libexec/i3-island/island-weather.sh
```

U tohoto sestavení byl překlad a testy ověřeny na X11 bez volitelné
knihovny Xft. Plný vzhled s Xft/Fontconfig je potřeba zkontrolovat
na notebooku s Arch Linuxem.
