# This is a sample commands.py.  You can add your own commands here.
#
# Please refer to commands_full.py for all the default commands and a complete
# documentation.  Do NOT add them all here, or you may end up with defunct
# commands when upgrading ranger.

from __future__ import (absolute_import, division, print_function)

import os
import re
import subprocess

from ranger.api.commands import Command


class my_edit(Command):
    """:my_edit <filename>

    A sample command for demonstration purposes that opens a file in an editor.
    """

    def execute(self):
        if self.arg(1):
            target_filename = self.rest(1)
        else:
            target_filename = self.fm.thisfile.path

        self.fm.notify("Let's edit the file " + target_filename + "!")

        if not os.path.exists(target_filename):
            self.fm.notify("The given file does not exist!", bad=True)
            return

        self.fm.edit_file(target_filename)

    def tab(self, tabnum):
        return self._tab_directory_content()


class pack(Command):
    """:pack <název[.přípona]>

    Zabalí označené soubory/adresáře (nebo aktuální) do archivu.
    Bez přípony vznikne zip dělený po 80 MB (.z01, .z02, ... .zip).
    Při výslovné příponě .tar.zst, .tar.gz, .tar.xz, .tar.bz2 nebo .tar
    se vytvoří nedělený tar archiv.
    """

    SPLIT_SIZE = '80m'
    TAR_EXT = ('.tar', '.tar.zst', '.tar.gz', '.tar.xz', '.tar.bz2',
               '.tgz', '.txz', '.tzst')

    def execute(self):
        name = self.rest(1)
        if not name:
            self.fm.notify("Zadej název archivu, např. zaloha", bad=True)
            return

        lower = name.lower()
        use_tar = lower.endswith(self.TAR_EXT)
        if not use_tar and not lower.endswith('.zip'):
            name += '.zip'

        files = [f.relative_path for f in self.fm.thistab.get_selection()]
        if use_tar:
            cmd = ['tar', '-caf', name, '--'] + files
        else:
            cmd = ['zip', '-r', '-s', self.SPLIT_SIZE, name, '--'] + files

        try:
            proc = subprocess.run(cmd, cwd=self.fm.thisdir.path,
                                  capture_output=True, text=True)
        except FileNotFoundError:
            self.fm.notify("Chybí program: " + cmd[0], bad=True)
            return

        if proc.returncode == 0:
            self.fm.notify("Zabaleno: " + name)
        else:
            self.fm.notify(proc.stderr.strip() or "Balení selhalo", bad=True)
        self.fm.reload_cwd()

    def tab(self, tabnum):
        return self._tab_directory_content()


class unpack(Command):
    """:unpack

    Rozbalí označené archivy (nebo ten pod kurzorem) do aktuálního adresáře.
    Umí i dělené zipy (.z01, .z02, ... .zip): nejdřív je složí do dočasného
    zipu, ten rozbalí a dočasný soubor smaže. Díly .z01, .z02 atd. přeskakuje.
    """

    def execute(self):
        cwd = self.fm.thisdir.path
        done = 0

        for f in self.fm.thistab.get_selection():
            name = f.basename
            if re.search(r'\.z\d+$', name, re.IGNORECASE):
                continue  # díl dělení, rozbalí se přes hlavní .zip

            split = (name.lower().endswith('.zip') and
                     os.path.exists(os.path.join(cwd, name[:-4] + '.z01')))
            tmp = None
            try:
                if split:
                    tmp = '.unpack-merged-%d.zip' % os.getpid()
                    proc = subprocess.run(
                        ['zip', '-s', '0', name, '--out', tmp],
                        cwd=cwd, capture_output=True, text=True)
                    if proc.returncode != 0:
                        self.fm.notify(proc.stderr.strip() or
                                       "Složení dílů selhalo", bad=True)
                        return
                    src = tmp
                else:
                    src = name

                proc = subprocess.run(['bsdtar', '-xf', src],
                                      cwd=cwd, capture_output=True, text=True)
                if proc.returncode != 0:
                    self.fm.notify(proc.stderr.strip() or
                                   "Rozbalení selhalo: " + name, bad=True)
                    return
                done += 1
            except FileNotFoundError as e:
                self.fm.notify("Chybí program: " + str(e.filename), bad=True)
                return
            finally:
                if tmp and os.path.exists(os.path.join(cwd, tmp)):
                    os.remove(os.path.join(cwd, tmp))

        if done:
            self.fm.notify("Rozbaleno archivů: %d" % done)
        self.fm.reload_cwd()


class split_file(Command):
    """:split_file [velikost]

    Rozdělí označené soubory (nebo ten pod kurzorem) na části po zadané velikosti.
    Výchozí velikost je 80M. Výsledek: soubor.part.000, soubor.part.001, ...
    Velikost jde zadat jako 80M (MiB), 80MB (desítkově), 500K, 1G apod.
    """

    def execute(self):
        size = self.arg(1) or '80M'
        cwd = self.fm.thisdir.path
        done = 0

        for f in self.fm.thistab.get_selection():
            if not f.is_file:
                self.fm.notify("Přeskakuji adresář: " + f.basename, bad=True)
                continue
            try:
                proc = subprocess.run(
                    ['split', '-b', size, '-d', '-a', '3', '--',
                     f.basename, f.basename + '.part.'],
                    cwd=cwd, capture_output=True, text=True)
            except FileNotFoundError:
                self.fm.notify("Chybí program: split", bad=True)
                return
            if proc.returncode != 0:
                self.fm.notify(proc.stderr.strip() or "Dělení selhalo", bad=True)
                return
            done += 1

        if done:
            self.fm.notify("Rozděleno souborů: %d (po %s)" % (done, size))
        self.fm.reload_cwd()
