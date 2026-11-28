"""Standalone C behavior tests for weather parser and layout cycle."""
from pathlib import Path
import subprocess
import tempfile
import unittest

class UIModelTests(unittest.TestCase):
    def test_layout_and_weather(self):
        folder = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as d:
            executable = Path(d) / 'ui-model'
            subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            str(folder/'tests'/'test_ui_model.c'), '-o', str(executable)],
                           capture_output=True, text=True, check=True)
            subprocess.run([str(executable)],check=True)
