#!/usr/bin/env bash
# Posbírá celé prostředí i3 ze STARÉHO počítače do složky dotfiles/ v tomto repozitáři.
#
#   cd i3-dynamic-island            # klon repozitáře na starém počítači
#   bash zabal-dotfiles.sh          # posbírá, zkontroluje, nic necommituje
#   git status                      # projdi, co přibylo
#   git add -A && git commit -m "dotfiles" && git push
#
# Další soubory/složky přidáš argumenty:  bash zabal-dotfiles.sh ~/.config/nvim ~/skripty
#
# Co se sbírá:
#   * konfigurace programů z i3 configu a běžné dotfiles (seznam CONFIGS níže),
#   * všechny vlastní skripty z ~/.local/bin a /usr/local/bin (jen text, ne binárky),
#   * vlastní fonty z ~/.local/share/fonts, tapety odkazované z configu,
#   * seznam ručně instalovaných balíčků (pacman i AUR) a zapnutých uživatelských služeb.
# Co se NIKDY nesbírá: hesla, tokeny, klíče (kdeconnect, ssh, gnupg, rclone, prohlížeče,
#   Ferdium), historie, cache, logy, databáze. Soubory, které podle obsahu vypadají,
#   že obsahují heslo nebo token, se přesunou do dotfiles-podezrele/ (mimo git).
set -Eeuo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OUT="$HERE/dotfiles"
SUSPECT="$HERE/dotfiles-podezrele"
say(){ printf '%s\n' "$*"; }
warn(){ printf 'Upozornění: %s\n' "$*" >&2; }
die(){ printf 'CHYBA: %s\n' "$*" >&2; exit 1; }
[[ ${EUID:-$(id -u)} -ne 0 ]] || die "Spouštěj jako svůj uživatel, ne root."
[[ -f "$HERE/novy-notebook.sh" ]] || die "Skript musí ležet v klonu repozitáře i3-dynamic-island."

CONFIGS=(
  # i3 a vše, co spouští
  .config/i3 .config/sxhkd .config/picom .config/dunst .config/rofi .config/greenclip.toml
  .config/autorandr .config/redshift .config/redshift.conf .config/autotiling
  .config/alacritty .config/ncmpcpp .config/mpd .config/zathura .config/mpv
  .config/qutebrowser .config/ranger .config/fr .config/i3-cursor-menu
  .config/systemd/user .config/xidlehook
  # vzhled, klávesnice, výchozí aplikace
  .config/gtk-3.0 .config/gtk-4.0 .gtkrc-2.0 .config/fontconfig .config/mimeapps.list
  .config/user-dirs.dirs .config/xkb .Xresources .Xdefaults .xinitrc .xprofile .xsession
  # shell a editor
  .zshrc .zshenv .zprofile .zlogin .p10k.zsh .config/zsh .bashrc .bash_profile .profile
  .config/nvim .vimrc .config/starship.toml .config/environment.d
)
# Nikdy (ani uvnitř sbíraných složek):
EXCLUDES=(
  '*.log' 'history' '.*history' '*_history' '*.history' 'history.*' '*cache*' '*Cache*' 'database' 'state' 'sticker.sql' '*.db' '*.sqlite*'
  '*.pid' 'socket' '*.sock' 'lyrics' 'cookies*' 'sessions'
  'qsettings' 'webengine' 'autoconfig.yml.bak' '__pycache__' '.git' '*.swp' 'tagged'
  '*.key' '*.pem' 'id_*' 'token*' '*token.json' 'rclone.conf'
  'log' 'last_state' 'last_playlist' 'contacts*' '.env' '*.env' '.bw-session'
  # odkazy *.wants/ vytvoří na novém PC až 'systemctl --user enable' (jen u služeb, jejichž program existuje)
  '*.wants'
)
SKIP_BIN=(i3-island i3-island-session i3-island-restore-polybar)   # instaluje install.sh
MAX_FILE=$((5*1024*1024))

