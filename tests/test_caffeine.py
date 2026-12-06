import pathlib,unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
class CaffeinePortTests(unittest.TestCase):
 def test_icon_only_to_the_right_of_weather(self):
  s=(ROOT/'i3-island.c').read_text()
  # 1.0.25: position comes from island.conf; next to weather it keeps the
  # small caffeine gap, the icon draws into its own slot.
  self.assertIn('if((a==IM_WEATHER&&b==IM_CAFFEINE)||(a==IM_CAFFEINE&&b==IM_WEATHER))return f->caffeine_gap;',s)
  self.assertIn('case IM_CAFFEINE:caffeine_icon(pix,x,0,w,h,caffeine_state);',s)
  self.assertIn('helper_command("C|CAFFEINE|TOGGLE")',s)
  self.assertIn('if(caffeine_state==1)return;',s)
  self.assertIn('state==1?GREEN',s)
 def test_helper_supervision(self):
  s=(ROOT/'i3-helper.c').read_text()
  for key in ['caffeine_tick(fd)','caffeine_stop();','caffeine_send(fd)','I3_ISLAND_CAFFEINE_SCRIPT','C|CAFFEINE|TOGGLE']:
   self.assertIn(key,s)
 def test_sound_and_fonts_are_preserved(self):
  s=(ROOT/'install-local.sh').read_text()
  self.assertIn('if [[ ! -e "$HOME/.local/share/i3-island/timer-done.wav" ]]',s)
  self.assertIn("readelf -d",s)
  self.assertIn('libXft',s)
 def test_guard_restores_xidlehook(self):
  s=(ROOT/'caffeine-session.py').read_text()
  self.assertIn('os.kill(pid, signal.SIGSTOP)',s)
  self.assertIn('os.kill(pid, signal.SIGCONT)',s)
  self.assertIn('resume_xidlehook(stopped_xidlehook)',s)
