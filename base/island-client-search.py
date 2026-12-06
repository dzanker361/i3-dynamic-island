#!/usr/bin/env python3
"""Client directory picker for Island. No shell interpolation or client content reads."""
import argparse
import ctypes
import platform
import tempfile
import codecs
import re
import fcntl
import hashlib
import json
import os
from pathlib import Path
import queue
import shutil
import signal
import socket
import subprocess
import threading
import time
import unicodedata
import uuid
import zlib

HOME = Path.home()
ROOTS = (HOME / 'Dokumenty/_OVB/__Aktuálně', HOME / 'Dokumenty/_OVB')
HERE = Path(__file__).resolve().parent


def normalize(value):
    return ''.join(c for c in unicodedata.normalize('NFKD', value.casefold())
                   if not unicodedata.combining(c))


def index_directories(root):
    rows = []
    errors = []
    if not root.is_dir():
        return rows, ['Zdrojová složka neexistuje: ' + str(root)]
    for parent, dirs, _ in os.walk(root, followlinks=False, onerror=lambda e: errors.append(str(e))):
        dirs[:] = sorted(d for d in dirs if not d.startswith('.'))
        for name in dirs:
            path = Path(parent) / name
            # Old archives may contain non-UTF8 filenames: don't crash the Tk UI.
            try:
                str(path).encode('utf-8')
            except UnicodeEncodeError:
                errors.append('Přeskočen název s neplatným UTF-8')
                continue
            if path.is_symlink():
                continue
            rel = str(path.relative_to(root))
            rows.append((path, rel, normalize(rel), normalize(name)))
    return rows, errors


def search(rows, query, limit=80):
    tokens = normalize(query).split()
    matches = [r for r in rows if all(t in r[2] for t in tokens)]
    matches.sort(key=lambda r: (
        0 if isinstance(r[0], Path) or (len(r) > 4 and r[4]) else 1,
        0 if tokens and all(t in r[3] for t in tokens) else 1,
        0 if tokens and r[3].startswith(tokens[0]) else 1,
        r[1].count(os.sep), r[3], r[2]))
    return matches[:limit], len(matches)


DRIVE_ROOT = 'OVB Aktualne backup:_OVB'

def drive_rows(items):
    rows = []
    for item in items:
        rel = item.get('Path', '')
        # Second independent guard: never show the excluded subtree.
        if (not rel or rel.split('/')[0] == EXCLUDE):
            continue
        identifier = item.get('ID', '')
        if not re.fullmatch(r'[A-Za-z0-9_-]+', identifier):
            continue
        is_dir = bool(item.get('IsDir', False))
        url = ('https://drive.google.com/drive/folders/' + identifier if is_dir
               else 'https://drive.google.com/file/d/' + identifier + '/view')
        rows.append((url, rel, normalize(rel), normalize(rel.rsplit('/', 1)[-1]), is_dir))
    return rows


EXCLUDE = '__Aktuálně'
FOLDER_TYPE = 'application/vnd.google-apps.folder'
SHORTCUT_TYPE = 'application/vnd.google-apps.shortcut'
DATA_DIR = Path(os.environ.get('XDG_DATA_HOME', HOME / '.local/share')) / 'island-client-search'
DATA_FILE = DATA_DIR / 'drive.enc'
# Starý nešifrovaný seznam: při prvním odemčení se převede do šifrovaného souboru a smaže.
LEGACY_CACHE = Path(os.environ.get('XDG_CACHE_HOME', HOME / '.cache')) / 'island-client-search/drive.json'
MIN_PASSWORD = 8
DELTA_MIN_AGE = 300          # mladší seznam se při otevření nekontroluje (F5 vynutí)
FULL_TTL = 7 * 86400         # nejpozději po týdnu celé nové načtení (zachytí trvalá smazání)
DELTA_OVERLAP = 600          # zpětné překrytí dotazu na změny (hodiny, zpoždění Disku)
MAGIC = b'ICS1'
SCRYPT_LOG_N = 16


class DeltaUnavailable(RuntimeError):
    pass


class WrongPassword(Exception):
    pass


def derive_key(password, salt, log_n=SCRYPT_LOG_N):
    return hashlib.scrypt(password.encode('utf-8'), salt=salt, n=1 << log_n, r=8, p=1,
                          maxmem=256 * 1024 * 1024, dklen=32)


def encrypt_blob(data, key, salt, log_n=SCRYPT_LOG_N):
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    header = MAGIC + bytes([log_n]) + salt
    nonce = os.urandom(12)
    plain = zlib.compress(json.dumps(data, ensure_ascii=False).encode('utf-8'))
    return header + nonce + AESGCM(key).encrypt(nonce, plain, header)


def decrypt_blob(blob, password):
    """Vrátí (key, salt, data). Špatné heslo = WrongPassword, poškozený soubor = ValueError."""
    from cryptography.exceptions import InvalidTag
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    if len(blob) < 4 + 1 + 16 + 12 + 16 or blob[:4] != MAGIC:
        raise ValueError('Soubor se seznamem Disku je poškozený')
    log_n = blob[4]
    if not 10 <= log_n <= 20:
        raise ValueError('Soubor se seznamem Disku je poškozený')
    header, salt = blob[:21], blob[5:21]
    nonce, body = blob[21:33], blob[33:]
    key = derive_key(password, salt, log_n)
    try:
        plain = AESGCM(key).decrypt(nonce, body, header)
    except InvalidTag:
        raise WrongPassword() from None
    try:
        return key, salt, json.loads(zlib.decompress(plain).decode('utf-8'))
    except (zlib.error, ValueError) as err:
        raise ValueError('Soubor se seznamem Disku je poškozený') from err


# ---- Key cache in the Linux kernel keyring ------------------------------------
# After the first password the derived AES key (never the password) is kept in
# the session keyring of the login. Every later picker started from this
# session reuses it without a dialog; logout (pam_keyinit revoke) or a reboot
# drops it. Ctrl+L forgets it at once. Any keyring failure only means the
# password is asked again.
KEYRING_TIMEOUT = 0  # seconds; 0 = until logout
KEY_SPEC_SESSION_KEYRING = -3
KEY_SPEC_USER_SESSION_KEYRING = -5
KEYCTL_GET_KEYRING_ID = 0
KEYCTL_SET_TIMEOUT, KEYCTL_SEARCH, KEYCTL_READ, KEYCTL_INVALIDATE = 15, 10, 11, 21
_SYSCALLS = {"x86_64": (248, 250), "aarch64": (217, 219), "i686": (286, 288),
             "armv7l": (309, 311)}  # (add_key, keyctl)


