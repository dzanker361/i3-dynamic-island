#!/usr/bin/env bash
# i3 Dynamic Island – instalátor (od 1.0.22)
#
#  * zdrojáky mají domov v ~/.config/i3-dynamic-island (lokální git s historií);
#    tvoje úpravy tam se při další instalaci 3cestně sloučí s novou verzí,
#  * google-calendar.py a island-client-search.py se slučují s nainstalovanými
#    kopiemi, takže ruční úpravy zůstanou,
#  * sestavení, testy, zálohu a restart Islandu dělá install-arch.sh,
#  * při konfliktu se nic nezmění; soubory se značkami jsou ve složce konflikty/.
#
# Použití: bash install.sh [--zkouska] [--no-autostart] [--no-start]
set -Eeuo pipefail

SRC="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
VERSION="$(cat "$SRC/VERSION")"
PROJ="${I3_ISLAND_PROJECT:-$HOME/.config/i3-dynamic-island}"
LIB="$HOME/.local/libexec/i3-island"
SEARCH_DIR="$HOME/.local/libexec/dwm-island"     # tam vyhledávač na notebooku leží
CONFDIR="${XDG_CONFIG_HOME:-$HOME/.config}/i3-island"
DRY=0 PASS=()
for arg in "$@"; do
  case "$arg" in
    --zkouska|--dry-run) DRY=1 ;;
    --no-autostart|--no-start) PASS+=("$arg") ;;
    *) echo "Neznámý přepínač: $arg" >&2; exit 2 ;;
  esac
done
say(){ printf '%s\n' "$*"; }
die(){ printf 'CHYBA: %s\n' "$*" >&2; exit 1; }
for cmd in git make cc python3 readelf cmp sha256sum; do
  command -v "$cmd" >/dev/null || die "chybí příkaz $cmd. Nic jsem nezměnil."
done
say "i3 Dynamic Island $VERSION · projekt: $PROJ"

STAGE="$(mktemp -d)"
trap 'rm -rf -- "$STAGE"' EXIT
TREE="$STAGE/tree"
mkdir -p "$TREE"
# Package files except release scaffolding.
# .git/.github: instalace přímo z klonu repozitáře (git clone) – jeho historie do projektu nepatří.
(cd "$SRC" && tar --exclude=./.git --exclude=./.github --exclude=./base --exclude=./konflikty --exclude='./__pycache__' \
   --exclude='./tests/__pycache__' -cf - .) | (cd "$TREE" && tar -xf -)
chmod -R u+w "$TREE"

CHANGED=() CONFLICTS=()
is_known_pristine(){ # $1 soubor, $2 jméno: nezměněná starší verze z base/KNOWN.sha256
  local sum; sum="$(sha256sum "$1" | cut -d' ' -f1)"
  [[ -f "$SRC/base/KNOWN.sha256" ]] && awk -v s="$sum" -v n="$2" '$1==s && $2==n {f=1} END {exit !f}' "$SRC/base/KNOWN.sha256"
}
merge_one(){ # $1 jméno, $2 tvoje verze, $3 základ (může chybět), $4 nová, $5 výstup
  local f="$1" cur="$2" base="$3" new="$4" out="$5"
  if [[ ! -f "$cur" ]]; then cp -- "$new" "$out"; return; fi
  if cmp -s "$cur" "$new"; then cp -- "$cur" "$out"; return; fi
  if { [[ -f "$base" ]] && cmp -s "$cur" "$base"; } || is_known_pristine "$cur" "$(basename "$f")"; then
    cp -- "$new" "$out"; CHANGED+=("$f"); return
  fi
  if [[ ! -f "$base" ]]; then CONFLICTS+=("$f"); cp -- "$cur" "$out"; return; fi
  cp -- "$cur" "$out"
  if git merge-file -L "tvoje verze" -L "předchozí verze" -L "verze $VERSION" "$out" "$base" "$new"; then
    CHANGED+=("$f (sloučeno s tvými úpravami)")
  else
    CONFLICTS+=("$f")
  fi
}

# 1. Tvoje úpravy v projektu (pokud už existuje) → do stromu k sestavení.
if [[ -d "$PROJ/.git" ]]; then
  while IFS= read -r f; do
    [[ -f "$PROJ/$f" && -f "$TREE/$f" ]] || continue
    case "$f" in *.wav|*.png) continue ;; esac
    # Základ = soubor z předchozí verze. Když v base/project chybí, soubor se od
    # minulé verze nezměnil, takže tvoje případná úprava v projektu prostě zůstane.
    pbase="$SRC/base/project/$f"; [[ -f "$pbase" ]] || pbase="$SRC/$f"
    merge_one "$f" "$PROJ/$f" "$pbase" "$SRC/$f" "$TREE/$f.merged" && \
      mv -f -- "$TREE/$f.merged" "$TREE/$f"
  done < <(cd "$SRC" && find . -type f ! -path './.git/*' ! -path './.github/*' ! -path './base/*' ! -path './konflikty/*' ! -name '*.pyc' | sed 's|^\./||')
