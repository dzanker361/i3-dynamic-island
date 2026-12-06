from pathlib import Path
import wave
import unittest

ROOT=Path(__file__).resolve().parents[1]

class ScaledPanelTests(unittest.TestCase):
    def test_bar_uses_responsive_heights(self):
        s=(ROOT/'i3-island.c').read_text()
        self.assertIn('m->height=!strcmp(m->name,"eDP-1")?43:32;',s)
        self.assertIn('notch_radius(h)',s) # 2.1: notch
        self.assertIn('panel_large(m->height)?510:440',s)
        self.assertIn('island_center_geometry_sized',s)
        self.assertIn('xft_bar_medium=XftFontOpenName',s)
        self.assertIn('bar_drawing=0',s)
    def test_gong_is_real_pcm_wave(self):
        with wave.open(str(ROOT/'assets'/'timer-done.wav')) as f:
            self.assertEqual(f.getnchannels(),2)
            self.assertEqual(f.getsampwidth(),2)
            # The bundled gong is 4.824 s long; it only needs to be a real
            # multi-second PCM recording, not a synthesized click.
            self.assertGreater(f.getnframes()/f.getframerate(),4)
    def test_sound_installer_preserves_preexisting_backup(self):
        install=(ROOT/'install-local.sh').read_text()
        self.assertIn('"$HERE/assets/timer-done.wav"',install)
        self.assertIn('"$BACKUP/$(basename "$b")"',install)
    def test_third_tag_has_filled_vector_folder(self):
        s=(ROOT/'i3-island.c').read_text()
        self.assertIn('if(number==3){draw_folder_icon',s)
        self.assertIn('XFillPolygon(dpy,d,gc,flap',s)

if __name__=='__main__':
    unittest.main()
