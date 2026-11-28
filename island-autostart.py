#!/usr/bin/env python3
"""Safe i3 autostart switcher: change only active Polybar exec startup lines.

No X/session commands here, so every config edit can be tested offline.
"""
import argparse
import datetime as dt
import os
from pathlib import Path
import re
import shutil
import stat
import sys
import tempfile

BEGIN = "# i3-island: begin managed autostart"
END = "# i3-island: end managed autostart"
DISABLED = "# i3-island: disabled-polybar "
NO_EOL = " (previous-config-without-final-newline)"
ISLAND_LINE = "exec_always --no-startup-id ~/.local/bin/i3-island-session"
# Conservative: only comment top-level i3 exec/exec_always launching Polybar by name/path.
POLYBAR_RE = re.compile(r"^\s*exec(?:_always)?\s+.*\bpolybar\b", re.I)


def activate(text: str):
    if BEGIN in text or END in text:
        if BEGIN in text and END in text:
            return text, 0  # idempotent
        raise ValueError('Konfigurace obsahuje neúplný blok i3-island; nic neměním.')
    if re.search(r'^\s*exec(?:_always)?\s+.*i3-island-session', text, re.M):
        raise ValueError('V konfiguraci už existuje vlastní autostart Islandu; nic neměním.')
    lines = text.splitlines(keepends=True)
    matched = sum(1 for line in lines if POLYBAR_RE.search(line) and not line.lstrip().startswith('#'))
    if not matched:
        raise ValueError('Nenalezen žádný aktivní exec/exec_always řádek Polybaru. Konfiguraci neměním.\n'
                         'Pošli výstup: grep -nEi "polybar|exec(_always)?" ~/.config/i3/config')
    updated = [DISABLED + line if POLYBAR_RE.search(line) and not line.lstrip().startswith('#') else line for line in lines]
    s = ''.join(updated)
    no_eol = not s.endswith('\n')
    if no_eol:
        s += '\n'
    s += '\n' + BEGIN + (NO_EOL if no_eol else '') + '\n' + ISLAND_LINE + '\n' + END + '\n'
    return s, matched


def restore(text: str):
    if BEGIN not in text and END not in text:
        return text, 0
    start = text.find(BEGIN)
    end = text.find(END)
    if start < 0 or end < start or text.count(BEGIN) != 1 or text.count(END) != 1:
        raise ValueError('Neúplný či opakovaný blok Islandu, automatický návrat odmítnut.')
    # Require the block to contain exactly one known exec line.
    block = text[start:end + len(END)]
    variants = (f'{BEGIN}\n{ISLAND_LINE}\n{END}',
                f'{BEGIN}{NO_EOL}\n{ISLAND_LINE}\n{END}')
    if block not in variants:
        raise ValueError('Autostart Islandu byl ručně změněn; automatický návrat odmítnut.')
    no_eol = (block == variants[1])
    before = text[:start]
    after = text[end + len(END):]
    if not before.endswith('\n') or not after.startswith('\n'):
        raise ValueError('Změněné oddělovače v autostartu Islandu; návrat odmítnut.')
    # Remove only the separator inserted before/after our managed block.
    # For a config without original final newline, remove our normalization too.
    s = before[:-1] + after[1:]
    if no_eol and s.endswith('\n'):
        s = s[:-1]
    count = s.count(DISABLED)
    if not count:
        raise ValueError('Chybí označený řádek původního Polybaru; automatický návrat odmítnut.')
    # Strip only our own marker at line starts, not inline text elsewhere.
    s = ''.join(line[len(DISABLED):] if line.startswith(DISABLED) else line
                for line in s.splitlines(keepends=True))
    return s, count


def atomic_write(path: Path, content: str):
    mode = stat.S_IMODE(path.stat().st_mode)
    fd, temp = tempfile.mkstemp(prefix='.config.i3-island-', dir=str(path.parent))
    try:
        os.fchmod(fd, mode)
        with os.fdopen(fd, 'w', encoding='utf-8', newline='') as f:
            f.write(content)
        os.replace(temp, path)
    finally:
        if os.path.exists(temp):
            os.unlink(temp)


def run():
    ap = argparse.ArgumentParser()
    ap.add_argument('action', choices=['activate', 'restore'])
    ap.add_argument('--config', type=Path, default=Path(os.environ.get('XDG_CONFIG_HOME', str(Path.home()/'.config')))/'i3'/'config')
    ap.add_argument('--backup-dir', type=Path, default=Path(os.environ.get('XDG_STATE_HOME', str(Path.home()/'.local/state')))/'i3-island'/'backups')
    args = ap.parse_args()
    path = args.config
    if not path.is_file() or path.is_symlink():
        print(f'Konfigurace {path} chybí nebo je symlink; nic neměním.', file=sys.stderr)
        return 2
    content = path.read_text(encoding='utf-8')
    try:
        new, count = activate(content) if args.action == 'activate' else restore(content)
    except ValueError as e:
        print(str(e), file=sys.stderr)
        return 2
    if content == new:
        print('Autostart už je v požadovaném stavu, beze změny.')
        return 0
    args.backup_dir.mkdir(mode=0o700, parents=True, exist_ok=True)
    timestamp = dt.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    backup = args.backup_dir / f'i3-config-before-{args.action}-{timestamp}'
    shutil.copy2(path, backup)
    os.chmod(backup, 0o600)
    atomic_write(path, new)
    print(f'Hotovo: {args.action}, upraveno řádků Polybaru: {count}.')
    print(f'Záloha: {backup}')
    return 0


if __name__ == '__main__':
    sys.exit(run())
