import importlib.machinery
from pathlib import Path
import tempfile
import unittest

m = importlib.machinery.SourceFileLoader('island_autostart', str(Path(__file__).parent.parent/'island-autostart.py')).load_module()


class AutostartTests(unittest.TestCase):
    def test_roundtrip_known_polybar_launch_styles(self):
        original = ('set $mod Mod4\n'
                    'exec_always --no-startup-id pkill polybar; polybar main & polybar secondary &\n'
                    '# exec_always --no-startup-id polybar obsolete\n'
                    'bindsym $mod+Return exec alacritty\n')
        activated, count = m.activate(original)
        self.assertEqual(count, 1)
        self.assertIn(m.ISLAND_LINE, activated)
        self.assertIn(m.DISABLED+'exec_always', activated)
        restored, count2 = m.restore(activated)
        self.assertEqual(count2, 1)
        self.assertEqual(restored, original)

    def test_idempotence_and_blank_lines(self):
        for original in ['exec --no-startup-id polybar main\n\n',
                         'exec --no-startup-id polybar main',
                         'exec_always --no-startup-id ~/.config/polybar/launch.sh\n']:
            activated, _ = m.activate(original)
            self.assertEqual(m.activate(activated)[0], activated)
            self.assertEqual(m.restore(activated)[0], original)
            self.assertEqual(m.restore(original)[0], original)

    def test_fails_closed_on_unrecognized_autostart(self):
        with self.assertRaises(ValueError):
            m.activate('exec_always --no-startup-id ~/.config/i3/custom-startup.sh\n')

    def test_fails_closed_on_modified_managed_block(self):
        activated, _ = m.activate('exec_always --no-startup-id polybar main\n')
        with self.assertRaises(ValueError):
            m.restore(activated.replace(m.ISLAND_LINE, 'exec_always some-other-script'))

    def test_atomic_write_preserves_file_mode(self):
        with tempfile.TemporaryDirectory() as t:
            path = Path(t)/'config'
            path.write_text('original\n')
            path.chmod(0o600)
            m.atomic_write(path, 'changed\n')
            self.assertEqual(path.read_text(), 'changed\n')
            self.assertEqual(path.stat().st_mode & 0o777, 0o600)


if __name__ == '__main__':
    unittest.main()