fi
# 2. Nainstalované skripty, které můžeš upravovat přímo.
merge_one google-calendar.py "$LIB/google-calendar.py" "$SRC/base/google-calendar.py" \
  "$TREE/google-calendar.py" "$STAGE/google-calendar.py"
cp -- "$STAGE/google-calendar.py" "$TREE/google-calendar.py"
merge_one island-client-search.py "$SEARCH_DIR/island-client-search.py" \
  "$SRC/base/island-client-search.py" "$TREE/island-client-search.py" "$STAGE/island-client-search.py"

if ((${#CONFLICTS[@]})); then
  mkdir -p "$SRC/konflikty"
  for f in "${CONFLICTS[@]}"; do
    name="$(basename "$f")"
    if [[ -f "$STAGE/$name" ]]; then cp -- "$STAGE/$name" "$SRC/konflikty/$name"; else cp -- "$TREE/$f" "$SRC/konflikty/$name"; fi
  done
  say ""
  say "Konflikt: tvoje úpravy se překrývají s novou verzí v: ${CONFLICTS[*]}"
  say "Nic jsem nezměnil. Soubory jsou v $SRC/konflikty/ – pošli je k ručnímu sloučení."
  exit 1
fi
for f in google-calendar.py island-client-search.py; do
  python3 -I -c 'import ast,sys; ast.parse(open(sys.argv[1],encoding="utf-8").read())' "$STAGE/$f" ||
    die "$f po sloučení není platný Python. Nic jsem nezměnil."
done

if ((DRY)); then
  say "Sestavuji a testuji nanečisto…"
  (cd "$TREE" && make -B -j2 all >"$STAGE/build.log" 2>&1 && make test >"$STAGE/test.log" 2>&1) ||
    { tail -25 "$STAGE/build.log" "$STAGE/test.log" 2>/dev/null >&2; die "sestavení nebo testy selhaly. Nic jsem nezměnil."; }
  readelf -d "$TREE/i3-island" | grep -q 'libXft\.so' || die "i3-island by byl bez Xft (fonty). Nic jsem nezměnil."
  say ""
  say "Zkouška v pořádku: sloučení, sestavení i testy prošly."
  say "Aktualizovaly by se nainstalované skripty: ${CHANGED[*]:-žádné}. Nic jsem nezměnil."
  exit 0
fi

# 3. Sestavení, testy, záloha a instalace programů (install-arch.sh → install-local.sh).
I3_ISLAND_ARCH_WRAPPER=1 bash "$TREE/install-arch.sh" "${PASS[@]}"

# 4. Vyhledávač Mod+Shift+E (instaluje se jen tam, kde už je).
if [[ -f "$SEARCH_DIR/island-client-search.py" ]] && ! cmp -s "$STAGE/island-client-search.py" "$SEARCH_DIR/island-client-search.py"; then
  BACK="$(ls -1dt "$HOME/.local/state/i3-island/backups"/*/ 2>/dev/null | head -1)"
  [[ -n "$BACK" ]] && cp -a -- "$SEARCH_DIR/island-client-search.py" "${BACK%/}/island-client-search.py"
  install -m755 "$STAGE/island-client-search.py" "$SEARCH_DIR/island-client-search.py"
  say "Vyhledávač aktualizován: $SEARCH_DIR/island-client-search.py"
fi

# 5. Nastavení (existující soubory se nepřepisují).
mkdir -p "$CONFDIR"
for conf in timer kalendar vzhled; do
  install -m644 "$TREE/$conf.conf.example" "$CONFDIR/$conf.conf.example"
  if [[ ! -f "$CONFDIR/$conf.conf" ]]; then
    install -m644 "$TREE/$conf.conf.example" "$CONFDIR/$conf.conf"
    say "Vytvořeno nastavení: $CONFDIR/$conf.conf"
  fi
done

# 6. Zdrojáky do projektu s git historií.
git_c(){
  local name email
  name="$(git -C "$PROJ" config user.name || true)"; email="$(git -C "$PROJ" config user.email || true)"
  git -C "$PROJ" -c user.name="${name:-i3-island}" -c user.email="${email:-i3-island@localhost}" \
    commit -q --no-verify -m "$1"
}
mkdir -p "$PROJ"
[[ -d "$PROJ/.git" ]] || git -C "$PROJ" init -q
(cd "$TREE" && tar --exclude=./i3-island --exclude=./i3-helper --exclude=./quick-notes-x11 \
   --exclude='./__pycache__' --exclude='./tests/__pycache__' -cf - .) | (cd "$PROJ" && tar -xf -)
install -m755 "$STAGE/island-client-search.py" "$PROJ/island-client-search.py"
printf '%s\n' '/i3-island' '/i3-helper' '/quick-notes-x11' '__pycache__/' '*.o' >"$PROJ/.gitignore"
git -C "$PROJ" add -A
git -C "$PROJ" diff --cached --quiet || git_c "i3 Island $VERSION"
git -C "$PROJ" tag -f "i3-island-v$VERSION" >/dev/null
say ""
say "Hotovo: i3 Island $VERSION. Historie: git -C $PROJ log --oneline"
say "Restart jen Islandu:      bash $PROJ/restart-live.sh"
say "Návrat k předchozí verzi: bash $PROJ/restore-backup.sh"
