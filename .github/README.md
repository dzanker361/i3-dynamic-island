# i3 Dynamic Island + celé prostředí i3

Moje kompletní pracovní prostředí pro Arch Linux a i3:

- **i3 Dynamic Island** – vlastní stavový panel v C (náhrada Polybaru): plochy, čas,
  počasí, baterie, kroužky Síť / CPU / RAM, pracovní časovače s evidencí, Google
  Kalendář, Caffeine, rychlé poznámky. Zdrojáky jsou v kořeni repozitáře,
  novinky v [README-v1.0.24.md](../README-v1.0.24.md), architektura v [AGENTS.md](../AGENTS.md).
- **dotfiles/** – i3 config a konfigurace všeho, co i3 spouští (sxhkd, picom, dunst,
  rofi, alacritty, ncmpcpp/mpd, autorandr, redshift, zsh…), vlastní skripty
  z `~/.local/bin` a `/usr/local/bin`, fonty, tapety, seznam balíčků a služeb.
- **balicky/i3-zaklad.txt** – programy, které používá i3 config.

## 1. Na starém notebooku: uložit prostředí do repozitáře

```bash
gh repo clone dzanker361/i3-dynamic-island && cd i3-dynamic-island
bash zabal-dotfiles.sh                    # posbírá vše do dotfiles/, nic necommituje
git status                                # projdi, co přibylo
git add -A && git commit -m "dotfiles ze starého notebooku" && git push

bash prenos-dat.sh zabal ~/i3-island-data.tar.gz --vcetne-rclone   # data s tokeny – NE do gitu
```

`zabal-dotfiles.sh` záměrně nesbírá hesla, tokeny ani klíče (KDE Connect, ssh, gpg,
rclone, prohlížeče, Ferdium), historie, cache a logy. Soubory, které podle obsahu
vypadají, že obsahují heslo nebo token, odloží do `dotfiles-podezrele/` (mimo git) –
projdi je ručně. Binární programy a spouštěče z `pip install` se neukládají, jen se
zapíšou do `dotfiles/MANIFEST.txt`.

Chybí-li něco, přidej to argumentem: `bash zabal-dotfiles.sh ~/.config/neco ~/skripty`.
Soubor, který kontrola označila omylem (např. ukázkové userscripty qutebrowseru),
zapiš do `dotfiles-povolene.txt` (cesta relativně k `dotfiles/`, lze použít `*`)
a spusť sběr znovu.

Nepřenáší se ani jiné projekty se svými daty a virtualenvy (např. `~/.hermes`,
`~/tobex-monitor`, `~/.local/share/diktuj`). Jejich služby `novy-notebook.sh`
nezapne, dokud na novém notebooku nebudou; přenes je zvlášť (nejlépe jako vlastní
git repozitáře).

## 2. Na novém notebooku: nainstalovat

Čistý Arch s i3, přihlášený jako běžný uživatel:

```bash
sudo pacman -S --needed git github-cli
gh auth login
gh repo clone dzanker361/i3-dynamic-island && cd i3-dynamic-island

bash novy-notebook.sh --zkouska                           # ověření, v ~ nic nezmění
bash novy-notebook.sh --data ~/i3-island-data.tar.gz      # instalace
```

`novy-notebook.sh` postupně:

1. nainstaluje balíčky – základ pro Island, programy z i3 configu a všechny ručně
   instalované balíčky ze starého notebooku; oficiální přes `pacman`, ostatní
   z AUR (`yay`/`paru`, yay si případně sám doinstaluje),
2. nakopíruje dotfiles; soubory, které přepisuje, nejdřív zazálohuje do
   `~/.local/state/i3-island/backups/dotfiles-*`. Cesty `/home/<starý uživatel>`
   přepíše na tvůj domov,
3. doinstaluje font Commit Mono, rozbalí data Islandu (`--data`),
4. zkontroluje i3 config (`i3 -C`), doplní autostart Islandu, pokud chybí,
5. sestaví, otestuje a nainstaluje Island (`install.sh`),
6. zapne uživatelské služby jako na starém notebooku, nabídne systémové služby,
   nastaví zsh jako shell,
7. na konci vypíše, co zbývá udělat ručně.

Přepínače: `--zkouska`, `--data SOUBOR`, `--jen-i3-balicky` (bez úplného seznamu
ze starého PC), `--bez-balicku`, `--bez-dotfiles`, `--vyhledavac`, `--picom`,
`--ponechat-i3bar`, `--no-start`. Podrobně: `bash novy-notebook.sh --help`.

### Co je potřeba udělat ručně

- znovu spárovat KDE Connect a přihlásit se do Ferdia,
- ověřit názvy monitorů (`xrandr`; config počítá s `eDP-1` a `DP-2`) a po připojení
  externího monitoru uložit profil: `autorandr --save docked --force`,
- přihlásit se ke Google Kalendáři v Islandu (pokud nebyl přenesen token).

## Aktualizace

- Island: `git pull && bash install.sh` – ruční úpravy v `~/.config/i3-dynamic-island`
  se 3cestně sloučí s novou verzí.
- Dotfiles: po změně konfigurace na kterémkoli notebooku `bash zabal-dotfiles.sh`,
  commit a push; na druhém `git pull && bash novy-notebook.sh --bez-balicku`.

## Užitečné příkazy

```bash
bash ~/.config/i3-dynamic-island/restart-live.sh     # restart jen Islandu
bash ~/.config/i3-dynamic-island/restore-backup.sh   # návrat k předchozí verzi Islandu
~/.local/bin/i3-island-restore-polybar               # návrat k Polybaru
tail -f ~/.local/state/i3-island/island-live.log     # log
make test                                            # testy Islandu (offline)
```
