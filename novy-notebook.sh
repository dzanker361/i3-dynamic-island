#!/usr/bin/env bash
# Instalace celého prostředí i3 + i3 Dynamic Island na nový počítač s Arch Linuxem.
#
#   gh repo clone dzanker361/i3-dynamic-island && cd i3-dynamic-island
#   bash novy-notebook.sh --zkouska      # ověří sestavení, nic v ~/ nezmění
#   bash novy-notebook.sh                # plná instalace
#
# Co skript dělá:
#   1. balíčky: základ pro Island, programy z i3 configu (balicky/i3-zaklad.txt)
#      a všechny ručně instalované balíčky ze starého PC (dotfiles/balicky-*.txt);
#      oficiální přes pacman, ostatní z AUR přes yay/paru (yay si případně doinstaluje),
#   2. dotfiles: konfigurace programů, skripty z ~/.local/bin a /usr/local/bin, fonty,
#      tapety (ze složky dotfiles/, kterou naplní zabal-dotfiles.sh na starém PC);
#      přepisované soubory se nejdřív zálohují,
#   3. font Commit Mono (pokud chybí),
#   4. volitelně data Islandu ze starého PC (--data, viz prenos-dat.sh),
#   5. i3 config: autostart Islandu (pokud chybí), vypnutí i3baru,
#      vždy se zálohou a kontrolou i3 -C,
#   6. install.sh: sestavení, testy, instalace Islandu do ~/.local,
#   7. zapne uživatelské služby jako na starém PC, nabídne systémové, zsh jako shell.
#
# Přepínače:
#   --zkouska         nainstaluje jen balíčky nutné k sestavení; ostatní jen vypíše
#   --data SOUBOR     rozbalí archiv z „bash prenos-dat.sh zabal“ (nic nepřepíše)
#   --jen-i3-balicky  neinstalovat úplný seznam balíčků ze starého PC
#   --bez-balicku     nespouštět pacman ani AUR
#   --bez-dotfiles    nekopírovat konfigurace a skripty z dotfiles/
#   --vyhledavac      i vyhledávač klientských složek (zapne se sám, byl-li na starém PC)
#   --picom           Picom s blur pro Island (jen když nemáš vlastní picom.conf)
#   --ponechat-i3bar  nechat zapnutý i3bar
#   --no-start        po instalaci Island nespouštět
set -Eeuo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DRY=0 DATA="" SEARCH=0 PICOM=0 PKGS=1 ALLPKGS=1 DOTS=1 KEEP_I3BAR=0 NOSTART=0
usage(){ sed -n '2,33p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }
while (($#)); do
  case "$1" in
    --zkouska|--dry-run) DRY=1 ;;
    --data) shift; (($#)) || { echo "--data potřebuje soubor" >&2; exit 2; }; DATA="$(realpath -- "$1")" ;;
    --data=*) DATA="$(realpath -- "${1#--data=}")" ;;
    --vyhledavac) SEARCH=1 ;;
    --picom) PICOM=1 ;;
    --bez-balicku) PKGS=0 ;;
    --jen-i3-balicky) ALLPKGS=0 ;;
    --bez-dotfiles) DOTS=0 ;;
    --ponechat-i3bar) KEEP_I3BAR=1 ;;
    --no-start) NOSTART=1 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Neznámý přepínač: $1" >&2; usage >&2; exit 2 ;;
  esac
  shift
done

say(){ printf '%s\n' "$*"; }
step(){ printf '\n==> %s\n' "$*"; }
warn(){ printf 'Upozornění: %s\n' "$*" >&2; }
die(){ printf 'CHYBA: %s\n' "$*" >&2; exit 1; }
have(){ command -v "$1" >/dev/null 2>&1; }
read_list(){ [[ -f "$1" ]] && sed -e 's/#.*//' -e 's/[[:space:]]//g' -e '/^$/d' "$1" || true; }

