import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / "i3-island.c").read_text(encoding="utf-8")


def snippet():
    start = SRC.index("static int font_pct=100;")
    end = SRC.index("static void fonts_setup(void){")
    body = SRC[start:end]
    return body[:body.rindex("#endif")]


class FontScaleTests(unittest.TestCase):
    def run_c(self, home, specs):
        prog = ("#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n" + snippet() +
                "int main(int c,char**v){appearance_load();printf(\"%d\\n\",font_pct);"
                "for(int i=1;i<c;i++)printf(\"%s\\n\",fname(v[i]));return 0;}\n")
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / "t.c"
            exe = Path(tmp) / "t"
            c.write_text(prog, encoding="utf-8")
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-o", str(exe), str(c)], check=True)
            env = dict(os.environ, HOME=home)
            env.pop("XDG_CONFIG_HOME", None)
            out = subprocess.run([str(exe), *specs], env=env, capture_output=True, text=True, check=True)
            return out.stdout.split("\n")[:-1], out.stderr

    def write_conf(self, home, text):
        d = Path(home) / ".config/i3-island"
        d.mkdir(parents=True, exist_ok=True)
        (d / "vzhled.conf").write_text(text, encoding="utf-8")

    def test_missing_file_keeps_original_names(self):
        with tempfile.TemporaryDirectory() as home:
            out, _ = self.run_c(home, ["Commit Mono:size=16"])
        self.assertEqual(out, ["100", "Commit Mono:size=16"])

    def test_scale_applies_to_family_and_size(self):
        with tempfile.TemporaryDirectory() as home:
            self.write_conf(home, "# komentář\n  pismo = 80\n")
            out, _ = self.run_c(home, ["Commit Mono:size=16", "monospace:size=13", "bez velikosti"])
        self.assertEqual(out, ["80", "Commit Mono:size=12.8", "monospace:size=10.4", "bez velikosti"])

    def test_without_spaces_and_out_of_range(self):
        with tempfile.TemporaryDirectory() as home:
            self.write_conf(home, "pismo=120\n")
            self.assertEqual(self.run_c(home, [])[0], ["120"])
            self.write_conf(home, "pismo = 10\n")
            out, err = self.run_c(home, [])
        self.assertEqual(out, ["100"])
        self.assertIn("50–150", err)

    def test_all_fonts_use_scale(self):
        setup = SRC[SRC.index("static void fonts_setup(void){"):]
        setup = setup[:setup.index("xft_bar_medium)return;")]
        self.assertEqual(len(re.findall(r'XftFontOpenName\(dpy,DefaultScreen\(dpy\),fname\("', setup)), 10)
        self.assertNotRegex(setup, r'XftFontOpenName\(dpy,DefaultScreen\(dpy\),"')
        self.assertIn("(scale?22:17)*font_pct/100", setup)
        self.assertIn("appearance_load();", setup)

    def test_installer_creates_config(self):
        self.assertIn("for conf in timer kalendar vzhled; do", (ROOT / "install.sh").read_text())
        self.assertIn("pismo = 100", (ROOT / "vzhled.conf.example").read_text())

    def test_installer_ignores_git_clone_metadata(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn("tar --exclude=./.git --exclude=./.github", text)
        self.assertIn("! -path './.git/*'", text)


if __name__ == "__main__":
    unittest.main()
