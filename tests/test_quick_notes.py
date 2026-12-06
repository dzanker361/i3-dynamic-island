"""Workspace routing and editor parity tests; no running WM needed."""
import subprocess
import tempfile
import unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
SRC=(ROOT/'i3-island.c').read_text()
NOTES=(ROOT/'quick-notes-x11.c').read_text()
class QuickNotesI3(unittest.TestCase):
    def test_nearest_free_workspace_on_both_outputs(self):
        snippet=r'''#include <stdio.h>
#include "i3-notes-target.h"
#define CHECK(x) do {if(!(x))return __LINE__;} while(0)
int main(void){
 int used[10]={0};
 used[3]=1;used[4]=1;
 CHECK(i3_notes_workspace(used,3,1,5)==2);
 CHECK(i3_notes_workspace(used,3,6,9)==7);
 used[4]=0;
 CHECK(i3_notes_workspace(used,3,1,5)==4);
 for(int i=1;i<=5;i++)used[i]=1;
 CHECK(i3_notes_workspace(used,3,1,5)==3);
 for(int i=6;i<=9;i++)used[i]=1;
 CHECK(i3_notes_workspace(used,8,6,9)==8);
 used[7]=0;
 CHECK(i3_notes_workspace(used,8,6,9)==7);
 puts("routing OK");return 0;
}'''
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp,'test.c');exe=Path(tmp,'test');t.write_text(snippet)
            c=subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-I',str(ROOT),str(t),'-o',str(exe)],capture_output=True,text=True)
            self.assertEqual(c.returncode,0,c.stderr)
            run=subprocess.run([str(exe)],capture_output=True,text=True)
            self.assertEqual(run.returncode,0,run.stderr)
            self.assertIn('routing OK',run.stdout)
    def test_panel_has_visible_notebook_icon_and_separate_hitbox(self):
        # 1.0.25: own slot and own click target from island.conf.
        for term in ['case IM_NOTES:draw_notes_icon(pix,x,0,w,h,GOLD);','case IM_NOTES:return bar_px(25);',
                     'case IM_NOTES:\n  if(panel)close_panel();\n  launch_quick_notes(m);','launch_quick_notes(m)']:
            self.assertIn(term,SRC)
        self.assertLess(SRC.index('draw_notes_icon(pix'),SRC.index('case IM_NOTES:\n  if(panel)close_panel();'))
        self.assertIn('notes_tree_scan',SRC)
        self.assertIn('"[con_id=%lld] focus"',SRC)
        self.assertIn('"workspace number %d"',SRC)
    def test_native_utf8_editor_parity(self):
        for t in ['select_word(', 'select_sentence(', 'mouse_motion(', 'primary_own(',
                  'pressed_button==1?gold','hover_button==1?hoverbg', 'XftDrawStringUtf8',
                  'XSetSelectionOwner(d,clipboard', 'notes.json','Snaprime úvěry - postup']:
            self.assertIn(t, NOTES)
        self.assertIn('i3-island/quick-notes', NOTES)
        self.assertIn('i3-island-notes',NOTES)
        self.assertNotIn('dwm-island/quick-notes',NOTES)
if __name__=='__main__':unittest.main()
