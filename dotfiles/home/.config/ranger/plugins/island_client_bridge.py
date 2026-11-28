"""Local directory IPC for Island. All ranger actions run in its UI thread."""
import atexit
import json
import os
from pathlib import Path
import socket
import time

import ranger.api

_previous_hook = ranger.api.hook_ready


def hook_ready(fm):
    _previous_hook(fm)
    server = None
    try:
        base = Path(os.environ.get('XDG_RUNTIME_DIR', '/tmp'))
        folder = base / ('island-ranger-%d' % os.getuid())
        folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        stat = folder.stat()
        if stat.st_uid != os.getuid() or stat.st_mode & 0o077:
            raise RuntimeError('Nezabezpečený adresář IPC')
        stem = folder / ('ranger-island-%d' % os.getpid())
        meta, endpoint = stem.with_suffix('.json'), stem.with_suffix('.sock')
        endpoint.unlink(missing_ok=True)
        server = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
        server.bind(str(endpoint))
        os.chmod(endpoint, 0o600)
        server.setblocking(False)
        data = {'pid': os.getpid(), 'display': os.environ.get('DISPLAY', ''),
                'window': os.environ.get('WINDOWID', '0'), 'active': time.time(),
                'bridge': 1}

        def publish():
            temp = meta.with_suffix('.tmp')
            temp.write_text(json.dumps(data))
            os.chmod(temp, 0o600)
            os.replace(temp, meta)

        def cleanup():
            server.close()
            endpoint.unlink(missing_ok=True)
            meta.unlink(missing_ok=True)

        def receive():
            # Bounded processing, no curses calls from background threads.
            for _ in range(8):
                try:
                    payload, sender = server.recvfrom(32768)
                except BlockingIOError:
                    break
                # Only reply to the picker's private socket in this directory.
                if not sender or Path(sender).parent != folder:
                    continue
                try:
                    request = json.loads(payload)
                    if float(request['expires']) < time.time():
                        raise ValueError('Požadavek vypršel, opakujte výběr.')
                    if fm.ui.console.visible:
                        raise ValueError('Zavřete příkazový řádek rangeru a opakujte výběr.')
                    path = Path(request['path']).resolve(strict=True)
                    root = (Path.home() / 'Dokumenty/_OVB').resolve()
                    if not path.is_dir() or not path.is_relative_to(root):
                        raise ValueError('Složka není dostupná v OVB.')
                    if fm.enter_dir(str(path)) is False:
                        raise ValueError('Ranger nemůže otevřít složku.')
                    data['active'] = time.time()
                    publish()
                    response = dict(data, ok=True)
                except Exception as error:
                    response = {'ok': False, 'error': str(error)}
                try:
                    server.sendto(json.dumps(response).encode(), sender)
                except OSError:
                    pass  # Picker may have closed while the request was pending.

        original_input = fm.ui.handle_input

        def handle_input():
            receive()
            # Cap idle waiting so IPC is serviced before the picker timeout.
            # Keep ranger's nonblocking mode while file loaders are active.
            fm.ui.win.timeout(0 if fm.ui.load_mode else 200)
            original_input()
            receive()

        publish()
        fm.ui.handle_input = handle_input
        atexit.register(cleanup)
    except Exception as error:
        if server is not None:
            server.close()
        fm.notify('Island propojení: ' + str(error), bad=True)


ranger.api.hook_ready = hook_ready