def _libc():
    numbers = _SYSCALLS.get(platform.machine())
    if not numbers:
        return None, None
    libc = ctypes.CDLL(None, use_errno=True)
    libc.syscall.restype = ctypes.c_long
    return libc, numbers


def _target_keyring(libc, numbers):
    """The login's session keyring (pam_keyinit, revoked at logout) if there is one,
    otherwise the per-user session keyring shared by all our processes. add_key to
    KEY_SPEC_SESSION_KEYRING without a real session keyring would create a private
    keyring that disappears with this process."""
    def keyring_id(spec):
        return libc.syscall(ctypes.c_long(numbers[1]), ctypes.c_long(KEYCTL_GET_KEYRING_ID),
                            ctypes.c_long(spec), ctypes.c_long(0))
    session, user_session = keyring_id(KEY_SPEC_SESSION_KEYRING), keyring_id(KEY_SPEC_USER_SESSION_KEYRING)
    if session > 0 and session != user_session:
        return KEY_SPEC_SESSION_KEYRING
    return KEY_SPEC_USER_SESSION_KEYRING


def keyring_name(salt):
    # Bound to the salt: a new password (new file) never matches an old key.
    return ("island-client-search:drive:" + salt.hex()).encode("ascii")


def keyring_find(salt):
    libc, numbers = _libc()
    if not libc:
        return None
    serial = libc.syscall(ctypes.c_long(numbers[1]), ctypes.c_long(KEYCTL_SEARCH),
                          ctypes.c_long(_target_keyring(libc, numbers)), b"user",
                          keyring_name(salt), ctypes.c_long(0))
    return serial if serial > 0 else None


def keyring_load(salt):
    """Cached 32-byte key for this cache file, or None."""
    try:
        serial = keyring_find(salt)
        if not serial:
            return None
        libc, numbers = _libc()
        buf = ctypes.create_string_buffer(64)
        size = libc.syscall(ctypes.c_long(numbers[1]), ctypes.c_long(KEYCTL_READ),
                            ctypes.c_long(serial), buf, ctypes.c_long(len(buf)))
        return buf.raw[:32] if size == 32 else None
    except (OSError, AttributeError, ValueError):
        return None


def keyring_store(salt, key):
    try:
        libc, numbers = _libc()
        if not libc or len(key) != 32:
            return False
        serial = libc.syscall(ctypes.c_long(numbers[0]), b"user", keyring_name(salt),
                              ctypes.c_char_p(bytes(key)), ctypes.c_size_t(len(key)),
                              ctypes.c_long(_target_keyring(libc, numbers)))
        if serial <= 0:
            return False
        if KEYRING_TIMEOUT > 0:
            libc.syscall(ctypes.c_long(numbers[1]), ctypes.c_long(KEYCTL_SET_TIMEOUT),
                         ctypes.c_long(serial), ctypes.c_long(int(KEYRING_TIMEOUT)))
        return True
    except (OSError, AttributeError, ValueError):
        return False


def keyring_forget(salt):
    try:
        libc, numbers = _libc()
        while libc:
            serial = keyring_find(salt)
            if not serial:
                break
            if libc.syscall(ctypes.c_long(numbers[1]), ctypes.c_long(KEYCTL_INVALIDATE),
                            ctypes.c_long(serial)) != 0:
                break
    except (OSError, AttributeError, ValueError):
        pass


def file_salt():
    """Salt from the header of the encrypted list (MAGIC, log_n, salt), or None."""
    try:
        with DATA_FILE.open('rb') as f:
            head = f.read(21)
    except OSError:
        return None
    return head[5:21] if len(head) == 21 and head[:4] == MAGIC else None


def decrypt_with_key(blob, key):
    """Like decrypt_blob, but with the key remembered in the keyring. Returns (salt, data)."""
    from cryptography.exceptions import InvalidTag
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    if len(blob) < 4 + 1 + 16 + 12 + 16 or blob[:4] != MAGIC:
        raise ValueError('Soubor se seznamem Disku je poškozený')
    header, salt = blob[:21], blob[5:21]
    try:
        plain = AESGCM(key).decrypt(blob[21:33], blob[33:], header)
    except InvalidTag:
        raise WrongPassword() from None
    return salt, json.loads(zlib.decompress(plain).decode('utf-8'))


def unlock_from_keyring():
    """(key, salt, data) from the session keyring without a dialog, or None."""
    salt = file_salt()
    if not salt:
        return None
    key = keyring_load(salt)
    if not key:
        return None
    try:
        salt, data = decrypt_with_key(DATA_FILE.read_bytes(), key)
    except Exception:
        keyring_forget(salt)          # stale key (e.g. the list was re-created)
        return None
    return key, salt, data


def write_encrypted(data, crypto):
    DATA_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
    blob = encrypt_blob(data, crypto['key'], crypto['salt'])
    fd, name = tempfile.mkstemp(dir=DATA_DIR, prefix='.drive-')   # mkstemp = práva 0600
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(blob)
            f.flush()
            os.fsync(f.fileno())
        os.replace(name, DATA_FILE)
    finally:
        Path(name).unlink(missing_ok=True)


def save_cache(items, crypto, root_id, stamp, full_stamp=None):
    data = {'schema': 3, 'root': DRIVE_ROOT, 'exclude': EXCLUDE, 'updated': stamp,
            'full_stamp': full_stamp or stamp, 'root_id': root_id, 'items': items}
    write_encrypted(data, crypto)
    return data


def valid_cache(data):
    try:
        return (isinstance(data, dict) and data['schema'] == 3 and data['root'] == DRIVE_ROOT
                and data['exclude'] == EXCLUDE and isinstance(data['items'], list)
                and float(data['updated']) > 0)
    except (KeyError, TypeError, ValueError):
        return False


def read_legacy_cache():
    try:
        data = json.loads(LEGACY_CACHE.read_text())
        if (data['root'] != DRIVE_ROOT or data['exclude'] != EXCLUDE
                or data.get('schema') != 2):
            return None
        stamp = float(data['updated'])
        return {'schema': 3, 'root': DRIVE_ROOT, 'exclude': EXCLUDE, 'updated': stamp,
                'full_stamp': stamp, 'root_id': None, 'items': list(data['items'])}
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return None


