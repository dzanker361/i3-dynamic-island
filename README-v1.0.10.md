# i3 Dynamic Island 1.0.10 – prostřední kapsle podle obsahu

Aktualizace verze 1.0.9 pro i3 na notebooku. Bez změny nastavení i3,
Polybaru, Picomu nebo Google OAuth.

## Dynamická šířka

- Pevné šířky 480 px (eDP-1) a 388 px (externí monitor) byly odstraněny.
- Šířka se počítá z reálné šířky textu aktuálního okna, indikátoru
  layoutu, časovače a počasí (včetně teploty), s krátkými rozestupy.
- Kapsle zůstává přibližně uprostřed obrazovky a nikdy nevstoupí do
  levé či pravé kapsle; v případě asymetrie se posune do volné oblasti.
- Text názvu okna se už automaticky neposouvá. Pouze pokud je název
  delší než prostor mezi krajními kapslemi, zobrazí se zkrácený konec
  se znakem `…`, bez animace.
- Při změně aktivního okna nebo textu časovače se šířka přepočítá.
- Klikací oblasti ikon rozložení, časovače a počasí zůstávají oddělené.
- Díky odstranění běžící animace názvu se také snižuje počet překreslení.

## Instalace a test

Rozbal ZIP a ve složce spusť:

```bash
bash install-local.sh
bash run-test.sh
```

Test ukonči `Ctrl+C`: Polybar se automaticky obnoví. Google Kalendář,
baterie, počasí a již hotové zkratky layoutu zůstávají beze změny.

Kompletní funkční test běží proti různě dlouhým názvům, změnám počasí,
a omezenému prostoru mezi kapslemi; výsledný vzhled s Xft je nutné
ověřit přímo na notebooku, protože zde nejsou vývojové hlavičky Xft.
