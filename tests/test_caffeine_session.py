"""Caffeine sidecar lifecycle and UI geometry (no real display / Dunst changes)."""
import os
import pathlib
import select
import signal
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'caffeine-session.py'


class CaffeineTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        bindir = self.root / 'bin'
        bindir.mkdir()
        self.log = self.root / 'commands.txt'
        self.env = os.environ.copy()
        self.env.update(PATH=str(bindir) + ':' + self.env.get('PATH', ''),
                        I3_CAFFEINE_TEST_LOG=str(self.log), DISPLAY=':55')
        # Real Python binary is used for the mock wrappers, no sh command injection.
        mock = r'''#!__PYTHON__
import os, pathlib, sys, time
p=pathlib.Path(os.environ['I3_CAFFEINE_TEST_LOG'])
app=pathlib.Path(sys.argv[0]).name
with p.open('a') as f:
    f.write(app+' '+ ' '.join(sys.argv[1:])+'\\n')
if app=='xset' and sys.argv[1:]==['q']:
    print('Screen Saver:\n  prefer blanking: yes allow exposures: yes\n  timeout: 600 cycle: 300\nDPMS (Energy Star):\n  Standby: 400 Suspend: 500 Off: 600\n  DPMS is Enabled')
if app=='dunstctl' and sys.argv[1:]==['is-paused']:
    print(os.environ.get('I3_TEST_DUNST_PAUSED','false'))
if app=='systemd-inhibit':
    time.sleep(100)
'''.replace('__PYTHON__', sys.executable)
        for name in ('xset', 'dunstctl', 'systemd-inhibit'):
            f = bindir / name
            f.write_text(mock)
            f.chmod(0o755)

    def launch(self, env=None):
        proc = subprocess.Popen([sys.executable, str(SCRIPT)], env=env or self.env,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.addCleanup(lambda: self.stop_if_alive(proc))
        return proc

    @staticmethod
    def stop_if_alive(proc):
        if proc.poll() is None:
            proc.terminate()
        try:
            proc.communicate(timeout=15)
        except subprocess.TimeoutExpired:
            proc.kill();proc.communicate(timeout=15)

    def await_status(self, proc, timeout=12):
        ready = select.select([proc.stdout], [], [], timeout)[0]
        self.assertTrue(ready, 'Caffeine process did not send a response')
        return proc.stdout.readline().strip()

    def test_activation_restores_exact_state_and_dunst(self):
        proc = self.launch()
        self.assertEqual(self.await_status(proc), 'READY')
        proc.terminate()
        proc.communicate(timeout=15)
        text = self.log.read_text()
        self.assertIn('xset s off', text)
        self.assertIn('xset -dpms', text)
        self.assertIn('dunstctl set-paused true', text)
        self.assertIn('dunstctl set-paused false', text)
        self.assertIn('xset s 600 300', text)
        self.assertIn('xset dpms 400 500 600', text)
        self.assertIn('xset +dpms', text)
        self.assertIn('xset s blank', text)

    def test_existing_paused_dunst_not_unpaused(self):
        env = self.env.copy();env['I3_TEST_DUNST_PAUSED']='true'
        proc = self.launch(env)
        self.assertEqual(self.await_status(proc), 'READY')
        proc.terminate();proc.communicate(timeout=15)
        self.assertNotIn('dunstctl set-paused false', self.log.read_text())

    def test_failure_restores_x11_and_does_not_report_ready(self):
        # Dunst query returns an unknown result; no inhibitor/X11 changes are allowed.
        env = self.env.copy();env['I3_TEST_DUNST_PAUSED']='invalid'
        proc = self.launch(env)
        self.assertIn('ERROR|', self.await_status(proc))
        proc.communicate(timeout=15)
        self.assertNotIn('xset s off', self.log.read_text())

    def test_xidlehook_is_suspended_and_restored(self):
        # Real process named xidlehook in /proc; only our own UID is touched.
        stub = self.root / 'xidlehook'
        stub.write_text('#!/bin/sh\nexec sleep 100\n')
        # A shell exec becomes "sleep" in /proc, so compile a true process.
        code = self.root / 'fake.c'
        code.write_text('#include <unistd.h>\nint main(void){for(;;)sleep(100);return 0;}')
        result = subprocess.run(['cc', str(code), '-o', str(stub)], capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        idle = subprocess.Popen([str(stub)])
        self.addCleanup(lambda: self.stop_if_alive(idle))
        proc = self.launch()
        self.assertEqual(self.await_status(proc), 'READY')
        def state():
            import re
            m=re.search(r'^State:\s*(\w)', pathlib.Path(f'/proc/{idle.pid}/status').read_text(), re.M)
            return m.group(1) if m else ''
        for _ in range(50):
            if state() == 'T': break
            time.sleep(.02)
        self.assertEqual(state(), 'T')
        proc.terminate();proc.communicate(timeout=15)
        for _ in range(50):
            if state() != 'T': break
            time.sleep(.02)
        self.assertNotEqual(state(), 'T')


if __name__ == '__main__':
    unittest.main()