def apply_changes(items, root_id, changes, trashed_ids):
    """Sloučí změny z Disku do uloženého seznamu (podle ID, takže řeší i přejmenování a přesuny)."""
    by_id = {it['ID']: dict(it) for it in items}

    def drop(identifier):
        node = by_id.pop(identifier, None)
        if node and node['IsDir']:
            prefix = node['Path'] + '/'
            for key in [k for k, v in by_id.items() if v['Path'].startswith(prefix)]:
                del by_id[key]

    for identifier in trashed_ids:
        drop(identifier)
    pending = []
    for ch in changes:
        if not ch.get('id') or not ch.get('name') or ch.get('mimeType') == SHORTCUT_TYPE:
            continue
        if ch.get('trashed'):
            drop(ch['id'])
        else:
            pending.append(ch)
    progressed = True
    while pending and progressed:
        progressed, rest = False, []
        for ch in pending:
            parent = (ch.get('parents') or [None])[0]
            if parent is not None and parent == root_id:
                base = ''
            elif parent in by_id and by_id[parent]['IsDir']:
                base = by_id[parent]['Path'] + '/'
            else:
                rest.append(ch)      # rodič zatím neznámý (např. nová složka ve stejné dávce)
                continue
            progressed = True
            path = base + ch['name']
            if path.split('/')[0] == EXCLUDE:
                drop(ch['id'])
                continue
            old = by_id.get(ch['id'])
            if old and old['IsDir'] and old['Path'] != path:
                old_prefix = old['Path'] + '/'
                for v in by_id.values():
                    if v['Path'].startswith(old_prefix):
                        v['Path'] = path + '/' + v['Path'][len(old_prefix):]
            by_id[ch['id']] = {'Path': path, 'ID': ch['id'],
                               'IsDir': ch.get('mimeType') == FOLDER_TYPE}
        pending = rest
    for ch in pending:               # rodič mimo strom _OVB: položka tam nepatří
        drop(ch['id'])
    return list(by_id.values())


def run_rclone(args, cancel, timeout=900):
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        proc = subprocess.Popen(['rclone'] + args, stdout=out, stderr=err)
        deadline = time.monotonic() + timeout
        try:
            while True:
                try:
                    proc.wait(timeout=0.4)
                    break
                except subprocess.TimeoutExpired:
                    pass
                if cancel.is_set():
                    raise RuntimeError('Načítání přerušeno; uložený seznam zachován')
                if time.monotonic() > deadline:
                    raise RuntimeError('rclone neodpověděl včas')
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
        if proc.returncode:
            err.seek(0)
            raise RuntimeError('Google Drive: ' + err.read()[-350:].decode(errors='replace'))
        out.seek(0)
        return out.read()


def find_root_id(cancel):
    remote, _, path = DRIVE_ROOT.partition(':')
    parent, _, name = path.rpartition('/')
    try:
        raw = run_rclone(['lsjson', remote + ':' + parent, '--dirs-only', '--no-modtime',
                          '--disable', 'ListR'], cancel, 300)
        for entry in json.loads(raw):
            if entry.get('Name') == name and entry.get('IsDir') and entry.get('ID'):
                return entry['ID']
    except (ValueError, TypeError) as err:
        raise DeltaUnavailable('Nelze zjistit ID kořenové složky') from err
    raise DeltaUnavailable('Kořenová složka Disku nenalezena')


def drive_query(query, cancel):
    remote = DRIVE_ROOT.partition(':')[0] + ':'
    try:
        result = json.loads(run_rclone(['backend', 'query', remote, query], cancel) or b'[]')
    except ValueError as err:
        raise DeltaUnavailable('rclone backend query vrátil neplatná data') from err
    if result is None:
        return []
    if not isinstance(result, list):
        raise DeltaUnavailable('rclone backend query vrátil neplatná data')
    return [r for r in result if isinstance(r, dict)]


def delta_drive(cancel, cache, crypto, note):
    """Stáhne jen změny od posledního uložení a sloučí je do seznamu."""
    root_id = cache.get('root_id') or find_root_id(cancel)
    started = time.time()    # čas před dotazem: co se změní během dotazu, příště dorazí znovu
    since = time.strftime('%Y-%m-%dT%H:%M:%S',
                          time.gmtime(float(cache['updated']) - DELTA_OVERLAP))
    note('Kontroluji změny na Google Drive…')
    changes = drive_query("modifiedTime > '%s'" % since, cancel)
    trashed = [r['id'] for r in drive_query('trashed = true', cancel) if r.get('id')]
    items = apply_changes(cache['items'], root_id, changes, trashed)
    data = save_cache(items, crypto, root_id, started, cache.get('full_stamp'))
    return drive_rows(items), started, data, len(changes) + len(trashed)


def sync_drive(cancel, cache, crypto, mode, progress, note):
    """Vrací (rows, stamp, data, poznámka)."""
    if mode == 'delta' and cache:
        try:
            rows, stamp, data, count = delta_drive(cancel, cache, crypto, note)
            return rows, stamp, data, f'změn: {count}'
        except DeltaUnavailable:
            note('Průběžná aktualizace není dostupná, načítám celý seznam…')
    rows, stamp, data = index_drive(cancel, crypto, progress)
    return rows, stamp, data, 'celý seznam'


class ArrayStream:
    def __init__(self):
        self.buffer = ''
        self.started = False
        self.done = False
        self.decoder = json.JSONDecoder()
        self.utf8 = codecs.getincrementaldecoder('utf-8')()

    def feed(self, data, final=False):
        self.buffer += self.utf8.decode(data, final=final)
        items = []
        while True:
            self.buffer = self.buffer.lstrip()
            if not self.started:
                if not self.buffer:
                    break
                if self.buffer[0] != '[':
                    raise ValueError('Neplatný seznam z rclone')
                self.started = True
                self.buffer = self.buffer[1:]
                continue
            self.buffer = self.buffer.lstrip(', \r\n\t')
            if self.buffer.startswith(']'):
                self.done = True
                self.buffer = self.buffer[1:]
                break
            if not self.buffer:
                break
            try:
                obj, end = self.decoder.raw_decode(self.buffer)
            except json.JSONDecodeError:
                break
            if not isinstance(obj, dict):
                raise ValueError('Neplatná položka seznamu')
            items.append(obj)
            self.buffer = self.buffer[end:]
        if final and (not self.done or self.buffer.strip()):
            raise ValueError('Nedokončený seznam z Disku; původní seznam zachován')
        return items


