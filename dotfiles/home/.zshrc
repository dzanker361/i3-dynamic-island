# -----------------------------------------------------------
# XDG Base Dirs (nastavit dříve než cokoliv jiného)
# -----------------------------------------------------------
export XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME/.config}"
export XDG_CACHE_HOME="${XDG_CACHE_HOME:-$HOME/.cache}"
export XDG_STATE_HOME="${XDG_STATE_HOME:-$HOME/.local/state}"

mkdir -p "$XDG_CACHE_HOME/zsh" "$XDG_STATE_HOME/zsh" 2>/dev/null

# -----------------------------------------------------------
# PATH
# -----------------------------------------------------------
typeset -U path  # Automaticky zajistí unikátnost položek v PATH
path=(
    "$HOME/.local/bin"
    $path
)
export PATH

# -----------------------------------------------------------
# Oh My Zsh
# -----------------------------------------------------------
export ZSH="$HOME/.oh-my-zsh"
ZSH_THEME="robbyrussell"
plugins=(git)
# fzf-tab (doplňování Tab přes fzf) – načte se, jen když je nainstalovaný
[[ -d "$ZSH/custom/plugins/fzf-tab" ]] && plugins+=(fzf-tab)

# Zcompdump cache do XDG adresáře (před načtením OMZ)
export ZSH_COMPDUMP="${XDG_CACHE_HOME}/zsh/zcompdump-${HOST}-${ZSH_VERSION}"

source "$ZSH/oh-my-zsh.sh"

# -----------------------------------------------------------
# Editor & Systémové proměnné
# -----------------------------------------------------------
export EDITOR="nvim"
export VISUAL="nvim"
export BROWSER="firefox"
export ADW_DISABLE_PORTAL=1

# -----------------------------------------------------------
# Historie
# -----------------------------------------------------------
export HISTFILE="${XDG_STATE_HOME}/zsh/history"
export HISTSIZE=100000
export SAVEHIST=100000

setopt EXTENDED_HISTORY
setopt HIST_IGNORE_ALL_DUPS
setopt HIST_REDUCE_BLANKS
setopt HIST_IGNORE_SPACE
setopt SHARE_HISTORY       # historie se zapisuje hned po každém příkazu a sdílí mezi terminály
setopt HIST_FIND_NO_DUPS   # při hledání v historii nezobrazuje duplicity
setopt HIST_SAVE_NO_DUPS

# z your places
if [[ -f /usr/share/zsh/functions/Completion/Unix/_z ]]; then
    fpath=(/usr/share/zsh/functions/Completion/Unix $fpath)
fi

# -----------------------------------------------------------
# Environmantal
# -----------------------------------------------------------
[[ -f "$XDG_CONFIG_HOME/zsh/.env" ]] && source "$XDG_CONFIG_HOME/zsh/.env"

# Keybindings (základ řeší Oh My Zsh přes terminfo)
bindkey '^[^[[C' forward-word       # Alt+šipka doprava
bindkey '^[^[[D' backward-word      # Alt+šipka doleva
[[ -n "${terminfo[kich1]}" ]] && bindkey "${terminfo[kich1]}" overwrite-mode   # Insert

# -----------------------------------------------------------
# Aliases
# -----------------------------------------------------------
# bat & man
alias cat='bat --paging=never'
export MANPAGER="sh -c 'col -bx | bat -l man -p'"
alias help='tldr'

# eza
alias ls='eza -a --icons --group --header --group-directories-first'
alias l='eza -a --icons --group-directories-first'
alias ll='eza -la --icons --git --group --header --group-directories-first --octal-permissions --time-style=long-iso'
alias la='eza -la --icons --git --group --header --group-directories-first --time-style=long-iso'
alias lt='eza -a --tree --icons --level=2 --git --group-directories-first'
alias l.='eza -a -d --icons .*'
alias ldir='eza -a -D -1 --icons'
alias listdir='eza -a -D -1 > list'

# Systém
alias grep='grep --color=auto'
alias egrep='grep -E'
alias fgrep='grep -F'
alias sc='sudo chmod +x'
alias ..='cd ..'
alias pdw='pwd'
alias df='df -h'
alias ff='fastfetch -c neofetch'
alias convert='magick'
alias myt='mov-cli -s youtube'
alias logout='loginctl terminate-user $USER'
alias poweroff='shutdown +0'

