"""1.0.23: month dots expire after 5 minutes, like the desktop panel."""
from pathlib import Path
import unittest
UI = (Path(__file__).resolve().parents[1] / "i3-island.c").read_text()
class MonthDotsRefresh(unittest.TestCase):
    def test_dots_have_a_lifetime(self):
        self.assertIn("marker_state==2&&now_ms()-marker_loaded<300000UL)return;", UI)
        self.assertIn("marker_state=2;marker_loaded=now_ms();", UI)
        # opening the calendar always goes through the month request
        self.assertIn("selected_day=tm.tm_mday;google_month_request();open_panel(1);", UI)
if __name__ == "__main__": unittest.main()
