from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def test_export_response_not_suppressed_by_timer_popup():
    ui = (ROOT / "i3-island.c").read_text()
    helper = (ROOT / "i3-helper.c").read_text()
    assert 'if(!strncmp(copy,"E|",2))' in ui
    assert 'open_panel(8);return;' in ui
    assert '"E|CSV uloženo: timer-report.csv\\n"' in helper
    assert '"E|CSV se nepodařilo uložit\\n"' in helper
    assert 'if(!panel||critical)' in ui