# Pacman & Paru / Yay
alias sp='sudo pacman'
alias sps='sudo pacman -S'
alias spr='sudo pacman -R'
alias sprs='sudo pacman -Rs'
alias sprdd='sudo pacman -Rdd'
alias spqo='sudo pacman -Qo'
alias spsii='sudo pacman -Sii'
alias upd='sudo pacman -Syu'
alias updy='yay -Syu'

# Swallowing (i3 / dwm)
alias zathura='devour zathura'
alias feh='devour feh'
alias sxiv='devour sxiv'
alias mpv='devour mpv'

# Neovim
alias v='nvim'
alias sv='sudo -E nvim'

# Rychlé úpravy konfigurací
alias cdi='cd "$HOME/.config/i3" && nvim config; cd -'
alias cdr='cd "$HOME/.config/ranger" && nvim rc.conf; cd -'

# Synchronizace
alias ovb-pull='rclone copy "OVB Aktualne backup:_OVB/__Aktuálně" "$HOME/Dokumenty/_OVB/__Aktuálně" --create-empty-src-dirs --exclude "**/venv/**" --exclude "**/.venv/**"'
alias hermes-pull='hermes gateway stop; rclone copy "OVB Aktualne backup:_Hermes_sync" "$HOME/.hermes" --exclude ".env" --exclude "auth.json" --exclude "config.yaml" --exclude "gateway.sock" --exclude "*.pid"'

# kubernetes
alias kubectl="minikube kubectl --"
alias kubeget="minikube kubectl -- get po -A"

extract() {
    [[ -f "$1" ]] || { echo "'$1' není platný soubor"; return 1; }
    case "$1" in
        *.tar|*.tar.*|*.tgz|*.tbz2|*.txz|*.tzst) tar xf "$1" ;;
        *.zip)    unzip "$1"      ;;
        *.rar)    unrar x "$1"    ;;
        *.7z)     7z x "$1"       ;;
        *.gz)     gunzip "$1"     ;;
        *.bz2)    bunzip2 "$1"    ;;
        *.xz)     unxz "$1"       ;;
        *.zst)    unzstd "$1"     ;;
        *.lzma)   unlzma "$1"     ;;
        *.Z)      uncompress "$1" ;;
        *)        echo "'$1' nelze rozbalit"; return 1 ;;
    esac
}

depends() {
    local search="$1"
    pacman -Sii "$search" | awk -F': ' '/^Required By/ {print $2}' | tr -s ' ' '\n'
}

# -----------------------------------------------------------
# Pluginy a integrace
# -----------------------------------------------------------
# FZF – vyhledávání souborů přes fd, náhledy přes bat/eza, barvy gruvbox
# Skryté soubory se defaultně neprohledávají (to byla hlavní brzda) – v hledání je zapneš Alt+H.
# Další složky k ignorování si přidej do ~/.config/fd/ignore
_fd_excl=(--exclude .git --exclude node_modules --exclude .cache --exclude venv --exclude .venv --exclude __pycache__)
export FZF_DEFAULT_COMMAND="fd --type f ${_fd_excl[*]}"
export FZF_CTRL_T_COMMAND="fd --type f --max-depth 5 ${_fd_excl[*]}"
export FZF_ALT_C_COMMAND="fd --type d --max-depth 5 ${_fd_excl[*]}"
export FZF_DEFAULT_OPTS="--height 60% --layout=reverse --border --info=inline
  --bind 'ctrl-/:toggle-preview'
  --color=bg+:#3c3836,fg+:#ebdbb2,hl:#fabd2f,hl+:#fabd2f,info:#83a598
  --color=pointer:#fb4934,marker:#b8bb26,prompt:#83a598,spinner:#8ec07c,header:#928374"
export FZF_CTRL_T_OPTS="--preview '[[ -d {} ]] && eza --tree --level=2 --icons --color=always {} || bat --color=always --style=numbers --line-range :300 {}'"
export FZF_ALT_C_OPTS="--preview 'eza --tree --level=2 --icons --color=always {}'"
export FZF_CTRL_R_OPTS="--preview 'echo {}' --preview-window down:3:wrap:hidden"