rm -rf -- "$OUT" "$SUSPECT"
mkdir -p "$OUT/home" "$OUT/usr-local-bin"
MANIFEST="$OUT/MANIFEST.txt"
{
  say "# Vytvořeno: $(date '+%Y-%m-%d %H:%M') na $(hostname 2>/dev/null || echo ?) skriptem zabal-dotfiles.sh"
  say "OLD_HOME=$HOME"
  say "OLD_USER=$(id -un)"
} >"$MANIFEST"

excl_args=(); for e in "${EXCLUDES[@]}"; do excl_args+=(--exclude="$e"); done

copy_home(){ # $1 cesta relativně k HOME
  local rel="$1"
  [[ -e "$HOME/$rel" || -L "$HOME/$rel" ]] || return 0
  (cd "$HOME" && tar "${excl_args[@]}" -cf - -- "$rel") | (cd "$OUT/home" && tar -xf -)
  if [[ -e "$OUT/home/$rel" || -L "$OUT/home/$rel" ]]; then say "  + ~/$rel"; fi
}

say "==> Konfigurace programů"
for c in "${CONFIGS[@]}"; do copy_home "$c"; done
for extra in "$@"; do
  abs="$(realpath -s -- "$extra")"
  [[ "$abs" == "$HOME/"* ]] || die "Doplňková cesta musí být v domovské složce: $extra"
  copy_home "${abs#"$HOME/"}"
done
# oh-my-zsh a podobné rámce jsou git klony – nekopíruj, jen zaznamenej k instalaci.
for fw in .oh-my-zsh .zinit .zplug .antigen; do
  if [[ -d "$HOME/$fw" ]]; then
    url="$(git -C "$HOME/$fw" remote get-url origin 2>/dev/null || true)"
    say "ZSH_FRAMEWORK=$fw ${url}" >>"$MANIFEST"
    say "  = ~/$fw (git klon, na novém PC se naklonuje: ${url:-neznámá adresa})"
    # vlastní pluginy/témata oh-my-zsh
    [[ -d "$HOME/$fw/custom" ]] && copy_home "$fw/custom"
  fi
done

is_text(){ [[ -f "$1" ]] && (( $(stat -c %s "$1") <= MAX_FILE )) && grep -Iq . "$1" 2>/dev/null; }

say "==> Vlastní skripty"
if [[ -d "$HOME/.local/bin" ]]; then
  while IFS= read -r -d '' f; do
    name="${f#"$HOME/.local/bin/"}"
    [[ " ${SKIP_BIN[*]} " == *" $name "* ]] && continue
    if [[ -L "$f" ]] && [[ "$(readlink -f -- "$f")" != "$HOME/.local/bin/"* ]]; then
      # odkaz do virtualenvu/pipx/uv apod. – na novém PC by vedl nikam
      say "SYMLINK_SKIPPED=~/.local/bin/$name -> $(readlink -- "$f")" >>"$MANIFEST"
    elif [[ -L "$f" ]]; then
      mkdir -p "$OUT/home/.local/bin/$(dirname "$name")"; cp -P -- "$f" "$OUT/home/.local/bin/$name"
    elif is_text "$f"; then
      mkdir -p "$OUT/home/.local/bin/$(dirname "$name")"; cp -p -- "$f" "$OUT/home/.local/bin/$name"
    else
      say "BINARY_SKIPPED=~/.local/bin/$name" >>"$MANIFEST"
    fi
  done < <(find "$HOME/.local/bin" -mindepth 1 \( -type f -o -type l \) -not -path '*/__pycache__/*' -print0)
  say "  + ~/.local/bin ($(find "$OUT/home/.local/bin" -mindepth 1 \( -type f -o -type l \) 2>/dev/null | wc -l) souborů)"