def index_drive(cancel, crypto, progress=lambda count, elapsed: None):
    command = ['rclone', 'lsjson', DRIVE_ROOT, '--recursive',
               '--exclude', '/' + EXCLUDE + '/**', '--disable', 'ListR',
               '--drive-skip-shortcuts', '--no-modtime']
    started_wall = time.time()    # seznam platí k začátku načítání
    try:
        root_id = find_root_id(cancel)
    except DeltaUnavailable:
        root_id = None
    with tempfile.TemporaryDirectory(prefix='island-drive-') as folder:
        output_path = Path(folder) / 'output'
        error_path = Path(folder) / 'error'
        with output_path.open('wb') as output, error_path.open('wb') as error:
            proc = subprocess.Popen(command, stdout=output, stderr=error)
            started = time.monotonic()
            parser = ArrayStream()
            items = []
            try:
                with output_path.open('rb') as reader:
                    while True:
                        if cancel.is_set():
                            raise RuntimeError('Načítání přerušeno; uložený seznam zachován')
                        # Only store the allowed metadata; never cache excluded files.
                        for item in parser.feed(reader.read()):
                            if drive_rows([item]):
                                items.append({'Path': item['Path'], 'ID': item['ID'], 'IsDir': bool(item.get('IsDir', False))})
                        elapsed = time.monotonic() - started
                        progress(len(items), elapsed)
                        if proc.poll() is not None:
                            for item in parser.feed(reader.read(), final=True):
                                if drive_rows([item]):
                                    items.append({'Path': item['Path'], 'ID': item['ID'], 'IsDir': bool(item.get('IsDir', False))})
                            if proc.returncode:
                                raise RuntimeError('Google Drive: ' + error_path.read_text(errors='replace')[-350:])
                            data = save_cache(items, crypto, root_id, started_wall)
                            return drive_rows(items), started_wall, data
                        if elapsed > 1800:
                            raise RuntimeError('Načítání překročilo 30 minut. F5 zopakuje načtení.')
                        cancel.wait(0.4)
            finally:
                if proc.poll() is None:
                    proc.kill()
                proc.wait()


