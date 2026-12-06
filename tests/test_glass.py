from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

class GlassTests(unittest.TestCase):
    def test_glass_is_background_only(self):
        s = (ROOT / "i3-island.c").read_text()
        for symbol in ("PILL_GLASS", "POPUP_GLASS"):
            self.assertIn("#define " + symbol, s)
        self.assertIn("use_argb?PILL_GLASS:BG", s)
        self.assertIn("use_argb?POPUP_GLASS:BG", s)
        self.assertIn("h,notch_radius(h),use_argb?PILL_GLASS:BG", s)  # 2.1: notch
        self.assertIn("15,use_argb?POPUP_GLASS:BG", s)
        self.assertIn("XSetClassHint(dpy,win,&hint)", s)
    def test_specific_rule_precedes_dock_rule(self):
        cfg = (ROOT / "picom-island.conf").read_text()
        self.assertLess(cfg.index("class_g = 'I3Island'"), cfg.index("window_type = 'dock'"))
        island_rule = next(line for line in cfg.splitlines() if "class_g = 'I3Island'" in line)
        for token in ("blur-background = true", "opacity = 1.0", "corner-radius = 0"):
            self.assertIn(token, island_rule)
    def test_layout_has_real_effect_and_logs_errors(self):
        s = (ROOT / "i3-island.c").read_text()
        self.assertIn("layout toggle splith splitv stacking", s)
        self.assertIn("layout toggle split", s)
        self.assertIn("focus parent; %s; focus child", s)
        self.assertIn("i3 odmítlo příkaz", s)

if __name__ == '__main__':
    unittest.main()
