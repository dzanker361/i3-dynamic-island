# ranger color scheme: gruvbox-medium
# Vyvážené téma – tmavé pozadí, čitelné nápovědy, bez přehnané oranžové.
# Umísti do ~/.config/ranger/colorschemes/gruvbox-medium.py
# a nastav v rc.conf: set colorscheme gruvbox-medium

from ranger.gui.colorscheme import ColorScheme
from ranger.gui.color import (
    black, blue, cyan, green, magenta, red, white, yellow,
    default, RESET,
    bold, reverse, dim, NORMAL,
    default_colors,
)

# Gruvbox dark palette (256-color approximations)
BG      = 235   # #282828
BG1     = 237   # #3c3836
BG2     = 239   # #504945
BG3     = 241   # #665c54
BG4     = 243   # #7c6f64

FG      = 223   # #ebdbb2
FG1     = 250   # #d5c4a1
FG2     = 246   # #bdae93
FG3     = 244   # #a89984

GRAY    = 244   # #a89984

RED     = 167   # #cc241d  (dark red)
RED2    = 203   # #fb4934  (bright red)
GREEN   = 142   # #98971a  (dark green)
GREEN2  = 154   # #b8bb26  (bright green)
YELLOW  = 214   # #d79921  (dark yellow/gold)
YELLOW2 = 229   # #fabd2f  (bright yellow)
BLUE    = 109   # #458588  (dark blue)
BLUE2   = 109   # #83a598  (bright blue)
PURPLE  = 132   # #b16286  (dark purple)
PURPLE2 = 175   # #d3869b  (bright purple)
AQUA    = 108   # #689d6a  (dark aqua)
AQUA2   = 115   # #8ec07c  (bright aqua)
ORANGE  = 208   # #d65d0e  (dark orange) – použit minimálně
ORANGE2 = 214   # #fe8019  (bright orange)


class ColorScheme(ColorScheme):
    progress_bar_color = BLUE

    def use(self, context):
        fg, bg, attr = default, default, NORMAL

        if context.reset:
            return default_colors

        elif context.in_browser:
            fg = FG
            bg = BG

            if context.selected:
                attr = reverse
            if context.empty or context.error:
                fg = RED2
                attr |= bold
            if context.border:
                fg = BG3
            if context.media:
                if context.image:
                    fg = PURPLE2
                else:
                    fg = PURPLE
            if context.container:
                fg = YELLOW
                attr |= bold
            if context.directory:
                fg = BLUE2
                attr |= bold
            elif context.executable and not any((
                context.media, context.container,
                context.fifo, context.socket
            )):
                fg = GREEN2
                attr |= bold
            if context.socket:
                fg = ORANGE2
                attr |= bold
            if context.fifo or context.device:
                fg = YELLOW2
                if context.device:
                    attr |= bold
            if context.link:
                fg = AQUA2 if context.good else RED2
                attr |= bold
            if context.bad:
                fg = RED
            if context.tag_marker and not context.selected:
                attr |= bold
                fg = RED2
            if not context.selected and (context.cut or context.copied):
                fg = FG3
                bg = BG1
                attr |= dim
            if context.main_column:
                if context.selected:
                    attr |= bold
                if context.marked:
                    attr |= bold
                    fg = YELLOW2
            if context.badinfo:
                if attr & reverse:
                    bg = PURPLE
                else:
                    fg = PURPLE

            if context.inactive_pane:
                fg = FG3

        elif context.in_titlebar:
            fg = FG1
            bg = BG1
            attr |= bold

            if context.hostname:
                fg = AQUA2 if context.good else RED2
            elif context.directory:
                fg = YELLOW
            elif context.tab:
                fg = BG if context.good else FG3
                bg = AQUA2 if context.good else BG2
            elif context.link:
                fg = AQUA2

        elif context.in_statusbar:
            fg = FG1
            bg = BG1

            if context.permissions:
                if context.good:
                    fg = AQUA2
                elif context.bad:
                    fg = RED2
            if context.marked:
                fg = YELLOW2
                attr |= bold
            if context.message:
                if context.bad:
                    fg = RED2
                    attr |= bold
            if context.loaded:
                bg = self.progress_bar_color
                fg = BG
            if context.vcsinfo:
                fg = BLUE2
                attr &= ~bold
            if context.vcscommit:
                fg = YELLOW
                attr &= ~bold
            if context.vcsdate:
                fg = AQUA
                attr &= ~bold

        if context.text:
            if context.highlight:
                attr |= reverse

        if context.in_taskview:
            fg = FG
            bg = BG

            if context.title:
                fg = AQUA2
                attr |= bold
            if context.selected:
                attr |= reverse
            if context.really_bad:
                fg = RED2
                attr |= bold
            if context.after:
                fg = FG3

        # ── Nápovědy (hints při otevírání souborů) ──────────────────────
        # Světlé pozadí BG2 + žlutý text = výborná čitelnost
        if context.in_pager:
            fg = FG1
            bg = BG
            if context.loader:
                fg = AQUA2

        # hint klávesy
        if hasattr(context, 'in_hint') and context.in_hint:
            fg = YELLOW2
            bg = BG2
            attr |= bold

        return fg, bg, attr