# fzf-tab – nastavení náhledů při doplňování tabulátorem (< > přepíná skupiny)
zstyle ':completion:*' menu no
zstyle ':completion:*:descriptions' format '[%d]'
zstyle ':completion:*' list-colors ${(s.:.)LS_COLORS}
zstyle ':completion:*:git-checkout:*' sort false
zstyle ':fzf-tab:*' use-fzf-default-opts yes
zstyle ':fzf-tab:*' switch-group '<' '>'
zstyle ':fzf-tab:complete:(cd|z|ls|l|ll|la|lt|eza):*' fzf-preview 'eza -1 -a --icons --color=always $realpath'
zstyle ':fzf-tab:complete:(nvim|v|sv|cat|bat|less|cp|mv|rm|fopen|zathura|mpv|sxiv|feh):*' fzf-preview \
    '[[ -d $realpath ]] && eza --tree --level=2 --icons --color=always $realpath || bat --color=always --style=numbers --line-range :200 $realpath 2>/dev/null || file -b $realpath'
zstyle ':fzf-tab:complete:(kill|ps):argument-rest' fzf-preview \
    '[[ $group == "[process ID]" ]] && ps --pid=$word -o cmd --no-headers -w -w'
zstyle ':fzf-tab:complete:(kill|ps):argument-rest' fzf-flags --preview-window=down:3:wrap
zstyle ':fzf-tab:complete:systemctl-*:*' fzf-preview 'SYSTEMD_COLORS=1 systemctl status $word'
zstyle ':fzf-tab:complete:(pacman|sp|sps|spr|sprs|spsii|yay):*' fzf-preview 'pacman -Si $word 2>/dev/null || pacman -Qi $word 2>/dev/null'
zstyle ':fzf-tab:complete:git-(add|diff|restore):*' fzf-preview 'git diff --color=always $word'
zstyle ':fzf-tab:complete:git-(checkout|switch):*' fzf-preview 'git log --oneline --graph --color=always -20 $word'

# ** + Tab (např. nvim **<Tab>, cd **<Tab>) bude používat fd
_fzf_compgen_path() { fd ${_fd_excl[@]} --follow . "$1" }
_fzf_compgen_dir()  { fd --type d ${_fd_excl[@]} --follow . "$1" }

[[ -f /usr/share/fzf/key-bindings.zsh ]] && source /usr/share/fzf/key-bindings.zsh
[[ -f /usr/share/fzf/completion.zsh ]]   && source /usr/share/fzf/completion.zsh

# _ftype – zařadí soubor: pdf / archive / image / media / office / text / other
_ftype() {
    case "${1:l}" in
        *.pdf|*.epub|*.djvu|*.cbz|*.cbr|*.ps)                                              echo pdf ;;
        *.tar|*.tar.*|*.tgz|*.tbz2|*.txz|*.tzst|*.zip|*.rar|*.7z|*.gz|*.bz2|*.xz|*.zst|*.lzma) echo archive ;;
        *.png|*.jpg|*.jpeg|*.gif|*.webp|*.bmp|*.svg|*.tif|*.tiff)                          echo image ;;
        *.mp4|*.mkv|*.webm|*.avi|*.mov|*.mp3|*.flac|*.ogg|*.opus|*.wav|*.m4a)              echo media ;;
        *.doc|*.docx|*.odt|*.xls|*.xlsx|*.ods|*.ppt|*.pptx|*.odp|*.html|*.htm)             echo office ;;
        *)  # vše textové (skripty, python, configy, prázdné soubory…) → text
            if [[ ! -s "$1" || "$(file -b --mime-encoding -- "$1")" != binary ]]; then
                echo text
            else
                echo other
            fi ;;
    esac
}