fi
if [[ -d /usr/local/bin ]]; then
  # Názvy spouštěčů, které nainstaloval pip (podle RECORD v dist-info).
  declare -A pipbin=()
  while IFS= read -r b; do pipbin[$b]=1; done < <(
    cat /usr/local/lib/python3*/*-packages/*.dist-info/RECORD /usr/lib/python3*/*-packages/*.dist-info/RECORD 2>/dev/null |
    grep -oE '(^|/)bin/[^,/]+,' | sed -E 's|.*bin/||; s|,$||' | sort -u)
  n=0
  while IFS= read -r -d '' f; do
    name="$(basename "$f")"
    # Spouštěče, které vytvořil pip/setuptools (pip install …): ty se neopisují,
    # vzniknou znovu instalací balíčku. Zaznamená se jen jejich název.
    if [[ -n "${pipbin[$name]:-}" ]] || { is_text "$f" && grep -qE -- "-script\.pyw|removesuffix\('\.exe'\)|^__requires__ = |load_entry_point\(" "$f"; }; then
      say "PIP_SKIPPED=/usr/local/bin/$name" >>"$MANIFEST"; continue
    fi
    if is_text "$f"; then cp -p -- "$f" "$OUT/usr-local-bin/$name"; n=$((n+1))
    else say "BINARY_SKIPPED=/usr/local/bin/$name" >>"$MANIFEST"; fi
  done < <(find /usr/local/bin -maxdepth 1 -type f -readable -print0)
  say "  + /usr/local/bin ($n skriptů)"
fi

say "==> Fonty a obrázky"
copy_home .local/share/fonts
# Obrázky odkazované z configů a skriptů (tapeta zámku apod.), max. 50 MB složka.
mapfile -t imgs < <(grep -rhoE "(~|\\\$HOME|$HOME)/[^\"' ]+\.(png|jpe?g|webp)" "$OUT/home" "$OUT/usr-local-bin" 2>/dev/null |
                    sed -e "s|^~/|$HOME/|" -e "s|^\\\$HOME/|$HOME/|" | sort -u)
declare -A seen_dir=()
for img in "${imgs[@]}"; do
  dir="$(dirname "$img")"
  [[ -d "$dir" && "$dir" == "$HOME/"* ]] || continue
  [[ -n "${seen_dir[$dir]:-}" ]] && continue; seen_dir[$dir]=1
  size="$(du -sm "$dir" | cut -f1)"
  if ((size <= 50)); then copy_home "${dir#"$HOME/"}"
  elif [[ -f "$img" ]]; then copy_home "${img#"$HOME/"}"
  fi
done

say "==> Balíčky a služby"
if command -v pacman >/dev/null; then
  pacman -Qqen >"$OUT/balicky-pacman.txt"
  pacman -Qqem >"$OUT/balicky-aur.txt" || true
  say "  pacman: $(wc -l <"$OUT/balicky-pacman.txt"), AUR: $(wc -l <"$OUT/balicky-aur.txt")"
fi
systemctl --user list-unit-files --state=enabled --no-legend 2>/dev/null | awk '{print $1}' >"$OUT/systemd-user.txt" || true
systemctl list-unit-files --state=enabled --no-legend 2>/dev/null | awk '{print $1}' >"$OUT/systemd-system.txt" || true
[[ -f "$HOME/.local/libexec/dwm-island/island-client-search.py" ]] && say "HAS_SEARCH=1" >>"$MANIFEST"
[[ "$(getent passwd "$(id -un)" | cut -d: -f7)" == */zsh ]] && say "LOGIN_SHELL=zsh" >>"$MANIFEST"