[[ ${EUID:-$(id -u)} -ne 0 ]] || die "Nespouštěj jako root (sudo si skript řekne sám)."
[[ -f "$HERE/install.sh" && -f "$HERE/i3-island.c" && -f "$HERE/VERSION" ]] || die "Skript musí ležet ve složce repozitáře."
[[ -z "$DATA" || -f "$DATA" ]] || die "Archiv s daty $DATA neexistuje."
VERSION="$(cat "$HERE/VERSION")"
CONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/i3/config"
STATE="${XDG_STATE_HOME:-$HOME/.local/state}/i3-island"
DOT="$HERE/dotfiles"
manifest(){ grep -m1 "^$1=" "$DOT/MANIFEST.txt" 2>/dev/null | cut -d= -f2- || true; }
STAMP="$(date +%Y%m%d-%H%M%S)"
NOTES=()   # co musí uživatel udělat ručně – vypíše se na konci
[[ "$(manifest HAS_SEARCH)" == 1 ]] && SEARCH=1
say "i3 Dynamic Island $VERSION – instalace prostředí i3 na nový počítač"
((DRY)) && say "(zkouška: v domovské složce se nic nezmění)"
if ((DOTS)) && [[ ! -f "$DOT/MANIFEST.txt" ]]; then
  warn "dotfiles/ obsahují jen i3 config – skripty a konfigurace programů ze starého PC zatím chybí."
  warn "Na starém PC spusť 'bash zabal-dotfiles.sh' a výsledek pushni; jinak nebudou fungovat zkratky na vlastní skripty."
fi

# ---------------------------------------------------------------- 1. balíčky
BASE_PKGS=(base-devel git pkgconf binutils libx11 libxft fontconfig json-c python
           xorg-xset dunst util-linux i3-wm curl unzip ttf-nerd-fonts-symbols)
