# i3 Dynamic Island 1.0.5 – dočasný test rezervace místa

Tato verze navazuje na 1.0.4, v níž se Island konečně vykresluje.

## Co se mění

- Testovací lišta je nyní X11 **managed dock**, který si i3 zařadí do vlastní dokovací oblasti a uvolní pro něj prostor nad dlaždicovými okny.
- EWMH `_NET_WM_STRUT_PARTIAL` rezervuje pouze horizontální rozsah daného monitoru: eDP-1 32 px, DP-2 24 px. V i3 je rozhodující správa typu DOCK.
- Prohlížecí režim stále ignoruje hlášení fullscreen, takže se Island neskrývá kvůli chybnému fullscreen příznaku.
- Na rozdíl od předchozího testu se **nesmí neustále volat XRaiseWindow** u dokovacího okna. Přepočet monitorů už neprovádí rekreaci při nezměněné geometrii.
- Polybar se po ukončení skriptu vrátí. Konfigurace i3 se nemění.

## Použití

```bash
bash install-local.sh
bash run-test.sh
```

Očekávané chování: horních 32 px eDP-1 bude odděleno od dlaždicových oken, kapsle budou viditelné, pracovní plocha nebude skákat.

Pokud uvidíš trhání nebo přestanou být kapsle vidět, ihned `Ctrl+C`; Polybar se obnoví. Pošli diagnostické řádky `i3-island: ...`, především `window-state`.

## Důležité

Při testu neměníme `~/.config/i3/config`, autostart ani nastavení Picomu. Trvalé spuštění není povoleno (`enable-after-test.sh` odmítá provedení).

Na externím monitoru DP-2 to zatím není ověřeno. V některých konfiguracích i3 mohou být dokovací oblasti spravovány podle výšky okna bez ohledu na EWMH strut; otestujeme to na skutečném i3.