def open_drive(url):
    subprocess.run(['xdg-open', url], check=True, timeout=15,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return 'Dokument otevřen v prohlížeči.'


def runtime_dir():
    base = Path(os.environ.get('XDG_RUNTIME_DIR', '/tmp'))
    directory = base / ('island-ranger-%d' % os.getuid())
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    if directory.stat().st_uid != os.getuid() or directory.stat().st_mode & 0o077:
        raise RuntimeError('Nezabezpečený adresář IPC')
    return directory


def i3_request(kind, command=None):
    args = ['i3-msg', '-t', kind]
    if command is not None:
        args.append(command)
    result = subprocess.run(args, capture_output=True, text=True, timeout=3,
                            check=True)
    data = json.loads(result.stdout)
    if kind == 'command' and (not data or any(not r.get('success') for r in data)):
        raise RuntimeError('i3 odmítlo přesun rangeru: ' + result.stdout.strip())
    return data


def using_i3():
    if not shutil.which('i3-msg'):
        return False
    try:
        i3_request('get_tree')
        return True
    except (OSError, ValueError, subprocess.SubprocessError):
        if os.environ.get('I3SOCK'):
            raise RuntimeError('Spojení s i3 nefunguje; ranger nebyl přesunut.')
        return False


def i3_nodes(node):
    yield node
    for child in node.get('nodes', []) + node.get('floating_nodes', []):
        yield from i3_nodes(child)


def i3_ranger_workspace(window=0, pid=0, instance=None, timeout=8):
    # WINDOWID is preferred; ranger's parent chain identifies its terminal
    # when a terminal does not export WINDOWID. Never select an arbitrary ranger.
    ancestors = set()
    while pid > 1 and pid not in ancestors:
        ancestors.add(pid)
        try:
            stat = Path('/proc/%d/stat' % pid).read_text()
            pid = int(stat.rsplit(')', 1)[1].split()[1])
        except (OSError, ValueError, IndexError):
            break
    deadline = time.monotonic() + timeout
    while True:
        nodes = list(i3_nodes(i3_request('get_tree')))
        windows = [n for n in nodes if n.get('window')]
        matches = [n for n in windows if window and n['window'] == window]
        if not matches and instance:
            matches = [n for n in windows
                       if n.get('window_properties', {}).get('instance') == instance]
        if not matches and not instance:
            matches = [n for n in windows if n.get('pid') in ancestors]
            if not matches and ancestors and shutil.which('xprop'):
                for node in windows:
                    result = subprocess.run(
                        ['xprop', '-id', str(node['window']), '_NET_WM_PID'],
                        capture_output=True, text=True, timeout=2)
                    match = re.search(r'=\s*(\d+)\s*$', result.stdout)
                    if match and int(match[1]) in ancestors:
                        matches.append(node)
        if len(matches) == 1:
            con = int(matches[0]['id'])
            # 'number 3' respects existing names such as '3: files'.
            i3_request('command',
                       f'[con_id={con}] move container to workspace number 3; '
                       f'workspace number 3; [con_id={con}] focus')
            return
        if time.monotonic() >= deadline:
            raise RuntimeError('Okno rangeru se v i3 nepodařilo jednoznačně najít '
                               'a přesunout na plochu 3. Zkuste výběr znovu.')
        time.sleep(0.1)


def open_directory(path):
    path = path.resolve(strict=True)
    if not path.is_dir() or not path.is_relative_to(ROOTS[1].resolve()):
        raise ValueError('Vybraná složka není dostupná v OVB')
    is_i3 = using_i3()
    directory = runtime_dir()
    peers = []
    for meta in directory.glob('ranger-*.json'):
        try:
            data = json.loads(meta.read_text())
            os.kill(int(data['pid']), 0)
            if data.get('display') == os.environ.get('DISPLAY', ''):
                peers.append((float(data.get('active', 0)), meta.with_suffix('.sock')))
        except (OSError, ValueError, KeyError, TypeError):
            pass
    if peers:
        endpoint = max(peers)[1]
        reply = directory / ('reply-' + uuid.uuid4().hex + '.sock')
        with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as client:
            try:
                client.bind(str(reply))
                os.chmod(reply, 0o600)
                client.settimeout(9)
                client.sendto(json.dumps({'path': str(path), 'expires': time.time() + 8}).encode(), str(endpoint))
                result = json.loads(client.recv(32768))
                if not result.get('ok'):
                    raise RuntimeError(result.get('error', 'Ranger odmítl požadavek'))
                window = int(str(result.get('window', '0')), 0)
                if is_i3:
                    i3_ranger_workspace(window=window, pid=int(result['pid']))
                else:
                    subprocess.run([str(HERE / 'island-client-window'), str(window), str(result['pid'])],
                                   check=True, timeout=3)
                return 'Otevřeno v běžícím rangeru.'
            except socket.timeout as err:
                raise RuntimeError('Ranger neodpověděl. Zavřete jeho dialog nebo běžící příkaz a zkuste znovu.') from err
            finally:
                reply.unlink(missing_ok=True)
    if not shutil.which('alacritty') or not shutil.which('ranger'):
        raise RuntimeError('Chybí alacritty nebo ranger.')
    instance = ('IslandClientRanger_' + uuid.uuid4().hex if is_i3 else 'IslandClientRanger')
    proc = subprocess.Popen(['alacritty', '--class', 'IslandClientRanger,' + instance,
                      '--title', 'Klientské složky', '-e', 'ranger', '--', str(path)],
                     start_new_session=True)
    if is_i3:
        i3_ranger_workspace(pid=proc.pid, instance=instance)
    return 'Spuštěn nový ranger.'


def signal_running_picker(lock_path):
    """Druhé spuštění = přepínač: požádá běžící picker, aby se schoval/zobrazil."""
    try:
        pid = int(lock_path.read_text().strip())
        cmd = Path('/proc/%d/cmdline' % pid).read_bytes()
        if b'island-client-search' in cmd:
            os.kill(pid, signal.SIGUSR1)
    except (OSError, ValueError):
        pass


def monitor_rect(app):
    pointer_x, pointer_y = app.winfo_pointerxy()
    try:
        output = subprocess.run(['xrandr', '--listactivemonitors'],
                                capture_output=True, text=True, timeout=3, check=True).stdout
        for line in output.splitlines():
            match = re.search(r'(\d+)/\d+x(\d+)/\d+([+-]\d+)([+-]\d+)', line)
            if match:
                w, h, x, y = map(int, match.groups())
                if x <= pointer_x < x+w and y <= pointer_y < y+h:
                    return x, y, w, h
    except (OSError, subprocess.SubprocessError):
        pass
    return 0, 0, app.winfo_screenwidth(), app.winfo_screenheight()


def main():
    import tkinter as tk
    from tkinter import ttk
    parser = argparse.ArgumentParser()
    parser.add_argument('--x', type=int, default=100)
    parser.add_argument('--y', type=int, default=45)
    parser.add_argument('--width', type=int, default=660)
    # Spouštěč ostrůvku (Alt+Space) hledá místní složky sám a sem posílá jen
    # otevření; --drive/--query otevře toto okno rovnou na Disku Google.
    parser.add_argument('--open', metavar='SLOZKA')
    parser.add_argument('--drive', action='store_true')
    parser.add_argument('--query', default='')
    args = parser.parse_args()
    if args.open:
        try:
            open_directory(Path(args.open))
            return 0
        except Exception as err:
            if shutil.which('notify-send'):
                subprocess.run(['notify-send', 'Klientské složky', str(err)],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               timeout=5, check=False)
            return 1
    lock_path = runtime_dir() / 'picker.lock'
    lock = lock_path.open('a+')
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        signal_running_picker(lock_path)
        return 0
    lock.seek(0)
    lock.truncate()
    lock.write(str(os.getpid()))
    lock.flush()
    app = tk.Tk(className='IslandClientSearch')
    app.withdraw()
    app.overrideredirect(True)
    app.attributes('-topmost', True)
    bg, fg, muted, accent = '#282828', '#ebdbb2', '#a89984', '#fabd2f'
    app.configure(bg=bg, highlightbackground='#665c54', highlightthickness=1)
    # Match the user's GTK font: positive Tk sizes are points.
    normal_font = ('MesloLGM Nerd Font', 16)
    app.option_add('*Font', normal_font)
    mx, my, mw, mh = monitor_rect(app)
    width = min(1100, mw - 40)
    # Okno vyjíždí od spodku monitoru; výšku určuje obsah (nejvýš půl monitoru).
    geo = {'x': mx + (mw - width) // 2, 'my': my, 'mh': mh, 'h': 100, 'y': my + mh, 'job': None}
    head = tk.Frame(app, bg=bg)
    head.pack(fill='x', padx=14, pady=(12, 8))
    tk.Label(head, text='Hledání', bg=bg, fg=fg, font=('MesloLGM Nerd Font', 16, 'bold')).pack(side='left')
    scope = tk.IntVar(value=0)
    query = tk.StringVar()
    status = tk.StringVar(value='Načítám složky…')
    indices, loaded, warnings = [[], [], []], [False, False, False], [[], [], []]
    results, jobs = [], queue.Queue()
    busy = [False]
    hidden = [False]
    toggle_request = [False]
    cloud_started = [False]
    cloud_stamp = [0]
    cloud_running = [False]
    cloud_message = tk.StringVar(value='')
    cloud_count = [0]
    cloud_start_time = [0.0]
    cloud_worker = [None]
    cancelled = threading.Event()
    crypto = {'key': None, 'salt': None}
    session = {'data': None}
    prompt = {'active': False, 'mode': 'unlock'}
    red = '#fb4934'
    scope_labels = (str(ROOTS[0]), str(ROOTS[1]), 'Google Drive: _OVB bez __Aktuálně')

    def start_cloud(force=False, full=False):
        if cloud_running[0] or (cloud_started[0] and not force):
            return
        if crypto['key'] is None:
            remembered = unlock_from_keyring()   # heslo zadané dříve v této relaci
            if remembered:
                key, salt, data = remembered
                crypto.update(key=key, salt=salt)
                session['data'] = data
            else:
                ask_password()
                return
        cloud_started[0] = True
        cache = session['data'] if valid_cache(session['data']) else None
        mode = 'full'
        if cache:
            indices[2], loaded[2], cloud_stamp[0] = drive_rows(cache['items']), True, float(cache['updated'])
            cloud_message.set('Uložený seznam: ' + time.strftime('%d.%m. %H:%M', time.localtime(cloud_stamp[0])))
            age, full_age = time.time() - cloud_stamp[0], time.time() - float(cache.get('full_stamp', 0))
            if not full and full_age < FULL_TTL:
                if not force and 0 <= age < DELTA_MIN_AGE:
                    return
                mode = 'delta'
        cloud_running[0] = True
        cloud_count[0] = 0
        cloud_start_time[0] = time.monotonic()
        cloud_message.set('Připojuji se ke Google Drive…')
        progress_bar.start(16)
        def worker():
            try:
                rows, stamp, data, note = sync_drive(
                    cancelled, cache, dict(crypto), mode,
                    lambda n, t: jobs.put(('progress', n, t)),
                    lambda text: jobs.put(('cloud-note', text)))
                jobs.put(('cloud-done', rows, stamp, data, note))
            except Exception as err:
                jobs.put(('cloud-error', str(err)))
        cloud_worker[0] = threading.Thread(target=worker, daemon=True)
        cloud_worker[0].start()

    # ---- heslový dialog (panel přes seznam, gruvbox dark)
    def show_prompt(mode):
        prompt.update(active=True, mode=mode)
        if mode == 'new':
            unlock_title.configure(text='Šifrování seznamu Disku')
            unlock_info.configure(text=f'První načtení: zvolte heslo (min. {MIN_PASSWORD} znaků). '
                                       'Uložený seznam se jím zašifruje; při zapomenutí heslo nelze obnovit.')
            row2.pack(fill='x', pady=(0, 6))
        else:
            unlock_title.configure(text='Seznam Disku je zašifrovaný')
            unlock_info.configure(text='Zadejte heslo. Zapomenuté heslo: smažte ' + str(DATA_FILE) + '.')
            row2.pack_forget()
        unlock_error.configure(text='')
        pw1.delete(0, 'end')
        pw2.delete(0, 'end')
        cloud_panel.pack_forget()      # místo pro dialog; po odemčení se vrátí (refresh)
        unlock_panel.place(in_=listing, x=0, y=0, relwidth=1, relheight=1)
        unlock_panel.lift()
        refit()
        app.after(50, pw1.focus_force)

    def hide_prompt():
        prompt['active'] = False
        unlock_panel.place_forget()
        pw1.delete(0, 'end')
        pw2.delete(0, 'end')
        refit()
        if not hidden[0]:
            app.after(50, entry.focus_force)

    def ask_password():
        if prompt['active']:
            return
        try:
            import cryptography.hazmat.primitives.ciphers.aead  # noqa: F401
        except ImportError:
            cloud_message.set('Chybí balíček python-cryptography: sudo pacman -S python-cryptography · pak F5')
            return
        cloud_message.set('Seznam Disku je zašifrovaný · zadejte heslo')
        show_prompt('unlock' if DATA_FILE.exists() else 'new')

    def cancel_prompt(_=None):
        hide_prompt()
        scope.set(0)
        refresh()
        return 'break'

    def submit_password(_=None):
        password = pw1.get()
        if not password:
            return 'break'
        def fail(text):
            unlock_error.configure(text=text)
            pw1.delete(0, 'end')
            pw2.delete(0, 'end')
            pw1.focus_force()
        if prompt['mode'] == 'new':
            if len(password) < MIN_PASSWORD:
                fail(f'Heslo je příliš krátké (min. {MIN_PASSWORD} znaků)')
                return 'break'
            if password != pw2.get():
                fail('Hesla se neshodují')
                return 'break'
        unlock_error.configure(text='Odvozuji klíč…', fg=muted)
        app.update_idletasks()
        try:
            if prompt['mode'] == 'new':
                salt = os.urandom(16)
                crypto.update(key=derive_key(password, salt), salt=salt)
                legacy = read_legacy_cache()
                session['data'] = legacy
                if legacy:
                    write_encrypted(legacy, crypto)
                    LEGACY_CACHE.unlink(missing_ok=True)
            else:
                key, salt, data = decrypt_blob(DATA_FILE.read_bytes(), password)
                crypto.update(key=key, salt=salt)
                session['data'] = data
        except WrongPassword:
            unlock_error.configure(fg=red)
            fail('Špatné heslo')
            return 'break'
        except (OSError, ValueError) as err:
            unlock_error.configure(fg=red)
            fail(str(err))
            return 'break'
        unlock_error.configure(fg=red)
        keyring_store(crypto['salt'], crypto['key'])   # klíč (ne heslo) do konce relace
        hide_prompt()
        refresh()          # vrátí panel načítání a spustí aktualizaci seznamu
        return 'break'

    def refresh(*_):
        nonlocal results
        i = scope.get()
        if i == 2:
            if not prompt['active']:
                cloud_panel.pack(fill='x', padx=14, pady=(0, 6), before=listing)
            start_cloud()
        else:
            cloud_panel.pack_forget()
            if prompt['active']:
                hide_prompt()
        results, total = search(indices[i], query.get())
        listing.delete(0, 'end')
        for row in results:
            listing.insert('end', ('[Složka] ' if len(row) > 4 and row[4] else '') + row[1])
        if results:
            listing.selection_set(0)
            listing.activate(0)
        if not busy[0]:
            if not loaded[i]:
                status.set(('Zadejte heslo k seznamu Disku' if crypto['key'] is None and prompt['active'] else
                            'Načítám názvy z Google Drive…' if cloud_running[0] else
                            'Seznam Disku není dostupný · F5 opakovat') if i == 2 else 'Načítám složky…')
            else:
                status.set(f'{total} výsledků · zobrazeno {len(results)} · ' + scope_labels[i] +
                           ((' · ' + warnings[i][0]) if warnings[i] else ''))
        refit()

    for i, label in enumerate(('Aktuální', 'Celé OVB', 'Google Drive')):
        tk.Radiobutton(head, text=label, value=i, variable=scope, command=refresh,
                       bg=bg, fg=fg, selectcolor='#504945', activebackground=bg,
                       activeforeground=accent, indicatoron=False, relief='flat',
                       padx=10, pady=3).pack(side='left', padx=(12, 0))
    entry = tk.Entry(app, textvariable=query, bg='#3c3836', fg=fg, insertbackground=accent,
                     relief='flat', font=normal_font)
    entry.pack(fill='x', padx=14, ipady=7)
    listing = tk.Listbox(app, bg=bg, fg=fg, selectbackground='#504945', selectforeground=accent,
                         activestyle='none', relief='flat', highlightthickness=0,
                         exportselection=False, font=normal_font)
    listing.pack(fill='both', expand=True, padx=14, pady=8)
    cloud_panel = tk.Frame(app, bg=bg)
    style = ttk.Style(app)
    style.theme_use('clam')
    style.configure('Gruvbox.Horizontal.TProgressbar', troughcolor='#3c3836', background=accent,
                    bordercolor=bg, lightcolor=accent, darkcolor=accent, thickness=8)
    progress_bar = ttk.Progressbar(cloud_panel, mode='indeterminate',
                                   style='Gruvbox.Horizontal.TProgressbar')
    progress_bar.pack(fill='x', pady=(4, 5))
    tk.Label(cloud_panel, textvariable=cloud_message, bg=bg, fg=accent,
             anchor='w', font=normal_font, wraplength=width-28).pack(fill='x')

    unlock_panel = tk.Frame(app, bg=bg, highlightbackground='#504945', highlightthickness=1)
    unlock_title = tk.Label(unlock_panel, text='', bg=bg, fg=accent, anchor='w',
                            font=('MesloLGM Nerd Font', 16, 'bold'))
    unlock_title.pack(fill='x', padx=12, pady=(10, 2))
    unlock_info = tk.Label(unlock_panel, text='', bg=bg, fg=muted, anchor='w', justify='left',
                           font=normal_font, wraplength=width-56)
    unlock_info.pack(fill='x', padx=12, pady=(0, 8))
    def password_row(label):
        row = tk.Frame(unlock_panel, bg=bg)
        tk.Label(row, text=label, bg=bg, fg=fg, width=11, anchor='w', font=normal_font).pack(side='left')
        field = tk.Entry(row, show='•', bg='#3c3836', fg=fg, insertbackground=accent, relief='flat',
                         font=normal_font, highlightthickness=1, highlightbackground='#504945',
                         highlightcolor=accent, disabledbackground='#3c3836')
        field.pack(side='left', fill='x', expand=True, ipady=5)
        return row, field
    row1, pw1 = password_row('Heslo')
    row1.pack(fill='x', padx=12, pady=(0, 6))
    row2, pw2 = password_row('Heslo znovu')
    unlock_error = tk.Label(unlock_panel, text='', bg=bg, fg=red, anchor='w', font=normal_font)
    unlock_error.pack(fill='x', padx=12, pady=(0, 6), side='bottom')
    pw1.bind('<Return>', lambda e: submit_password() if prompt['mode'] == 'unlock' else (pw2.focus_force(), 'break')[1])
    pw2.bind('<Return>', submit_password)
    pw1.bind('<Tab>', lambda e: (pw2.focus_force() if prompt['mode'] == 'new' else None, 'break')[1])
    pw2.bind('<Tab>', lambda e: (pw1.focus_force(), 'break')[1])
    for field in (pw1, pw2):
        field.bind('<Escape>', cancel_prompt)
        field.bind('<Down>', lambda e: 'break')
        field.bind('<Up>', lambda e: 'break')

    status_label = tk.Label(app, textvariable=status, bg=bg, fg=muted, anchor='w', font=normal_font,
                            wraplength=width-28)
    status_label.pack(fill='x', padx=14)
    tk.Label(app, text='↑↓ výběr   TAB doplnit   ENTER otevřít   Ctrl+1/2/3 rozsah · F5 změny na Disku (Ctrl+F5 celý znovu) · Ctrl+L zamknout Disk   Super+Shift+E schovat   ESC zavřít',
             bg=bg, fg=muted, anchor='w', font=normal_font, wraplength=width-28).pack(fill='x', padx=14, pady=(4, 10))

    def move(delta):
        if not results:
            return 'break'
        current = listing.curselection()
        pos = max(0, min(len(results)-1, (current[0] if current else 0) + delta))
        listing.selection_clear(0, 'end')
        listing.selection_set(pos)
        listing.activate(pos)
        listing.see(pos)
        return 'break'

    def complete(_=None):
        selection = listing.curselection()
        if selection:
            query.set(results[selection[0]][1])
            entry.icursor('end')
        return 'break'

    def choose(_=None):
        selection = listing.curselection()
        if busy[0] or not selection:
            return 'break'
        path = results[selection[0]][0]
        is_cloud = scope.get() == 2
        busy[0] = True
        status.set('Otevírám složku…')
        def worker():
            try:
                jobs.put(('open', open_drive(path) if is_cloud else open_directory(path)))
            except Exception as err:
                jobs.put(('error', str(err)))
        threading.Thread(target=worker, daemon=True).start()
        return 'break'

    query.trace_add('write', refresh)
    app.bind('<Down>', lambda _: move(1))
    app.bind('<Up>', lambda _: move(-1))
    listing.bind('<Down>', lambda _: move(1))
    listing.bind('<Up>', lambda _: move(-1))
    app.bind('<Tab>', complete)
    app.bind('<Return>', choose)
    listing.bind('<Double-Button-1>', choose)
    app.bind('<Escape>', lambda _: close())
    def check_focus():
        if not hidden[0] and not busy[0] and app.focus_displayof() is None:
            app.destroy()
    app.bind('<FocusOut>', lambda _: app.after(150, check_focus))
    def switch(i):
        scope.set(i)
        refresh()
        return 'break'
    app.bind('<Control-Key-1>', lambda _: switch(0))
    app.bind('<Control-Key-2>', lambda _: switch(1))
    app.bind('<Control-Key-3>', lambda _: switch(2))
    app.bind('<Control-scaron>', lambda _: switch(2))
    # Czech layout and layout-independent scope shortcuts
    app.bind('<Control-plus>', lambda _: switch(0))
    app.bind('<Control-ecaron>', lambda _: switch(1))
    entry.bind('<Control-Left>', lambda _: switch(max(0, scope.get()-1)))
    entry.bind('<Control-Right>', lambda _: switch(min(2, scope.get()+1)))
    listing.bind('<Control-Left>', lambda _: switch(max(0, scope.get()-1)))
    listing.bind('<Control-Right>', lambda _: switch(min(2, scope.get()+1)))


    def rest_y():
        return geo['my'] + geo['mh'] - geo['h']

    def off_y():
        return geo['my'] + geo['mh']

    def fit():
        """Výška podle obsahu, nejvýš polovina monitoru."""
        listing.configure(height=1)
        app.update_idletasks()
        h1 = app.winfo_reqheight()
        listing.configure(height=2)
        app.update_idletasks()
        row_h = max(1, app.winfo_reqheight() - h1)
        limit = geo['mh'] * 3 // 5 if prompt['active'] else geo['mh'] // 2
        rows = max(1, min(len(results), (limit - (h1 - row_h)) // row_h))
        if prompt['active']:
            unlock_panel.update_idletasks()
            need = -(-(unlock_panel.winfo_reqheight() + 8) // row_h)   # panel se musí vejít celý
            rows = max(rows, min(need, (limit - (h1 - row_h)) // row_h))
        listing.configure(height=rows)
        app.update_idletasks()
        return min(app.winfo_reqheight(), limit)

    def refit():
        geo['h'] = fit()
        if not hidden[0] and geo['job'] is None:  # okno stojí: spodní hrana zůstává u spodku
            geo['y'] = rest_y()
            app.geometry(f'{width}x{geo["h"]}+{geo["x"]}+{geo["y"]}')

    def slide(direction, done=None, steps=10, delay=14):
        if geo['job']:
            app.after_cancel(geo['job'])
        start_y = geo['y']
        def step(i):
            end_y = rest_y() if direction == 'up' else off_y()
            ease = 1 - (1 - i / steps) ** 3
            geo['y'] = int(start_y + (end_y - start_y) * ease)
            app.geometry(f'{width}x{geo["h"]}+{geo["x"]}+{geo["y"]}')
            if i < steps:
                geo['job'] = app.after(delay, step, i + 1)
            else:
                geo['job'] = None
                if done:
                    done()
        step(1)

    def show():
        hidden[0] = False
        was_hidden = app.state() == 'withdrawn'
        px, py, pw, ph = monitor_rect(app)
        geo.update(x=px + (pw - width) // 2, my=py, mh=ph)
        geo['h'] = fit()
        if was_hidden:
            geo['y'] = off_y()
        app.geometry(f'{width}x{geo["h"]}+{geo["x"]}+{geo["y"]}')
        app.deiconify()
        app.attributes('-topmost', True)
        app.lift()
        slide('up')

    def hide(destroy=False):
        hidden[0] = True
        try:
            app.grab_release()  # jinak by globální grab blokoval práci jinde
        except tk.TclError:
            pass
        slide('down', app.destroy if destroy else app.withdraw)

    def close(_=None):
        hide(destroy=True)
        return 'break'

    def toggle(_=None):
        if busy[0]:
            return 'break'
        if hidden[0]:
            show()
            app.after(100, activate_keyboard)
        else:
            hide()
        return 'break'

    # Dokud je okno vidět, drží globální grab klávesnice a sxhkd zkratku nedostane,
    # proto ji obsluhuje i samotné okno.
    for widget in (app, entry, listing):
        for seq in ('<Mod4-Shift-E>', '<Mod4-Shift-e>'):
            widget.bind(seq, toggle)
    signal.signal(signal.SIGUSR1, lambda *_: toggle_request.__setitem__(0, True))

    def reload_cloud(_=None, full=False):
        if scope.get() == 2 and (cloud_worker[0] is None or not cloud_worker[0].is_alive()):
            warnings[2] = []
            start_cloud(force=True, full=full)
            refresh()
        return 'break'
    app.bind('<F5>', reload_cloud)

    def lock_drive(_=None):
        """Ctrl+L: zapomenout klíč v okně i v klíčence relace."""
        if cloud_running[0]:
            status.set('Disk se právě aktualizuje; zamknout půjde po dokončení.')
            return 'break'
        salt = crypto['salt'] or file_salt()
        if salt:
            keyring_forget(salt)
        crypto.update(key=None, salt=None)
        session['data'] = None
        indices[2], loaded[2], warnings[2] = [], False, []
        cloud_started[0] = False
        cloud_message.set('')
        switch(0)
        status.set('Seznam Google Drive zamčen; příště se zeptám na heslo.')
        return 'break'

    for widget in (app, entry, listing, pw1, pw2):
        widget.bind('<Control-l>', lock_drive)
        widget.bind('<Control-L>', lock_drive)
    app.bind('<Control-F5>', lambda _: reload_cloud(full=True))

    def indexer():
        for i, root in enumerate(ROOTS):
            rows, errors = index_directories(root)
            jobs.put(('index', i, rows, errors))
    threading.Thread(target=indexer, daemon=True).start()

    def poll():
        if toggle_request[0]:
            toggle_request[0] = False
            toggle()
        try:
            while True:
                event = jobs.get_nowait()
                if event[0] == 'index':
                    _, i, rows, errors = event
                    indices[i], warnings[i], loaded[i] = rows, errors, True
                    if scope.get() == i:
                        refresh()
                elif event[0] == 'progress':
                    _, count, elapsed = event
                    cloud_count[0] = count
                    minutes, seconds = divmod(int(elapsed), 60)
                    cloud_message.set(f'Načteno {count:,} položek · {minutes}:{seconds:02d} · '
                                      f'{count/max(1, elapsed):.1f} pol./s' +
                                      (' · hledáte v uloženém seznamu' if loaded[2] else ''))
                elif event[0] == 'cloud-done':
                    _, rows, stamp, data, note = event
                    cloud_running[0] = False
                    progress_bar.stop()
                    progress_bar['value'] = 0
                    indices[2], loaded[2], cloud_stamp[0] = rows, True, stamp
                    session['data'] = data
                    warnings[2] = []
                    cloud_message.set(f'Hotovo · {len(rows):,} položek · {note} · aktualizováno ' +
                                      time.strftime('%H:%M'))
                    if scope.get() == 2:
                        refresh()
                elif event[0] == 'cloud-note':
                    cloud_message.set(event[1] + (' · hledáte v uloženém seznamu' if loaded[2] else ''))
                elif event[0] == 'cloud-error':
                    cloud_running[0] = False
                    progress_bar.stop()
                    progress_bar['value'] = 0
                    cloud_message.set('Aktualizace selhala. ' +
                                      ('Uložený seznam je dostupný. ' if loaded[2] else '') +
                                      event[1] + ' · F5 opakovat')
                    if scope.get() == 2:
                        refresh()
                elif event[0] == 'open':
                    app.destroy()
                    return
                else:
                    busy[0] = False
                    status.set(event[1])
        except queue.Empty:
            pass
        app.after(80, poll)
    def keep_above():
        # override-redirect windows bypass WM stacking rules. Raise explicitly,
        # without repeatedly stealing keyboard focus or raising a hidden menu.
        if not hidden[0] and app.winfo_ismapped():
            app.lift()
        app.after(100, keep_above)

    if args.drive:
        scope.set(2)
    if args.query:
        query.set(args.query)       # trace -> refresh()
        entry.icursor('end')
    elif args.drive:
        refresh()
    show()
    keep_above()
    def activate_keyboard(attempt=0):
        try:
            app.grab_set_global()
            (pw1 if prompt['active'] else entry).focus_force()
        except tk.TclError:
            if attempt < 15:
                app.after(100, lambda: activate_keyboard(attempt + 1))
    app.after(150, activate_keyboard)
    poll()
    try:
        app.mainloop()
    finally:
        cancelled.set()
        if cloud_worker[0]:
            cloud_worker[0].join(timeout=2)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
