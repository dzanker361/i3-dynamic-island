#!/usr/bin/env bash
# i3 Dynamic Island – přenos osobních dat mezi počítači.
#
#   Na starém počítači:  bash prenos-dat.sh zabal [soubor.tar.gz] [--vcetne-rclone]
#   Na novém notebooku:  bash prenos-dat.sh rozbal soubor.tar.gz
#                        (nebo: bash novy-notebook.sh --data soubor.tar.gz)
#
# Co se přenáší (jen to, co na starém počítači existuje):
#   ~/.config/i3-island/                 timer.conf, kalendar.conf, Google OAuth klient a výběr kalendářů
#   ~/.local/state/i3-island/            evidence časovače, CSV, poznámky, Google token (bez záloh a logu)
#   ~/.local/share/i3-island/            vlastní zvuk časovače
#   ~/.local/share/island-client-search/ zašifrovaný seznam klientských složek
#   ~/.config/rclone/rclone.conf         jen s --vcetne-rclone (obsahuje přístup ke Google Disku)
#
# Archiv obsahuje přihlašovací tokeny: nikdy ho nedávej do gitu ani na GitHub.
# Rozbalení nikdy nepřepíše existující soubor na novém počítači.
set -Eeuo pipefail

die(){ printf 'CHYBA: %s\n' "$*" >&2; exit 1; }
say(){ printf '%s\n' "$*"; }
usage(){ sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; }

[[ ${EUID:-$(id -u)} -ne 0 ]] || die "Nespouštěj jako root; data patří do tvého domovského adresáře."
[[ -n "${HOME:-}" && -d "$HOME" ]] || die "Chybí HOME."

PATHS=(
  .config/i3-island
  .local/state/i3-island
  .local/share/i3-island
  .local/share/island-client-search
)
RCLONE=.config/rclone/rclone.conf

zabal(){
  local out="" with_rclone=0 arg
  for arg in "$@"; do
    case "$arg" in
      --vcetne-rclone) with_rclone=1 ;;
      -*) die "Neznámý přepínač: $arg" ;;
      *) [[ -z "$out" ]] || die "Zadej jen jeden výstupní soubor."; out="$arg" ;;
    esac
  done
  [[ -n "$out" ]] || out="$PWD/i3-island-data-$(hostname 2>/dev/null || echo pc)-$(date +%Y%m%d-%H%M).tar.gz"
  [[ ! -e "$out" ]] || die "Soubor $out už existuje."
  local list=() p
  for p in "${PATHS[@]}"; do [[ -e "$HOME/$p" ]] && list+=("$p"); done
  if ((with_rclone)); then
    if [[ -f "$HOME/$RCLONE" ]]; then list+=("$RCLONE"); else say "Upozornění: $HOME/$RCLONE neexistuje, přeskakuji."; fi
  fi
  ((${#list[@]})) || die "Nenašel jsem žádná data Islandu k přenesení."
  (umask 077
   tar -C "$HOME" -czf "$out" \
     --exclude='.local/state/i3-island/backups' \
     --exclude='.local/state/i3-island/island-live.log' \
     --exclude='*.tmp.*' \
     -- "${list[@]}")
  chmod 600 "$out"
  say "Hotovo: $out"
  say "Obsahuje: ${list[*]}"
  say "Archiv obsahuje přihlašovací tokeny – přenes ho na flashce nebo přes scp, ne přes GitHub."
}

rozbal(){
  (($# == 1)) || die "Použití: bash prenos-dat.sh rozbal soubor.tar.gz"
  local arch="$1" name ok p
  [[ -f "$arch" ]] || die "Archiv $arch neexistuje."
  # Bezpečnost: povol jen známé cesty, žádné absolutní cesty, '..' ani odkazy.
  while IFS= read -r name; do
    name="${name#./}"
    [[ -n "$name" ]] || continue
    [[ "$name" != /* && "/$name/" != */../* ]] || die "Archiv obsahuje nepovolenou cestu: $name"
    ok=0
    for p in "${PATHS[@]}" "$RCLONE"; do
      # přesná shoda, obsah povolené složky, nebo nadřazená složka (končí '/')
      [[ "$name" == "$p" || "$name" == "$p/"* || ( "$name" == */ && "$p/" == "$name"* ) ]] && { ok=1; break; }
    done
    ((ok)) || die "Archiv obsahuje neočekávaný soubor: $name. Nic jsem nerozbalil."
  done < <(tar -tzf "$arch")
  if tar -tvzf "$arch" | grep -q '^[lh]'; then
    die "Archiv obsahuje odkazy (symlinky). Nic jsem nerozbalil."
  fi
  local before after
  before="$(mktemp)"; after="$(mktemp)"
  trap 'rm -f -- "$before" "$after"' RETURN
  (cd "$HOME" && find "${PATHS[@]}" "$RCLONE" -type f 2>/dev/null | sort) >"$before" || true
  (umask 077; tar -C "$HOME" -xzf "$arch" --skip-old-files --no-same-owner)
  (cd "$HOME" && find "${PATHS[@]}" "$RCLONE" -type f 2>/dev/null | sort) >"$after" || true
  local added skipped
  added="$(comm -13 "$before" "$after" | wc -l)"
  skipped="$(tar -tzf "$arch" | grep -v '/$' | sed 's|^\./||' | sort | comm -12 - "$before" | wc -l)"
  [[ -f "$HOME/$RCLONE" ]] && chmod 600 "$HOME/$RCLONE"
  say "Data rozbalena do $HOME: nových souborů $added, ponecháno existujících $skipped."
  ((skipped == 0)) || say "Existující soubory jsem nepřepsal. Pokud chceš data ze starého počítače, nejdřív je smaž a spusť rozbalení znovu."
}

case "${1:-}" in
  zabal) shift; zabal "$@" ;;
  rozbal) shift; rozbal "$@" ;;
  -h|--help|"") usage ;;
  *) usage >&2; exit 2 ;;
esac
