# Gruvbox Light colorscheme for Ranger
# Inspired by https://github.com/alfunx/ranger-colorschemes
#
# V gruvbox light paletě:
#   yellow  = oranžová (#d65d0e / bright orange)
#   brown   = tmavě oranžová (použita jako accent)
#   blue    = modrá (#076678)
#   green   = zelená (#79740e)
#   red     = červená (#9d0006)
#   cyan    = tyrkysová (#427b58)
#   magenta = fialová (#8f3f71)

from ranger.gui.colorscheme import ColorScheme
from ranger.gui.color import *

class Default(ColorScheme):
    progress_bar_color = yellow  # oranžová pro progress bar

    def use(self, context):
        fg, bg, attr = default_colors

        if context.reset:
            return default_colors

        elif context.in_browser:
            if context.selected:
                attr = reverse
            else:
                attr = normal

            if context.empty or context.error:
                bg = red
                fg = black

            if context.border:
                attr = normal
                fg = yellow  # oranžový rámeček

            if context.media:
                if context.image:
                    fg = magenta
                else:
                    fg = yellow  # oranžová pro media soubory

            if context.container:
                attr |= bold
                fg = yellow  # oranžová pro archivy/kontejnery

            if context.directory:
                attr |= bold
                fg = yellow  # oranžová pro adresáře (gruvbox light styl)

            elif context.executable and not \
                    any((context.media, context.container,
                        context.fifo, context.socket)):
                attr |= bold
                fg = green  # zelená pro spustitelné soubory

            if context.socket:
                attr |= bold
                fg = magenta

            if context.fifo or context.device:
                fg = yellow
                if context.device:
                    attr |= bold

            if context.link:
                fg = cyan if context.good else red

            if context.tag_marker and not context.selected:
                attr |= bold
                if fg in (red, magenta):
                    fg = white
                else:
                    fg = red

            if not context.selected and (context.cut or context.copied):
                attr |= bold
                fg = yellow
                bg = black

            if context.main_column:
                if context.selected:
                    attr |= bold
                if context.marked:
                    attr |= bold
                    fg = yellow  # oranžová pro označené položky

            if context.badinfo:
                if attr & reverse:
                    bg = magenta
                else:
                    fg = magenta

        elif context.in_titlebar:
            attr |= bold
            if context.hostname:
                fg = red if context.bad else yellow  # oranžová hostname
            elif context.directory:
                fg = yellow  # oranžová cesta v titulbaru
            elif context.tab:
                if context.good:
                    bg = yellow  # oranžová aktivní tab
                    fg = black
            elif context.link:
                fg = cyan

        elif context.in_statusbar:
            if context.permissions:
                if context.good:
                    fg = cyan
                elif context.bad:
                    fg = magenta
            if context.marked:
                attr |= bold | reverse
                fg = yellow  # oranžová pro označené
            if context.message:
                if context.bad:
                    attr |= bold
                    fg = red
            if context.loaded:
                bg = self.progress_bar_color
            if context.vcsinfo:
                fg = yellow
                attr &= ~bold
            if context.vcscommit:
                fg = yellow
                attr &= ~bold
            if context.vcsdate:
                fg = cyan
                attr &= ~bold

        if context.text:
            if context.highlight:
                attr |= reverse

        if context.in_taskview:
            if context.title:
                fg = yellow  # oranžová nadpis tasků

            if context.selected:
                attr |= reverse

            if context.loaded:
                if context.selected:
                    fg = self.progress_bar_color
                else:
                    bg = self.progress_bar_color

        if context.vcsfile and not context.selected:
            attr &= ~bold
            if context.vcsconflict:
                fg = magenta
            elif context.vcsuntracked:
                fg = default
            elif context.vcschanged:
                fg = red
            elif context.vcsunknown:
                fg = red
            elif context.vcsstaged:
                fg = green
            elif context.vcssync:
                fg = green
            elif context.vcsignored:
                fg = default

        elif context.vcsremote and not context.selected:
            attr &= ~bold
            if context.vcssync or context.vcsnone:
                fg = green
            elif context.vcsbehind:
                fg = red
            elif context.vcsahead:
                fg = yellow  # oranžová pro ahead
            elif context.vcsdiverged:
                fg = magenta
            elif context.vcsunknown:
                fg = red

        return fg, bg, attr
