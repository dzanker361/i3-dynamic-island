"""Timer restart button and the permanent 50/10 work-break cycle."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class TimerRestartTests(unittest.TestCase):
    def test_two_phase_cycle_and_restart_command(self):
        worktimer = (ROOT / 'island-worktimer.h').read_text()
        ui = (ROOT / 'i3-island.c').read_text()
        helper = (ROOT / 'i3-helper.c').read_text()
        self.assertIn('#define WT_CONFIG_DEFAULTS {50*WT_MINUTE,10*WT_MINUTE,10*WT_MINUTE,1,', worktimer)  # 1 kolo = 50/10 bez konce
        self.assertIn('if(!(phase&1))return wtc.work_ms;', worktimer)  # sudá fáze = práce, lichá = pauza
        self.assertIn('static void wt_restart(uint64_t now)', worktimer)
        self.assertIn('"Restart"', ui)
        self.assertIn('timer_restart()', ui)
        self.assertIn('C|RESTART', ui)
        self.assertIn('C|RESTART', helper)
        self.assertIn('wt_restart(now)', helper)
        self.assertIn('"Práce %d min"', ui)
        self.assertIn('"Pauza %d min"', ui)

    def test_restart_button_has_its_own_third_column(self):
        ui = (ROOT / 'i3-island.c').read_text()
        self.assertIn('int bw3=(w-54)/3;', ui)
        self.assertIn('draw_button(pix,36+2*bw3,190,bw3,44,"Restart",BLUE)', ui)
        self.assertIn('else timer_restart();', ui)


if __name__ == '__main__':
    unittest.main()