SEARCH_PKGS=(tk python-cryptography rclone ranger alacritty xorg-xrandr xorg-xprop xdg-utils)
not_installed(){ # stdin: názvy → stdout: ty, které nejsou nainstalované
  sort -u | comm -23 - <(pacman -Qq | sort -u)
}
if ((PKGS)); then
  step "Balíčky"
  have pacman || die "pacman nenalezen (není to Arch?). Spusť skript s --bez-balicku a balíčky nainstaluj ručně."
  base=("${BASE_PKGS[@]}")
  # Zvuk konce časovače: stačí kterýkoli přehrávač; když žádný není, vezmi malý alsa-utils.
  have pw-play || have paplay || have aplay || base+=(alsa-utils)
  ((SEARCH)) && base+=("${SEARCH_PKGS[@]}")
  ((PICOM)) && base+=(picom)
  mapfile -t base_missing < <(printf '%s\n' "${base[@]}" | not_installed)
  if [[ " ${base_missing[*]} " == *" base-devel "* ]] && have cc && have make; then
    mapfile -t base_missing < <(printf '%s\n' "${base_missing[@]}" | grep -vx base-devel)
  fi
  if ((${#base_missing[@]})); then
    say "Základ pro Island: ${base_missing[*]}"
    sudo pacman -S --needed "${base_missing[@]}"
  fi
  # Programy prostředí: z i3 configu + (volitelně) úplný seznam ze starého PC.
  rest=$( { read_list "$HERE/balicky/i3-zaklad.txt"
            if ((ALLPKGS)); then read_list "$DOT/balicky-pacman.txt"; read_list "$DOT/balicky-aur.txt"; fi
          } | not_installed )
  mapfile -t repo_pkgs < <(comm -12 <(printf '%s\n' "$rest" | sed '/^$/d' | sort -u) <(pacman -Slq | sort -u))
  mapfile -t aur_pkgs  < <(comm -23 <(printf '%s\n' "$rest" | sed '/^$/d' | sort -u) <(pacman -Slq | sort -u))
  if ((DRY)); then
    say "Doinstalovalo by se z repozitářů (${#repo_pkgs[@]}): ${repo_pkgs[*]:-nic}"
    say "Doinstalovalo by se z AUR (${#aur_pkgs[@]}): ${aur_pkgs[*]:-nic}"
  else
    if ((${#repo_pkgs[@]})); then
      say "Z repozitářů (${#repo_pkgs[@]}): ${repo_pkgs[*]}"
      sudo pacman -S --needed "${repo_pkgs[@]}" ||
        NOTES+=("pacman neinstaloval všechny balíčky (konflikt?). Zkus ručně: sudo pacman -S --needed ${repo_pkgs[*]}")
    fi
    if ((${#aur_pkgs[@]})); then
      say "Z AUR (${#aur_pkgs[@]}): ${aur_pkgs[*]}"
      AUR=""; for h in yay paru; do have "$h" && { AUR="$h"; break; }; done
      if [[ -z "$AUR" ]]; then
        say "Instaluji pomocníka pro AUR (yay-bin)…"
        tmp="$(mktemp -d)"
        if git clone --depth 1 https://aur.archlinux.org/yay-bin.git "$tmp/yay-bin" &&
           (cd "$tmp/yay-bin" && makepkg -si --noconfirm); then AUR=yay; fi
        rm -rf -- "$tmp"
      fi
      if [[ -n "$AUR" ]]; then
        "$AUR" -S --needed "${aur_pkgs[@]}" ||
          NOTES+=("Některé balíčky z AUR se nenainstalovaly. Zkus ručně: $AUR -S --needed ${aur_pkgs[*]}")
      else
        NOTES+=("Nepodařilo se nainstalovat yay. Balíčky z AUR doinstaluj ručně: ${aur_pkgs[*]}")
      fi
    fi
  fi
fi

# --------------------------------------------------------------- 2. dotfiles
if ((DOTS)) && [[ -d "$DOT/home" ]]; then
  step "Konfigurace programů a skripty (dotfiles)"
  OLD_HOME="$(manifest OLD_HOME)"; OLD_HOME="${OLD_HOME:-/home/dl}"
  mapfile -d '' -t files < <(cd "$DOT/home" && find . -mindepth 1 \( -type f -o -type l \) -printf '%P\0')
  ulb=(); [[ -d "$DOT/usr-local-bin" ]] && mapfile -d '' -t ulb < <(cd "$DOT/usr-local-bin" && find . -maxdepth 1 -type f -printf '%P\0')
  if ((DRY)); then
    say "Nainstalovalo by se ${#files[@]} souborů do ~ a ${#ulb[@]} skriptů do /usr/local/bin."
  else
    # zsh rámec (oh-my-zsh…) naklonovat dřív, než se do něj nakopírují vlastní pluginy
    while read -r fw url; do
      [[ -n "$fw" && -n "$url" && ! -e "$HOME/$fw" ]] || continue
      git clone --depth 1 "$url" "$HOME/$fw" && say "Naklonováno ~/$fw" || NOTES+=("Nepodařilo se naklonovat ~/$fw z $url")
    done < <(grep '^ZSH_FRAMEWORK=' "$DOT/MANIFEST.txt" 2>/dev/null | cut -d= -f2-)
    BK="$STATE/backups/dotfiles-$STAMP"
    had_i3=0; [[ -f "$CONFIG" ]] && had_i3=1
    nb=0
    for rel in "${files[@]}"; do
      t="$HOME/$rel" s="$DOT/home/$rel"
      [[ -e "$t" || -L "$t" ]] || continue
      if [[ -L "$s" && -L "$t" && "$(readlink "$s")" == "$(readlink "$t")" ]] || { [[ ! -L "$s" && ! -L "$t" ]] && cmp -s "$s" "$t"; }; then continue; fi
      mkdir -p "$BK/home/$(dirname "$rel")"; cp -a -- "$t" "$BK/home/$rel"; rm -f -- "$t"; nb=$((nb+1))
    done
    (cd "$DOT/home" && tar -cf - .) | (cd "$HOME" && tar -xf - --no-same-owner)
    # Cesty ze starého PC (např. /home/dl) → tvůj domov na novém PC.
    if [[ "$OLD_HOME" != "$HOME" ]]; then
      for rel in "${files[@]}"; do
        t="$HOME/$rel"
        [[ -f "$t" && ! -L "$t" ]] && grep -Iq . "$t" 2>/dev/null && grep -qF "$OLD_HOME" "$t" &&
          sed -i "s|$OLD_HOME/|$HOME/|g; s|$OLD_HOME\$|$HOME|g" "$t"
      done
    fi
    say "Nainstalováno ${#files[@]} souborů do $HOME (přepsáno a zazálohováno: $nb)."
    ((nb)) && say "Záloha přepsaných souborů: $BK"
    if ((${#ulb[@]})); then
      say "Skripty do /usr/local/bin (${#ulb[@]}): ${ulb[*]}"
      tmp="$(mktemp -d)"
      for f in "${ulb[@]}"; do
        cp -p -- "$DOT/usr-local-bin/$f" "$tmp/$f"
        [[ "$OLD_HOME" != "$HOME" ]] && sed -i "s|$OLD_HOME/|$HOME/|g" "$tmp/$f"
        if [[ -f "/usr/local/bin/$f" ]] && ! cmp -s "$tmp/$f" "/usr/local/bin/$f"; then
          mkdir -p "$BK/usr-local-bin"; cp -p -- "/usr/local/bin/$f" "$BK/usr-local-bin/$f"
        fi
      done
      sudo install -m755 -t /usr/local/bin "${ulb[@]/#/$tmp/}" ||
        NOTES+=("Skripty do /usr/local/bin se nenainstalovaly; zkopíruj je ručně z dotfiles/usr-local-bin/.")
      rm -rf -- "$tmp"
    fi
    [[ -d "$HOME/.local/share/fonts" ]] && have fc-cache && fc-cache -f >/dev/null 2>&1 || true
    # i3 config ze starého PC musí projít kontrolou (chybějící include apod.).
    if [[ -f "$CONFIG" ]] && have i3 && ! i3 -C -c "$CONFIG" >/dev/null 2>&1; then
      warn "i3 config ze starého PC neprošel kontrolou i3 -C:"
      i3 -C -c "$CONFIG" 2>&1 | grep -iE 'error|chyba' | head -5 >&2 || true
      if ((had_i3)) && [[ -f "$BK/home/.config/i3/config" ]]; then
        mv -f -- "$CONFIG" "$CONFIG.ze-stareho-pc"; cp -p -- "$BK/home/.config/i3/config" "$CONFIG"
      else
        mv -f -- "$CONFIG" "$CONFIG.ze-stareho-pc"
      fi
      NOTES+=("i3 config ze starého PC je uložen jako $CONFIG.ze-stareho-pc (neprošel i3 -C, nejspíš chybí soubor, na který odkazuje). Oprav ho a přejmenuj na config.")
    fi
    links="$(grep '^SYMLINK_SKIPPED=' "$DOT/MANIFEST.txt" 2>/dev/null | cut -d= -f2- | sed 's/ -> .*//' | tr '\n' ' ' || true)"
    [[ -z "$links" ]] || NOTES+=("Programy nainstalované přes pipx/uv/venv se nepřenáší, nainstaluj je znovu: $links")
    bins="$(grep '^BINARY_SKIPPED=' "$DOT/MANIFEST.txt" 2>/dev/null | cut -d= -f2- | tr '\n' ' ' || true)"
    [[ -z "$bins" ]] || NOTES+=("Binární programy ze starého PC se nepřenáší (v gitu by byly bez zdrojáku); doinstaluj je balíčkem nebo zkopíruj ručně, pokud je potřebuješ: $bins")
    while IFS= read -r b; do NOTES+=("Na starém PC se používá, ale nebylo sebráno: $b"); done < <(grep '^NOT_COLLECTED=' "$DOT/MANIFEST.txt" 2>/dev/null | cut -d= -f2-)
  fi
fi

# ------------------------------------------------------------- 3. Commit Mono
step "Font Commit Mono"
if have fc-list && fc-list : family | grep -qiE '^commit ?mono(,|$)'; then
  say "Font je nainstalovaný."
elif ! have curl || ! have python3; then
  warn "Chybí curl nebo python3; font Commit Mono si nainstaluj ručně (https://commitmono.com)."
else
  FONT_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/fonts/CommitMono"
  tmp="$(mktemp -d)"
  # Nejnovější vydání z GitHubu; když API neodpoví, známé vydání 1.143.
  url="$(curl -fsSL --max-time 20 https://api.github.com/repos/eigilnikolajsen/commit-mono/releases/latest 2>/dev/null |
         python3 -I -c 'import json,sys
for a in json.load(sys.stdin).get("assets",[]):
    if a.get("name","").lower().endswith(".zip"):
        print(a["browser_download_url"]); break' 2>/dev/null || true)"
  [[ -n "$url" ]] || url="https://github.com/eigilnikolajsen/commit-mono/releases/download/v1.143/CommitMono-1.143.zip"
  if curl -fsSL --max-time 120 -o "$tmp/font.zip" "$url"; then
    mkdir -p "$FONT_DIR"
    # Rozbal jen soubory písma, bez podsložek (žádné cesty z archivu).
    python3 -I - "$tmp/font.zip" "$FONT_DIR" <<'PY'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
n = 0
with zipfile.ZipFile(src) as z:
    fonts = [i for i in z.infolist() if not i.is_dir()
             and not os.path.basename(i.filename).startswith(".")
             and os.path.basename(i.filename).lower().endswith((".otf", ".ttf"))]
    # Stejné písmo bývá v OTF i TTF; stačí jedna sada (přednost OTF).
    otf = [i for i in fonts if i.filename.lower().endswith(".otf")]
    for info in (otf or fonts):
        name = os.path.basename(info.filename)
        with z.open(info) as f, open(os.path.join(dst, name), "wb") as out:
            out.write(f.read())
        n += 1
print(f"Nainstalováno souborů písma: {n}")
PY
    fc-cache -f "$FONT_DIR" >/dev/null 2>&1 || true
  else
    warn "Font Commit Mono se nepodařilo stáhnout; panel použije náhradní písmo."
    NOTES+=("Nainstaluj font Commit Mono ručně (https://commitmono.com) a spusť: fc-cache -f")
  fi
  rm -rf -- "$tmp"
fi

# ------------------------------------------------------- 4. data ze starého PC
if [[ -n "$DATA" ]]; then
  step "Data ze starého počítače"
  if ((DRY)); then
    tar -tzf "$DATA" >/dev/null && say "Archiv je čitelný; při ostré instalaci se rozbalí."
  else
    bash "$HERE/prenos-dat.sh" rozbal "$DATA"
  fi
fi

# ------------------------------------------------------------- 5. i3 config
step "Konfigurace i3 ($CONFIG)"
PASS=()
((NOSTART)) && PASS+=(--no-start)
((DRY)) && PASS+=(--zkouska)

if [[ -L "$CONFIG" ]]; then
  warn "i3 config je symlink (dotfiles?); nic v něm neměním. Autostart přidej ručně:"
  warn "  exec_always --no-startup-id ~/.local/bin/i3-island-session"
  PASS+=(--no-autostart)
else
  if [[ ! -f "$CONFIG" ]]; then
    if [[ -f /etc/i3/config ]]; then
      if ((DRY)); then say "Config chybí; při instalaci se vytvoří z /etc/i3/config."
      else install -Dm644 /etc/i3/config "$CONFIG"; say "Vytvořen $CONFIG z výchozího /etc/i3/config (Mod = Alt)."
           NOTES+=("i3 config vznikl z výchozí šablony (modifikátor Alt). Pokud chceš klávesu Win, změň v něm 'set \$mod Mod1' na Mod4.")
      fi
    else
      warn "Nenalezen $CONFIG ani /etc/i3/config; autostart nastav ručně."
      PASS+=(--no-autostart)
    fi
  fi
  if [[ -f "$CONFIG" ]] && ((DRY == 0)); then
    mkdir -p "$STATE/backups"
    BACKUP="$STATE/backups/i3-config-before-novy-notebook-$(date +%Y%m%d-%H%M%S)"
    cp -p -- "$CONFIG" "$BACKUP"
    # Vypíše na stdout akce; mění config jen v paměti a zapisuje atomicky.
    actions="$(python3 -I - "$CONFIG" "$KEEP_I3BAR" "$PICOM" <<'PY'
import os, re, sys, tempfile
path, keep_bar, picom = sys.argv[1], sys.argv[2] == "1", sys.argv[3] == "1"
text = open(path, encoding="utf-8").read()
lines = text.splitlines(keepends=True)
active = lambda l: not l.lstrip().startswith("#")
polybar = any(active(l) and re.search(r"^\s*exec(?:_always)?\s+.*\bpolybar\b", l, re.I) for l in lines)
island = re.search(r"^\s*exec(?:_always)?\s+.*i3-island-session", text, re.M)
acts = []
out = []
if not keep_bar:
    depth = 0
    for l in lines:
        if depth == 0 and active(l) and re.match(r"^\s*bar\s*\{", l):
            depth = l.count("{") - l.count("}")
            out.append("# i3-island: disabled-i3bar " + l); acts.append("i3bar")
            continue
        if depth > 0:
            depth += l.count("{") - l.count("}")
            out.append("# i3-island: disabled-i3bar " + l)
            continue
        out.append(l)
    lines = out
new = "".join(lines)
block = []
if not polybar and not island:
    block.append("exec_always --no-startup-id ~/.local/bin/i3-island-session")
    acts.append("autostart")
if picom and not re.search(r"^\s*exec(?:_always)?\s+.*\bpicom\b", new, re.M):
    block.append("exec --no-startup-id picom --daemon")
    acts.append("picom")
if block:
    if new and not new.endswith("\n"):
        new += "\n"
    new += "\n# i3-island: begin novy-notebook\n" + "\n".join(block) + "\n# i3-island: end novy-notebook\n"
if polybar:
    acts.append("polybar")
if island:
    acts.append("island-uz-je")
if new != text:
    fd, tmp = tempfile.mkstemp(prefix=".config.i3-island-", dir=os.path.dirname(path))
    with os.fdopen(fd, "w", encoding="utf-8", newline="") as f:
        f.write(new)
    os.chmod(tmp, os.stat(path).st_mode & 0o7777)
    os.replace(tmp, path)
print(" ".join(sorted(set(acts))))
PY
)"
    if have i3 && ! i3 -C -c "$CONFIG" >/dev/null 2>&1; then
      cp -p -- "$BACKUP" "$CONFIG"
      die "i3 -C odmítl upravený config; vrátil jsem původní ($BACKUP). Island jsem neinstaloval."
    fi
    if cmp -s "$BACKUP" "$CONFIG"; then rm -f -- "$BACKUP"; else say "Záloha původního configu: $BACKUP"; fi
    [[ " $actions " == *" i3bar "* ]] && say "i3bar (blok bar { … }) zakomentován – Island ho nahrazuje."
    [[ " $actions " == *" picom "* ]] && say "Přidán autostart Picomu."
    if [[ " $actions " == *" autostart "* ]]; then
      say "Přidán autostart Islandu (exec_always … i3-island-session)."
      PASS+=(--no-autostart)   # install-arch.sh řádek najde a Island spustí
    elif [[ " $actions " == *" island-uz-je "* ]]; then
      say "Autostart Islandu už v configu je."
      PASS+=(--no-autostart)
    elif [[ " $actions " == *" polybar "* ]]; then
      say "Nalezen Polybar; install.sh ho bezpečně nahradí Islandem."
    fi
  elif [[ -f "$CONFIG" ]]; then
    grep -qE '^[[:space:]]*bar[[:space:]]*\{' "$CONFIG" && ((KEEP_I3BAR == 0)) && say "Zakomentoval bych i3bar."
    grep -qE '^[[:space:]]*exec(_always)?[[:space:]].*(polybar|i3-island-session)' "$CONFIG" ||
      say "Přidal bych autostart Islandu."
  fi
fi

# ----------------------------------------------------------- 6. install.sh
step "Sestavení, testy a instalace (install.sh)"
# install.sh kopíruje celou svou složku do ~/.config/i3-dynamic-island (vlastní git
# s historií úprav). Spouštím ho z čisté kopie bez .git tohoto klonu, aby se
# repozitáře nepomíchaly.
STAGE="$(mktemp -d)"
cleanup(){ rm -rf -- "$STAGE"; }
trap cleanup EXIT
mkdir -p "$STAGE/src"
(cd "$HERE" && tar --exclude=./.git --exclude=./.github --exclude=./konflikty \
   --exclude='./__pycache__' --exclude='./tests/__pycache__' \
   --exclude=./i3-island --exclude=./i3-helper --exclude=./quick-notes-x11 -cf - .) |
  (cd "$STAGE/src" && tar -xf -)
if ! bash "$STAGE/src/install.sh" "${PASS[@]}"; then
  if [[ -d "$STAGE/src/konflikty" ]]; then
    rm -rf -- "$HERE/konflikty"; cp -a -- "$STAGE/src/konflikty" "$HERE/konflikty"
    warn "Konfliktní soubory jsou v $HERE/konflikty/"
  fi
  die "install.sh skončil chybou (viz výše)."
fi
((DRY)) && { say ""; say "Zkouška hotová. Pro ostrou instalaci spusť: bash novy-notebook.sh${DATA:+ --data $DATA}"; exit 0; }

# ------------------------------------------------- 7. vyhledávač, picom, služby
if ((SEARCH)); then
  step "Vyhledávač klientských složek"
  SEARCH_DIR="$HOME/.local/libexec/dwm-island"
  if [[ -f "$SEARCH_DIR/island-client-search.py" ]]; then
    say "Už nainstalován (aktualizuje ho install.sh): $SEARCH_DIR/island-client-search.py"
  else
    install -Dm755 "$HERE/island-client-search.py" "$SEARCH_DIR/island-client-search.py"
    say "Nainstalováno: $SEARCH_DIR/island-client-search.py"
  fi
  have rclone && ! rclone listremotes 2>/dev/null | grep -qx 'OVB Aktualne backup:' &&
    NOTES+=("Vyhledávač potřebuje rclone remote 'OVB Aktualne backup' (rclone config, nebo přenes rclone.conf přes prenos-dat.sh --vcetne-rclone).")
  grep -qs 'island-client-search' "$CONFIG" "${XDG_CONFIG_HOME:-$HOME/.config}/sxhkd/sxhkdrc" ||
  NOTES+=("Klávesovou zkratku vyhledávače přidej do i3 configu, např.:
      bindsym \$mod+Shift+e exec --no-startup-id python3 ~/.local/libexec/dwm-island/island-client-search.py
    Pozor: výchozí i3 config má na \$mod+Shift+e ukončení i3 – ten řádek nejdřív smaž nebo přesuň.")
fi
if ((PICOM)); then
  step "Picom"
  PC="${XDG_CONFIG_HOME:-$HOME/.config}/picom/picom.conf"
  if [[ ! -f "$PC" ]]; then
    install -Dm644 "$HERE/picom-island.conf" "$PC"; say "Nainstalován $PC (blur pro Island)."
  elif cmp -s "$PC" "$HERE/picom-island.conf"; then
    say "picom.conf už odpovídá verzi pro Island."
  elif ! grep -q "I3Island" "$PC"; then
    NOTES+=("Máš vlastní $PC – pravidla pro Island (class_g = 'I3Island') přenes ručně z picom-island.conf.")
  fi
fi

# Služby a shell jako na starém PC.
if [[ -f "$DOT/systemd-user.txt" ]]; then
  step "Služby"
  skipped_units=()
  if systemctl --user daemon-reload >/dev/null 2>&1; then
    while read -r u; do
      [[ -n "$u" ]] || continue
      systemctl --user is-enabled "$u" >/dev/null 2>&1 && continue
      systemctl --user cat "$u" >/dev/null 2>&1 || continue
      # Zapni jen službu, jejíž program na tomto PC existuje (jinak by při každém
      # přihlášení padala – typicky jiné projekty, které se přes dotfiles nepřenáší).
      svc="$u"; [[ "$u" == *.service ]] || svc="${u%.*}.service"
      exec_line="$(systemctl --user show -p ExecStart --value "$svc" 2>/dev/null || true)"
      prog="$(sed -n 's/.*path=\([^ ;]*\).*/\1/p' <<<"$exec_line" | head -1)"
      lost=""
      [[ -n "$prog" && ! -x "$prog" ]] && lost="$prog"
      # i skripty v argumentech (např. /bin/bash ~/projekt/skript.sh)
      for a in $(sed -n 's/.*argv\[\]=\([^;]*\);.*/\1/p' <<<"$exec_line"); do
        [[ -z "$lost" && ( "$a" == "$HOME/"* || "$a" == /usr/local/* ) && ! -e "$a" ]] && lost="$a"
      done
      if [[ -n "$lost" ]]; then
        skipped_units+=("$u ($lost)"); continue
      fi
      systemctl --user enable "$u" >/dev/null 2>&1 && say "Zapnuta uživatelská služba: $u" || warn "Nelze zapnout $u"
    done < <(read_list "$DOT/systemd-user.txt")
    ((${#skipped_units[@]})) && NOTES+=("Tyto uživatelské služby jsem nezapnul, chybí jejich program (jiné projekty – přenes je zvlášť a pak: systemctl --user enable --now …): ${skipped_units[*]}")
  else
    NOTES+=("Uživatelské služby (systemctl --user) teď nejsou dostupné; po přihlášení do i3 spusť znovu: bash novy-notebook.sh --bez-balicku (zapne jen služby, jejichž program existuje).")
  fi
  if [[ -f "$DOT/systemd-system.txt" ]]; then
    mapfile -t sysu < <(read_list "$DOT/systemd-system.txt" | while read -r u; do
      case "$u" in getty@*|autovt@*|*.target|systemd-*|dbus*|*@.service) continue ;; esac
      systemctl is-enabled "$u" >/dev/null 2>&1 && continue
      systemctl cat "$u" >/dev/null 2>&1 && printf '%s\n' "$u"
    done)
    if ((${#sysu[@]})); then
      say "Na starém PC byly zapnuté i tyto systémové služby: ${sysu[*]}"
      if [[ -t 0 ]] && read -r -p "Zapnout je i tady? [a/N] " ans && [[ "$ans" == [aAyY]* ]]; then
        sudo systemctl enable "${sysu[@]}" || warn "Některé služby se nepodařilo zapnout."
      else
        NOTES+=("Systémové služby ze starého PC nejsou zapnuté: sudo systemctl enable ${sysu[*]}")
      fi
    fi
  fi
fi
if [[ "$(manifest LOGIN_SHELL)" == zsh ]] && have zsh && [[ "$(getent passwd "$(id -un)" | cut -d: -f7)" != */zsh ]]; then
  say "Nastavuji zsh jako přihlašovací shell (chsh se zeptá na heslo)…"
  chsh -s "$(command -v zsh)" || NOTES+=("Přepni shell ručně: chsh -s $(command -v zsh)")
fi
if [[ -f "$CONFIG" ]] && grep -qE 'output (eDP-1|DP-2)|autorandr --load' "$CONFIG"; then
  NOTES+=("i3 config počítá s výstupy eDP-1 a DP-2 a s autorandr profilem 'docked'. Na novém notebooku ověř názvy příkazem xrandr a po připojení monitoru ulož profil: autorandr --save docked --force")
fi
grep -qs kdeconnect "$CONFIG" && NOTES+=("KDE Connect a Ferdium je potřeba znovu spárovat / přihlásit (klíče a přihlášení se záměrně nepřenášejí).")

# Načti změněný i3 config v běžící relaci (zmizí i3bar). Island hlídá flock,
# takže exec_always nespustí druhou instanci.
if [[ -n "${BACKUP:-}" && -f "${BACKUP:-}" ]] && [[ -n "${DISPLAY:-}" ]] && have i3-msg &&
   i3-msg -t get_version >/dev/null 2>&1; then
  i3-msg reload >/dev/null 2>&1 && say "i3 config znovu načten." || true
fi

# ----------------------------------------------------------------- shrnutí
step "Hotovo – i3 Dynamic Island $VERSION"
[[ -f "${XDG_CONFIG_HOME:-$HOME/.config}/i3-island/google-oauth-client.json" ]] ||
  NOTES+=("Google Kalendář: zkopíruj ~/.config/i3-island/google-oauth-client.json ze starého počítače (nebo použij --data) a přihlas se kliknutím na kalendář v Islandu.")
if [[ -z "${DISPLAY:-}" ]]; then
  NOTES+=("Instalace běžela mimo grafickou relaci: přihlas se do i3 (nebo v běžící i3 stiskni \$mod+Shift+r) a Island se spustí sám.")
fi
if ((${#NOTES[@]})); then
  say "Zbývá udělat ručně:"
  for n in "${NOTES[@]}"; do say "  • $n"; done
fi
say ""
say "Restart jen Islandu:  bash ~/.config/i3-dynamic-island/restart-live.sh"
say "Log:                  $STATE/island-live.log"
say "Návrat k předchozí verzi: bash ~/.config/i3-dynamic-island/restore-backup.sh"