# fopen – otevře soubor(y) podle typu; víc textových souborů otevře najednou v nvim (taby)
fopen() {
    (( $# )) || { echo "Použití: fopen <soubor>..."; return 1; }
    local f
    local -a texts
    for f in "$@"; do
        [[ -e "$f" ]] || { echo "✘ Soubor neexistuje: $f"; continue; }
        if [[ -d "$f" ]]; then builtin cd -- "$f"; continue; fi
        case "$(_ftype "$f")" in
            text)    texts+=("$f") ;;
            pdf)     zathura "$f" ;;
            image)   sxiv "$f" ;;
            media)   mpv "$f" ;;
            archive)
                read -q "?Rozbalit ${f:t} do ${f:h}? [y/N] " || { echo; continue; }
                echo
                ( builtin cd -- "${f:h}" && extract "${f:t}" ) && echo "✔ Rozbaleno do ${f:h}" ;;
            *)       xdg-open "$f" >/dev/null 2>&1 &! ;;
        esac
    done
    (( $#texts )) && nvim -p -- "${texts[@]}"
}

# Společný výběr souborů (Ctrl+T, Ctrl+O, fo, fr) – navigaci a náhledy obstarává ~/.local/bin/fzf-fm
_fpick_header='Enter: otevřít / vejít · Backspace (prázdné) nebo Alt-←: o složku výš · Alt-→: do složky · Tab: označit
Ctrl-F: hledat v podsložkách · Alt-H: skryté · Alt-G: domů · Ctrl-Y: vložit cestu · Ctrl-D: jít sem · Ctrl-E: yazi'
_fpick_binds=(
    --bind 'enter:transform:fzf-fm enter {}'
    --bind 'alt-right:transform:fzf-fm right {}'
    --bind 'alt-left:transform:fzf-fm up'
    --bind 'bspace:transform:fzf-fm bspace'
    --bind 'alt-h:transform:fzf-fm toggle hidden'
    --bind 'ctrl-f:transform:fzf-fm toggle deep'
    --bind 'alt-g:transform:fzf-fm home'
    --bind 'focus:transform:fzf-fm focus {}'
    --preview 'fzf-fm preview {}'
    --preview-window 'right:55%:hidden'
)

# Náhledy obrázků přes ueberzugpp (skutečný obrázek i v alacritty); bez něj se použije chafa
_fimg_start() {
    local sock
    _fimg_opts=()
    if sock="$(fzf-fm ueb-start 2>/dev/null)"; then
        export FM_UEB_SOCKET="$sock"
        _fimg_opts=(--height=100%)   # celá obrazovka, aby obrázek seděl přesně v náhledu
    fi
}
_fimg_stop() {
    [[ -n "$FM_UEB_SOCKET" ]] && fzf-fm ueb-stop "$FM_UEB_SOCKET"
    unset FM_UEB_SOCKET
}

# _fpick [složka] – terminálový správce souborů; vypíše stisknutou klávesu a absolutní cesty vybraných položek
_fpick() {
    command -v fzf-fm &>/dev/null || { echo "✘ Chybí ~/.local/bin/fzf-fm" >&2; return 1; }
    local S out dir i
    local -a items
    S="$(mktemp -d "${TMPDIR:-/tmp}/fzf-fm.XXXXXX")" || return 1
    print -r -- "${${1:-.}:A}" > "$S/dir"
    export FM_STATE="$S"
    _fimg_start
    out=$(fzf-fm list |
        fzf --ansi --multi --expect=ctrl-y,ctrl-d,ctrl-e "${_fimg_opts[@]}" \
            --prompt "$(fzf-fm prompt)" --header "$_fpick_header" "${_fpick_binds[@]}")
    _fimg_stop
    dir="$(<"$S/dir")"
    [[ -n "$S" && -d "$S" ]] && rm -rf -- "$S"
    unset FM_STATE
    [[ "$out" == *$'\n'* ]] || return 1
    print -r -- "${out%%$'\n'*}"
    items=("${(@f)${out#*$'\n'}}")
    for i in "${items[@]}"; do
        [[ -z "$i" || "$i" == ../ ]] && continue
        print -r -- "${dir%/}/${i%/}"
    done
}

# _fparse <výstup fzf> – do REPLY dá stisknutou klávesu, do reply vybrané soubory
_fparse() {
    reply=()
    [[ "$1" == *$'\n'* ]] || return 1
    REPLY="${1%%$'\n'*}"
    reply=("${(@f)${1#*$'\n'}}")
    reply=(${reply:#})
    (( $#reply ))
}

# _fact <klávesa> <soubory…> – Enter otevře, Ctrl-D skočí do složky souboru, Ctrl-E otevře yazi na souboru
_fact() {
    local key="$1"; shift
    case "$key" in
        ctrl-d) if [[ -d "$1" ]]; then builtin cd -- "$1"; else builtin cd -- "${1:h}"; fi ;;
        ctrl-e) y "$1" ;;
        *)      fopen "$@" ;;
    esac
}

# fo [složka] – hledání souborů jako příkaz (Ctrl-Y vypíše cesty)
fo() {
    _fparse "$(_fpick "${1:-.}")" || return
    [[ "$REPLY" == ctrl-y ]] && { print -rl -- "${reply[@]}"; return }
    _fact "$REPLY" "${reply[@]}"
}

# fr – naposledy otevřené soubory v nvim
fr() {
    local -a files
    files=(${(f)"$(nvim -u NONE --headless \
        -c 'lua for _, f in ipairs(vim.v.oldfiles) do if vim.fn.filereadable(f) == 1 then io.write(f .. "\n") end end' \
        -c 'qa!' 2>/dev/null)"})
    (( $#files )) || { echo "Žádné nedávno otevřené soubory."; return 1; }
    local out
    _fimg_start
    out="$(print -rl -- "${files[@]}" |
        fzf --multi --no-sort --expect=ctrl-y,ctrl-d,ctrl-e "${_fimg_opts[@]}" \
            --header 'Enter: otevřít · Tab: označit · Ctrl-Y: vložit cestu · Ctrl-D: jít do složky · Ctrl-E: yazi' \
            --bind 'focus:transform:fzf-fm focus {}' \
            --preview 'fzf-fm preview {}' --preview-window 'right:55%:hidden')"
    _fimg_stop
    _fparse "$out" || return
    [[ "$REPLY" == ctrl-y ]] && { print -rl -- "${reply[@]}"; return }
    _fact "$REPLY" "${reply[@]}"
}

# Ctrl+T / Ctrl+O – vyhledávání souborů přímo z příkazové řádky
_fo_widget() {
    if _fparse "$(_fpick .)"; then
        if [[ "$REPLY" == ctrl-y ]]; then
            LBUFFER+="${(j: :)${(q)reply[@]#$PWD/}} "
        else
            zle -I
            _fact "$REPLY" "${reply[@]}" </dev/tty
            local fn
            for fn in $precmd_functions; do "$fn"; done   # obnoví prompt po změně složky
        fi
    fi
    zle reset-prompt
}
zle -N _fo_widget
bindkey '^T' _fo_widget
bindkey '^O' _fo_widget

# rgf – hledej text v obsahu souborů, otevře nvim přímo na řádku
rgf() {
    [[ -n "$1" ]] || { echo "Použití: rgf <text> [složka]"; return 1; }
    local sel
    sel=$(rg --line-number --no-heading --color=always --smart-case "$1" "${2:-.}" |
        fzf --ansi --delimiter : \
            --preview 'bat --color=always --style=numbers --highlight-line {2} {1}' \
            --preview-window '+{2}/2') || return
    "${EDITOR:-nvim}" "${sel%%:*}" +"$(cut -d: -f2 <<<"$sel")"
}

# fcd – skoč do libovolné podsložky (i hluboko), s náhledem stromu
fcd() {
    local d
    d=$(fd --type d ${_fd_excl[@]} . "${1:-.}" |
        fzf --preview 'eza --tree --level=2 --icons --color=always {}') && cd "$d"
}

# y – rychlý správce souborů yazi; po zavření zůstaneš ve složce, kde jsi skončil
y() {
    local tmp cwd
    tmp="$(mktemp -t yazi-cwd.XXXXXX)"
    yazi "$@" --cwd-file="$tmp"
    IFS= read -r -d '' cwd < "$tmp"
    [[ -n "$cwd" && "$cwd" != "$PWD" ]] && builtin cd -- "$cwd"
    rm -f -- "$tmp"
}

# -----------------------------------------------------------
# fzf nástroje: balíčky, procesy, git
# -----------------------------------------------------------
# fpac [hledaný text] – vyhledá a nainstaluje balíčky z repozitářů (Tab označí víc)
fpac() {
    local -a pk
    pk=(${(f)"$(pacman -Slq | sort -u |
        fzf --multi --query="$1" --header 'Tab: označit víc · Enter: nainstalovat' \
            --preview 'pacman -Si {}' --preview-window 'right:60%:wrap')"})
    (( $#pk )) && sudo pacman -S --needed -- "${pk[@]}"
}

# fyay [hledaný text] – totéž pro AUR
fyay() {
    command -v yay &>/dev/null || { echo "✘ yay není nainstalovaný"; return 1; }
    local -a pk
    pk=(${(f)"$(yay -Sl --aur 2>/dev/null | awk '{print $2}' |
        fzf --multi --query="$1" --header 'Tab: označit víc · Enter: nainstalovat z AUR' \
            --preview 'yay -Si --aur {}' --preview-window 'right:60%:wrap')"})
    (( $#pk )) && yay -S --needed -- "${pk[@]}"
}

# fpacr – vybere a odinstaluje ručně nainstalované balíčky (pacman -Rs)
fpacr() {
    local -a pk
    pk=(${(f)"$(pacman -Qqe |
        fzf --multi --query="$1" --header 'Tab: označit víc · Enter: odinstalovat (pacman -Rs)' \
            --preview 'pacman -Qi {}' --preview-window 'right:60%:wrap')"})
    (( $#pk )) && sudo pacman -Rs -- "${pk[@]}"
}

# fkill [signál] – vybere a ukončí procesy (fkill KILL = natvrdo)
fkill() {
    local -a pids
    pids=(${(f)"$(ps -u "$USER" -o pid=,%cpu=,%mem=,args= --sort=-%cpu |
        fzf --multi --header "Tab: označit víc · Enter: ukončit (signál ${1:-TERM})" \
            --preview 'ps -o pid,ppid,etime,%cpu,%mem,args -ww -p {1}' --preview-window 'down:4:wrap' |
        awk '{print $1}')"})
    (( $#pids )) && kill -s "${1:-TERM}" -- "${pids[@]}" && echo "✔ Ukončeno: ${pids[*]}"
}

# fgl – procházení git logu s náhledem změn (Enter: celý commit, Ctrl-Y: zkopíruje hash)
fgl() {
    git rev-parse --git-dir &>/dev/null || { echo "✘ Nejsi v git repozitáři"; return 1; }
    git log --color=always --date=short \
        --format='%C(yellow)%h%C(reset) %C(green)%ad%C(reset) %s %C(blue)(%an)%C(reset)' "$@" |
        fzf --ansi --no-sort \
            --header 'Enter: celý commit · Ctrl-Y: kopírovat hash · Esc: konec' \
            --preview 'git show --color=always --stat --patch {1}' --preview-window 'right:60%' \
            --bind 'enter:execute(git show --color=always {1} | less -R)' \
            --bind 'ctrl-y:execute-silent(printf %s {1} | xclip -selection clipboard)+abort'
}

# fgb – přepnutí větve výběrem (i vzdálené, seřazené podle posledního commitu)
fgb() {
    git rev-parse --git-dir &>/dev/null || { echo "✘ Nejsi v git repozitáři"; return 1; }
    local b
    b=$(git for-each-ref --sort=-committerdate --format='%(refname:lstrip=2)' refs/heads refs/remotes |
        grep -v '/HEAD$' |
        fzf --header 'Enter: přepnout na větev' \
            --preview 'git log --oneline --graph --color=always -20 {}') || return
    if git show-ref --verify --quiet "refs/remotes/$b"; then
        git switch "${b#*/}"
    else
        git switch "$b"
    fi
}

# Zoxide
command -v zoxide &>/dev/null && eval "$(zoxide init zsh)"

# Autosuggestions
ZSH_AUTOSUGGEST_STRATEGY=(history)   # strategie 'completion' zpomalovala psaní
if [[ -f /usr/share/zsh/plugins/zsh-autosuggestions/zsh-autosuggestions.zsh ]]; then
    source /usr/share/zsh/plugins/zsh-autosuggestions/zsh-autosuggestions.zsh
else
    print -u2 "zsh-autosuggestions není nainstalovaný"
fi

# Syntax highlighting (musí být na úplném konci)
ZSH_HIGHLIGHT_HIGHLIGHTERS=(main brackets)
ZSH_HIGHLIGHT_MAXLENGTH=300
if [[ -f /usr/share/zsh/plugins/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh ]]; then
    source /usr/share/zsh/plugins/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh
    ZSH_HIGHLIGHT_STYLES[single-quoted-argument-unclosed]='fg=red,bold'
    ZSH_HIGHLIGHT_STYLES[double-quoted-argument-unclosed]='fg=red,bold'
else
    print -u2 "zsh-syntax-highlighting není nainstalovaný"
fi
