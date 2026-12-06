"""Use real i3 JSON containers to validate active-parent layout inference."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class LayoutTreeTests(unittest.TestCase):
    def test_focused_parent(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'test-layout-tree'
            cflags = subprocess.check_output(['pkg-config', '--cflags', 'x11', 'json-c'], text=True).split()
            libs = subprocess.check_output(['pkg-config', '--libs', 'x11', 'json-c'], text=True).split()
            command = ['cc', '-std=c11', '-O2', '-w', *cflags,
                       str(root / 'tests' / 'test_layout_tree.c'), '-o', str(exe), *libs, '-lm']
            result = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            subprocess.run([str(exe)], check=True)
