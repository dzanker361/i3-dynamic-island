# i3 Dynamic Island 1.0.3 – test viditelnosti

Opravná **testovací** verze. Neaktivuje se trvale a nenahrazuje i3 ani Polybar.

## Změny

- Preview okno je `override-redirect` bez značky `_NET_WM_WINDOW_TYPE_DOCK`.
- Během vykreslení se panel přesune nad běžná okna.
- Pokud jej další okno zakryje, zachytí `VisibilityNotify` a po krátkém omezení opět zvýší jeho pořadí.
- V režimu DEBUG se vypíše `window-state`, `visibility`, rozměry, hloubka a fullscreen.
- Při testu nerezervuje místo nad aplikacemi, může proto zakrývat jejich horních 32 pixelů.

## Instalace a test

```bash
bash install-local.sh
bash run-test.sh
```

Test zastaví Polybar jen dočasně. `Ctrl+C` obnoví Polybar, nedojde ke změně souborů konfigurace i3.

**Když kapsle neuvidíš**, pošli výstup `window-state` a `visibility` z testovacího terminálu. Již není nutné vypínat Picom ani instalovat xwininfo.
