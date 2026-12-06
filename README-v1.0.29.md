# i3 Dynamic Island 1.0.29 – panel v běžícím Zenu

Zen (i Firefox) najde své otevřené okno přes D-Bus. Když helper startuje dřív,
než má relace `DBUS_SESSION_BUS_ADDRESS`, `zen-browser --new-tab` okno nenajde
a otevře nové. Helper teď před otevřením odkazu převezme od běžícího Zenu
(Firefoxu, LibreWolfu) jeho `DBUS_SESSION_BUS_ADDRESS`, `DISPLAY`,
`XAUTHORITY` a `MOZ_*` – odkaz pak přijde jako nový panel do otevřeného okna.

Instalace: `bash install.sh --zkouska && bash install.sh`
