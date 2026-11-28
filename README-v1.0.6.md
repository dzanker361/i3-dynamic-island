# i3 Dynamic Island 1.0.6 – oprava zavírání nabídek

Tato testovací verze navazuje přímo na **1.0.5**; nemění způsob
rezervování 32 px na eDP-1 a 24 px na DP-2, ani nastavení i3, Polybaru,
Picomu nebo pomocného procesu.

## Co je opravené

- Druhé kliknutí na datum zavře měsíční kalendář, denní program i výběr kalendářů.
- Druhé kliknutí na ikonu počasí zavře předpověď.
- Druhé kliknutí na ikonu časovače zavře jeho nabídku, včetně zadávání vlastní délky.
- Kliknutí na jiný ovládací prvek nabídku přepne, kliknutí na volné místo lišty ji zavře.
- Kliknutí na pracovní plochu zavře otevřenou nabídku a zachová přepnutí tagu.

## Instalace a testování

Rozbal archiv a z jeho složky spusť:

```bash
bash install-local.sh
bash run-test.sh
```

Instalátor vytvoří zálohu a **neupravuje** konfiguraci i3 ani autostart.
`Ctrl+C` ukončí test a vrátí Polybar.

Nejdřív zkus dvakrát kliknout na datum, pak dvakrát na ikonu počasí a
nakonec dvakrát na časovač. Ověř také, že v kalendáři jde stále přejít do
denního programu a zase zpět.

**Omezení:** Grafickou odezvu klikání je potřeba potvrdit v reálném i3;
zdrojová kontrola a případné testy v sestavovacím prostředí ji nenahrazují.