say "==> Soubory, na které se configy a skripty odkazují"
# Malé soubory/složky v ~/.config (do 5 MB) se doberou automaticky; ostatní se jen vypíšou.
missing=0
declare -A seen_ref=()
while IFS= read -r p; do
  abs="${p/#\~/$HOME}"; abs="${abs/#\$HOME/$HOME}"; abs="${abs%/}"
  [[ "$abs" == "$HOME/"* && -e "$abs" ]] || continue
  rel="${abs#"$HOME/"}"
  [[ -n "${seen_ref[$rel]:-}" ]] && continue; seen_ref[$rel]=1
  [[ -e "$OUT/home/$rel" ]] && continue
  grep -qxF "BINARY_SKIPPED=~/$rel" "$MANIFEST" && continue
  case "$rel" in .local/bin/i3-island*|.local/libexec/i3-island/*|.local/libexec/dwm-island/*|.local/state*|.cache*|.config/i3-island/*|.local/share|.config/rclone*) continue ;; esac
  if [[ "$rel" == .config/* ]] && (( $(du -sk -- "$abs" | cut -f1) <= 5120 )); then
    copy_home "$rel"
    [[ -e "$OUT/home/$rel" ]] && continue
  fi
  say "NOT_COLLECTED=~/$rel" >>"$MANIFEST"; say "  ? ~/$rel"; missing=1
done < <(grep -rhoE "(~|\\\$HOME|$HOME)/[A-Za-z0-9._/@+-]+" "$OUT/home" "$OUT/usr-local-bin" 2>/dev/null | sed 's/[.,;:]$//' | sort -u)
((missing)) && say "  (? = používá se, ale nesebral jsem: data, velké složky nebo jiné projekty; potřebuješ-li je, přidej je jako argumenty)"

say "==> Kontrola hesel a tokenů"
# klíčové slovo s přiřazenou hodnotou (password = xyz…), nebo typický tvar tokenu/klíče
PATTERN="((password|passwd|heslo|secret|api[_-]?key|access[_-]?token|refresh_token|client_secret)[\"']?[[:space:]]*[:=][[:space:]]*[\"']?[^[:space:]\"'\$]{6,}|BEGIN [A-Z ]*PRIVATE KEY|ghp_[A-Za-z0-9]{20}|github_pat_|GOCSPX-|AIza[0-9A-Za-z_-]{30}|xox[bp]-)"
# dotfiles-povolene.txt: cesty (glob, relativně k dotfiles/), které jsi zkontroloval a jsou bezpečné
ALLOW="$HERE/dotfiles-povolene.txt"
allowed(){ local r="$1" g; [[ -f "$ALLOW" ]] || return 1
  while IFS= read -r g; do g="${g%%#*}"; g="${g%"${g##*[![:space:]]}"}"; [[ -n "$g" ]] || continue
    # shellcheck disable=SC2053
    [[ "$r" == $g ]] && return 0; done <"$ALLOW"; return 1; }
mapfile -t sus < <(grep -rIlE -i "$PATTERN" "$OUT" 2>/dev/null | grep -v -e '/balicky-' -e '/systemd-' -e '/MANIFEST.txt$' |
                   while IFS= read -r f; do allowed "${f#"$OUT/"}" || printf '%s\n' "$f"; done || true)
if ((${#sus[@]})); then
  for f in "${sus[@]}"; do
    rel="${f#"$OUT/"}"
    mkdir -p "$SUSPECT/$(dirname "$rel")"; mv -- "$f" "$SUSPECT/$rel"
  done
  warn "${#sus[@]} souborů vypadá, že obsahují heslo nebo token – přesunul jsem je do dotfiles-podezrele/ (mimo git):"
  for f in "${sus[@]}"; do warn "  ${f#"$OUT/"}"; done
  warn "Projdi je. Bezpečné cesty zapiš do dotfiles-povolene.txt (např. home/.config/qutebrowser/userscripts/*)"
  warn "a spusť skript znovu. Skutečná hesla přenes přes flashku."
fi


grep -qE '^/?dotfiles-podezrele/' "$HERE/.gitignore" 2>/dev/null || say "/dotfiles-podezrele/" >>"$HERE/.gitignore"
say ""
say "Hotovo: $(find "$OUT" -type f | wc -l) souborů v dotfiles/. Nic jsem necommitoval."
say "Projdi:  git -C \"$HERE\" status   a pak:  git add -A && git commit -m 'dotfiles' && git push"
