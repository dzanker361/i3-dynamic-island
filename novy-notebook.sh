#!/usr/bin/env bash
# i3 Dynamic Island – instalace na nový (čistý) počítač s Arch Linuxem a i3.
#
#   git clone https://github.com/dzanker361/i3-dynamic-island.git
#   cd i3-dynamic-island
#   bash novy-notebook.sh --zkouska      # jen ověří, nic nezmění (kromě balíčků)
#   bash novy-notebook.sh                # plná instalace
#
# Co skript dělá:
#   1. doinstaluje balíčky přes pacman (zeptá se na sudo heslo),
#   2. doinstaluje font Commit Mono do ~/.local/share/fonts (pokud chybí),
#   3. volitelně rozbalí data ze starého počítače (--data, viz prenos-dat.sh),
#   4. připraví ~/.config/i3/config: autostart Islandu, vypnutí i3baru
#      (vždy se záložní kopií a kontrolou i3 -C; při chybě vše vrátí),
#   5. spustí původní instalátor install.sh (sestavení, testy, instalace do ~/.local),
#   6. volitelně nainstaluje vyhledávač klientů (--vyhledavac) a Picom (--picom).
#
# Přepínače:
#   --zkouska         balíčky a font nainstaluje, ale i3 config ani ~/.local nemění
#   --data SOUBOR     rozbalí archiv z „bash prenos-dat.sh zabal“ (nic nepřepíše)
#   --vyhledavac      i vyhledávač klientských složek (rclone, ranger, alacritty, tk)
#   --picom           i Picom s průhledností/blur pro Island
#   --bez-balicku     nespouštět pacman (balíčky si řešíš sám)
#   --ponechat-i3bar  nechat zapnutý i3bar (jinak se zakomentuje blok bar { … })
#   --no-start        po instalaci Island nespouštět
set -Eeuo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DRY=0 DATA="" SEARCH=0 PICOM=0 PKGS=1 KEEP_I3BAR=0 NOSTART=0
usage(){ sed -n '2,27p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }
while (($#)); do
  case "$1" in
    --zkouska|--dry-run) DRY=1 ;;
    --data) shift; (($#)) || { echo "--data potřebuje soubor" >&2; exit 2; }; DATA="$(realpath -- "$1")" ;;
    --data=*) DATA="$(realpath -- "${1#--data=}")" ;;
    --vyhledavac) SEARCH=1 ;;
    --picom) PICOM=1 ;;
    --bez-balicku) PKGS=0 ;;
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

[[ ${EUID:-$(id -u)} -ne 0 ]] || die "Nespouštěj jako root (sudo si skript řekne sám jen pro pacman)."
[[ -f "$HERE/install.sh" && -f "$HERE/i3-island.c" && -f "$HERE/VERSION" ]] || die "Skript musí ležet ve složce repozitáře."
[[ -z "$DATA" || -f "$DATA" ]] || die "Archiv s daty $DATA neexistuje."
VERSION="$(cat "$HERE/VERSION")"
CONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/i3/config"
STATE="${XDG_STATE_HOME:-$HOME/.local/state}/i3-island"
NOTES=()   # co musí uživatel udělat ručně – vypíše se na konci
say "i3 Dynamic Island $VERSION – instalace na nový počítač"
((DRY)) && say "(zkouška: i3 config ani ~/.local se nezmění)"

# ---------------------------------------------------------------- 1. balíčky
BASE_PKGS=(base-devel git pkgconf binutils libx11 libxft fontconfig json-c python
           xorg-xset dunst util-linux i3-wm curl unzip ttf-nerd-fonts-symbols)
SEARCH_PKGS=(tk python-cryptography rclone ranger alacritty xorg-xrandr xorg-xprop xdg-utils)
if ((PKGS)); then
  step "Balíčky"
  if ! have pacman; then
    warn "pacman nenalezen (není to Arch?). Balíčky nainstaluj ručně a spusť skript s --bez-balicku."
    exit 1
  fi
  want=("${BASE_PKGS[@]}")
  # Zvuk konce časovače: stačí kterýkoli z přehrávačů; když žádný není, vezmi malý alsa-utils.
  have pw-play || have paplay || have aplay || want+=(alsa-utils)
  ((SEARCH)) && want+=("${SEARCH_PKGS[@]}")
  ((PICOM)) && want+=(picom)
  missing=()
  for p in "${want[@]}"; do pacman -Qq "$p" >/dev/null 2>&1 || missing+=("$p"); done
  # base-devel je skupina/metabalíček; když je nainstalovaný překladač a make, stačí to.
  if [[ " ${missing[*]} " == *" base-devel "* ]] && have cc && have make; then
    missing=("${missing[@]/base-devel}")
  fi
  mapfile -t missing < <(printf '%s\n' "${missing[@]}" | sed '/^$/d')
  if ((${#missing[@]})); then
    say "Instaluji: ${missing[*]}"
    sudo pacman -S --needed "${missing[@]}"
  else
    say "Všechny balíčky už jsou nainstalované."
  fi
fi

# ------------------------------------------------------------- 2. Commit Mono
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

# ------------------------------------------------------- 3. data ze starého PC
if [[ -n "$DATA" ]]; then
  step "Data ze starého počítače"
  if ((DRY)); then
    tar -tzf "$DATA" >/dev/null && say "Archiv je čitelný; při ostré instalaci se rozbalí."
  else
    bash "$HERE/prenos-dat.sh" rozbal "$DATA"
  fi
fi

# ------------------------------------------------------------- 4. i3 config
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

# ----------------------------------------------------------- 5. install.sh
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

# ------------------------------------------------- 6. volitelné: vyhledávač, picom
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
  else
    NOTES+=("Máš vlastní $PC – pravidla pro Island (class_g = 'I3Island') přenes ručně z picom-island.conf.")
  fi
fi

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
