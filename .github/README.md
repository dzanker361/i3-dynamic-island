# i3 Dynamic Island

Vlastní stavový panel pro i3 (X11, napsaný v C) jako náhrada Polybaru: kapsle
s plochami, časem, počasím, baterií, kroužky Síť / CPU / RAM, pracovní časovače
s evidencí, Google Kalendář, Caffeine a rychlé poznámky.

Aktuální verze: **1.0.24** – co je nového v [README-v1.0.24.md](../README-v1.0.24.md),
starší změny v souborech `README-v*.md`, architektura v [AGENTS.md](../AGENTS.md).

## Instalace na nový notebook (Arch Linux + i3)

```bash
sudo pacman -S --needed git github-cli
gh auth login                      # repozitář je soukromý
gh repo clone dzanker361/i3-dynamic-island
cd i3-dynamic-island

bash novy-notebook.sh --zkouska    # ověří sestavení a testy, nic nezmění
bash novy-notebook.sh              # instalace
```

`novy-notebook.sh` udělá vše potřebné:

1. doinstaluje balíčky přes `pacman` (překladač, X11/Xft knihovny, json-c, Python,
   dunst, i3, symbolový Nerd Font, případně přehrávač zvuku),
2. stáhne font **Commit Mono** do `~/.local/share/fonts`, pokud chybí,
3. upraví `~/.config/i3/config`: přidá autostart Islandu a zakomentuje výchozí
   i3bar (záloha v `~/.local/state/i3-island/backups/`, kontrola `i3 -C`,
   při chybě vrátí původní stav). Když v configu najde Polybar, nahradí ho
   původním bezpečným postupem z `install.sh`,
4. spustí `install.sh`: sestavení, 76 offline testů, instalace do `~/.local`
   (bez sudo), projekt s historií úprav v `~/.config/i3-dynamic-island`,
5. v běžící i3 relaci Island rovnou spustí.

Přepínače:

| přepínač | co dělá |
|---|---|
| `--zkouska` | jen ověření (balíčky a font ale doinstaluje) |
| `--data SOUBOR` | rozbalí data ze starého počítače (viz níže) |
| `--vyhledavac` | i vyhledávač klientských složek (rclone, ranger, alacritty, tk) |
| `--picom` | i Picom s průhledností a blur pro Island |
| `--ponechat-i3bar` | nevypínat i3bar |
| `--bez-balicku` | nespouštět pacman |
| `--no-start` | po instalaci Island nespouštět |

## Přenos dat ze starého počítače

Nastavení časovače a kalendáře, evidence odpracovaného času, poznámky a přihlášení
ke Google Kalendáři nejsou v gitu (obsahují tokeny). Přenes je archivem:

```bash
# na starém počítači (v klonu tohoto repozitáře – stačí i jen soubor prenos-dat.sh)
bash prenos-dat.sh zabal ~/i3-island-data.tar.gz            # + --vcetne-rclone pro vyhledávač
# zkopíruj soubor na notebook (flashka, scp) a tam:
bash novy-notebook.sh --data ~/i3-island-data.tar.gz
```

Rozbalení nikdy nepřepíše soubor, který na novém počítači už existuje.

## Aktualizace

Po stažení nové verze (`git pull`) stačí `bash install.sh` – tvoje ruční úpravy
v `~/.config/i3-dynamic-island` se 3cestně sloučí s novou verzí.

## Užitečné příkazy

```bash
bash ~/.config/i3-dynamic-island/restart-live.sh     # restart jen Islandu
bash ~/.config/i3-dynamic-island/restore-backup.sh   # návrat k předchozí verzi
~/.local/bin/i3-island-restore-polybar               # návrat k Polybaru
tail -f ~/.local/state/i3-island/island-live.log     # log
make test                                            # testy (offline, bez displeje)
```
