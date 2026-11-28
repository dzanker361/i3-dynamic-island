# i3 Dynamic Island 1.0.4 – preview: oprava detekce fullscreenu

## Příčina neviditelné lišty

Ve verzi 1.0.3 hlásila diagnostika `fullscreen=1`, `expected_mapped=0` a `map_state=0`. Island proto sám skryl svůj panel ještě před vykreslením.

## Opravy

- Testovací režim (`run-test.sh`) **nikdy automaticky neschovává panel kvůli fullscreenu**. Tím lze bezpečně ověřit samotné vykreslování i případné problémy s 32bitovou průhledností.
- Pro budoucí běžné spuštění byl filtr fullscreenu zpřesněn: kontroluje pouze aplikační kontejnery `con` a `floating_con`, ne uzly `root`, `output` nebo `workspace`.
- Preview nezasahuje do konfigurace i3, Picomu ani autostartu Polybaru.

## Instalace a test

```bash
bash install-local.sh
bash run-test.sh
```

Sleduj, zda u `window-state` nyní platí `fullscreen=0` a `expected_mapped=1`. `map_state=2` označuje `IsViewable`.

Po `Ctrl+C` by se měl obnovit Polybar. V náhledovém režimu Island nerezervuje místo a může překrývat horní část okna – to je očekávané.

**Zatím nespouštěj `enable-after-test.sh`.** Nejprve musí projít vizuální kontrola na notebooku.
