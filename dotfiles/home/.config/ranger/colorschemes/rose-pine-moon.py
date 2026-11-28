# ranger color scheme: rose-pine-moon
from ranger.gui.colorscheme import ColorScheme
from ranger.gui.color import default, RESET, bold, reverse, dim, NORMAL, default_colors

BG      = 235
BG1     = 236
BG2     = 237
BG3     = 238
FG      = 189
FG1     = 182
FG2     = 139
FG3     = 96
RED     = 211
GREEN2  = 73
YELLOW  = 222
YELLOW2 = 229
BLUE    = 116
BLUE2   = 152
PURPLE  = 183
PURPLE2 = 219
AQUA    = 174
AQUA2   = 210
ORANGE2 = 222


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
                fg = RED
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
                fg = AQUA2 if context.good else RED
                attr |= bold
            if context.bad:
                fg = RED
            if context.tag_marker and not context.selected:
                attr |= bold
                fg = RED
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
                fg = AQUA2 if context.good else RED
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
                    fg = RED
            if context.marked:
                fg = YELLOW2
                attr |= bold
            if context.message:
                if context.bad:
                    fg = RED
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
                fg = RED
                attr |= bold
            if context.after:
                fg = FG3

        if context.in_pager:
            fg = FG1
            bg = BG
            if context.loader:
                fg = AQUA2

        if hasattr(context, 'in_hint') and context.in_hint:
            fg = YELLOW2
            bg = BG2
            attr |= bold

        return fg, bg, attr
