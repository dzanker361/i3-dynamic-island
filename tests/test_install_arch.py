"""Static and smoke checks for the Arch Linux one-command installer."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'install-arch.sh'


class InstallArchTests(unittest.TestCase):
    def test_script_is_executable_and_syntax_is_valid(self):
        self.assertTrue(SCRIPT.is_file())
        self.assertTrue(SCRIPT.stat().st_mode & 0o111)
        result = subprocess.run(['bash', '-n', str(SCRIPT)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_help_lists_optional_switches(self):
        result = subprocess.run(['bash', str(SCRIPT), '--help'],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('--no-autostart', result.stdout)
        self.assertIn('--no-start', result.stdout)

    def test_installer_uses_existing_safe_components(self):
        text = SCRIPT.read_text()
        for token in ('pkg-config --exists', 'I3_ISLAND_ARCH_WRAPPER=1',
                      'install-local.sh', 'island-autostart.py" activate',
                      'restart-live.sh', 'i3 -C -c', 'restore-polybar.sh',
                      'pacman -S --needed'):
            self.assertIn(token, text)
        self.assertNotIn('sudo pacman -S', text.replace('sudo pacman -S --needed', ''))

    def test_polybar_is_killed_only_with_working_island_autostart(self):
        text = SCRIPT.read_text()
        # Starting (and therefore killing Polybar) requires a confirmed or
        # already-present Island autostart entry; otherwise the user would be
        # left without any panel.
        self.assertIn('if ((START)) && ((AUTOSTART_OK))', text)
        self.assertIn('i3-island-session', text)
        self.assertIn('Polybar jsem neukončil', text)


if __name__ == '__main__':
    unittest.main()
