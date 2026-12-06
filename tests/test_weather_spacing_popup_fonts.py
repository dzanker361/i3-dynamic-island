"""Regression checks for the weather glyph clearance and enlarged popup fonts."""
import re
import unittest
from pathlib import Path

SRC=(Path(__file__).resolve().parents[1]/'i3-island.c').read_text()

class WeatherSpacingAndPopupFonts(unittest.TestCase):
    def test_weather_icon_has_clearance_on_both_sides(self):
        self.assertIn('weather_gap=large?22:17', SRC)
        self.assertIn('weather_slot=bar_px(25)', SRC)
        self.assertIn('weather_icon_bar(pix,wx+bar_px(4)', SRC)
        self.assertIn('textdraw(pix,wx+weather_slot,ty,temperature_w+6,temperature', SRC)
        # X11 weather glyph stays within a 19px bounding box. For the
        # 43px panel, it must end before the temperature's 4px text inset.
        px=lambda n:(n*4+1)//3
        self.assertGreaterEqual(px(25)+4-(px(4)+19), 8)
        self.assertGreaterEqual(22, 19)

    def test_popup_fonts_larger_without_bar_font_change(self):
        # 1.1.2: same font as dwm Island, Commit Mono as the fallback family.
        F='"MesloLGM Nerd Font,Commit Mono:pixelsize=%d"'
        self.assertRegex(SRC, r'xft_small=XftFontOpenName\([^\n]*'+re.escape(F%17))
        self.assertRegex(SRC, r'xft_medium=XftFontOpenName\([^\n]*'+re.escape(F%20))
        self.assertRegex(SRC, r'xft_large=XftFontOpenName\([^\n]*'+re.escape(F%24))
        self.assertRegex(SRC, r'xft_bar_small=XftFontOpenName\([^\n]*'+re.escape(F%18))
        self.assertRegex(SRC, r'xft_bar_medium=XftFontOpenName\([^\n]*'+re.escape(F%24))
        self.assertIn('m->height=!strcmp(m->name,"eDP-1")?43:32;',SRC)
        self.assertIn('bar_drawing=1', SRC)

    def test_agenda_has_room_for_larger_type_and_matching_click_target(self):
        self.assertIn('p==6?445:', SRC)
        self.assertIn('int k=i+scroll,y=78+i*55;', SRC)
        self.assertIn('textdraw(pix,28,y+22,w-60,ev[k].title', SRC)
        self.assertIn('textdraw(pix,28,y+42,w-60,ev[k].location', SRC)
        self.assertIn('draw_button(pix,18,406,w-36,34', SRC)
        self.assertIn('if(y>=404)open_panel(1)', SRC)
        self.assertLess(78+4*55+42+22, 406)

if __name__=='__main__':unittest.main()
